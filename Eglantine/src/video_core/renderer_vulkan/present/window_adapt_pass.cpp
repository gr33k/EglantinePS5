// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2024 yuzu Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/frontend/framebuffer_layout.h"
#include "hud.h"
#include "switch_menu_view.h"
#include "vulkan_hud_shaders.h"
#include "video_core/framebuffer_config.h"
#include "video_core/host_shaders/vulkan_present_vert_spv.h"
#include "video_core/renderer_vulkan/present/layer.h"
#include "video_core/renderer_vulkan/present/present_push_constants.h"
#include "video_core/renderer_vulkan/present/util.h"
#include "video_core/renderer_vulkan/present/window_adapt_pass.h"
#include "video_core/renderer_vulkan/vk_present_manager.h"
#include "video_core/renderer_vulkan/vk_shader_util.h"
#include "video_core/vulkan_common/vulkan_device.h"
#include "video_core/vulkan_common/vulkan_memory_allocator.h"

namespace Vulkan {

WindowAdaptPass::WindowAdaptPass(const Device& device, VkFormat frame_format, vk::Sampler&& sampler_, vk::ShaderModule&& fragment_shader_)
    : sampler(std::move(sampler_))
    , fragment_shader(std::move(fragment_shader_))
{
    CreateDescriptorSetLayout(device);
    CreatePipelineLayout(device);
    CreateVertexShader(device);
    CreateRenderPass(device, frame_format);
    CreatePipelines(device);
}

WindowAdaptPass::~WindowAdaptPass() = default;

void WindowAdaptPass::Draw(const Device& device, RasterizerVulkan& rasterizer, Scheduler& scheduler, size_t image_index,
                           std::list<Layer>& layers,
                           std::span<const Tegra::FramebufferConfig> configs,
                           const Layout::FramebufferLayout& layout, Frame* dst, bool draw_hud) {

    const VkFramebuffer host_framebuffer{*dst->framebuffer};
    const VkRenderPass renderpass{*render_pass};
    const VkPipelineLayout graphics_pipeline_layout{*pipeline_layout};
    const VkExtent2D render_area{
        .width = dst->width,
        .height = dst->height,
    };

    const size_t layer_count = configs.size();
    std::vector<PresentPushConstants> push_constants(layer_count);
    std::vector<VkDescriptorSet> descriptor_sets(layer_count);
    std::vector<VkPipeline> graphics_pipelines(layer_count);

    auto layer_it = layers.begin();
    for (size_t i = 0; i < layer_count; i++) {
        switch (configs[i].blending) {
        case Tegra::BlendMode::Opaque:
        default:
            graphics_pipelines[i] = *opaque_pipeline;
            break;
        case Tegra::BlendMode::Premultiplied:
            graphics_pipelines[i] = *premultiplied_pipeline;
            break;
        case Tegra::BlendMode::Coverage:
            graphics_pipelines[i] = *coverage_pipeline;
            break;
        }

        layer_it->ConfigureDraw(device, &push_constants[i], &descriptor_sets[i], rasterizer, *sampler,
                                image_index, configs[i], layout);
        layer_it++;
    }

    const auto hud = draw_hud ? Eden::GetVulkanHud() : Eden::HudSnapshot{};
    const auto menu_state = Eden::SwitchMenu::view.load(std::memory_order_acquire);
    const auto menu_generation =
        static_cast<Eden::SwitchMenu::Page>(menu_state & 0xffu) == Eden::SwitchMenu::Page::closed
            ? 0u : static_cast<std::uint32_t>(menu_state >> 32);
    const auto menu_ticket = Eden::SwitchMenu::TicketFor(dst, menu_generation);
    if ((hud.width || menu_generation) && !hud_pipeline) {
        const VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(hud)};
        hud_layout = device.GetLogical().CreatePipelineLayout(VkPipelineLayoutCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .pushConstantRangeCount = 1,
            .pPushConstantRanges = &range,
        });
        auto vertex = BuildShader(device, EDEN_HUD_VERT_SPV);
        auto fragment = BuildShader(device, EDEN_HUD_FRAG_SPV);
        hud_pipeline = CreateWrappedCoverageBlendingPipeline(
            device, render_pass, hud_layout, std::tie(vertex, fragment));
    }
    const VkPipeline hud_graphics_pipeline = *hud_pipeline;
    const VkPipelineLayout hud_pipeline_layout = *hud_layout;

    scheduler.Record([=](vk::CommandBuffer cmdbuf) {
        const f32 bg_red = Settings::values.bg_red.GetValue() / 255.0f;
        const f32 bg_green = Settings::values.bg_green.GetValue() / 255.0f;
        const f32 bg_blue = Settings::values.bg_blue.GetValue() / 255.0f;
        const VkClearAttachment clear_attachment{
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .colorAttachment = 0,
            .clearValue =
                {
                    .color = {.float32 = {bg_red, bg_green, bg_blue, 1.0f}},
                },
        };
        const VkClearRect clear_rect{
            .rect =
                {
                    .offset = {0, 0},
                    .extent = render_area,
                },
            .baseArrayLayer = 0,
            .layerCount = 1,
        };

        BeginRenderPass(cmdbuf, renderpass, host_framebuffer, render_area);
        cmdbuf.ClearAttachments({clear_attachment}, {clear_rect});

        for (size_t i = 0; i < layer_count; i++) {
            cmdbuf.BindPipeline(VK_PIPELINE_BIND_POINT_GRAPHICS, graphics_pipelines[i]);
            cmdbuf.PushConstants(graphics_pipeline_layout, VK_SHADER_STAGE_VERTEX_BIT,
                                 push_constants[i]);
            cmdbuf.BindDescriptorSets(VK_PIPELINE_BIND_POINT_GRAPHICS, graphics_pipeline_layout, 0,
                                      descriptor_sets[i], {});
            cmdbuf.Draw(4, 1, 0, 0);
        }

        // The overlay's box, against the corner and at the size the settings name, laid out for a
        // picture 1080 rows high and scaled to this one (hud.h, PlaceHud).
        const auto hud_place = Eden::PlaceHud(hud, render_area.width, render_area.height);
        if (hud.width && (hud.loading || hud_place.shown)) {
            const VkRect2D scissor = hud.loading ? VkRect2D{{0, 0}, render_area} :
                VkRect2D{{static_cast<int32_t>(hud_place.box_x), static_cast<int32_t>(hud_place.box_y)},
                         {hud_place.box_w, hud_place.box_h}};
            const VkViewport viewport{static_cast<float>(scissor.offset.x), static_cast<float>(scissor.offset.y),
                static_cast<float>(scissor.extent.width), static_cast<float>(scissor.extent.height), 0, 1};
            cmdbuf.SetViewport(0, viewport);
            cmdbuf.SetScissor(0, scissor);
            cmdbuf.BindPipeline(VK_PIPELINE_BIND_POINT_GRAPHICS, hud_graphics_pipeline);
            auto constants = hud;
            if (hud.loading) {
                // The loading scene fills the picture: tell it how large that is.
                constants.x = render_area.width;
                constants.y = render_area.height;
            } else {
                // Where the text starts in this picture, and the rows its cells are laid out for.
                constants.x = hud_place.text_x;
                constants.y = hud_place.text_y;
                constants.width = hud_place.cell_rows;
            }
            cmdbuf.PushConstants(hud_pipeline_layout, VK_SHADER_STAGE_FRAGMENT_BIT, constants);
            cmdbuf.Draw(4, 1, 0, 0);
        }

        // The EmuHub menu is drawn after the guest and independently of the FPS HUD.
        // Confirm visibility only for four complete rows in this exact frame.
        if (menu_generation && hud_graphics_pipeline != VK_NULL_HANDLE &&
            Eden::SwitchMenu::FitsVulkanMenu(render_area.width, render_area.height, true)) {
            const auto units = [height = render_area.height](uint32_t value) {
                return value * height / 1080u;
            };
            const unsigned page=(menu_state>>9)&7u, cursor=(menu_state>>12)&7u;
            const unsigned res=(menu_state>>15)&15u, filter=(menu_state>>19)&15u;
            const bool error=menu_state&(1u<<23);
            const char* words[8]={"MENU","RESUME GAME","VIDEO SETTINGS","CONTROLS","CORE OPTIONS","ADVANCED","SELECT       BACK","RETURN TO EMUHUB"};
            if(page==1){
                words[0]="INPUT";
                words[1]=(menu_state&(1u<<24))?"SWAP A / B      SWAPPED":"SWAP A / B";
                words[2]=(menu_state&(1u<<25))?"SWAP X / Y      SWAPPED":"SWAP X / Y";
                words[3]="BACK";
                words[4]="";
                words[5]="THIS SESSION ONLY";
            }else if(page==2){
                static constexpr const char* sizes[]={"RESOLUTION       DEFAULT","RESOLUTION          0.5X","RESOLUTION         0.75X","RESOLUTION            1X","RESOLUTION          1.5X","RESOLUTION            2X","RESOLUTION            3X","RESOLUTION            4X"};
                static constexpr const char* filters[]={"UPSCALING        DEFAULT","UPSCALING       BILINEAR","UPSCALING            FSR","UPSCALING        BICUBIC","UPSCALING        NEAREST","UPSCALING           FSR3"};
                words[0]="CORE";
                words[1]=sizes[res<8?res:0];
                words[2]=filters[filter<6?filter:0];
                words[3]="USE CORE DEFAULTS";
                words[4]=error?"SAVE FAILED - RETRY":"SAVE FOR NEXT LAUNCH";
                words[5]="DISCARD AND GO BACK";
            }else if(page==4){
                const auto mute=(menu_state>>26)&3u, vibration=(menu_state>>28)&3u;
                words[0]="AUDIO";
                words[1]=mute==1?"GAME AUDIO            ON":mute==2?"GAME AUDIO           OFF":"GAME AUDIO       DEFAULT";
                words[2]=vibration==1?"VIBRATION            OFF":vibration==2?"VIBRATION             ON":"VIBRATION        DEFAULT";
                words[3]="USE CORE DEFAULTS";
                words[4]=error?"SAVE FAILED - RETRY":"SAVE FOR NEXT LAUNCH";
                words[5]="DISCARD AND GO BACK";
            }else if(page==5){
                words[0]="VIDEO";
                words[1]="TOGGLE FPS AND RESUME";
                words[2]="BACK";words[3]=words[4]="";
                words[5]="TOUCHPAD + R1 IN GAME";
            }else if(page==3){
                words[0]="EXIT";
                words[1]="RETURN TO EMUHUB?";
                words[2]="UNSAVED PROGRESS MAY BE LOST";
                words[3]=words[4]=words[5]="";
                words[6]="RETURN       CANCEL";
            }
            auto dp=[height=render_area.height](uint32_t v){return v*height/1080u;};
            const unsigned width=dp(800), left=render_area.width>=width?(render_area.width-width)/2:0u;
            unsigned rows_drawn=0;
            const unsigned count=page==3?4u:page==0?8u:page==1?6u:page==5?5u:7u;
            const unsigned top=(1080u-(92u+72u*(count-2u)+78u))/2u;
            for (unsigned j=0; j<count; ++j) {
                const unsigned row=(j+1==count)?6u:((page==1||page==5)&&j+2==count)?5u:(j==6?7u:j);
                Eden::HudSnapshot line{};
                for (unsigned k=0;k<28 && words[row][k];++k) line.glyphs[k]=uint32_t(words[row][k]);
                line.loading=0xee000000u|row|(j+1<count && j==cursor+1?16u:0u)|(page==3?32u:0u)|((page==1||page==5)?64u:0u);
                const auto upper=top+(j?92u+(j-1)*72u:0u);
                const auto w=width,y=dp(upper),h=dp(upper+(row==0?92u:row==6?78u:72u))-y;
                const auto x=left;
                if (!w || !h || x + w > render_area.width || y + h > render_area.height) break;
                const VkRect2D scissor{{static_cast<int32_t>(x), static_cast<int32_t>(y)}, {w, h}};
                const VkViewport viewport{static_cast<float>(x), static_cast<float>(y),
                    static_cast<float>(w), static_cast<float>(h), 0, 1};
                cmdbuf.SetViewport(0, viewport);
                cmdbuf.SetScissor(0, scissor);
                cmdbuf.BindPipeline(VK_PIPELINE_BIND_POINT_GRAPHICS, hud_graphics_pipeline);
                line.x = x;
                line.y = y;
                line.width = render_area.height;
                cmdbuf.PushConstants(hud_pipeline_layout, VK_SHADER_STAGE_FRAGMENT_BIT, line);
                cmdbuf.Draw(4, 1, 0, 0);
                ++rows_drawn;
            }
            if (rows_drawn==count) {
                // Palette rows reuse the existing 128-byte push constants and HUD pipeline.
                static constexpr uint32_t pixels[61][20]={{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973820u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3149647052u,3149642683u,3149642683u,3435973563u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973820u,3435973563u,3149642939u,3435973580u,3435973836u,3150761164u,3149642700u,3435973835u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3167538380u,3435973836u,3435973820u,3435973836u,3434925260u,3435973836u,3435973836u,3435973836u},
{3435973836u,2000080076u,2012116855u,2004252519u,3435906679u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3419196620u,2290365291u,3419131447u,1145324345u,3435902787u,3435973836u,2043399372u,2004370500u,3435973577u,3435973836u},
{3435973836u,286506172u,286331153u,286331153u,3434885936u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3419196620u,1145184846u,3149645346u,1145324583u,3435902754u,3435973836u,1223474380u,1109533218u,3435973577u,3435973836u},
{3435973836u,1350844u,0u,0u,3418756912u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3419196620u,1145324615u,2092745540u,2290649155u,3435908740u,3435973836u,1212795852u,1109533218u,3435973577u,3435973836u},
{3435973836u,228540u,286261248u,273u,3418848864u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3166489804u,1145324103u,1824241540u,1145325636u,3435907460u,3435973836u,676252620u,1948394018u,3435973820u,3435973836u},
{3435973836u,228540u,286261248u,1u,3149494641u,3166419899u,3150761147u,3434855611u,3149642700u,3167538107u,2612771771u,608453191u,2076954228u,1145324616u,3149642100u,3149647035u,679984059u,3827442210u,3434855355u,3435973836u},
{3435973836u,93131u,0u,0u,3435887073u,3435973836u,3434855372u,3419196620u,3435973836u,3435969740u,2630667468u,572662308u,2043398516u,1145324612u,3435974116u,3435969740u,680058060u,2485396002u,3150761164u,3435973836u},
{3435973836u,14796u,858984448u,70451u,2658791059u,2004327401u,2043464942u,3164530551u,2576841163u,4207724953u,2040428409u,572662306u,2411444596u,1145324612u,4008146808u,4008430574u,612951934u,2015642692u,3432478791u,3435973835u},
{3435973836u,6091u,2577272832u,3827859177u,572680167u,823202594u,309958531u,3347329297u,858854332u,533525299u,2201030929u,572662306u,2395786472u,1145324612u,608313992u,1111988610u,612508194u,608453700u,3072476194u,3435973820u},
{3435973836u,286332876u,2576953344u,3883396841u,1006u,369u,270608u,1913651200u,924u,398222096u,1929379840u,572662308u,1201598183u,1145324610u,1145324622u,1143499140u,1115964484u,1109673028u,1111770180u,3435973563u},
{3435973836u,286332860u,2658611201u,2523393774u,377u,17u,77824u,536870912u,1006u,398225200u,3875536896u,572662338u,608445000u,1145324612u,1145324622u,1143507428u,1122518084u,1145324612u,608453700u,3435973575u},
{3167538380u,286332060u,286261521u,855642385u,55u,257u,12561u,805306368u,375u,110950704u,1997537280u,572802114u,1145324612u,2219066436u,1145324583u,1143507432u,1115112516u,1145324612u,1145324612u,3435969682u},
{3167538380u,286261628u,17u,3858759680u,55u,0u,65809u,805306368u,103u,60619056u,1191182336u,572802114u,1145184802u,2183414852u,574899239u,1143246568u,1111958084u,1145324612u,574899268u,3435969650u},
{3435973836u,286339452u,286331153u,3876585472u,269553943u,286339856u,319885585u,268435472u,1114174u,32292400u,772800512u,572671010u,572662306u,1914839586u,572662308u,572685976u,572989986u,2183275042u,572662308u,3435969652u},
{3419196620u,2004321387u,858993732u,3910140211u,286331159u,856791393u,2036404531u,806424849u,17895737u,275634032u,1311768593u,2219345988u,1145324612u,3829679172u,1145324610u,1145208471u,1143882820u,3997451332u,1145324622u,3435907908u},
{3419196620u,2004305017u,860112759u,2570064691u,286470967u,856923795u,4025946931u,806424849u,17895739u,292277985u,1197473809u,2223540360u,2290649224u,3896805512u,1145324610u,1145212574u,2284291140u,4007938184u,1149535374u,3435907908u},
{3419196620u,2004321358u,1734751031u,3915461427u,322122550u,859019678u,2080060211u,1611731217u,286331161u,288995699u,1215303953u,1149798536u,2219057700u,2001242248u,2219066434u,1149402782u,2284287044u,3921102984u,1216906318u,3435973492u},
{3419196620u,2004318023u,3919167287u,3890710398u,322122547u,859007897u,1773875507u,2433814801u,286339862u,287230438u,2222002449u,3901261960u,2230220935u,1195935880u,2219066434u,2290372334u,2286216328u,4006496392u,2290648110u,3435969652u},
{3167538380u,2004318023u,2577000759u,2577301225u,858993459u,858995609u,966353203u,2433815347u,286470931u,856923110u,2229473553u,3897067656u,2222909310u,1313376392u,2223260740u,2290624750u,2286085256u,2394835080u,2290649160u,3435969764u},
{2629618892u,2004318018u,2576840246u,1765177753u,1664312115u,859007385u,381645107u,3004379955u,322122547u,858863971u,2222330129u,3897067656u,2219744187u,776505480u,1149798532u,2290631751u,2290279560u,2296662152u,1216907394u,3435969684u},
{3971796172u,2004318082u,1719105127u,387134310u,1634100787u,859007385u,381678387u,3054711603u,858993459u,858985267u,2222395667u,3897067656u,2286460092u,776505480u,1216907400u,2290649154u,2290251912u,1143113864u,1216907400u,3435973559u},
{2092747980u,2004318068u,1735882615u,993211238u,2472961587u,858994585u,918549299u,4128453427u,858993459u,858993459u,2286359347u,2655553672u,2284383163u,1317308552u,2290649224u,2290649224u,2290255944u,2290649224u,2223540360u,3435973577u},
{2076953804u,2004318084u,1717991287u,996356915u,3006686771u,858994623u,916452915u,4281545523u,858993459u,858993459u,2286826291u,3196618888u,2286480828u,1316259976u,2290649224u,2290649224u,2290370632u,2290649224u,3834153096u,3435973820u},
{1238093004u,2004318084u,862349175u,962671411u,3056809523u,858994335u,862650163u,4281545523u,858993462u,858993459u,2286826291u,3196356744u,2286190027u,2397341832u,2290649220u,2290648200u,2290624328u,2290648200u,3192424584u,3435973835u},
{667667660u,859063364u,858993459u,329331507u,4128453427u,858993151u,829161267u,4284560179u,858992954u,858992947u,2286379315u,3379857544u,2286062539u,2296678536u,2290649156u,2290648132u,2290624584u,2290631816u,3420735624u,3435973835u},
{415026380u,1714631475u,858993507u,919802163u,1714500451u,322122751u,859530801u,2942513971u,286339947u,288449841u,572809489u,3380888098u,572673739u,2006458914u,608445006u,572662404u,608315522u,1145337924u,3167633956u,3435973836u},
{3921464524u,2577002102u,2129587945u,4133906023u,1701209855u,1718615983u,4294702677u,3059045718u,1431764908u,1431662422u,862348629u,3420874339u,2288466379u,3956181128u,2290639703u,2290648199u,2290649224u,1216907128u,3418134340u,3435973836u},
{3435973836u,4294967273u,4294967295u,4294338159u,4284940287u,1728052426u,4291559414u,3489031935u,1432353740u,1718615039u,1718616054u,3434047334u,2004810443u,3167526638u,2666428015u,4008146814u,4008636030u,2022211230u,3435908254u,3435973836u},
{3150761164u,3435973836u,3435973836u,3435973836u,3435973836u,3435973820u,3435973836u,3435977389u,3132935372u,3435973836u,3435834076u,3435973836u,3435973836u,3419131084u,3435903948u,3435973836u,3435973836u,3434863820u,3435969484u,3435973836u},
{3435973836u,3149642683u,3149642683u,3166419899u,3433806779u,2863312348u,1459473354u,2862962005u,3435969739u,4207664332u,3210040661u,3434855354u,3153771468u,3435969467u,3150761163u,3149642683u,3149642683u,3167538107u,3435973819u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,1431698124u,3438630229u,3402409469u,1432014301u,2773833045u,3722304715u,3394612397u,3435969979u,3435973836u,3435973836u,3435973836u,3418082508u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,2863311533u,4294967295u,1431655882u,1609913845u,3433387349u,1431690444u,2773874005u,3435973852u,4116011724u,3150761181u,4294967290u,3668617898u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,4241280204u,1431655765u,1431655765u,1442471845u,1431655765u,1431655765u,1610590975u,4116010325u,4116706655u,1431655775u,2862964565u,1431655765u,1431655765u,3435974095u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,2899102924u,1431655765u,1431655765u,1432337573u,1431655765u,1431655765u,1437377877u,1398101333u,1431655733u,1431655253u,4116010325u,1431655765u,1431655765u,3435973834u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3721186508u,2863311581u,1431677644u,894656341u,1431655253u,1442557781u,1431527253u,1431655763u,1431655253u,2773832531u,3722291885u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973837u,3150761164u,1431677917u,1431655765u,1432024405u,1442622639u,1431698607u,1431698165u,1431655765u,3701822805u,3434855357u,3704409292u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,2857762012u,2863617530u,2863446703u,1433185740u,3722107611u,2864565450u,4289373690u,3452754607u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,2896538828u,3435900364u,3436039372u,2784812237u,3453799644u,3435908300u,3435973835u,3436039116u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3452751052u,3436039133u,3435973837u,3435973836u,3435973836u,3435973836u,3721190876u,3435973837u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3436039372u,3435973836u,3435973836u,3452751052u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u},
{3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u,3435973836u}};
                for(unsigned v=0;v<61;++v){
                    const auto x=left+dp(34), y=dp(top+17+v), w=dp(160), h=dp(top+18+v)-y;
                    if(!h||!w)continue;
                    Eden::HudSnapshot strip{};
                    strip.x=x;strip.y=y;strip.width=render_area.height;strip.loading=0xee000008u;
                    for(unsigned k=0;k<20;++k)strip.glyphs[k]=pixels[v][k];
                    const VkRect2D clip{{static_cast<int32_t>(x),static_cast<int32_t>(y)},{w,h}};
                    const VkViewport box{float(x),float(y),float(w),float(h),0,1};
                    cmdbuf.SetViewport(0,box);cmdbuf.SetScissor(0,clip);
                    cmdbuf.PushConstants(hud_pipeline_layout,VK_SHADER_STAGE_FRAGMENT_BIT,strip);
                    cmdbuf.Draw(4,1,0,0);
                }
                Eden::SwitchMenu::RecordFullDraw(menu_ticket,menu_generation);
            }

        }
        cmdbuf.EndRenderPass();
    });
}

VkDescriptorSetLayout WindowAdaptPass::GetDescriptorSetLayout() {
    return *descriptor_set_layout;
}

VkRenderPass WindowAdaptPass::GetRenderPass() {
    return *render_pass;
}

void WindowAdaptPass::CreateDescriptorSetLayout(const Device& device) {
    descriptor_set_layout =
        CreateWrappedDescriptorSetLayout(device, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER});
}

void WindowAdaptPass::CreatePipelineLayout(const Device& device) {
    const VkPushConstantRange range{
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
        .offset = 0,
        .size = sizeof(PresentPushConstants),
    };

    pipeline_layout = device.GetLogical().CreatePipelineLayout(VkPipelineLayoutCreateInfo{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .setLayoutCount = 1,
        .pSetLayouts = descriptor_set_layout.address(),
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &range,
    });
}

void WindowAdaptPass::CreateVertexShader(const Device& device) {
    vertex_shader = BuildShader(device, VULKAN_PRESENT_VERT_SPV);
}

void WindowAdaptPass::CreateRenderPass(const Device& device, VkFormat frame_format) {
    render_pass = CreateWrappedRenderPass(device, frame_format, VK_IMAGE_LAYOUT_UNDEFINED);
}

void WindowAdaptPass::CreatePipelines(const Device& device) {
    opaque_pipeline = CreateWrappedPipeline(device, render_pass, pipeline_layout,
                                            std::tie(vertex_shader, fragment_shader));
    premultiplied_pipeline = CreateWrappedPremultipliedBlendingPipeline(
        device, render_pass, pipeline_layout, std::tie(vertex_shader, fragment_shader));
    coverage_pipeline = CreateWrappedCoverageBlendingPipeline(
        device, render_pass, pipeline_layout, std::tie(vertex_shader, fragment_shader));
}

} // namespace Vulkan
