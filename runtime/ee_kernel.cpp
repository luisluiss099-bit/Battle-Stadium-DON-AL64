#include "ee_kernel.hpp"
namespace al64 {
namespace {
using U32=std::uint32_t;using U64=std::uint64_t;
constexpr U32 auto_address=0xffffffffu;
constexpr U32 ram_end=static_cast<U32>(ee_ram_size);
bool in_ram(U32 a,U32 n){return U64(a)+n<=ram_end;}
}
KernelResult handle_syscall(EeKernel& k,EeCpu& c,EeMemory& m){
    // A call in a delay slot needs exception/BD semantics that are not modelled.
    if(c.delay)return KernelResult::unsupported;
    try{
        if((m.read32(c.pc)&0xfc00003fu)!=0x0000000cu)return KernelResult::invalid;
    }catch(const std::exception&){return KernelResult::invalid;}
    const U32 id=U32(c.gpr[3].lo);
    const U32 a=U32(c.gpr[4].lo),b=U32(c.gpr[5].lo),d=U32(c.gpr[6].lo),
              e=U32(c.gpr[7].lo),f=U32(c.gpr[8].lo);
    U32 result=0;
    switch(id){
    case 0x3c:{
        if(k.thread_ready||!d||d>ram_end/2||(d&15)||!in_ram(a,1)||
           !in_ram(f,4)||(f&3)||(e&&(!in_ram(e,4)||(e&3))))
            return KernelResult::invalid;
        // PS2tek documents the automatic returned SP as RAM end minus size.
        // For this diagnostic, conservatively reserve another size below it
        // for a descending stack. Actual BIOS layout is not yet verified.
        U64 top=b==auto_address?U64(ram_end)-d:U64(b)+d;
        if(top>ram_end||top<d||(top&15)||top-d<k.image_end)
            return KernelResult::invalid;
        // Only no-argument boot is supported. Do not fabricate argv strings.
        if(e&&(e>=k.image_end||m.read32(e)!=0))return KernelResult::unsupported;
        k.stack_pointer=U32(top);k.stack_low=U32(top-d);
        k.gp=a;k.args=e;k.root=f;k.thread_ready=true;result=k.stack_pointer;
        break;
    }
    case 0x3d:{
        if(!k.thread_ready||k.heap_ready||a<k.image_end||a>k.stack_low||(a&15))
            return KernelResult::invalid;
        // -1 means all available space; cap at the conservative stack guard.
        const U64 end=b==auto_address?k.stack_low:U64(a)+b;
        if(end>k.stack_low)return KernelResult::invalid;
        k.heap_begin=a;k.heap_end=U32(end);k.heap_ready=true;result=k.heap_end;
        break;
    }
    case 0x7f:result=ram_end;break;
    default:return KernelResult::unsupported;
    }
    c.gpr[2].lo=result;
    c.pc+=4;
    return KernelResult::handled;
}
}
