#include "iop_spu2.hpp"
#include <iostream>
using namespace al64;
void check_at(bool ok,int line){if(!ok)throw std::runtime_error("SPU2 test line "+std::to_string(line));}
#define check(x) check_at((x),__LINE__)
int main(){
    IopSpu2 s;using U=std::uint32_t;
    auto w=[&](U off,U value){s.write(0x1f900000u+off,value,2);};
    auto r=[&](U off){return s.read(0x1f900000u+off,2);};
    auto block=[&](U addr,U header){w(0x1a8,addr>>16);w(0x1aa,addr&65535);w(0x1ac,header);for(unsigned i=0;i<7;++i)w(0x1ac,0x1f21);};
    block(0x100,0x0100);check(s.sound_word(0x100)==0x0100&&s.sound_word(0x107)==0x1f21&&r(0x1aa)==0x108);
    w(0x1c0,0);w(0x1c2,0x100);w(0,0x2000);w(2,0x2000);w(4,0x1000);w(0x188,1);w(0x190,1);w(0x760,0x2000);w(0x762,0x2000);w(0x1a0,1);
    check(!(r(0x340)&1));
    const int expect[]={1024,2048,-1024,1024};
    for(unsigned i=0;i<28;++i){auto p=s.render_frame();check(p[0]==expect[i%4]&&p[1]==expect[i%4]);}
    check(r(0x340)&1);check(s.render_frame()[0]==0);
    block(0x200,0x0700);w(0x1c2,0x200);w(0x1a0,1);
    for(unsigned i=0;i<56;++i)check(s.render_frame()[0]==expect[i%4]);
    w(0x1a4,1);check(s.render_frame()[0]==0);
    bool rejected=false;try{w(0x1b0,1);}catch(const std::out_of_range&){rejected=true;}check(rejected);
    std::cout<<"SPU2 PIO, dry ADPCM PCM, loop and key-off checks passed\n";
}
