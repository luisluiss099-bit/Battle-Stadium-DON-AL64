#include "ee_kernel.hpp"
#include <iostream>
#include <stdexcept>
using namespace al64;
using U=std::uint32_t;
void check_at(bool b,int line){if(!b)throw std::runtime_error("timer line "+std::to_string(line));}
#define check(b) check_at((b),__LINE__)
void word(EeMemory&m,U a,U w){std::uint8_t b[]={std::uint8_t(w),std::uint8_t(w>>8),std::uint8_t(w>>16),std::uint8_t(w>>24)};m.write(a,b,4);}
int main(){
    EeMemory m;EeKernel k(0x6000);EeCpu c;c.pc=0x1000;
    word(m,0x1000,12);c.gpr[3].lo=0x10;c.gpr[4].lo=11;c.gpr[5].lo=0x2000;
    check(handle_syscall(k,c,m)==KernelResult::handled&&c.gpr[2].lo==12);
    word(m,0x1004,12);c.gpr[3].lo=0x14;c.gpr[4].lo=11;
    check(handle_syscall(k,c,m)==KernelResult::handled&&m.read32(0x1000f010)==(1u<<11));
    // Callback writes a word through a0-independent address, returns, and restores registers.
    word(m,0x2000,0x24010063);word(m,0x2004,0xac010300);word(m,0x2008,0x03e00008);word(m,0x200c,0);
    c.gpr[1].lo=42;word(m,0x1008,0);word(m,0x100c,0);
    word(m,0x10001020,1);word(m,0x10001010,0x180);
    check(kernel_step(k,c,m).stop==Stop::none&&c.pc==0x100c);
    check(kernel_step(k,c,m).stop==Stop::none&&c.pc==0x2000&&k.irq_active);
    for(unsigned i=0;i<5;++i)check(kernel_step(k,c,m).stop==Stop::none);
    check(!k.irq_active&&c.pc==0x100c&&c.gpr[1].lo==42&&m.read32(0x300)==99);
    check(m.read32(0x10001010)&0x400);
    word(m,0x10001010,0x400);check(!(m.read32(0x10001010)&0x400));
    word(m,0x100c,0x42000039);check(kernel_step(k,c,m).stop==Stop::none&&!(c.cop0_status&0x10000));
    word(m,0x1010,0x42000038);check(kernel_step(k,c,m).stop==Stop::none&&(c.cop0_status&0x10000));
    c.cop0_status|=4;c.cop0_error_epc=0x1800;word(m,0x1014,0x42000018);
    check(kernel_step(k,c,m).stop==Stop::none&&c.pc==0x1800&&!(c.cop0_status&4));
    std::cout<<"Timer/INTC checks passed\n";
}
