#pragma once
#include "ee_cpu.hpp"
namespace al64 {
// Diagnostic single-thread startup model. No scheduler, BIOS or guest allocator.
struct EeKernel {
    explicit EeKernel(std::uint32_t image_end):image_end(image_end){}
    std::uint32_t image_end;
    std::uint32_t stack_low=0, stack_pointer=0, heap_begin=0, heap_end=0;
    std::uint32_t gp=0, args=0, root=0;
    bool thread_ready=false, heap_ready=false;
};
enum class KernelResult { handled, unsupported, invalid };
KernelResult handle_syscall(EeKernel& k,EeCpu& c,EeMemory& m);
}
