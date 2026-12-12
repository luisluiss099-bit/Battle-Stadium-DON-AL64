#pragma once
#include "ee_cpu.hpp"
#include "iop_services.hpp"
namespace al64 {
// Cooperative diagnostic kernel; limited timer interrupts, no BIOS or timer preemption.
struct EeSema { bool used=false; std::uint32_t count=0, maximum=0; };
enum class ThreadState { dormant, ready, running, waiting };
struct EeThread {
    bool used=false;
    std::uint32_t entry=0, stack=0, size=0, gp=0, priority=0;
    ThreadState state=ThreadState::dormant;
    EeCpu context{};
    std::uint32_t waiting_sema=0,initial_priority=0,wakeup_count=0;
    std::uint64_t ticket=0;
    bool suspended=false;
};
struct EeKernel {
    explicit EeKernel(std::uint32_t image_end,const std::vector<RamRange>& bss={},const std::vector<RamRange>& load={}):image_end(image_end),writable_bss(bss),writable_load(load){}
    std::uint32_t image_end;
    std::vector<RamRange> writable_bss;
    std::vector<RamRange> writable_load;
    std::uint32_t stack_low=0, stack_pointer=0, heap_begin=0, heap_end=0;
    std::uint32_t gp=0, args=0, root=0;
    bool thread_ready=false, heap_ready=false;
    std::array<EeSema,64> semas{};
    std::array<EeThread,32> threads{};
    std::uint32_t main_priority=64, current=1;
    std::uint64_t next_ticket=1;
    // Virtual console defaults: Japanese, 4:3, UTC+09:00, OSD2 extended language.
    std::uint32_t osd_config=(540u<<21)|(2u<<13);
    std::array<std::uint8_t,4> osd_extended{{0,0,2,0}};
    static constexpr std::uint32_t syscall_table=0x00070000u;
    std::array<std::uint32_t,512> syscall_handlers{};
    struct IrqHandler {std::uint32_t pc=0,arg=0,id=0;};
    using IrqChain=std::vector<IrqHandler>;
    std::array<IrqChain,15> irq_handlers{};
    std::array<IrqChain,10> dma_handlers{};
    std::uint32_t next_irq_id=32,irq_cause=0;
    std::size_t irq_index=0;
    bool irq_dma=false;
    std::optional<IopServices> iop;
    std::string debug_log;
    std::uint32_t vsync_flag=0,vsync_csr=0;
    bool idle=false;
    bool irq_active=false;
    EeCpu irq_saved{};
    bool custom_active=false;
    std::uint32_t custom_return_pc=0;
    EeReg custom_ra{};
};
enum class KernelResult { handled, unsupported, invalid, would_block };
const char* syscall_name(std::uint32_t id);
StepResult kernel_step(EeKernel& k,EeCpu& c,EeMemory& m);
KernelResult handle_syscall(EeKernel& k,EeCpu& c,EeMemory& m);
}
