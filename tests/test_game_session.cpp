#include "game_session.hpp"
#include <iostream>
#include <cstring>
using namespace al64;
void check(bool b){if(!b)throw std::runtime_error("session check failed");}
int main(){
    std::vector<std::uint8_t> elf(0x8c);auto put=[&](unsigned a,unsigned v,unsigned n=4){for(unsigned j=0;j<n;++j)elf.at(a+j)=std::uint8_t(v>>(8*j));};
    elf[0]=0x7f;elf[1]='E';elf[2]='L';elf[3]='F';elf[4]=elf[5]=elf[6]=1;
    put(16,2,2);put(18,8,2);put(20,1);put(24,0x1000);put(28,52);put(40,52,2);put(42,32,2);put(44,1,2);
    put(52,1);put(56,0x80);put(60,0x1000);put(64,0x1000);put(68,12);put(72,16);put(76,5);put(80,4);
    put(0x80,0x24020001);put(0x84,0x24420001);put(0x88,0xffffffff);
    GameSession s([&](std::uint64_t off,std::uint8_t* dst,std::size_t n){if(off+n>elf.size())throw std::out_of_range("fixture read");std::memcpy(dst,elf.data()+off,n);});
    s.set_buttons(0x2000);check(s.run(1)&&s.iterations()==1);check(s.run(1)&&s.iterations()==2);check(!s.run(1)&&s.iterations()==3&&!s.fault().empty());check(!s.run(1)&&s.iterations()==3&&s.frame().argb.empty()&&s.audio().empty());
    EeGs gs;check(capture_scanout(gs).argb.empty());gs.write(0x12000000,1);gs.write(0x12000070,1u<<9);gs.write(0x12000080,(3ULL<<32)|(3ULL<<44));
    auto f=capture_scanout(gs);check(f.width==4&&f.height==4&&f.argb.size()==16&&f.argb[15]==0xff000000u);
    std::vector<std::uint8_t> packet;auto pair=[&](std::uint64_t a,std::uint64_t b){for(auto v:{a,b})for(unsigned i=0;i<8;++i)packet.push_back(std::uint8_t(v>>(8*i)));};
    pair((1ULL<<60)|0x8004,14);pair(1ULL<<48,0x50);pair(0,0x51);pair(2|(1ULL<<32),0x52);pair(0,0x53);pair((2ULL<<58)|0x8001,0);pair(0x8044556680112233ULL,0);
    gs.gif_packet(packet.data(),packet.size()/16);f=capture_scanout(gs);check(f.argb[0]==0xff332211u&&f.argb[1]==0xff665544u);
    // Interlaced frame mode reads only the upper half of the selected buffer.
    packet.clear();pair((1ULL<<60)|0x8004,14);pair(1ULL<<48,0x50);pair(0,0x51);pair(1|(4ULL<<32),0x52);pair(0,0x53);pair((2ULL<<58)|0x8001,0);pair(0x8000002280000011ULL,0x8000004480000033ULL);
    gs.gif_packet(packet.data(),packet.size()/16);
    gs.write(0x12000020,1);f=capture_scanout(gs);check(f.argb[0]==0xff110000u&&f.argb[4]==0xff220000u&&f.argb[8]==0xff330000u&&f.argb[12]==0xff440000u);
    gs.write(0x12000020,3);f=capture_scanout(gs);check(f.height==4&&f.argb[0]==0xff110000u&&f.argb[4]==0xff110000u&&f.argb[8]==0xff220000u&&f.argb[12]==0xff220000u);
    gs.set_crt(0,2,0);for(unsigned i=0;i<4920000;++i)gs.tick();check(gs.frame_epoch()==1);
    std::cout<<"Persistent runtime session and scanout passed\n";
}
