#pragma once
#include "ee_cpu.hpp"
namespace al64 {
// Diagnostic kernel, no scheduler or BIOS. IDs and limits are local policy.
struct EeSema { bool used=false; std::uint32_t count=0, maximum=0; };
struct EeThread { bool used=false; std::uint32_t entry=0, stack=0, size=0, gp=0, priority=0; };
struct EeKernel {
    explicit EeKernel(std::uint32_t image_end):image_end(image_end){}
    std::uint32_t image_end;
    std::uint32_t stack_low=0, stack_pointer=0, heap_begin=0, heap_end=0;
    std::uint32_t gp=0, args=0, root=0;
    bool thread_ready=false, heap_ready=false;
    std::array<EeSema,64> semas{};
    std::array<EeThread,32> threads{};
    std::uint32_t main_priority=64;
};
enum class KernelResult { handled, unsupported, invalid, would_block };
const char* syscall_name(std::uint32_t id);
KernelResult handle_syscall(EeKernel& k,EeCpu& c,EeMemory& m);
}
