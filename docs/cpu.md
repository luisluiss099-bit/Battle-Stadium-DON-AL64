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
