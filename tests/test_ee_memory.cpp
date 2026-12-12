#include "ee_memory.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace al64;
void put(std::vector<std::uint8_t>& b,std::size_t off,std::uint32_t x,unsigned n=4) {
    for(unsigned i=0;i<n;++i) b.at(off+i)=std::uint8_t(x>>(8*i));
}
std::vector<std::uint8_t> fixture() {
    std::vector<std::uint8_t> b(0x84,0);
    b[0]=0x7f;b[1]='E';b[2]='L';b[3]='F';b[4]=b[5]=b[6]=1;
    put(b,16,2,2);put(b,18,8,2);put(b,20,1);put(b,24,0x1000);put(b,28,52);
    put(b,40,52,2);put(b,42,32,2);put(b,44,1,2);
    put(b,52,1);put(b,56,0x80);put(b,60,0x1000);put(b,64,0x1000);
    put(b,68,4);put(b,72,16);put(b,76,5);put(b,80,4);
    put(b,0x80,0x12345678);
    return b;
}
void require(bool ok,const char* msg) {if(!ok) throw std::runtime_error(msg);}
template<class F> void rejected(F f) {
    try {f();} catch(const std::invalid_argument&) {return;} catch(const std::out_of_range&) {return;}
    throw std::runtime_error("invalid input accepted");
}
int main(){
    auto b=fixture();
    auto image=load_elf(b);
    require(image.entry==0x1000 && image.segments==1,"entry metadata");
    require(image.memory.read32(0x1000)==0x12345678,"segment load / little endian");
    require(image.memory.read32(0x1004)==0 && image.memory.read8(0x100f)==0,"BSS");
    rejected([&]{image.memory.read32(1);});
    rejected([&]{image.memory.read32(0x02000000);});
    auto bad=b;bad.resize(60);rejected([&]{load_elf(bad);});
    bad=b;put(bad,72,3);rejected([&]{load_elf(bad);});
    bad=b;put(bad,60,0xfffffff0);rejected([&]{load_elf(bad);});
    bad=b;put(bad,24,0x1004);rejected([&]{load_elf(bad);});
    bad=b;put(bad,76,4);rejected([&]{load_elf(bad);});
    bad=b;put(bad,56,0x84);rejected([&]{load_elf(bad);});
    require(image.memory.read32(0x801000)==0,"unallocated RAM");
    require(image.memory.read32(0x80001000)==0x12345678,"KSEG0 alias");
    require(image.memory.read32(0xa0001000)==0x12345678,"KSEG1 alias");
    std::uint8_t bytes[]={3,0,0,0};
    image.memory.write(0xa0001000,bytes,4);
    require(image.memory.read32(0x1000)==3,"alias write");
    require(image.memory.read32(0x10001810)==0,"Timer 3 reset");
    image.memory.write(0x10001810,bytes,4);
    require(image.memory.read32(0x10001810)==3,"Timer 3 disabled configuration");
    bytes[0]=0x84;rejected([&]{image.memory.write(0x10001810,bytes,4);});
    require(image.memory.read32(0x10001800)==0,"Timer 3 count reset");
    auto writable=fixture();put(writable,76,7);auto wi=load_elf(writable);
    require(wi.writable_bss.size()==1&&wi.writable_bss[0].begin==0x1004&&wi.writable_bss[0].end==0x1010,"writable BSS range");
    std::cout<<"EE memory and ELF loader checks passed\n";
}
