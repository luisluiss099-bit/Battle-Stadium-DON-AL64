#include "diagnostic.hpp"
#include <stdexcept>
#include <iostream>
#include <cstring>
#include <algorithm>
using namespace al64;
using U=std::uint32_t;using B=std::vector<std::uint8_t>;
void check(bool b){if(!b)throw std::runtime_error("Disc check failed");}
void put(B& b,std::size_t p,U x,unsigned n=4){for(unsigned i=0;i<n;++i)b.at(p+i)=std::uint8_t(x>>(8*i));}
void both(B& b,std::size_t p,U x){put(b,p,x);for(unsigned i=0;i<4;++i)b.at(p+4+i)=std::uint8_t(x>>(8*(3-i)));}
B elf(){
    B b(0x84);b[0]=0x7f;b[1]='E';b[2]='L';b[3]='F';b[4]=b[5]=b[6]=1;
    put(b,16,2,2);put(b,18,8,2);put(b,20,1);put(b,24,0x1000);put(b,28,52);
    put(b,40,52,2);put(b,42,32,2);put(b,44,1,2);
    put(b,52,1);put(b,56,0x80);put(b,60,0x1000);put(b,64,0x1000);
    put(b,68,4);put(b,72,16);put(b,76,5);put(b,80,4);put(b,0x80,0x48000000);return b;
}
int main(){
    auto e=elf();B iso(24*2048);
    auto p=16*2048;iso[p]=1;std::memcpy(iso.data()+p+1,"CD001",5);iso[p+6]=1;both(iso,p+80,24);
    iso[p+129]=8;iso[p+130]=8;
    auto root=p+156;iso[root]=34;both(iso,root+2,20);both(iso,root+10,2048);iso[root+25]=2;iso[root+32]=1;
    auto rec=20*2048;iso[rec]=46;both(iso,rec+2,21);both(iso,rec+10,e.size());iso[rec+32]=13;std::memcpy(iso.data()+rec+33,"SLPS_256.75;1",13);
    std::copy(e.begin(),e.end(),iso.begin()+21*2048);
    auto reader=[](const B& b){return [&b](std::uint64_t off,std::uint8_t* dst,std::size_t n){if(off>b.size()||n>b.size()-off)throw std::runtime_error("short read");std::copy_n(b.data()+off,n,dst);};};
    check(read_game_elf(reader(e))==e);check(read_game_elf(reader(iso))==e);
    check(diagnose(reader(iso),10).find("opcode=0x48000000")!=std::string::npos);
    iso[rec+2]=255;bool bad=false;try{read_game_elf(reader(iso));}catch(const std::runtime_error&){bad=true;}check(bad);
    std::cout<<"ISO/ELF and native diagnostic checks passed\n";
}
