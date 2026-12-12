#include "ee_kernel.hpp"
#include <stdexcept>
#include <iostream>
using namespace al64;
void check(bool b){if(!b)throw std::runtime_error("kernel test failed");}
void word(EeMemory&m,std::uint32_t a,std::uint32_t w){
    std::uint8_t data[]={std::uint8_t(w),std::uint8_t(w>>8),std::uint8_t(w>>16),std::uint8_t(w>>24)};
    m.write(a,data,4);
}
int main(){
    EeMemory m;EeCpu c;EeKernel k(0x6000);c.pc=0x1000;
    for(unsigned i=0;i<6;++i)word(m,0x1000+4*i,12);
    c.gpr[3].lo=0x3d;check(handle_syscall(k,c,m)==KernelResult::invalid&&c.pc==0x1000);
    c.gpr[3].lo=0x3c;c.gpr[4].lo=0x4000;c.gpr[5].lo=~0ULL;c.gpr[6].lo=0x80000;
    c.gpr[7].lo=0x5000;c.gpr[8].lo=0x1100;
    check(step(c,m).stop==Stop::syscall);
    check(handle_syscall(k,c,m)==KernelResult::handled&&k.thread_ready);
    check(k.stack_pointer==0x1f80000&&k.stack_low==0x1f00000&&c.gpr[2].lo==k.stack_pointer&&c.pc==0x1004);
    c.gpr[3].lo=0x3d;c.gpr[4].lo=0x6000;c.gpr[5].lo=~0ULL;
    check(handle_syscall(k,c,m)==KernelResult::handled&&k.heap_ready&&k.heap_end==k.stack_low);
    check(c.pc==0x1008&&k.heap_begin==0x6000);
    c.gpr[3].lo=0x74;check(handle_syscall(k,c,m)==KernelResult::unsupported&&c.pc==0x1008);
    c.gpr[3].lo=0x7f;c.delay=true;check(handle_syscall(k,c,m)==KernelResult::unsupported&&c.pc==0x1008);
    c.delay=false;check(handle_syscall(k,c,m)==KernelResult::handled&&c.gpr[2].lo==ee_ram_size);
    // LD / SD round trip, preserves upper 64 bits, rejects misalignment.
    c.gpr[1]={0x0123456789abcdefULL,0x1234};c.gpr[2].hi=0x9876;
    word(m,c.pc,(63u<<26)|(1u<<16)|0x200u);
    word(m,c.pc+4,(55u<<26)|(2u<<16)|0x200u);
    word(m,c.pc+8,(55u<<26)|(2u<<16)|0x201u);
    check(step(c,m).stop==Stop::none);
    check(step(c,m).stop==Stop::none&&c.gpr[2].lo==c.gpr[1].lo&&c.gpr[2].hi==0x9876);
    check(step(c,m).stop==Stop::memory_fault);
    // Separate explicit-stack test with invalid and then valid heap range.
    EeKernel explicit_k(0x6000);c={};c.pc=0x1200;word(m,0x1200,12);word(m,0x1204,12);
    c.gpr[3].lo=0x3c;c.gpr[4].lo=0x4000;c.gpr[5].lo=0x10000;c.gpr[6].lo=0x1000;c.gpr[8].lo=0x1100;
    check(handle_syscall(explicit_k,c,m)==KernelResult::handled&&explicit_k.stack_low==0x10000);
    c.gpr[3].lo=0x3d;c.gpr[4].lo=0x6000;c.gpr[5].lo=0xffff;
    check(handle_syscall(explicit_k,c,m)==KernelResult::invalid&&!explicit_k.heap_ready);
    c.gpr[5].lo=0x1000;check(handle_syscall(explicit_k,c,m)==KernelResult::handled&&explicit_k.heap_end==0x7000);
    std::cout<<"Kernel diagnostic tests passed\n";
}
