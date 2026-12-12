# Battle Stadium D.O.N AL64 — v0.0.18

Independent Android Legacy static recompilation prototype targeting Android ARM64. Not a playable port. Android diagnostic APK uses the native reference runtime (not full static recompilation). No code from another Battle Stadium D.O.N port is included. Users must provide their own original PS2 game files locally. Do not commit the disc image, original executable, assets, generated game code or compiled game code.

Reference disc: SLPS-25675, SYSTEM.CNF version 1.02, NTSC.

## Local development

    python3 -m unittest discover -s tests -v
    python3 tools/recompile.py /path/to/SLPS_256.75 entry.cpp
    clang++ --target=aarch64-linux-android24 -O2 -ffreestanding -fno-exceptions -fno-rtti -c entry.cpp -o entry-arm64.o
    readelf -h entry-arm64.o

The generator reads the ELF entry segment and translates a narrow straight-line subset of R5900 instructions (PADDUW, MTHI/MTLO, MTHI1/MTLO1, NOP). It stops at unsupported instructions. Generated C++ and object files remain local. On the submitted original executable, the earlier prototype translated 33 instructions; the first unsupported instruction is at 0x0010008c. AArch64 object generation does not establish Android execution or full CPU correctness.

## Native diagnostics

See [CPU and kernel development notes](docs/cpu.md) for C++ runtime, synthetic tests, and the local ELF probe. Android CI builds a static library and a separate diagnostic APK. Kernel support is experimental.

## Next

Expand instruction semantics and tests; implement branch delay slots, memory, syscalls and PS2 subsystem interfaces. Integrate Android NDK before graphics, audio and input.

Technical reference: https://israpps.github.io/ps2tek/ (instruction descriptions only).

Unofficial independent project, not affiliated with original rights holders. Distribution rights for generated outputs must be assessed separately. Project source license to be determined by the owner.

Thanks to Muse for helping Luis connect GitHub.

## Android diagnostic APK

Open [Actions](https://github.com/luisluiss099-bit/Battle-Stadium-DON-AL64/actions), select the successful AL64 Android diagnostic APK run and download its artifact ZIP. Extract the APK. The app opens a user-selected local raw ISO9660 or ELF and executes a bounded native reference diagnostic, showing stop reason and syscall trace. No assets bundled, no network permission. Debug signing key generated per CI run; uninstall prior diagnostic builds if signatures differ. v0.0.9 user device log confirmed 452064 steps before SetSyscall. v0.0.17 implements bounded guest handler registration and dispatch; BIOS-dependent memory is not emulated, and a handler accessing it will stop. Syscall traces now include arguments and return address. No v0.0.17 device test yet; no GS rendering, audio, controller input, IOP execution or full static recompiler. The APK is explicitly not the playable game.

SetSyscall ABI reference: https://psi-rockin.github.io/ps2tek/ . No host function pointers or real kernel privileges are exposed.

## v0.0.17

Experimental guest-visible syscall table at 0x80070000 (synthetic layout), direct RAM aliases, guest handler execution in low kernel RAM, MOVZ/MOVN, branch-likely annul semantics, byte loads and disabled Timer 3 mode register. No actual BIOS, active timers or interrupt delivery. The local independent Python diagnostic with the original ELF reached 1,600,115 steps and first Timer 3 MMIO read after the two handler registrations and table scans; this is not an Android execution result. No playable build.

## v0.0.17

Adds BLTZ/BGEZ and likely variants, plus Linux host probe artifact for local game tests without uploading original game data.

## v0.0.17

64-bit immediate shifts, PCPYH/PCPYLD/PCPYUD and aligned LQ support, with five-million-step host probe budget.

## v0.0.17

Deterministic EE timer/INTC register model, bounded HLE interrupt callback dispatch, CP0 status/EPC transfers, DI/EI and ERET. Not cycle accurate; no HBLANK/gated timers or nested syscalls in interrupts. v0.0.13 compiled C++ host probe on user ELF reached AddIntcHandler after 1,607,445 steps. No playable build.

## v0.0.17

Writable ELF BSS ranges allow guest-supplied static stacks; priority zero accepted for SDK startup threads. Host probe logs the thread descriptor on failure. Variable 64-bit shifts added. v0.0.14 C++ host run against the original ELF reached CreateThread at 1,607,682 steps. Not playable.

## v0.0.17

Implements ReferThreadStatus (48-byte guest structure), SleepThread, WakeupThread, CancelWakeupThread and EndOfHeap. v0.0.15 verified with original local ELF: stops at syscall 0x30 after 1,607,732 steps. The scheduler remains cooperative and stops when no runnable thread exists. No playable release yet.

## v0.0.17

Virtual console configuration (Japanese, 4:3, UTC+09:00 by default), integer multiply/divide and variable shifts, halfword and FPU memory operations. CI exports a tracked-source snapshot for reproducible local diagnostics without game data. v0.0.16 confirmed on original ELF through StartThread and WaitSema, stopping at GetOsdConfigParam after 1,607,869 steps.

## v0.0.18

Partial VIF/GIF configuration, DMA register model, unaligned EE memory operations and SIF register/handler plumbing. Original ELF reaches the IOP-ready polling loop at 8,222,761 steps. No IOP execution, DMA transfer engine, VU execution or GS rendering yet. Diagnostic only.

## Current development milestone (not a playable release)

Native HLE SIF command/RPC transport, ISO9660/ROMDIR reading, bounded IOP heap and CDVD initialization, validated reboot image handling, DMA interrupt callbacks, GS CRT/VBLANK, and a restricted software GS sprite rasterizer with normal GIF DMA. The original ISO reaches 12,657,043 reference steps, including the first GS clear packet, then stops at an unimplemented SIF RPC bind. This is a host test, not Android gameplay. Original IOP modules are inspected, not executed; disc search/sector reads are not yet exposed to guest RPC. Textures, VU programs, general triangles, audio, input and full static recompilation remain absent. No original game files are included. Technical descriptions: https://psi-rockin.github.io/ps2tek/ and https://ps2dev.github.io/ps2sdk/sifcmd-common_8h_source.html .

Follow-up host run: 12,676,181 reference steps. CDVD SCMD media selection and SearchFile RPC now use actual ISO file metadata; additional SIMD operations passed. The next unsupported request is CDVD GetError. No playable build.

## CDVD sector transfer milestone

Native read-only DVD sector RPC, CDVD error status and both readiness endpoints, packed word/halfword arithmetic, IOP heap allocation modes. Original ISO host test transferred 57 sectors of the first requested data archive (116736 bytes) into EE RAM and reached LOADFILE binding at 12,785,982 steps. The synchronous HLE DVD reads bypass cache alignment fixups by writing directly into unified guest RAM, then sending the original completion callback. No real IOP execution, no timing fidelity, no playable build. Local CTest (10 suites) and Python tests (5) passed. ABI references: https://ps2dev.github.io/ps2sdk/libcdvd-common_8h.html and https://psi-rockin.github.io/ps2tek/ . The additional readiness and system memory allocation request layouts were verified against the original disc's CDVDFSV and FILEIO modules, without publishing proprietary bytes.

## IRX startup checkpoint

LOADFILE version query is backed by the version marker in the validated reboot image. IRX ELF loader supports local 32/26/HI16/LO16 relocations and import table decoding. Independent R3000A interpreter implements an integer subset, including load and branch delays. LOADFILE buffer request now executes a bounded isolated startup trial; no resident module ID or success is returned until a real IOP kernel is available. Original ISO reaches 12,786,950 EE steps and executes the first 59 SIO2MAN startup steps, registering its library and writing SIO2 control before stopping at thevent:4 (CreateEventFlag). No original module data is committed. This is not a playable release. Local CTest 11 suites and 5 Python tests pass. Full IOP scheduler, events, interrupts, DMA, SIO2 protocol, GS textures/VU, audio and static recompilation remain incomplete.

## Resident IOP module milestone

The resident IOP environment now retains initialized IRX RAM, CPU contexts, event flags, semaphores and export libraries across LOADFILE requests. A transactional load commits the state and returns a positive module ID only after the original entry point returns zero and runnable threads reach quiescence. Stack arena is a bounded experimental allocation (0x1c0000–0x200000); argv[0] is the IRX module name. Registered libraries link by name/version/ordinal. IRQ registration and DMA configuration are retained, but actual IOP hardware IRQs and active DMA, RPC server execution and reboot policies remain unimplemented. Host test of original ISO completed SIO2MAN startup (151 IOP steps, result 0, one waiting worker), retained it, then reached multitap_manager at 12,946,784 EE steps, stopping after 66 IOP steps at sifcmd:14. Native 12 CTest suites and 5 Python tests passed locally. No playable release, no original game bytes included. Interface references: https://ps2dev.github.io/ps2sdk/thevent_8h_source.html , https://ps2dev.github.io/ps2sdk/thbase_8h_source.html , https://ps2dev.github.io/ps2sdk/thsemap_8h_source.html , https://ps2dev.github.io/ps2sdk/loadfile-common_8h_source.html . Reboot-mode bits at loadcore:27 were verified in the original LOADCORE module; only the metadata write is implemented.

## Resident IOP RPC dispatch

The resident IOP machine implements SIF RPC initialization, queue creation, server registration, and parking of RPC server threads. EE bind and call packets now resolve registered guest servers and execute the actual relocated R3000A callback on its saved thread context, returning the bytes from the callback's guest pointer. A transactional copy prevents partial resident state on unsupported calls. Single in-flight request; static mapped module buffers only; no chained callbacks, arbitrary IOP DMA, asynchronous timing, or general IRQ delivery. Synthetic integration test registers a guest server and executes two requests with distinct inputs and outputs. Original disc host test now passes multitap_manager startup and reaches mcman at 14,269,609 EE steps, stopping at secrman:4 after 228 IOP steps. 12 CTest suites and 5 Python tests passed locally. No playable release. ABI reference: https://ps2dev.github.io/ps2sdk/sifrpc-common_8h_source.html and https://psi-rockin.github.io/ps2tek/index.html .

## Memory card module initialization

SECRMAN 4/5 and MODLOAD 13 retain validated guest callbacks (registration only; no authentication, decryption, or KELF loading is implemented). IOMAN 20/21 invoke original driver init/deinit callbacks and commit registration/removal only on successful return. Bounded SYSCLIB memory/string operations implemented. LOADFILE accepts removable resident startup return 2 as well as 0; unloading is not implemented. CDVDMAN sceCdSC(-11) exposes an actual shared event object, initially 0x29 according to the original CDVDMAN initialization; asynchronous streaming is not implemented. Original ISO host probe passed mcman (1215 IOP steps, resident return 2), mcserv and cdvd_st_driver, reaching Sound_Device_Library at 15,800,081 EE steps. The next stop is an IOP bus write to 0x1f801404 (SPU2 bus configuration). 12 CTest suites and 5 Python tests passed locally. No playable release. References: https://ps2dev.github.io/ps2sdk/secrman_8h.html , https://akuhak.github.io/ps2sdk-doxy/iop/modload_8h_source.html , https://ps2dev.github.io/ps2sdk/ioman_8h.html , https://ps2dev.github.io/ps2sdk/sysclib_8h.html and https://ps2dev.github.io/ps2sdk/cdvdman_8h_source.html .

## SPU2 bus and SIO2 PIO checkpoint

Model the initial SPU2 bus mapping and delays and DMA priority/enable registers. Implement bounded SIO2 PIO queues and IRQ17 delivery to the original IOP handler with saved context and reserved interrupt stack. The virtual peripherals are disconnected; PIO responses indicate no attached device. DMA-based SIO2 transfers, connected pad protocol, memory card storage, sound synthesis and audio output are not implemented. Original disc host run passed the initial sound library bus setup and multitap RPC, reaching 15,804,745 EE steps before vblank:8 in the resident RPC server. Local 13 CTest suites and five Python tests pass. No playable release. Hardware references: https://psi-rockin.github.io/ps2tek/index.html and https://ps2dev.github.io/ps2sdk/vblank_8h.html .

## IOP VBLANK and multiplication checkpoint

Register/release bounded IOP VBLANK callbacks by phase and priority; dispatch actual relocated handler code at GS video events in a saved interrupt context and run awakened workers. Callback persistence until explicit release, synchronous event scheduling, no general interrupt timing or VBLANK wait imports. Add R3000A signed and unsigned multiply HI/LO. Synthetic guest callback test writes multiplication result to RAM. Host probe of original ISO reaches 15,806,410 EE steps, past VBLANK registration, then stops at thbase:22 (ReferThreadStatus). All 13 CTest suites and five Python tests passed locally. No gameplay, connected pad backend, 3D rendering, audio output or complete static recompilation. ABI: https://akuhak.github.io/ps2sdk-doxy/iop/vblank_8h_source.html .

## IOP thread status, data DMA and EE numeric checkpoint

IOP ReferThreadStatus (thbase:22) now serializes the modeled 68-byte thread information with stack, attributes, priorities and wait state. Kernel register-context pointer and reserved words are zero in this HLE; no guest register-frame storage. Implement ordinary IOP-to-EE SIF0 data transfers (attr=0), staged until a successful resident run and armed EE receive chain; no additional command IRQ or async timing. Add R3000A LWL/LWR/SWL/SWR with pending-load merge, EE finite FPU conversions, comparisons, BC1 branches and approximate round-toward-zero arithmetic, uncached CP0 tag reads, and masked-depth GS clear support. Original disc host probe passed thbase:22 and IOP VBLANK data updates, reached 27,417,495 EE steps, and stopped at active VIF1 chain DMA (CHCR 0x105). 13 CTest suites and 5 Python tests passed locally. Still no VU execution, general 3D, audio output, connected controls or playable build. Sources: https://ps2dev.github.io/ps2sdk/thbase_8h_source.html , https://ps2dev.github.io/ps2sdk/sifman_8h.html and https://psi-rockin.github.io/ps2tek/index.html .

## VIF1 source-chain and scratchpad checkpoint

Implement bounded VIF1 source-chain DMA walking in main RAM (REFE/CNT/NEXT/REF/CALL/RET/END, limited tag data forwarding), transactional VIF DIRECT/DIRECTHL to GS packets, TEXA state, and independent 16 KiB EE scratchpad. No DMA scratchpad tag sources, REFS stalls, partial/asynchronous chain execution, VU programs or general 3D. Duplicate IOP export registration now returns an error to the original guest rather than aborting the interpreter. Local original-disc probe passes the initial VIF1 chains and scratchpad operations, reaching 28,261,071 EE steps before the second Sound_Device_Library initialization returns 1 (nonresident); LOADFILE still explicitly stops on this return. No audio or playable build. Local 13 CTest suites plus 5 Python tests pass, including rollback, scratchpad isolation, and duplicate-export error. Reference: https://psi-rockin.github.io/ps2tek/index.html and https://ps2dev.github.io/ps2sdk/loadcore_8h.html .

## Transient audio module and SPU2 checkpoint

The duplicate Sound_Device_Library startup now returns its genuine nonresident result (1) and a transient module ID without replacing the existing library. This is restricted to a verified duplicate registration path, balanced interrupt state, and writes within the candidate image or its startup stack; other nonresident paths remain unsupported. Added bounded guest logging, selected SYSCLIB functions, IOP VBLANK waits and initial SPU2 register/PIO sound RAM state with a deterministic dry ADPCM-to-PCM renderer. The renderer is tested with synthetic blocks, not clocked by the running game; ADSR, interpolation fidelity, effects, DMA, IRQ and Android audio output remain incomplete. Host original-disc probe passed the second sound library, sdr_driver and CRI_ADX_Driver, reaching 30,596,677 EE steps before CreateThread rejects a new descriptor (attribute 0x20, static stack in the file-backed image). No playable release. Local 14 CTest suites and five Python tests passed. References: https://ps2dev.github.io/ps2sdk/loadcore_8h.html and https://psi-rockin.github.io/ps2tek/index.html .

## Initial triangle rasterization checkpoint

Adds bounded untextured GS triangle lists (flat and Gouraud), approximate fixed-point coverage and interpolated Z, plus packed PRIM/RGBA/XYZ2 decoding. Regression fixtures cover winding, clipping by triangle edges, interpolation and packet rollback. Not exact GS DDA; textures, blending, strips/fans, VU microprograms, ADC, Android display and original-disc validation remain incomplete. No playable build. Reference: https://psi-rockin.github.io/ps2tek/index.html .

## Original-disc scheduler and interrupt checkpoint

Local original ISO probe confirms CreateThread initialized static stack fix. Added bounded non-current thread suspension/resumption, old-priority return, interrupt-driven idle semaphore wait, and ordered INTC/DMAC handler chains. The SDK alarm callback resumes the main thread; second VBLANK registration passes. Probe reached 35,647,054 runtime iterations (including idle clock ticks), then resident IOP RPC function 0x40c stopped at IOP PC 0x29bf0 reading DMA register 0x1f8010c8. 14 CTest suites and 5 Python tests passed locally. No actual gameplay, self-suspension quirk and full interrupt ABI remain incomplete. Reference: https://psi-rockin.github.io/ps2tek/ . Original disc remains local.

## Original-disc SPU2 DMA and interrupt-thread checkpoint

Added bounded SPU2 normal DMA writes, two planar PCM AutoDMA buffers, DMA completion IRQ dispatch, and non-rescheduling iReferThreadStatus/iGetThreadId/iWakeupThread. Original ISO advanced through the first 2048-byte AutoDMA transfer and interrupt thread calls to 72,673,567 runtime iterations (including idle clock ticks), stopping on resident IOP RPC server 1122080 function 256: sysmem:4, mode 0, size 17024 at IOP PC 1045188. 14 CTest suites and five Python tests passed locally. PCM mixer is tested independently; playback clock, full DMA timing, Android audio and gameplay are not implemented. Original data stays local. Reference: https://psi-rockin.github.io/ps2tek/ .

### Shared IOP heap checkpoint

Original-disc RPC now passes the sysmem:4 request using the shared allocation map. Guest allocations are aligned to 256 bytes, cannot overlap modules/stacks or host allocations, and can only be freed by their owner. Module load, VBLANK, and resident RPC stage heap changes with RAM and CPU state. Original-disc execution next stops in the same RPC on timrman:4 (source 1, 32-bit counter), IOP PC 1045628. All 19 local test suites passed. Gameplay remains unverified.

### IOP hard timers and VSYNC checkpoint

Local original ISO passes timrman:4/20/22/23 and executes the actual timer callback and woken worker. Added approximate system-clock timer prescaling, guest callback return/rearm, IOP sleep/wakeup, 64-bit system time conversion, QueryIntrContext, EE SetVSyncFlag, and DIV1/DIVU1. The 500,000,000-iteration probe reaches its raised limit without an unsupported-opcode stop, but remains in recurring VBLANK/RPC activity; this is not evidence of gameplay or full boot. Timing is approximate, and repeated VBLANK/RPC requires diagnosis. All 14 CTest and 5 Python suites pass locally, including timer callback, wakeup, VSYNC and division regressions. No game assets uploaded. Technical reference: https://psi-rockin.github.io/ps2tek/ .

### Clocked SPU2 DMA checkpoint

The original sound driver enabled DMA interrupts before registering its handler. Preserve that enable state and GP, deliver pending IRQs even with no runnable thread, expose DMA busy/completed STATX, and consume planar AutoDMA buffers at an approximate 48 kHz. Added R3000A DIV/DIVU and regression fixtures for queued PCM and callback delivery. The original ISO now completes DMA callbacks that formerly stalled; a 150,000,000-iteration local run reached the limit with 23,440 mixed frames, all silent, still recurring VSYNC/RPC. Synthetic PCM output is nonzero; no audible game output or Android gameplay verified. All 14 CTest and 5 Python suites passed locally. Reference: https://ps2dev.github.io/ps2sdk/spu2_8c_source.html .

### IPU initialization checkpoint

Original-disc tracing confirms sound driver completion status now returns 1 and subsequent bank DMA requests advance through different addresses. Execution reached SQRT.S at 248,441,054 runtime iterations. Implemented the bounded nonnegative finite EE SQRT.S subset (operand FT, approximate truncation), with positive and rejected-negative tests. Next original-disc stop: 248,494,297 iterations at EE PC 0x10bc58, writing 0x40000000 to IPU_CTRL (0x10002010). Mixed 40,293 silent frames; no gameplay or audible output verified. 14 CTest suites passed. Reference: https://psi-rockin.github.io/ps2tek/ .

### IPU tables and EE floating-point checkpoint

Implemented idle IPU reset, FIFO, BCLR, SETIQ and SETVQ with real table consumption and completion IRQ, plus SETTH register state. Active MPEG decoding remains unsupported. Added finite MAX.S/MIN.S and flush-to-zero on arithmetic underflow (FPU flags and extended values remain incomplete). Original-disc probe passed IPU initialization, then reached 301,883,416 runtime iterations at EE PC 0x2bbd6c, instruction 0xd8a10000 (LQC2). 49,449 mixed frames remained silent. 14 local CTest and five Python suites passed before the final underflow fix; CPU regression also passed afterwards. No gameplay or Android display verified. Reference: https://psi-rockin.github.io/ps2tek/ .

### VU0 macro geometry and scratchpad DMA checkpoint

Added bounded VU0 vector register transfers (LQC2/SQC2, QMTC2/QMFC2), broadcast multiply/accumulate macro operations, finite scalar MADD/MSUB family, and normal SPR DMA copying between RAM and scratchpad. Original-disc run passes the observed vector matrix routine and SPR DMA, then stops at runtime iteration 303,090,214 at PC 0x2d7bc8, instruction 0x46005283 (DIV.S). All 14 local CTest and 5 Python suites passed. VU microprograms, complete flags/precision, rendered Android display, sound and controls remain unverified; no playable release. 49,677 mixed frames are still silent. Reference: https://psi-rockin.github.io/ps2tek/ .

### EE extended float and VU1 data upload checkpoint

Implemented approximate extended finite EE floating-point arithmetic (including signed saturation, DIV.S zero divisor, SQRT.S magnitude, selected FCR31 flags, MIN/MAX and saturated integer conversion). Initial GS texture configuration and FBA state are supported; texture sampling and blending are not. VIF now stages unmasked/masked V4-32 data, skip cycles, STROW/STCOL and bounded MPG upload with rollback on unsupported commands. The original-disc probe passes the former DIV.S stop and reaches 303,101,106 runtime iterations, at EE PC 0x2d3e60 (VIF1 DMA CHCR 0x145). The staged stream reaches MSCALF 0x15000000 at byte 1484, which still explicitly stops because VU1 microprogram execution is not implemented. No completed DMA or gameplay is claimed for this packet. All 14 CTest and five Python suites passed locally. 49,679 mixed audio frames remain silent. No original data committed. Technical reference: https://psi-rockin.github.io/ps2tek/ .

### Initial VU1 micro execution

Added a bounded synchronous VU1 micro interpreter (integer/vector memory ops, basic FMAC arithmetic and conversions, TOP/ITOP, branch and E delay slots, and XGKICK packet forwarding). Original disc entered MSCALF and reached XGKICK at micro PC 42 after implementing ISWR. The complete original graphics submission is not verified; timing, MAC/CLIP flags, Q/P and remaining instructions are incomplete. Synthetic tests cover branch/E delay slots and XGKICK forwarding. No playable release or game assets. Technical reference: https://psi-rockin.github.io/ps2tek/ .

### First original VU1 graphics submissions

GS accepts PACKED STQ/UV/XYZF2 and ADC/no-draw vertex kicks, untextured triangle fans/strips and triangle alpha blending. Local original ISO now passes the initial MSCALF/XGKICK packet and reaches 307,363,200 runtime iterations, stopping at EE PC 0x2d3e60 with unsupported GS sprite format/test. All 14 CTest and five Python tests pass locally, including synthetic fan, blend and ADC checks. No original frame displayed; 50,403 mixed audio frames remain silent. Rendering/flags/timing remain approximate; textures, Android gameplay, controls and static recompilation remain incomplete. No game data committed. References: https://psi-rockin.github.io/ps2tek/ and https://israpps.github.io/ps2sdk/gif__tags_8h.html .

### 16-bit depth buffer checkpoint

Original sprite uses FRAME 0xffffffff000a0000, ZBUF 0x0a000118 and TEST 0x3140a (color write fully masked, PSMZ16S). Added halfword-swizzled PSMZ16/PSMZ16S reads/writes for sprites and triangles, preserving adjacent halfwords and framebuffer masks. Original ISO passes the former GS stop and reaches 401,450,401 runtime iterations, then faults attempting unaligned EE PC 0x1. 66,568 mixed audio frames are silent. All 14 CTest and five Python suites pass locally. Still no original visible frame or playable build. Reference: https://psi-rockin.github.io/ps2tek/ .

### VSYNC stack corruption checkpoint

Original-disc trace: SetVSyncFlag last registered stack pointers 0x1f7fdc0/0x1f7fdc8 at iteration 243,430,537. The saved return PC 0x131d34 was written there by original code at iteration 356,970,643; stale VBLANK notification overwrote it with 1 at iteration 361,483,093. Retire the notification on delivery (bounded SDK-compatible one-shot behavior; not full BIOS verification). Regression checks that a later VBLANK cannot overwrite reused memory. Original ISO reaches the 500,000,000 runtime iteration cap at EE PC 0x2d4790, beyond the old PC=1 fault; further IOP heap allocations occur. 83,514 mixed audio frames are silent. All 14 CTest and five Python tests pass locally. No actual gameplay or visible frame verified.

### ADDI and scanout observation

Implemented signed ADDI, preserving upper GPR bits and delay-slot execution; overflow still explicitly stops rather than emulating an exception. Original ISO reaches 519,653,907 runtime iterations at EE syscall 0x77, resident RPC server 109144 function 1, unsupported dmacman:28 (channel 11, address 265024, block size 36, count 1). Local scanout inspection finds both selected 640-pixel-wide display buffers entirely black; 86,893 mixed audio frames remain silent. All 14 CTest and five Python tests pass locally. This is not a playable build.

### SIO2 DMA configuration checkpoint

Added bounded SIO2 input/output block staging, dmacman slice DMA configuration/start for channels 11/12, and disconnected peripheral responses. The original ISO now advances past the dmacman:28 import within the same RPC, then stops at thbase:33 (a0=300); runtime count remains 519,653,907 because this is within the same EE syscall. Synthetic PIO/DMA tests and all 14 CTest plus 5 Python suites pass locally. Actual controller/card behavior and complete original DMA exchange remain unverified. Both scanout buffers are black and audio silent; no playable release.

### IOP delay, alarm and deferred SIF0 checkpoint

Implemented timed DelayThread, guest alarm callbacks with rearming and cancellation, and deferred ordinary SIF0 payloads when asynchronous workers finish before EE reception is rearmed. All 14 CTest and five Python tests passed locally. Original ISO passed thbase:33 and thbase:35, then the former unarmed SIF0 failure, reaching 523,843,534 runtime iterations at EE PC 0x2d3ce0 writing GIF CHCR 0x104. Scanout still black, audio silent. No playable build. Reference for API contracts: https://ps2dev.github.io/ps2sdk/thbase_8h.html .

### GIF chain, PATH3 and image transfer checkpoint

Implemented GIF source chain DMA, deferred PATH3 masked packet delivery, bounded FIFO occupancy and GS host-to-local IMAGE uploads for PSMCT32/24/16/16S. Original-disc run passes the prior GIF CHCR/FIFO stall and the first BITBLTBUF and image upload commands, stopping inside the same VIF1 packet on unsupported GS triangle attributes at 523,843,544 iterations, EE PC 0x2d3d34. The entire packet is not committed because the rasterizer still rejects the draw. Both scanout buffers are black; 89,209 mixed audio frames are silent. All 14 local CTest suites and five Python tests passed. No playable build. No third-party project source or game data committed. Hardware documentation: https://psi-rockin.github.io/ps2tek/ .

### Initial textured triangles and pixel tests

Nearest-neighbor direct-color texture sampling supports UV and perspective STQ coordinates, TEXA and initial TFX/CLAMP behavior. Added alpha comparison and AFAIL selective color/depth writes, destination alpha and disabled depth-test handling. All 14 local CTest suites and five Python tests pass, including a 2x2 synthetic texture and selective alpha failure writes. Indexed textures, filtering, exact GS coverage, original visible frame and Android gameplay remain unverified. No external source or game assets added.

### Initial PSMT4 palette sampling

Original disc at iteration 523,843,544 requested TEX0 0x20057b859540abc0 (PSMT4, 32x64, CSM1 RGBA32 CLUT, CSA 0, CLD 1). Added independent nibble-address computation from GS hardware layout, packed 4-bit uploads, and the bounded matching 16-entry palette lookup. All 14 CTest suites and 5 Python tests pass locally. Other CLUT formats and cache semantics, indexed 8-bit, and original scanout are not yet verified. No third-party source files or game data included. Layout reference: https://gist.github.com/tellowkrinkle/bd6c6e1735cf5e03110ec57ddeea43a9 .

### Initial controller protocol

Independent single-port SIO2 pad responses (digital/analog, active-low button bits, configuration and query commands), with host input API retained across resident module load. Local original ISO test enables the first pad and injects Circle at 600M and 700M iterations. At 800M the SIO2 endpoint has answered 158 pad queries, but both the displayed warning and final CPU state remain unchanged. End-to-end controller delivery is not verified. The 640x448 framebuffer remains the same original memory-card warning, and 145,280 mixed frames are silent. All 14 CTest and five Python suites pass locally. No game assets or third-party source committed. Reference: https://psi-rockin.github.io/ps2tek/ .

### Per-port controller status and restartable IOP workers

Model combined SIO2 pad transactions with distinct missing-port bits and accessed-port count, rather than treating the whole transaction as disconnected. Return ordinary exited IOP worker threads to dormant state so PADMAN can restart them. Original ISO publishes analog mode 0x73 and Circle active-low bytes FF DF to the EE double-buffered pad areas 0x4d6bc0/0x4d6c40; port two remains disconnected. The warning changes to a memory-card slot check after Circle with No selected. 800M iteration local runs finish within budget; synthetic regressions and all 14 CTest plus five Python tests pass. Nonzero PCM samples observed; Android playback and actual gameplay still unverified. No third-party source or game assets committed. Hardware references: https://psi-rockin.github.io/ps2tek/ and public SIO2 status bit definitions in PCSX2.

### Card warning passed; initial PSMT8 support

Original-disc input sequence Left at 600M, Circle at 700/800/900M (20M iterations per pulse) advanced from the memory-card question to the original Japanese health warning at 1.2B iterations. This is host runtime end-to-end controller evidence, not Android gameplay. A longer probe stopped at 2,959,247,287 iterations on PSMT8 TEX0 0x2006700665322f80. Added independent PSMT8 byte swizzle, IMAGE transfer and initial CSM1 256-color RGBA32 CLUT sampling, with alias and palette tests. Exact CLUT cache semantics remain incomplete. Reference hardware layout: https://gist.github.com/tellowkrinkle/bd6c6e1735cf5e03110ec57ddeea43a9 .

### Persistent Android frontend (development)

The runtime now exposes an owned session with bounded execution slices, GS scanout, digital input, and a bounded stereo PCM buffer. JNI owns a duplicated local ISO descriptor, and the Android Activity uses a worker thread, bitmap presentation, touch/gamepad button mapping and AudioTrack. This is an experimental integration, not an Android gameplay verification: no physical Android device test has been performed. Dual-circuit blending, analog-axis input, exact timing and audio pacing remain incomplete. The native session, scanout and PCM fixture tests pass locally. The original-disc host probe passed the card warning and health screen, progressed past PSMT8 sampling, and encountered an EE byte read of VIF1 CHCR at 3,962,951,876 iterations. Byte lanes of mapped DMAC registers are now supported. No third-party code or game assets added.

### VIF1 scratchpad source chains

Original-disc trace passes the CHCR byte read and write, then starts CHCR 0x145 with TADR 0x80000080 at iteration 3,962,952,208. VIF/GIF source-chain walking now distinguishes the SPR address bit, wraps within 16 KiB, supports inline TTE words and REF payloads, and preserves the SPR bit in completion registers. All 15 native CTest suites and five Python tests pass locally. Original-disc completion of this chain remains to be verified. The previous revision 44ee8e5 passed Android ARM64 compilation and native CI; no device gameplay has been verified.

Original ISO completed the first SPR VIF chain and subsequently attempted CHCR 0x70000145 at iteration 3,962,952,397. Mode dispatch now ignores the retained high tag bits for VIF1 and GIF source chains, with a regression restarting a chain using its prior tag bits. The following original-disc chain remains to be validated; no gameplay claim. Local 15 CTest and five Python checks pass.

### EE idle SleepThread

The original disc passes the repeated SPR DMA chain and stops at EE SleepThread (0x32), thread 7, at 3,963,322,640 runtime iterations, with no runnable peer. Permit the final thread to sleep in the IOP-backed scheduler, preserving its context while timers and interrupts advance. A regression executes a guest IRQ callback calling iWakeupThread and verifies correct resume. All 15 native CTest and five Python checks passed locally. Revision 05e05a5 passed Android ARM64 and native CI. Original-disc continuation after SleepThread and device gameplay remain unverified.

### IPU input DMA and bit reservoir

Implemented channel 4 normal/source-chain/resumed REF transfers, bounded input FIFO backpressure, D_ENABLER pause and resume, bit-offset FDEC lookahead, and bit-aligned SETIQ/SETVQ. Synthetic regression verifies an actual pending two-quadword remainder, resumption after bit consumption, and completion IRQ. All 15 CTest suites and five Python tests passed locally. The previous original-disc checkpoint was CHCR 0x30000105 at EE PC 0x35c4bc, iteration 3,987,443,989. Original-disc continuation after this change is not yet verified; macroblock decoding and output DMA remain unimplemented. Hardware reference: https://psi-rockin.github.io/ps2tek/ .

### MPEG VLC commands

The original ISO passed the prior channel 4 CHCR write and reached VDEC 0x30000000 at EE PC 0x106374, iteration 3,987,454,742. Implemented MPEG H.262 macroblock address increment, I/P/B types, signed motion code and dual-prime VLC commands, including encoded bit lengths, input starvation and invalid prefix indication. All 15 CTest and five Python checks passed locally. Original-disc continuation and BDEC/IDEC/CSC output are not yet verified. Reference: ITU-T H.262 Annex B and PS2tek register documentation. No third-party code or game assets imported.

### Initial MPEG-2 BDEC and IPU output DMA

The original ISO passed VDEC and reached channel 3 CHCR 0x100, EE PC 0x107b2c, iteration 3,987,455,132, with 48 quadwords requested. Channel 3 now waits for actual decoded data and supports normal RAM and wrapping SPR destinations. Initial MPEG-2 BDEC uses standard H.262 VLC, quantization, scan orders, mismatch control, numerical IDCT and RAW16 planar output. A local synthetic intra DC macroblock test verifies all 384 samples and 48-quadword DMA including wrap. Exact hardware rounding, stream coverage and real movie output remain to be validated. MPEG1, IDEC, CSC and PACK remain unsupported. No game assets or external implementation source included. No gameplay or device claim.

### MPEG long AC prefix correction

Original ISO advanced through channel 3 and the first BDEC command, stopping at the second BDEC at iteration 3,987,455,878. The 14-bit run-zero AC codes had an incorrect leading binary value; corrected the 16 entries and added prefix-freedom and spatially varying long-coefficient regression tests. A local independent decode of all 40 macroblocks of the first slice of the actual opening stream matched 98.626% of 15,360 samples exactly against FFmpeg, with maximum absolute difference 1. Original video and reference decoder were used locally only, not committed. Full-game integration and output remain to be validated.

### RAW16 clamp and packing path

Original-disc probe with corrected long AC codes reached 3,987,456,095 iterations, PC 0x106bc4, unsupported PMINH (0x710341e8). Added signed packed word/halfword min/max and PPACB, with regression covering the actual clamp instruction encodings and aliased packing destination. All 15 CTest and five Python tests pass locally. Independent host decoding of the complete first intra picture of the actual opening stream reconstructed 1,120 macroblocks (430,080 samples) with 98.267% exact agreement and maximum absolute sample error 1 against FFmpeg; this is not yet full-game playback. Revision d86e870 passed ARM64 and native CI. No third-party implementation files or original game assets committed.

### Initial IPU CSC color conversion

Implemented multi-macroblock RAW8 to RGB32/RGB16 conversion with fixed-point color coefficients, alpha thresholds, optional ordered dithering and output DMA backpressure. Regression verifies two consecutive DMA macroblocks, black/white pixels, and RGB16 alpha. All 15 CTest and five Python checks passed locally. Actual movie CSC invocation and display have not yet been validated. The preceding original-disc run reached 3,987,456,307 iterations, PC 0x106c30, word 0x00ff00ff, after the RAW16 packing instructions succeeded. Prior e1bc891 passed native and Android ARM64 CI. No external source files or game assets included.

### MPEG inline shift decoding

Allow the unused rs field of immediate arithmetic shifts to be ignored, including 0x00ff00ff (DSRA32 to r0) encountered by the original RAW16 packer. No PC-specific bypass. Regression checks the original word and a nonzero destination arithmetic shift. All 15 CTest and five Python checks passed locally. Original-disc continuation remains to be verified.

### SPR_TO source chains

Support channel 9 CHCR 0x105 with RAM source-chain tags REFE/CNT/NEXT/REF/END, bounded payload copies into wrapping scratchpad, completion register updates and IRQ status. Unsupported stack/stall/tag-forwarding modes stop explicitly. Regression verifies REF + inline END, 16 KiB destination wrap, final registers and invalid-chain rollback. All 15 native CTest suites and five Python checks passed locally. Original-disc continuation after the previous 0x106d90 stop remains to be verified. This is not a playable release. No external code or game data added. Hardware reference: https://psi-rockin.github.io/ps2tek/ .

### Movie SIMD motion compensation checkpoint

The original ISO passed SPR_TO DMA and reached iteration 3,988,537,403, EE PC 0x106ef4, instruction 0x7019cbf6 (PSRLH). Added packed halfword/word immediate shifts, lower/upper word/halfword/byte interleave, and QFSRV 128-bit funnel shift. All 15 native CTest suites and five Python checks pass locally. Original-disc continuation after these instructions remains to be verified. SPR_TO revision ff2f7ac passed Android ARM64 and native CI. No gameplay, movie display or Android device verification yet. No third-party implementation source or game assets added. Opcode reference: Toshiba TX79 instruction set.

### Movie reconstruction and integer multiply-accumulate

The completed original-disc run from revision 579b01d passed the PSRLH blocker and stopped at iteration 3,996,900,904, EE PC 0x310014, instruction 0x70662000 (MADD). Display circuit 0 was black; circuit 1 contained black and white halves, not a verified movie frame. Audio statistics: 692,723 mixed stereo frames, 2,856 nonzero, peak 11,135. Implemented three-operand MADD/MADDU and secondary bank MADD1/MADDU1 using 64-bit wrapping accumulation and sign-extended result words. Local 15 CTest suites and five Python tests pass, including carry, negative operands, bank isolation and zero destination. Original-disc continuation after MADD is pending. Revision 579b01d passed both GitHub workflows. No third-party code or game assets added; no Android gameplay verified. Reference for instruction semantics: Toshiba TX79 architecture manual.

### Textured GS sprites

Original ISO with e70d3d2 passed MADD, reached 4,011,783,609 runtime iterations, EE PC 0x102600, opcode 0xae020000, GIF CHCR 0x105, then stopped on unsupported GS primitive attributes. Both final scanouts were black; 695,296 mixed stereo frames, 2,856 nonzero, peak 11,135. Added texture coordinate retention for the first sprite vertex, reversed rectangle endpoints, nearest-neighbor UV/constant-Q STQ sampling and existing fragment blending. Variable/zero STQ Q, fog and AA remain explicit unsupported cases. Local regression verifies a reversed textured rectangle using four known colors. All 15 CTest and five Python tests pass. e70d3d2 passed both native and Android ARM64 workflows. Original-disc continuation after the sprite change remains to be verified. No movie display, menu or gameplay claim; no external implementation or game assets added. Hardware reference: https://psi-rockin.github.io/ps2tek/ .

### Original movie and post-movie graphics checkpoint

Revision be55a0b passed native and Android ARM64 CI. Original disc executed to a 6,000,000,000 iteration budget without an unsupported instruction, with distinct recognizable opening MPEG-2 scenes captured at 4.5B and 5.5B; local FFmpeg comparison confirmed scene correspondence. Raw scanouts contained vertically duplicated/adjacent fields. During the movie PMODE=0x66, SMODE2=3, framebuffer bases 0/70, 640x448 display. Implement half-height source read and row-doubling presentation for interlaced frame mode (no field history or full merge). The warning screens use SMODE2=1 and remain full-height. A second original-disc run with ordinary Start button pulses beginning at 4.6B exited the movie, returned to SMODE2=1, and stopped at iteration 4,854,661,689, EE PC 0x2b1688, instruction 0x70021789 (PEXEW); both raw scanouts white. Added PEXEW, PPACW and PPACH with aliasing tests. All 15 CTest suites and five Python tests pass. Corrected scanout and post-movie continuation on original disc remain to be verified. No original game assets or external source files committed. No menu, gameplay, real device or full-speed claim.

### Post-movie geometry UNPACK

Revision d925dcf passed both native and Android ARM64 CI. Original disc rendered the opening at iteration 4.4B using the actual capture_scanout frontend function, without adjacent-buffer duplication. Ordinary Start input returned to the normal display mode, passed PEXEW, and reached 4,857,430,611 iterations, EE PC 0x2d3d34, VIF command 0x682d8000 at byte 19476 (V3-32, 45 vectors, TOPS). Added scalar and V2/V3/V4 32/16/8-bit unpack formats and V4-5 expansion, padded payload sizes, signed/unsigned extension, masks and bounded V3 lookahead. V3 W is hardware-indeterminate; exact FIFO alignment quirks and fill/offset modes remain unimplemented. All 15 local CTest suites and five Python tests pass. Original-disc continuation beyond this VIF packet remains unverified. No menu or gameplay/device validation claim. No third-party source or original game data committed. Reference: https://psi-rockin.github.io/ps2tek/ .

### VU1 MAC flag checkpoint

Revision 213f4eb passed both native and Android ARM64 CI. The original-disc run passed V3-32 UNPACK and entered its VU1 microprogram at the previous EE stop location (4,857,430,611 iterations, EE PC 0x2d3d34). New lower-opcode stop: micro PC 70, word 0x34032000 (FMAND). Implement FMAND, FMEQ and FMOR with arithmetic-result MAC bits and an approximate four-issued-pair visibility pipeline, excluding min/max flag writes. A targeted local memory/VU regression passed, testing negative and zero lanes, early/late flag reads and all three operations. Full FMAC dependency stalls, scalar/clip/status timing and exact floating-point exceptions are not modeled. Original-disc continuation beyond FMAND and complete menu/gameplay remain unverified. No external implementation files or game assets added. Reference: https://psi-rockin.github.io/ps2tek/index.html#vuregisters .
