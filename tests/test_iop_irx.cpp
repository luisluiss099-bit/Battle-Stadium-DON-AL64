#include "iop_start.hpp"
#include <iostream>
#include <cstring>
using U=std::uint32_t;using B=std::uint8_t;
void check_at(bool ok,int line){if(!ok)throw std::runtime_error("IOP IRX check line "+std::to_string(line));}
#define check(b) check_at((b),__LINE__)
void put(std::vector<B>& b,U p,U w,unsigned n=4){for(unsigned i=0;i<n;++i)b.at(p+i)=B(w>>(8*i));}
int main(){
    std::vector<B> f(0x220);put(f,0,0x464c457f);f[4]=f[5]=f[6]=1;put(f,16,0xff80,2);put(f,18,8,2);put(f,20,1);put(f,28,52);put(f,32,0x180);put(f,40,52,2);put(f,42,32,2);put(f,44,2,2);put(f,46,40,2);put(f,48,2,2);
    put(f,52,1);put(f,56,0x100);put(f,68,64);put(f,72,80);put(f,76,7);
    put(f,84,0x70000080);put(f,88,0x80);put(f,100,32);put(f,0x8c,64);std::memcpy(f.data()+0x9a,"test",4);
    put(f,0x100,0x2402002a);put(f,0x104,0x03e00008);put(f,0x108,0);put(f,0x10c,0x20);
    put(f,0x110,0x41e00000);put(f,0x118,0x101);std::memcpy(f.data()+0x11c,"testlib",7);put(f,0x124,0x03e00008);put(f,0x128,0x24000004);
    put(f,0x188,2);put(f,0x194,64);put(f,0x1ac,9);put(f,0x1b8,0x210);put(f,0x1bc,8);put(f,0x1cc,8);put(f,0x210,12);put(f,0x214,2);
    auto image=al64::relocate_irx(f,0x20000);check(image.name=="test"&&image.entry==0x20000&&image.bytes.size()==80&&image.bytes[64]==0);
    check(image.bytes[12]==0x20&&image.bytes[14]==2&&image.imports.at(0x20024).ordinal==4);
    auto start=al64::trial_iop_start(image);check(start.stop==al64::IopStartResult::Stop::returned&&start.result==42&&start.steps==3);
    image.entry=0x20024;start=al64::trial_iop_start(image);check(start.stop==al64::IopStartResult::Stop::import&&start.detail.rfind("testlib:4 ",0)==0);
    f[0]=0;bool bad=false;try{al64::relocate_irx(f,0x20000);}catch(const std::exception&){bad=true;}check(bad);
    // A load is visible after, not during, the next instruction.
    std::vector<B> ram(128);put(ram,0,0x8c010040);put(ram,4,0x24220001);put(ram,8,0x24230001);put(ram,64,7);
    al64::IopCpu cpu;cpu.r[1]=3;
    auto read=[&](U a,unsigned n){U v=0;for(unsigned i=0;i<n;++i)v|=U(ram.at(a+i))<<(8*i);return v;};auto write=[&](U a,U v,unsigned n){put(ram,a,v,n);};
    for(unsigned i=0;i<3;++i)check(cpu.step(read,write)==al64::IopCpu::Stop::none);
    check(cpu.r[2]==4&&cpu.r[3]==8);
    cpu={};cpu.r[1]=65;cpu.r[2]=0x12345678;
    put(ram,0,0xa8220003);put(ram,4,0xb8220000);put(ram,8,0x88230003);put(ram,12,0x98230000);put(ram,16,0);
    for(unsigned i=0;i<5;++i)check(cpu.step(read,write)==al64::IopCpu::Stop::none);
    check(cpu.r[3]==0x12345678&&ram[65]==0x78&&ram[68]==0x12&&ram[69]==0);
    // Signed, unsigned, zero-divisor and signed overflow semantics.
    cpu={};put(ram,0,0x0022001a);cpu.r[1]=U(-17);cpu.r[2]=5;
    check(cpu.step(read,write)==al64::IopCpu::Stop::none&&cpu.lo==U(-3)&&cpu.hi==U(-2));
    cpu.pc=0;cpu.r[2]=0;check(cpu.step(read,write)==al64::IopCpu::Stop::none&&cpu.lo==1&&cpu.hi==U(-17));
    cpu.pc=0;cpu.r[1]=0x80000000u;cpu.r[2]=U(-1);check(cpu.step(read,write)==al64::IopCpu::Stop::none&&cpu.lo==0x80000000u&&cpu.hi==0);
    cpu.pc=0;put(ram,0,0x0022001b);cpu.r[1]=0xffffffffu;cpu.r[2]=2;check(cpu.step(read,write)==al64::IopCpu::Stop::none&&cpu.lo==0x7fffffffu&&cpu.hi==1);
    std::cout<<"IRX relocation and R3000A checks passed\n";
}
