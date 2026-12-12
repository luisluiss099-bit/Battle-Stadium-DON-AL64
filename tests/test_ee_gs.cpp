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
    p.back()=0;p[p.size()-8]=0x7e;bool rejected=false;try{m.gs().gif_packet(p.data(),p.size()/16);}catch(const std::out_of_range&){rejected=true;}check(rejected&&m.gs().framebuffer_pixel(0,1,3,3)==0x80402010);
    p.clear();pair((1ULL<<60)|0x8005,14);pair(0,0x42);pair(0x0a000001ULL|(1ULL<<32),0x4e);pair(0x80909090,1);pair(0,5);pair(16|(16ULL<<16),5);
    m.gs().gif_packet(p.data(),p.size()/16);check(m.gs().framebuffer_pixel(0,1,0,0)==0x80909090&&m.gs().framebuffer_pixel(0,1,1,0)==0x80402010);
    std::cout<<"GS sprite and DMA checks passed\n";
}
