// SPDX-License-Identifier: GPL-3.0-or-later
#version 450
#extension GL_GOOGLE_include_directive : enable
layout(push_constant) uniform Text { uint glyphs[28]; uint width; uint x; uint y; uint loading; } text;
layout(location = 0) out vec4 color;
#include "loading_text.glsl"
#include "loading_scene.glsl"
void main() {
    // Vulkan push-constant arrays require dynamically uniform indices. Load
    // each word at a constant index before the per-pixel local-array lookup.
    uint glyphs[28] = uint[28](
        text.glyphs[0], text.glyphs[1], text.glyphs[2], text.glyphs[3],
        text.glyphs[4], text.glyphs[5], text.glyphs[6], text.glyphs[7],
        text.glyphs[8], text.glyphs[9], text.glyphs[10], text.glyphs[11],
        text.glyphs[12], text.glyphs[13], text.glyphs[14], text.glyphs[15],
        text.glyphs[16], text.glyphs[17], text.glyphs[18], text.glyphs[19],
        text.glyphs[20], text.glyphs[21], text.glyphs[22], text.glyphs[23],
        text.glyphs[24], text.glyphs[25], text.glyphs[26], text.glyphs[27]);
    if ((text.loading & 0xfffffff0u)==0xee000000u) {
        int row=int(text.loading&3u);
        bool confirm=(text.loading&8u)!=0u;
        bool focus=(text.loading&4u)!=0u;
        float unitPx=float(text.width)/1080.;
        vec2 pt=(gl_FragCoord.xy-vec2(text.x,text.y))/unitPx;
        float x=pt.x,y=pt.y;
        float gy=y+float(row)*80.;
        vec2 edge=abs(vec2(x,gy)-vec2(400.,160.))-vec2(375.,135.);
        float sd=length(max(edge,0.))+min(max(edge.x,edge.y),0.)-25.;
        if(sd>0.)discard;
        vec3 cyan=vec3(.27,.92,1.),pink=vec3(1.,.34,.64),white=vec3(.93,.97,1.);
        vec3 accent=mix(cyan,pink,x/800.);
        vec3 ink=white;
        vec3 bg=mix(vec3(.078,.11,.22),vec3(.025,.041,.106),gy/320.);
        if(sd>-2.)bg=mix(bg,accent,.6);
        if(gy<6.)bg=accent;
        float scale=4.,start=88.;
        if(row==0){
            ink=cyan;start=40.;scale=4.;
            if(x>624.&&x<752.&&abs(y-43.)<11.&&mod(x+y*.54,26.)<16.)bg=accent;
        } else if(row<3){
            vec2 d=abs(pt-vec2(400.,40.))-vec2(360.,24.);
            float r=length(max(d,0.))+min(max(d.x,d.y),0.)-12.;
            if(r<0.&&!confirm)bg=focus?mix(cyan,vec3(.52,.76,1.),x/800.):vec3(.10,.15,.256);
            if(focus&&!confirm){
                ink=vec3(.025,.06,.15);
                if(abs(abs(y-40.)+(x-65.)-8.)<3.&&abs(y-40.)<12.)bg=ink;
            }
            if(confirm){
                start=40.;scale=row==1?4.:3.;
                ink=row==1?white:vec3(1.,.775,.51);
            }
        } else {
            scale=3.;start=88.;
            if(y<1.6&&x>32.&&x<768.)bg=vec3(.20,.29,.43);
            vec2 a=abs(pt-vec2(60.,39.)),b=pt-vec2(330.,39.);
            if(abs(a.x-a.y)<3.6&&max(a.x,a.y)<12.)bg=vec3(.44,.68,1.);
            if(abs(length(b)-12.)<2.6)bg=pink;
        }
        vec2 local=pt-vec2(start,40.-scale*3.);
        if(local.x>=0.&&local.y>=0.){
            ivec2 cell=ivec2(local/scale);
            int i=cell.x/6, col=cell.x%6;
            if(i<28 && col<5 && cell.y<6){
                uint word=glyphs[i];
                int bit=cell.y*5+col;
                if(bit<32 && ((word>>uint(bit))&1u)!=0u)bg=ink;
            }
        }
        color=vec4(bg,1.);
        return;
    }

    if (text.loading != 0u && text.loading != 0x80000000u) {
        // The loading screen: x and y carry the picture's size, loading the milliseconds since
        // it began (plus one), the glyphs' words what the start is doing (hud.h). Vulkan counts
        // rows from the top.
        vec2 size = vec2(float(text.x), float(text.y));
        uint state[24];
        for (int i = 0; i < 24; ++i) state[i] = glyphs[i];
        color = vec4(loading_scene(vec2(gl_FragCoord.x, size.y - gl_FragCoord.y), size,
                                   float(text.loading - 1u) * 0.001, state), 1.0);
        return;
    }
    // The overlay: x and y are where its text starts, width the rows its cells are laid out
    // for (a glyph's cell is 4 pixels in a picture 1080 rows high at 1x; hud.h, PlaceHud). Two
    // glyphs to a word, the even one in the low half (hud.h, HudText).
    ivec2 p = ivec2(gl_FragCoord.xy) - ivec2(text.x, text.y);
    float cell_size = 4.0 * float(text.width) / 1080.0;
    bool ink = false;
    if (p.x >= 0 && p.y >= 0) {
        ivec2 cell = ivec2(vec2(p) / cell_size);
        int i = cell.x / 4;
        int x = cell.x % 4;
        if (i < 56 && x < 3 && cell.y < 5) {
            uint glyph = (glyphs[i >> 1] >> uint((i & 1) * 16)) & 0x7fffu;
            ink = ((glyph >> uint((4 - cell.y) * 3 + 2 - x)) & 1u) != 0u;
        }
    }
    color = ink ? vec4(0.9, 0.95, 1.0, 1.0) : vec4(0.025, 0.04, 0.075, 0.5);
}
