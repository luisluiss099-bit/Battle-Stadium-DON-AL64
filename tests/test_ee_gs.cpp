#include "ee_memory.hpp"
#include <iostream>
#include <stdexcept>
using namespace al64;
using U=std::uint32_t;using Q=std::uint64_t;using B=std::uint8_t;
void check(bool b){if(!b)throw std::runtime_error("GS check failed");}
void word(EeMemory&m,U a,U w){B b[4];for(unsigned i=0;i<4;++i)b[i]=B(w>>(8*i));m.write(a,b,4);}
int main(){
    EeMemory m;std::vector<B> p;
    auto pair=[&](Q a,Q b){for(Q v:{a,b})for(unsigned i=0;i<8;++i)p.push_back(B(v>>(i*8)));};
    pair((1ULL<<60)|0x8009,14);pair(1ULL<<16,0x4c);pair(1|(1ULL<<32),0x4e);pair(1,0x1a);pair((3ULL<<16)|(3ULL<<48),0x40);pair(0x30000,0x47);pair(6,0);pair(0x80402010,1);pair(0,5);pair(64|(64ULL<<16),5);
    m.write(0x1000,p.data(),p.size());word(m,0x1000a010,0x1000);word(m,0x1000a020,p.size()/16);word(m,0x1000a000,0x101);
    check(m.gs().framebuffer_pixel(0,1,0,0)==0x80402010);check(m.gs().framebuffer_pixel(0,1,3,3)==0x80402010);check(m.gs().framebuffer_pixel(0,1,4,3)==0);check(m.read32(0x1000a020)==0&&m.read32(0x1000a000)==1&&(m.read32(0x1000e010)&4));
    // GIF channel ignores DIR; REF payloads and END tags form one packet.
    word(m,0x3000,0x30000000u|U(p.size()/16));word(m,0x3004,0x1000);
    word(m,0x3010,0x70000000);word(m,0x3014,0);
    word(m,0x1000e010,4);word(m,0x1000a030,0x3000);word(m,0x1000a000,0x104);
    check(m.gs().framebuffer_pixel(0,1,3,3)==0x80402010&&m.read32(0x1000a030)==0x3020&&m.read32(0x1000a000)==0x70000004&&(m.read32(0x1000e010)&4));
    // Path3 masking defers the complete packet until VIF unmask, without losing it.
    std::vector<B> vcmd(16,0);vcmd[1]=0x80;vcmd[3]=6;m.graphics().stream(0x10005000,vcmd.data(),vcmd.size(),nullptr);
    p.clear();pair((1ULL<<60)|0x8001,14);pair(0xabcdef,0x08);m.write(0x1000,p.data(),p.size());
    word(m,0x3000,0x30000002);word(m,0x3004,0x1000);word(m,0x1000e010,4);word(m,0x1000a030,0x3000);word(m,0x1000a000,0x104);
    check(m.read32(0x1000a000)==0x104&&((m.read32(0x10003020)>>24)&31)==2&&m.gs().drawing_register(8)==0&&!(m.read32(0x1000e010)&4));
    word(m,0x4000,0x70000001);word(m,0x4004,0);word(m,0x4010,0x06000000);word(m,0x4014,0);word(m,0x4018,0);word(m,0x401c,0);
    word(m,0x10009030,0x4000);word(m,0x10009000,0x105);
    check(m.gs().drawing_register(8)==0xabcdef&&!(m.read32(0x10003020)&0x1f000000)&&!(m.read32(0x1000a000)&0x100)&&(m.read32(0x1000e010)&4));
    p.clear();pair((1ULL<<60)|0x8001,14);pair(0,0x7e);
    p.back()=0;p[p.size()-8]=0x7e;bool rejected=false;try{m.gs().gif_packet(p.data(),p.size()/16);}catch(const std::out_of_range&){rejected=true;}check(rejected&&m.gs().framebuffer_pixel(0,1,3,3)==0x80402010);
    p.clear();pair((1ULL<<60)|0x8005,14);pair(0,0x42);pair(0x0a000001ULL|(1ULL<<32),0x4e);pair(0x80909090,1);pair(0,5);pair(16|(16ULL<<16),5);
    m.gs().gif_packet(p.data(),p.size()/16);check(m.gs().framebuffer_pixel(0,1,0,0)==0x80909090&&m.gs().framebuffer_pixel(0,1,1,0)==0x80402010);
    // Untextured flat triangle, packed PRIM/RGBA/XYZ2, opposite winding.
    EeGs g;p.clear();pair((1ULL<<60)|0x8005,14);pair(1ULL<<16,0x4c);pair(1|(1ULL<<32),0x4e);pair(1,0x1a);pair((7ULL<<16)|(7ULL<<48),0x40);pair(0x30000,0x47);
    g.gif_packet(p.data(),p.size()/16);
    auto packed_xyz=[&](U x,U y,U z=1){pair(Q(x*16)|(Q(y*16)<<32),z);};
    p.clear();pair((1ULL<<60)|0x8001,0);pair(3,0);
    pair((2ULL<<60)|0x8003,0x51);pair(0x10|(0x20ULL<<32),0x30|(0x80ULL<<32));packed_xyz(0,0);
    pair(0x10|(0x20ULL<<32),0x30|(0x80ULL<<32));packed_xyz(0,4);
    pair(0x10|(0x20ULL<<32),0x30|(0x80ULL<<32));packed_xyz(4,0);
    g.gif_packet(p.data(),p.size()/16);
    check(g.framebuffer_pixel(0,1,0,0)==0x80302010&&g.framebuffer_pixel(0,1,1,1)==0x80302010&&g.framebuffer_pixel(0,1,3,3)==0);
    // Gouraud triangle, A+D path: three different vertex colors.
    p.clear();pair((1ULL<<60)|0x8007,14);pair(3|8,0);pair(0x800000ff,1);pair(0,5);pair(0x8000ff00,1);pair(64,5);pair(0x80ff0000,1);pair(64ULL<<16,5);
    g.gif_packet(p.data(),p.size()/16);
    U color=g.framebuffer_pixel(0,1,0,0);check((color&255)>100&&((color>>8)&255)>0&&((color>>16)&255)>0&&(color>>24)==128);
    // A textured triangle remains unsupported and rolls back all packet changes.
    p[16]=0x13;rejected=false;try{g.gif_packet(p.data(),p.size()/16);}catch(const std::out_of_range&){rejected=true;}check(rejected&&g.framebuffer_pixel(0,1,0,0)==color);
    p.clear();pair((1ULL<<60)|0x8004,14);pair(0x123,0x08);pair(0x456,0x06);pair(0,0x49);pair(1,0x4a);g.gif_packet(p.data(),p.size()/16);
    check(g.drawing_register(8)==0x123&&g.drawing_register(6)==0x456&&g.drawing_register(0x4a)==1);
    p.clear();pair((1ULL<<60)|0x8004,14);pair(6,0);pair(0x00112233,1);pair(0,5);pair(16|(16ULL<<16),5);g.gif_packet(p.data(),p.size()/16);check(g.framebuffer_pixel(0,1,0,0)==0x80112233);
    // STQ/RGBA/XYZF2 triangle fan, including ADC and alpha blending.
    EeGs f;p.clear();pair((1ULL<<60)|0x800b,14);pair(1ULL<<16,0x4c);pair(1|(1ULL<<32),0x4e);pair(1,0x1a);pair((7ULL<<16)|(7ULL<<48),0x40);pair(0x30000,0x47);pair(0x44,0x42);pair(1,0x46);pair(6,0);pair(0x80202020,1);pair(0,5);pair(64|(64ULL<<16),5);
    f.gif_packet(p.data(),p.size()/16);
    p.clear();pair((3ULL<<60)|(1ULL<<46)|(0x45ULL<<47)|0x8004,0x412);
    for(auto v:std::array<std::array<U,2>,4>{{{0,0},{4,0},{4,4},{0,4}}}){
        pair(0x3f0000003f000000ULL,0x40000000);pair(0x60|(0x60ULL<<32),0x60|(0x40ULL<<32));
        pair(Q(v[0]*16)|(Q(v[1]*16)<<32),(1ULL<<4)|(0x7fULL<<36));
    }
    f.gif_packet(p.data(),p.size()/16);
    check(f.framebuffer_pixel(0,1,0,0)==0x40404040&&f.framebuffer_pixel(0,1,3,3)==0x40404040&&f.framebuffer_pixel(0,1,0,3)==0x40404040&&f.framebuffer_pixel(0,1,4,4)==0);
    check(f.drawing_register(2)==0x3f0000003f000000ULL&&(f.drawing_register(1)>>32)==0x40000000&&f.drawing_register(0xa)==0x7f);
    p.clear();pair((3ULL<<60)|(1ULL<<46)|(5ULL<<47)|0x8003,0x412);
    for(auto v:std::array<std::array<U,2>,3>{{{0,0},{4,0},{4,4}}}){pair(0,0x3f800000);pair(0xff|(0xffULL<<32),0xff|(0x80ULL<<32));pair(Q(v[0]*16)|(Q(v[1]*16)<<32),1ULL<<47);}
    f.gif_packet(p.data(),p.size()/16);check(f.framebuffer_pixel(0,1,3,0)==0x40404040);
    // PSMZ16S depth-only sprite, as used by the original game; preserve color.
    p.clear();pair((1ULL<<60)|0x8006,14);pair(0xffffffff00010000ULL,0x4c);pair(0x0a000001,0x4e);pair(0x3140a,0x47);pair(6,0);pair(0,5);pair(64|(64ULL<<16)|(0x1234ULL<<32),5);
    f.gif_packet(p.data(),p.size()/16);
    check(f.depth_pixel(1,1,0,0,10)==0x1234&&f.depth_pixel(1,1,3,3,10)==0x1234&&f.depth_pixel(1,1,4,3,10)==0&&f.framebuffer_pixel(0,1,0,0)==0x40404040);
    p.clear();pair((1ULL<<60)|0x8005,14);pair(0x50000,0x47);pair(6,0);pair(0,5);pair(16|(16ULL<<16)|(0x1000ULL<<32),5);pair(0,0x7f);
    f.gif_packet(p.data(),p.size()/16);check(f.depth_pixel(1,1,0,0,10)==0x1234);
    p.clear();pair((1ULL<<60)|0x8003,14);pair(6,0);pair(0,5);pair(16|(16ULL<<16)|(0x2222ULL<<32),5);
    f.gif_packet(p.data(),p.size()/16);check(f.depth_pixel(1,1,0,0,10)==0x2222&&f.depth_pixel(1,1,1,0,10)==0x1234);
    // IMAGE upload to a 16-bit texture, with an unaligned-in-page base pointer.
    EeGs tex;p.clear();pair((1ULL<<60)|0x8004,14);pair((3ULL<<32)|(1ULL<<48)|(2ULL<<56),0x50);pair(0,0x51);pair(4|(2ULL<<32),0x52);pair(0,0x53);
    pair((2ULL<<58)|0x8001,0);pair(0x4444333322221111ULL,0x8888777766665555ULL);
    tex.gif_packet(p.data(),p.size()/16);check(tex.texture_pixel(3,1,2,0,0)==0x1111&&tex.texture_pixel(3,1,2,3,0)==0x4444&&tex.texture_pixel(3,1,2,0,1)==0x5555&&tex.texture_pixel(3,1,2,3,1)==0x8888);
    // 24-bit upload spans quadwords, retaining the fourth byte already in VRAM.
    p.clear();pair((1ULL<<60)|0x8004,14);pair((32ULL<<32)|(1ULL<<48)|(1ULL<<56),0x50);pair(0,0x51);pair(6|(1ULL<<32),0x52);pair(0,0x53);
    pair((2ULL<<58)|0x8002,0);for(unsigned j=1;j<=32;++j)p.push_back(B(j));tex.gif_packet(p.data(),p.size()/16);
    check(tex.texture_pixel(32,1,1,0,0)==0x030201&&tex.texture_pixel(32,1,1,5,0)==0x121110);
    // Fixed UV triangle sampling a 2x2 RGBA texture; DECAL with texture alpha.
    EeGs textured;p.clear();pair((1ULL<<60)|0x8004,14);pair((64ULL<<32)|(1ULL<<48),0x50);pair(0,0x51);pair(2|(2ULL<<32),0x52);pair(0,0x53);
    pair((2ULL<<58)|0x8001,0);pair(0x8022222280111111ULL,0x8044444480333333ULL);textured.gif_packet(p.data(),p.size()/16);
    p.clear();pair((1ULL<<60)|0x800e,14);pair(1ULL<<16,0x4c);pair(1|(1ULL<<32),0x4e);pair(1,0x1a);pair((7ULL<<16)|(7ULL<<48),0x40);pair(0x30000,0x47);
    pair(64|(1ULL<<14)|(1ULL<<26)|(1ULL<<30)|(1ULL<<34)|(1ULL<<35),6);pair(0x113,0);pair(0x80808080,1);
    pair(0,3);pair(0,5);pair(32,3);pair(64,5);pair(32ULL<<16,3);pair(64ULL<<16,5);
    textured.gif_packet(p.data(),p.size()/16);check(textured.framebuffer_pixel(0,1,0,0)==0x80111111&&textured.framebuffer_pixel(0,1,2,0)==0x80222222&&textured.framebuffer_pixel(0,1,0,2)==0x80333333);
    // Textured sprite retains first vertex UV, uses the second vertex color and depth.
    p.clear();pair((1ULL<<60)|0x8007,14);pair(0x116,0);pair(0x80808080,1);pair(0,3);pair(64|(0ULL<<16),5);pair(32|(32ULL<<16),3);pair(64ULL<<16,5);pair(0,0x7f);
    textured.gif_packet(p.data(),p.size()/16);
    check(textured.framebuffer_pixel(0,1,0,0)==0x80222222&&textured.framebuffer_pixel(0,1,3,0)==0x80111111&&textured.framebuffer_pixel(0,1,0,3)==0x80444444&&textured.framebuffer_pixel(0,1,3,3)==0x80333333);
    // Alpha NEVER with RGB_ONLY preserves destination alpha and depth.
    p.clear();pair((1ULL<<60)|0x8006,14);pair(0x3001,0x47);pair(1,0x4e);pair(6,0);pair(0x20123456,1);pair(0,5);pair(16|(16ULL<<16)|(42ULL<<32),5);
    textured.gif_packet(p.data(),p.size()/16);check(textured.framebuffer_pixel(0,1,0,0)==0x80123456&&textured.depth_pixel(1,1,0,0,0)==0);
    // Alpha NEVER with ZB_ONLY updates depth but not color.
    p.clear();pair((1ULL<<60)|0x8005,14);pair(0x2001,0x47);pair(6,0);pair(0x20ffffff,1);pair(0,5);pair(16|(16ULL<<16)|(99ULL<<32),5);
    textured.gif_packet(p.data(),p.size()/16);check(textured.framebuffer_pixel(0,1,0,0)==0x80123456&&textured.depth_pixel(1,1,0,0,0)==99);
    // PSMT4 with 16-color CSM1 palette at a separate block.
    EeGs indexed;p.clear();pair((1ULL<<60)|0x8004,14);pair((64ULL<<32)|(2ULL<<48)|(20ULL<<56),0x50);pair(0,0x51);pair(4|(2ULL<<32),0x52);pair(0,0x53);pair((2ULL<<58)|0x8001,0);pair(0x76543210,0);indexed.gif_packet(p.data(),p.size()/16);
    check(indexed.texture_pixel(64,2,20,0,0)==0&&indexed.texture_pixel(64,2,20,3,0)==3&&indexed.texture_pixel(64,2,20,0,1)==4&&indexed.texture_pixel(64,2,20,3,1)==7);
    p.clear();pair((1ULL<<60)|0x8004,14);pair((80ULL<<32)|(1ULL<<48),0x50);pair(0,0x51);pair(8|(2ULL<<32),0x52);pair(0,0x53);pair((2ULL<<58)|0x8004,0);
    for(U j=0;j<16;j+=4){pair(Q(0x80000000u+j)|(Q(0x80000001u+j)<<32),Q(0x80000002u+j)|(Q(0x80000003u+j)<<32));}indexed.gif_packet(p.data(),p.size()/16);
    p.clear();pair((1ULL<<60)|0x800e,14);pair(1ULL<<16,0x4c);pair(1|(1ULL<<32),0x4e);pair(1,0x1a);pair((7ULL<<16)|(7ULL<<48),0x40);pair(0x30000,0x47);
    pair(64|(2ULL<<14)|(20ULL<<20)|(2ULL<<26)|(1ULL<<30)|(1ULL<<34)|(1ULL<<35)|(80ULL<<37)|(1ULL<<61),6);pair(0x113,0);pair(0x80808080,1);
    pair(0,3);pair(0,5);pair(64,3);pair(64,5);pair(32ULL<<16,3);pair(64ULL<<16,5);indexed.gif_packet(p.data(),p.size()/16);
    check(indexed.framebuffer_pixel(0,1,2,0)==0x80000002&&indexed.framebuffer_pixel(0,1,0,2)==0x80000004);
    // PSMT8 byte addressing and CSM1 256-entry palette (swap index bits 3 and 4).
    EeGs t8;p.clear();pair((1ULL<<60)|0x8004,14);pair((64ULL<<32)|(2ULL<<48)|(19ULL<<56),0x50);pair(0,0x51);pair(16|(1ULL<<32),0x52);pair(0,0x53);pair((2ULL<<58)|0x8001,0);for(U j=0;j<16;++j)p.push_back(B(j+8));t8.gif_packet(p.data(),p.size()/16);
    check(t8.texture_pixel(64,2,19,0,0)==8&&t8.texture_pixel(64,2,19,15,0)==23);
    check(t8.texture_pixel(64,1,0,0,0)==0x00100008&&t8.texture_pixel(64,1,0,1,0)==0x00110009);
    p.clear();pair((1ULL<<60)|0x8004,14);pair((96ULL<<32)|(1ULL<<48),0x50);pair(0,0x51);pair(16|(16ULL<<32),0x52);pair(0,0x53);pair((2ULL<<58)|0x8040,0);
    for(U j=0;j<256;j+=4)pair(Q(0x80000000u+j)|(Q(0x80000001u+j)<<32),Q(0x80000002u+j)|(Q(0x80000003u+j)<<32));t8.gif_packet(p.data(),p.size()/16);
    p.clear();pair((1ULL<<60)|0x800e,14);pair(1ULL<<16,0x4c);pair(1|(1ULL<<32),0x4e);pair(1,0x1a);pair((7ULL<<16)|(7ULL<<48),0x40);pair(0x30000,0x47);
    pair(64|(2ULL<<14)|(19ULL<<20)|(4ULL<<26)|(1ULL<<34)|(1ULL<<35)|(96ULL<<37)|(1ULL<<61),6);pair(0x113,0);pair(0x80808080,1);
    pair(0,3);pair(0,5);pair(64,3);pair(64,5);pair(0,3);pair(64ULL<<16,5);t8.gif_packet(p.data(),p.size()/16);
    check(t8.framebuffer_pixel(0,1,0,0)==0x80000010&&t8.framebuffer_pixel(0,1,2,0)==0x80000012);
    std::cout<<"GS sprite, DMA and triangle checks passed\n";
}
