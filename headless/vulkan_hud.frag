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
        float x=pt.x,y=pt.y,gy=y+float(row)*80.;
        vec2 edge=abs(vec2(x,gy)-vec2(400.,160.))-vec2(382.,142.);
        float sd=length(max(edge,0.))+min(max(edge.x,edge.y),0.)-18.;
        if(sd>0.)discard;
        vec3 cyan=vec3(.36,.9,1.),white=vec3(.94,.97,1.);
        vec3 bg=mix(vec3(.055,.095,.2),vec3(.027,.045,.11),gy/320.);
        vec3 accent=mix(cyan,vec3(.53,.48,1.),x/800.);
        if(sd>-1.5)bg=mix(bg,accent,.38);
        if(gy<4.)bg=accent;
        float px=3.,start=92.,lineY=30.;
        vec3 ink=white;
        uint word=0u;
        if(row==0){
            px=4.;start=36.;lineY=28.;
            ink=mix(white,cyan,smoothstep(32.,55.,y));
            if((x+.46*y)>=275.&&(x+.46*y)<351.&&abs(y-42.)<10.&&mod(x+.46*y-275.,19.)<11.)bg=accent;
            if(x>320.){
                px=2.;start=764.-float(19)*16.;lineY=35.;
                ink=vec3(.69,.79,.97);
            }
        } else if(row<3){
            vec2 d=abs(pt-vec2(400.,40.))-vec2(359.,23.);
            float r=length(max(d,0.))+min(max(d.x,d.y),0.)-9.;
            if(r<0.&&!confirm)bg=focus?mix(vec3(.085,.37,.64),vec3(.095,.21,.45),x/800.):vec3(.085,.13,.225);
            if(focus&&!confirm){
                if(x<40.&&r<0.)bg=cyan;
                if(abs(abs(y-40.)+(x-66.)-7.)<2.6&&abs(y-40.)<10.)bg=cyan;
            }
            if(confirm){
                start=40.;px=row==1?3.:2.5;
                ink=row==1?white:vec3(1.,.79,.54);
            }
        } else {
            px=2.5;start=84.;lineY=31.;
            if(y<1.6&&x>32.&&x<768.)bg=vec3(.19,.26,.39);
            vec2 a=abs(pt-vec2(55.,40.)),b=pt-vec2(355.,40.);
            float ca=1.-smoothstep(2.,3.5,abs(a.x-a.y));
            if(max(a.x,a.y)<11.)bg=mix(bg,vec3(.48,.76,1.),ca);
            bg=mix(bg,vec3(1.,.53,.72),1.-smoothstep(1.7,3.1,abs(length(b)-11.)));
        }
        vec2 local=pt-vec2(start,lineY);
        if(local.x>=0.&&local.y>=0.&&local.y<8.*px){
            ivec2 cell=ivec2(local/px);
            int i=cell.x/8;
            bool rightSide=(row==0 && x>320.);
            if(rightSide){ switch(i){case 0:word=1041284159u;break;case 1:word=1025279038u;break;case 2:word=1041269793u;break;case 3:word=589284910u;break;case 4:word=589092465u;break;case 5:word=138547359u;break;case 6:word=474091662u;break;case 7:word=589092465u;break;case 8:word=1041284159u;break;case 9:word=0u;break;case 10:word=4026531889u;break;case 11:word=4026531886u;break;case 12:word=4026531888u;break;case 13:word=4026531888u;break;case 14:word=4026531888u;break;case 15:word=4026531886u;break;case 16:word=4026531888u;break;case 17:word=4026531888u;break;case 18:word=4026531891u;break;} }
            else if(i<28)word=glyphs[i];
            uvec2 bits=uvec2(0);
            switch(word){ case 589284910u:bits=uvec2(1667446300u,6513535u);break;
case 521715247u:bits=uvec2(1063478079u,4154211u);break;
case 1007715390u:bits=uvec2(50554428u,3958275u);break;
case 521717295u:bits=uvec2(1667445535u,2044771u);break;
case 1041284159u:bits=uvec2(1057162111u,8323843u);break;
case 34651199u:bits=uvec2(1057162111u,197379u);break;
case 1025279038u:bits=uvec2(1929578108u,8152675u);break;
case 588840497u:bits=uvec2(2137219939u,6513507u);break;
case 474091662u:bits=uvec2(404232318u,8263704u);break;
case 580033841u:bits=uvec2(253440867u,7551775u);break;
case 1041269793u:bits=uvec2(101058054u,8259078u);break;
case 588830577u:bits=uvec2(1803515747u,6513515u);break;
case 589092465u:bits=uvec2(2070898531u,6513523u);break;
case 488162862u:bits=uvec2(1667457854u,4088675u);break;
case 35112495u:bits=uvec2(1667457855u,197439u);break;
case 580372015u:bits=uvec2(1935893311u,7551775u);break;
case 520632382u:bits=uvec2(1040409406u,4088672u);break;
case 138547359u:bits=uvec2(404232318u,1579032u);break;
case 488162865u:bits=uvec2(1667457891u,4088675u);break;
case 145278513u:bits=uvec2(2003002211u,531518u);break;
case 138553905u:bits=uvec2(1013343846u,1579032u);break;
case 134357550u:bits=uvec2(811827006u,1835036u);break;
case 4026531886u:bits=uvec2(0u,789504u);break;
case 4026531888u:bits=uvec2(1667445276u,1844835u);break;
case 4026531889u:bits=uvec2(404233240u,8263704u);break;
case 4026531890u:bits=uvec2(1013998398u,8324894u);break;
case 4026531891u:bits=uvec2(1008218238u,4088672u);break;
case 4026531892u:bits=uvec2(859192376u,3158143u);break;
case 4026531893u:bits=uvec2(1614742335u,4088672u);break;
case 4026531894u:bits=uvec2(1057162812u,4088675u);break;
case 4026531895u:bits=uvec2(405824383u,789516u);break;
case 4026531896u:bits=uvec2(505881374u,4088185u);break;
case 4026531897u:bits=uvec2(2120442686u,1978464u);break; }
            if((((cell.y<4?bits.x:bits.y)>>uint((cell.y%4)*8+(cell.x%8)))&1u)!=0u)bg=ink;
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
