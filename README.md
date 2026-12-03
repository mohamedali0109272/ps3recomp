# ps3recomp

A modular **PS3-to-Android static recompiler and runtime** prototype. It parses unencrypted 64-bit Big-Endian PowerPC ELF binaries, decodes Cell PPU instructions, lifts them into endian-safe C++20, and pairs them with a portable runtime (`ps3rt`) targeting Android NDK (`arm64-v8a`) + Vulkan.

> **Note:** `ps3recomp` operates strictly on unencrypted ELF binaries (such as PS3 homebrew). It does not include DRM circumvention or decryption for `SELF`/`SPRX` containers.

## Architecture

```
ps3recomp/
├── CMakeLists.txt
├── recompiler/                 # Host CLI tool (ELF -> C++20)
│   ├── include/ps3recomp/
│   │   ├── elf_loader.h        # 64-bit Big-Endian ELF64 & .opd parser
│   │   ├── ppc_decoder.h       # Cell PPU PowerPC instruction decoder
│   │   └── cpp_lifter.h        # C++20 code generator
│   └── src/
│       ├── elf_loader.cpp
│       ├── ppc_decoder.cpp
│       ├── cpp_lifter.cpp
│       └── main.cpp
├── runtime/                    # Target runtime (Host test + Android NDK)
│   ├── include/ps3rt/
│   │   ├── ppu_context.h       # PPU registers & Big-Endian MemoryBus
│   │   ├── lv2_syscalls.h      # CellOS LV2 syscall HLE
│   │   └── rsx_vulkan.h        # RSX (libgcm) -> Vulkan backend skeleton
│   └── src/
│       ├── memory_bus.cpp
│       ├── lv2_syscalls.cpp
│       └── rsx_vulkan.cpp
├── android/                    # Android NDK NativeActivity project (arm64-v8a)
│   └── app/
│       ├── build.gradle.kts
│       └── src/main/
│           ├── AndroidManifest.xml
│           └── cpp/
│               ├── CMakeLists.txt
│               └── native_main.cpp
└── tests/
    └── test_main.cpp           # Synthetic PPC64 ELF + MemoryBus + LV2 tests
```

## Building (Host + Tests)

Requires CMake 3.20+ and a C++20 compiler (MSVC, Clang, or GCC):

```powershell
cmake -B build -S ps3recomp
cmake --build build
ctest --test-dir build --output-on-failure
```

Usage:

```powershell
./build/ps3recomp path/to/homebrew.elf generated_game.cpp
```

## Building for Android (`arm64-v8a`)

Open `ps3recomp/android` in Android Studio (with NDK & CMake 3.22.1 installed) or build via Gradle once the Android SDK/NDK is configured.

## Roadmap

1. **PPU ISA Coverage**: Add floating-point (`lfs`/`stfs`/`fadd`/`fmul`), rotate/shift (`rlwinm`, `rldicl`), and AltiVec/VMX (`vmx` → ARM NEON).
2. **SPU Support**: Add an SPU ELF/job decoder and either static lifting or a fast SPU interpreter + MFC DMA queue.
3. **RSX → Vulkan**: Implement `libgcm` FIFO command decoding and RSX microcode → SPIR-V shader translation.
4. **HLE Libraries**: Expand `cellFs`, `cellPad` (Android GameController), and `cellAudio` (AAudio/Oboe).
