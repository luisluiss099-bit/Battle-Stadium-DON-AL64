#include "ee_kernel.hpp"
#include <stdexcept>
#include <iostream>
#include <string>
using namespace al64;
void check_at(bool b,int line){if(!b)throw std::runtime_error("kernel test failed at line "+std::to_string(line));}
#define check(b) check_at((b),__LINE__)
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
    // Single-thread semaphores and dormant thread descriptors.
    auto call=[&](std::uint32_t id,std::uint32_t a=0,std::uint32_t b=0){
        word(m,c.pc,12);c.gpr[3].lo=id;c.gpr[4].lo=a;c.gpr[5].lo=b;
        return handle_syscall(explicit_k,c,m);
    };
    check(call(0x2f)==KernelResult::handled&&c.gpr[2].lo==1);
    check(call(0x29,0,32)==KernelResult::handled&&explicit_k.main_priority==32);
    word(m,0x2004,1);word(m,0x2008,1);
    check(call(0x40,0x2000)==KernelResult::handled);
    const auto sem=std::uint32_t(c.gpr[2].lo);
    check(sem!=0&&call(0x44,sem)==KernelResult::handled&&explicit_k.semas[sem].count==0);
    auto prev=c.pc;check(call(0x44,sem)==KernelResult::would_block&&c.pc==prev);
    check(call(0x45,sem)==KernelResult::handled&&c.gpr[2].lo==~0ULL);
    check(call(0x42,sem)==KernelResult::handled&&explicit_k.semas[sem].count==1);
    check(call(0x42,sem)==KernelResult::invalid&&explicit_k.semas[sem].count==1);
    check(call(0x41,sem)==KernelResult::handled&&!explicit_k.semas[sem].used);
    check(call(0x45,sem)==KernelResult::invalid);
    word(m,0x2104,0x1100);word(m,0x2108,0x12000);word(m,0x210c,0x1000);
    word(m,0x2110,0x4000);word(m,0x2114,32);
    check(call(0x20,0x2100)==KernelResult::handled);
    auto thread=std::uint32_t(c.gpr[2].lo);
    check(thread>=2&&explicit_k.threads[thread].used);
    check(call(0x20,0x2100)==KernelResult::invalid); // overlapping stack
    // Delete a dormant descriptor before scheduling tests in the separate suite.
    check(call(0x21,thread)==KernelResult::handled&&!explicit_k.threads[thread].used);
    prev=c.pc;check(call(0x77)==KernelResult::unsupported&&c.pc==prev);
    check(std::string(syscall_name(0x77))=="SifSetDma");
    // Register a synthetic user-RAM handler; return to the syscall wrapper.
    word(m,0x1800,0x2402002a);word(m,0x1804,0x03e00008);word(m,0x1808,0);
    check(call(0x74,0x83,0x1800)==KernelResult::handled);
    check(explicit_k.syscall_handlers[0x83]==0x1800);
    check(m.read32(0x80000000u+EeKernel::syscall_table+0x83*4)==0x1800);
    c.gpr[31]={0x1234,0x5678};prev=c.pc;
    check(call(0x83)==KernelResult::handled&&explicit_k.custom_active&&c.pc==0x1800);
    for(unsigned i=0;i<4;++i)check(kernel_step(explicit_k,c,m).stop==Stop::none);
    check(!explicit_k.custom_active&&c.pc==prev+4&&c.gpr[2].lo==42&&c.gpr[31].lo==0x1234&&c.gpr[31].hi==0x5678);
    check(call(0x74,0x84,0x80000000)==KernelResult::unsupported);
    check(explicit_k.syscall_handlers[0x84]==0);
    word(m,0x80076000,0x24020007);word(m,0x80076004,0x03e00008);word(m,0x80076008,0);
    check(call(0x74,0x5b,0x80076000)==KernelResult::handled);
    prev=c.pc;check(call(0x5b)==KernelResult::handled&&c.pc==0x80076000);
    for(unsigned i=0;i<4;++i)check(kernel_step(explicit_k,c,m).stop==Stop::none);
    check(c.pc==prev+4&&c.gpr[2].lo==7);
    check(call(0x64,0)==KernelResult::handled&&call(0x64,2)==KernelResult::handled);
    EeKernel bss_kernel(0x9000,{{0x7000,0x9000}},{{0x6900,0x9000}});EeCpu q;q.pc=0x1500;
    word(m,0x1500,12);q.gpr[3].lo=0x3c;q.gpr[4].lo=0x4000;q.gpr[5].lo=0x18000;
    q.gpr[6].lo=0x1000;q.gpr[8].lo=0x1100;
    check(handle_syscall(bss_kernel,q,m)==KernelResult::handled);
    word(m,0x2204,0x1100);word(m,0x2208,0x7400);word(m,0x220c,0x400);word(m,0x2210,0x4000);word(m,0x2214,0);
    word(m,q.pc,12);q.gpr[3].lo=0x20;q.gpr[4].lo=0x2200;
    check(handle_syscall(bss_kernel,q,m)==KernelResult::handled&&bss_kernel.threads[q.gpr[2].lo].priority==0);
    word(m,0x2208,0x6800);word(m,q.pc,12);q.gpr[3].lo=0x20;q.gpr[4].lo=0x2200;
    check(handle_syscall(bss_kernel,q,m)==KernelResult::invalid);
    // Nonzero EE attr/option do not alter scheduling; initialized static stack.
    word(m,0x2208,0x6900);word(m,0x221c,0x20);word(m,0x2220,0x1234);
    word(m,q.pc,12);q.gpr[3].lo=0x20;q.gpr[4].lo=0x2200;
    check(handle_syscall(bss_kernel,q,m)==KernelResult::handled);
    const auto static_thread=std::uint32_t(q.gpr[2].lo);
    check(bss_kernel.threads[static_thread].stack==0x6900&&bss_kernel.threads[static_thread].size==0x400);
    word(m,q.pc,12);q.gpr[3].lo=0x20;q.gpr[4].lo=0x2200;
    check(handle_syscall(bss_kernel,q,m)==KernelResult::invalid); // live stack overlap
    word(m,0x2208,0x6800);
    check(handle_syscall(bss_kernel,q,m)==KernelResult::invalid); // crosses writable segment boundary
    check(call(0x4b,0x3000)==KernelResult::handled&&m.read32(0x3000)==((540u<<21)|(2u<<13)));
    word(m,0x3000,0x12345678);check(call(0x4a,0x3000)==KernelResult::handled);
    check(call(0x4b,0x3004)==KernelResult::handled&&m.read32(0x3004)==0x12345678);
    c.gpr[6].lo=0;check(call(0x6f,0x3010,4)==KernelResult::handled&&m.read32(0x3010)==0x00020000);
    c.gpr[6].lo=3;check(call(0x6f,0x3010,2)==KernelResult::invalid);
    check(call(0x78)==KernelResult::handled&&m.read32(0x1000c000)==0x184);
    c.gpr[6].lo=0;check(call(0x12,5,0x1800)==KernelResult::handled&&explicit_k.dma_handlers[5].front().pc==0x1800);
    check(call(0x16,5)==KernelResult::handled&&m.read32(0x1000e010)==0x200000);
    check(call(0x17,5)==KernelResult::handled&&m.read32(0x1000e010)==0);
    check(call(0x13,5,6)==KernelResult::handled&&explicit_k.dma_handlers[5].empty());
    check(call(0x79,0x80000001,0x6000)==KernelResult::handled);
    check(call(0x7a,0x80000001)==KernelResult::handled&&c.gpr[2].lo==0x6000);
    check(call(0x7a,4)==KernelResult::handled&&c.gpr[2].lo==0);
    word(m,0x3000,0x3010);const std::uint8_t msg[]={'a','b','c',0};m.write(0x3010,msg,4);
    check(call(0x7c,0x10,0x3000)==KernelResult::handled&&explicit_k.debug_log=="abc"&&c.gpr[2].lo==1);
    check(call(0x7c,0x11,0x3000)==KernelResult::unsupported);
    // SetVSyncFlag validates both pointers and writes at vertical blank.
    EeKernel vk(0x6000);EeCpu vc;vc.pc=0x5000;word(m,vc.pc,12);vc.gpr[3].lo=0x73;vc.gpr[4].lo=0x3001;vc.gpr[5].lo=0x3018;
    check(handle_syscall(vk,vc,m)==KernelResult::invalid);vc.gpr[4].lo=0x3000;check(handle_syscall(vk,vc,m)==KernelResult::handled);
    word(m,0x3000,0);word(m,vc.pc,0x08001401);word(m,vc.pc+4,0);m.gs().set_crt(0,2,0);
    for(unsigned i=0;i<4428000;++i)check(kernel_step(vk,vc,m).stop==Stop::none);
    check(m.read32(0x3000)==1&&m.read32(0x3018)==std::uint32_t(m.gs().read(0x12001000)));
    // VSync notification is retired after delivery; reused stack memory is not overwritten.
    check(vk.vsync_flag==0&&vk.vsync_csr==0);
    word(m,0x3000,0x12345678);word(m,0x3018,0x87654321);
    for(unsigned i=0;i<4920000;++i)check(kernel_step(vk,vc,m).stop==Stop::none);
    check(m.read32(0x3000)==0x12345678&&m.read32(0x3018)==0x87654321);
    std::cout<<"Kernel diagnostic tests passed\n";
}
