# ps3recomp

A modular **PS3-to-Android static recompiler and runtime** prototype. It reads unencrypted 64-bit Big-Endian PowerPC ELF binaries (directly or from an ISO 9660 image), decodes Cell PPU instructions, lifts them into endian-safe C++20, and pairs them with a portable runtime (`ps3rt`) targeting Android NDK (`arm64-v8a`) + Vulkan.

> **Note:** `ps3recomp` operates strictly on unencrypted ELF binaries (such as PS3 homebrew). It does not include DRM circumvention or decryption for `SELF`/`SPRX`/`PKG` containers. Retail discs and packages are not supported.

## Architecture

```
ps3recomp/
├── CMakeLists.txt
├── recompiler/                 # Host CLI tool (ELF / ISO -> C++20)
│   ├── include/ps3recomp/
│   │   ├── elf_loader.h        # 64-bit Big-Endian ELF64 & .opd parser
│   │   ├── ppc_decoder.h       # Cell PPU PowerPC instruction decoder
│   │   ├── cpp_lifter.h        # C++20 code generator
│   │   └── iso9660.h           # ISO 9660 reader (extracts the game ELF)
│   └── src/
│       ├── elf_loader.cpp
│       ├── ppc_decoder.cpp
│       ├── cpp_lifter.cpp
│       ├── iso9660.cpp
│       └── main.cpp
├── runtime/                    # Target runtime (Host test + Android NDK)
│   ├── include/ps3rt/
│   │   ├── ppu_context.h       # PPU registers & Big-Endian MemoryBus
│   │   ├── lv2_syscalls.h      # CellOS LV2 syscall HLE
│   │   ├── rsx_vulkan.h        # RSX (libgcm) -> Vulkan backend skeleton
│   │   └── spu_core.h          # SPU core skeleton
│   └── src/
│       ├── memory_bus.cpp
│       ├── lv2_syscalls.cpp
│       ├── rsx_vulkan.cpp
│       └── spu_core.cpp
├── android/                    # Android NDK NativeActivity project (arm64-v8a)
│   ├── settings.gradle.kts
│   ├── build.gradle.kts
│   └── app/
│       ├── build.gradle.kts
│       └── src/main/
│           ├── AndroidManifest.xml
│           └── cpp/
│               ├── CMakeLists.txt
│               ├── native_main.cpp
│               └── generated/  # Written by tools/build_apk.sh (git-ignored)
├── tools/
│   └── build_apk.sh            # ISO/ELF -> APK, end to end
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

Recompile a homebrew ELF, or the ELF inside an ISO:

```powershell
./build/ps3recomp path/to/homebrew.elf generated_game.cpp
./build/ps3recomp path/to/homebrew.iso generated_game.cpp [/PATH/IN/ISO.ELF]
```

If the ISO path is omitted, the first `.elf` found in the image is used.

## Building an APK (ISO/ELF -> `arm64-v8a` APK)

`tools/build_apk.sh` runs the full chain: host recompiler, C++ generation, copy into the Android project, and a Gradle build.

```bash
ANDROID_HOME=/path/to/Android/Sdk tools/build_apk.sh game.iso [/PATH/IN/ISO.ELF] [out.apk]
```

Requirements:

- CMake 3.22+, a C++20 compiler, and Gradle (or `android/gradlew`)
- Android SDK via `ANDROID_HOME` (or `ANDROID_SDK_ROOT`)
- Android NDK under `$ANDROID_HOME/ndk/` (or set `ANDROID_NDK_HOME`)

The output defaults to `out/ps3recomp.apk`. It is debug-signed, so it can be sideloaded for testing. `.pkg` inputs are rejected; extract the unencrypted ISO or ELF first.

To build the Android project by hand instead, open `android/` in Android Studio with NDK and CMake 3.22.1 installed. Without a generated game, the app launches with an empty runtime and logs a warning.

## Roadmap

1. **PPU ISA Coverage**: Add floating-point (`lfs`/`stfs`/`fadd`/`fmul`), rotate/shift (`rlwinm`, `rldicl`), and AltiVec/VMX (`vmx` → ARM NEON).
2. **Data Loading**: Map the ELF's data segments into the runtime `MemoryBus` before entry. The Android entry point currently starts with empty memory.
3. **SPU Support**: Add an SPU ELF/job decoder and either static lifting or a fast SPU interpreter + MFC DMA queue.
4. **RSX → Vulkan**: Implement `libgcm` FIFO command decoding and RSX microcode → SPIR-V shader translation.
5. **HLE Libraries**: Expand `cellFs`, `cellPad` (Android GameController), and `cellAudio` (AAudio/Oboe).
