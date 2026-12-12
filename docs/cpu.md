# v0.0.4 — CPU reference core

Independent C++17 reference interpreter, not a static recompiler or a complete emulator. Intended to serve as a semantic reference for future translated blocks. ELF loader and physical memory are shared with this core; Python static translator is still separate.

128-bit GPRs (scalar writes preserve upper 64 bits), HI/LO banks, a subset of integer and packed operations, aligned LW/LWU/SW, ordinary branches and jumps with delay slots. Unknown instructions, syscalls, memory faults and branches in delay slots stop explicitly without pretending to implement kernel or hardware behavior.

Run locally with an original extracted ELF, which must never be committed:

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build --output-on-failure
    ./build/ee_probe /path/to/SLPS_256.75 1000

Stop values: 0 none, 1 unsupported, 2 memory_fault, 3 syscall, 4 branch_in_delay. This diagnostic starts with zeroed CPU state, not authentic BIOS boot state. No CP0, complete FPU, VU, IOP, DMA, GS, SPU2, interrupts, exceptions or system calls implemented. Only synthetic tests are included; real game behavior requires separate validation. No APK yet.

Shift amount register stores bit counts (MTSAB / MTSAH); MTC1 and MFC1 transfer raw 32-bit FPR values. No complete FPU control/flag semantics, pipeline hazards or coprocessor enable checks yet. Reference: EE Core Instruction Set Manual, MTSAB/MTSAH and MTC1/MFC1 descriptions; independent implementation.

## v0.0.5 — diagnostic boot operations

ADD.S, SUB.S, MUL.S, DIV.S, ADDA.S, SUBA.S, MULA.S use a restricted host floating-point model (normal finite inputs or zero, representable results; no claim of bit-exact EE rounding or flags). Unsupported exceptional inputs stop rather than return fabricated results. MOV.S, ABS.S and NEG.S are raw bit operations. CTC1 accepts only zero to FCR31, CFC1 reads that register. SYNC has no pending operations in this synchronous RAM-only model. SB and aligned SQ support BSS initialization. The probe logs the syscall ID in v1 and arguments a0–a3 and r8, then stops; no kernel call is emulated.

The submitted ELF has ADDA.S at 0x00100110 and contains SetupThread (0x3c) / SetupHeap (0x3d) calls. These are static observations until the updated probe is run on the local original. No game bytes committed.

References for semantics: https://israpps.github.io/ps2tek/PS2/EE/ and https://ps2dev.github.io/ps2sdk/syscallnr_8h.html . Independent code, no source from another port.

## v0.0.6 — boot kernel diagnostic

LD and SD support aligned 64-bit RAM accesses. A single-thread diagnostic kernel handles SetupThread (0x3c), SetupHeap (0x3d) and GetMemorySize (0x7f). The automatic stack policy follows the documented returned pointer (RAM end minus requested size) and reserves a conservative additional descending-stack range below it; the heap cannot overlap that range or the loaded ELF. This is an explicit experimental policy, not a BIOS-verified stack layout. Only zero argc is supported. Other services (including SetSyscall, scheduler, heap allocator, interrupts and BIOS patches) stop; no success is fabricated for them. Kernel return registers and PC are updated only for handled calls. No kernel calls from delay slots. Source for ABI: https://ps2dev.github.io/ps2sdk/kernel_8h.html and https://psi-rockin.github.io/ps2tek/index.html (EE syscalls). No code from other ports.

The original local ELF contains SetupThread with automatic stack and 512 KiB size, followed by SetupHeap with automatic size. The new probe can try both; real execution of the updated C++ path must be separately verified.

## v0.0.7 — kernel object tables

Diagnostic main thread ID 1 and local priority state; CreateThread / DeleteThread manage dormant descriptors with validated stacks. StartThread explicitly stops because no context switching exists. CreateSema, DeleteSema, SignalSema, WaitSema (available count only) and PollSema track counts. Empty WaitSema returns would_block to the host without advancing PC. Empty PollSema returns sign-extended -1 to the guest. Invalid IDs and overflowing counts stop diagnostically rather than implementing all BIOS error semantics. IDs, pool capacities, default priority and stack overlap policy are experimental. No interrupts, runnable queues, thread switching, or IOP execution. SIF syscall names are decoded for trace logs; SIF DMA and RPC are not implemented.

ABI references (interface descriptions only): https://ps2dev.github.io/ps2sdk/kernel_8h.html , https://ps2dev.github.io/ps2sdk/syscallnr_8h.html and https://israpps.github.io/ps2tek/ . All new tests are synthetic. No proprietary game data included.

## v0.0.8 — cooperative scheduler

Reference CPU contexts are saved per thread. StartThread initializes a guest stack, GP and argument, and schedules a runnable thread at syscall boundaries by priority, FIFO among equal priorities. RotateThreadReadyQueue supports the current priority only. ExitThread supports workers with another ready thread. WaitSema suspends the current thread when another is runnable; SignalSema transfers a permit to the oldest waiter. A wait with no runnable thread stops diagnostically, and deletion with pending waiters is unsupported. No timer preemption, interrupt handling, BIOS-perfect context layout, guest return trampoline, or IOP execution. A returning worker without ExitThread traps at an invalid return address. Syscall traces identify caller and active thread. Interface reference: https://ps2dev.github.io/ps2sdk/syscallnr_8h.html . Synthetic integration tests validate context preservation and wakeups; original game not validated by these tests.

### SIF memory foundation

Adds 2 MiB independent IOP RAM and a synchronous bounded copy primitive for EE-to-IOP and IOP-to-EE transfers. Invalid ranges are rejected before writing. This is host-side infrastructure only: not connected to guest SIF syscalls, no DMA tags, registers, transfer timing, IRQ, RPC, IOP instruction execution or BIOS modules. No fake completion is reported to the guest. Synthetic round-trip and bounds tests are included.

## v0.0.11 — kernel table and direct aliases

Guest-visible synthetic syscall table at 0x80070000. Registered guest functions can be dispatched via the table; direct RAM aliases map KSEG0/KSEG1 without privilege or TLB checks. Synthetic low kernel RAM is not original BIOS memory. Cache flush 0/2 is a no-op in the synchronous RAM-only reference model. Branch-likely, MOVZ/MOVN, SRA, LB/LBU supported. Timer 3 mode reads disabled reset state and accepts disabled clock selection/flag acknowledge only; active mode stops. No clock, INTC or real BIOS. Reference: https://ps2dev.github.io/ps2sdk/timer_8h_source.html and https://psi-rockin.github.io/ps2tek/.

## v0.0.12

REGIMM BLTZ/BGEZ/BLTZL/BGEZL and delay-slot tests. Host probe is exported as a CI artifact for local execution against user-owned files. No guest data in CI.

## v0.0.13

64-bit immediate shifts and packed register copies, aligned LQ (unaligned accesses still stop), synthetic register/quadword round-trip tests. Host probe budget increased to 5 million. No timing or BIOS fidelity claim.

## v0.0.14

EE timers count one modeled bus clock per two reference instructions, clock divisors 1/16/256, count/compare/overflow and write-one-to-clear flags. INTC pending/mask, single handler per cause, basic CP0 status/EPC and ERET. Callback saves/restores reference CPU context; dispatch only outside delay slots and guest syscall handlers. This HLE path is not BIOS accurate and stops at nested syscalls, unhandled IRQs and gated/HBLANK timer modes. Documentation reference: https://psi-rockin.github.io/ps2tek/ (EE Timers, COP0, INTC and syscall ABI). No real-time performance claim.

## v0.0.15

Static stacks wholly inside writable BSS now accepted; all thread and main stack overlaps still rejected. Priority 0 accepted in the diagnostic scheduler for SDK internal startup threads. DSLLV/DSRLV/DSRAV and synthetic tests. ABI reference: https://ps2dev.github.io/ps2sdk/kernel_8h.html .

## v0.0.16

Thread status ABI, sleep/wakeup accounting and heap boundary query. Status writes are bounded to RAM and preserve initial/current priority separately. Reference: https://ps2dev.github.io/ps2sdk/kernel_8h.html and syscallnr.h. No interrupt-safe variants or full idle scheduling.

## v0.0.17

OSD settings implemented as mutable per-run state with bounded ConfigParam and Config2Param guest buffers. Defaults are virtual-console choices, not BIOS measurements. Added 32-bit MULT/MULTU/DIV/DIVU, variable shifts, LH/LHU/SH and LWC1/SWC1. Source snapshot exported by CI. Reference: https://ps2dev.github.io/ps2sdk/osd__config_8h.html .
