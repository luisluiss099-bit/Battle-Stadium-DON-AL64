# Native runtime: initial ELF loader (v0.0.3)

The C++17 library models only 32 MiB of physical EE main RAM. It reads ELF32 little-endian MIPS PT_LOAD headers, copies file-backed data, clears BSS and validates that the entry points at a complete word in an executable segment. It rejects overlapping segments, truncated input, addresses outside main RAM and unaligned word reads. The loader has not been validated against the actual game disc in this commit.

No instruction execution, memory aliases, MMIO, TLB, CPU exceptions, IOP, GS, VU, SPU2, Android JNI or launcher yet. No other game's port code is used. Keep original game data and generated code outside Git.

Host tests:

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build --output-on-failure
    python3 -m unittest discover -s tests -v

Android ARM64 library build (NDK required):

    cmake -S . -B build/android -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DBUILD_TESTING=OFF
    cmake --build build/android

This produces a static library, not an APK or playable build.
