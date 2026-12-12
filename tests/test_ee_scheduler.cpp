#include "ee_kernel.hpp"
#include <stdexcept>
#include <iostream>
#include <string>
using namespace al64;
using U=std::uint32_t;
void check_at(bool b,int line){if(!b)throw std::runtime_error("scheduler line "+std::to_string(line));}
#define check(b) check_at((b),__LINE__)
void word(EeMemory& m,U a,U w){std::uint8_t v[]={std::uint8_t(w),std::uint8_t(w>>8),std::uint8_t(w>>16),std::uint8_t(w>>24)};m.write(a,v,4);}
int main(){
    EeMemory m;EeCpu c;EeKernel k(0x6000);c.pc=0x1000;
    auto call=[&](U id,U a=0,U b=0){word(m,c.pc,12);c.gpr[3].lo=id;c.gpr[4].lo=a;c.gpr[5].lo=b;return handle_syscall(k,c,m);};
    c.gpr[6].lo=0x1000;c.gpr[8].lo=0x1100;
    check(call(0x3c,0x4000,0x10000)==KernelResult::handled);
    check(call(0x29,0,32)==KernelResult::handled&&c.gpr[2].lo==64);
    word(m,0x2004,1);word(m,0x2008,0);
    check(call(0x40,0x2000)==KernelResult::handled);U sem=U(c.gpr[2].lo);
    word(m,0x2104,0x1800);word(m,0x2108,0x12000);word(m,0x210c,0x1000);
    word(m,0x2110,0x4000);word(m,0x2114,32);
    check(call(0x20,0x2100)==KernelResult::handled);U worker=U(c.gpr[2].lo);
    c.gpr[16]={0x123456789ULL,0x9988};c.fpr[7]=0x3f800000;
    check(call(0x22,worker,0x55)==KernelResult::handled&&k.current==1);
    check(k.threads[worker].state==ThreadState::ready);
    check(call(0x30,worker,0x2200)==KernelResult::handled);
    check(m.read32(0x2200)==2&&m.read32(0x2204)==0x1800&&m.read32(0x2208)==0x12000);
    check(m.read32(0x2214)==32&&m.read32(0x2218)==32);
    check(call(0x30,worker,0x1fffffc)==KernelResult::invalid);
    check(call(0x21,worker)==KernelResult::invalid);
    U resume=c.pc+4;
    check(call(0x44,sem)==KernelResult::handled&&k.current==worker&&c.pc==0x1800);
    check(k.threads[1].state==ThreadState::waiting&&c.gpr[4].lo==0x55&&c.gpr[29].lo==0x12ff0);
    check(call(0x2f)==KernelResult::handled&&c.gpr[2].lo==worker);
    check(call(0x41,sem)==KernelResult::unsupported);
    check(call(0x42,sem)==KernelResult::handled&&k.current==worker&&k.semas[sem].count==0);
    check(k.threads[1].state==ThreadState::ready);
    check(call(0x2b,32)==KernelResult::handled&&k.current==1&&c.pc==resume);
    check(c.gpr[2].lo==sem&&c.gpr[16].lo==0x123456789ULL&&c.gpr[16].hi==0x9988&&c.fpr[7]==0x3f800000);
    check(call(0x2b,32)==KernelResult::handled&&k.current==worker);
    check(call(0x23)==KernelResult::handled&&k.current==1&&k.threads[worker].state==ThreadState::dormant);
    check(call(0x21,worker)==KernelResult::handled);
    U prev=c.pc;check(call(0x44,sem)==KernelResult::would_block&&c.pc==prev);
    word(m,0x2114,16);
    check(call(0x20,0x2100)==KernelResult::handled);worker=U(c.gpr[2].lo);
    check(call(0x22,worker)==KernelResult::handled&&k.current==worker);
    check(call(0x23)==KernelResult::handled&&k.current==1);
    check(call(0x21,worker)==KernelResult::handled);
    word(m,0x2114,32);
    check(call(0x20,0x2100)==KernelResult::handled);worker=U(c.gpr[2].lo);
    check(call(0x22,worker)==KernelResult::handled&&k.current==1);
    check(call(0x33,1)==KernelResult::handled&&k.threads[1].wakeup_count==1);
    check(call(0x32)==KernelResult::handled&&k.current==1&&k.threads[1].wakeup_count==0);
    check(call(0x32)==KernelResult::handled&&k.current==worker);
    check(call(0x30,1,0x2200)==KernelResult::handled&&m.read32(0x2200)==4&&m.read32(0x2224)==1);
    check(call(0x33,1)==KernelResult::handled&&k.threads[1].state==ThreadState::ready);
    check(call(0x23)==KernelResult::handled&&k.current==1);
    check(call(0x21,worker)==KernelResult::handled);
    // Suspend a ready worker; even raising its priority cannot dispatch it.
    check(call(0x20,0x2100)==KernelResult::handled);worker=U(c.gpr[2].lo);
    check(call(0x22,worker)==KernelResult::handled&&k.current==1);
    check(call(0x37,worker)==KernelResult::handled&&k.threads[worker].suspended);
    check(call(0x29,worker,16)==KernelResult::handled&&c.gpr[2].lo==32&&k.current==1);
    check(call(0x30,worker,0x2200)==KernelResult::handled&&m.read32(0x2200)==8);
    check(call(0x39,worker)==KernelResult::handled&&k.current==worker);
    check(call(0x32)==KernelResult::handled&&k.current==1);
    check(call(0x37,worker)==KernelResult::handled);
    check(call(0x30,worker,0x2200)==KernelResult::handled&&m.read32(0x2200)==12);
    check(call(0x33,worker)==KernelResult::handled&&k.current==1);
    check(call(0x30,worker,0x2200)==KernelResult::handled&&m.read32(0x2200)==8);
    check(call(0x39,worker)==KernelResult::handled&&k.current==worker);
    check(call(0x23)==KernelResult::handled&&k.current==1);
    check(call(0x21,worker)==KernelResult::handled);
    // Interrupt-safe thread operations must not switch context within the syscall.
    check(call(0x20,0x2100)==KernelResult::handled);worker=U(c.gpr[2].lo);
    check(call(0x22,worker)==KernelResult::handled&&k.current==1);
    check(call(0x32)==KernelResult::handled&&k.current==worker);
    check(call(0xffffffcfu,1,0x2200)==KernelResult::handled&&m.read32(0x2200)==4);
    check(call(0xffffffd1u)==KernelResult::handled&&c.gpr[2].lo==worker);
    check(call(0xffffffccu,1)==KernelResult::handled&&k.current==worker&&k.threads[1].state==ThreadState::ready);
    check(call(0x23)==KernelResult::handled&&k.current==1);
    check(call(0x21,worker)==KernelResult::handled);
    // Idle while the only runnable guest waits. A chained IRQ executes both
    // callbacks, the second signals the semaphore, then restores guest context.
    k.iop.emplace();
    word(m,0x1900,0x24020000);word(m,0x1904,0x03e00008);word(m,0x1908,0);
    word(m,0x1940,0x2403ffbd);word(m,0x1944,0x24040000|sem);word(m,0x1948,12);
    word(m,0x194c,0x24020000);word(m,0x1950,0x03e00008);word(m,0x1954,0);
    c.gpr[6].lo=0;check(call(0x10,5,0x1900)==KernelResult::handled);U first=U(c.gpr[2].lo);
    c.gpr[6].lo=0xffffffffu;check(call(0x10,5,0x1940)==KernelResult::handled);U second=U(c.gpr[2].lo);
    check(first!=second&&k.irq_handlers[5].size()==2);
    check(call(0x14,5)==KernelResult::handled);resume=c.pc+4;
    check(call(0x44,sem)==KernelResult::handled&&k.idle&&k.threads[1].state==ThreadState::waiting);
    check(kernel_step(k,c,m).stop==Stop::none&&k.idle&&c.pc==resume);
    m.timers().raise(1u<<5);
    check(kernel_step(k,c,m).stop==Stop::none&&k.irq_active&&c.pc==0x1900);
    for(unsigned i=0;i<4;++i)check(kernel_step(k,c,m).stop==Stop::none);
    check(k.irq_active&&c.pc==0x1940);
    for(unsigned i=0;i<16&&k.irq_active;++i){auto step=kernel_step(k,c,m);if(step.stop==Stop::syscall)check(handle_syscall(k,c,m)==KernelResult::handled);else check(step.stop==Stop::none);}
    check(!k.irq_active&&!k.idle&&k.current==1&&c.pc==resume&&c.gpr[2].lo==sem);
    check(call(0x11,5,second)==KernelResult::handled&&k.irq_handlers[5].size()==1);
    check(call(0x11,5,first)==KernelResult::handled&&k.irq_handlers[5].empty());
    // SleepThread also permits the last runnable thread to block until an IRQ wakes it.
    word(m,0x1940,0x2403ffcc);word(m,0x1944,0x24040001);
    c.gpr[6].lo=0;check(call(0x10,5,0x1940)==KernelResult::handled);
    resume=c.pc+4;check(call(0x32)==KernelResult::handled&&k.idle&&k.threads[1].state==ThreadState::waiting);
    check(kernel_step(k,c,m).stop==Stop::none&&k.idle&&c.pc==resume);
    m.timers().raise(1u<<5);
    for(unsigned i=0;i<16;++i){auto step=kernel_step(k,c,m);if(step.stop==Stop::syscall)check(handle_syscall(k,c,m)==KernelResult::handled);else check(step.stop==Stop::none);if(!k.irq_active&&!k.idle)break;}
    check(!k.irq_active&&!k.idle&&k.current==1&&c.pc==resume&&c.gpr[2].lo==0);
    std::cout<<"Scheduler checks passed\n";
}
