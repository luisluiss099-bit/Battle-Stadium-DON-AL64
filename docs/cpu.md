# v0.0.4 — CPU reference core

Independent C++17 reference interpreter, not a static recompiler or a complete emulator. Intended to serve as a semantic reference for future translated blocks. ELF loader and physical memory are shared with this core; Python static translator is still separate.

128-bit GPRs (scalar writes preserve upper 64 bits), HI/LO banks, a subset of integer and packed operations, aligned LW/LWU/SW, ordinary branches and jumps with delay slots. Unknown instructions, syscalls, memory faults and branches in delay slots stop explicitly without pretending to implement kernel or hardware behavior.

Run locally with an original extracted ELF, which must never be committed:

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build --output-on-failure
    ./build/ee_probe /path/to/SLPS_256.75 1000

Stop values: 0 none, 1 unsupported, 2 memory_fault, 3 syscall, 4 branch_in_delay. This diagnostic starts with zeroed CPU state, not authentic BIOS boot state. No CP0, FPU arithmetic, VU, IOP, DMA, GS, SPU2, interrupts, exceptions or system calls implemented. Only synthetic tests are included; real game behavior requires separate validation. No APK yet.

Shift amount register stores bit counts (MTSAB / MTSAH); MTC1 and MFC1 transfer raw 32-bit FPR values. No FPU arithmetic, control registers, pipeline hazards or coprocessor enable checks yet. Reference: EE Core Instruction Set Manual, MTSAB/MTSAH and MTC1/MFC1 descriptions; independent implementation.
