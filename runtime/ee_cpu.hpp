#pragma once
#include "ee_memory.hpp"
#include <array>
#include <cstdint>
namespace al64 {
struct alignas(16) EeReg { std::uint64_t lo=0, hi=0; };
struct EeCpu {
    std::array<EeReg,32> gpr{};
    std::uint64_t hi=0,lo=0,hi1=0,lo1=0;
    std::uint32_t sa_bits=0;
    std::array<std::uint32_t,32> fpr{};
    std::uint32_t fpu_acc=0, fcr31=0;
    using VuVec=std::array<std::uint32_t,4>;
    std::array<VuVec,32> vf{};
    VuVec vu_acc{};
    std::uint32_t cop0_status=0x00010c01u,cop0_epc=0,cop0_error_epc=0;
    std::uint32_t cop0_taglo=0,cop0_taghi=0;
    std::uint32_t pc=0;
    bool delay=false;
    std::uint32_t target=0;
};
enum class Stop { none, unsupported, memory_fault, syscall, branch_in_delay, interrupt_pending };
struct StepResult { Stop stop; std::uint32_t pc, word; };
StepResult step(EeCpu& cpu,EeMemory& ram);
}
