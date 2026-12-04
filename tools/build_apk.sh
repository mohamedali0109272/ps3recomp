#!/usr/bin/env bash
# Full chain: unencrypted PS3 ISO or ELF  ->  ps3recomp (C++20)  ->  Android NDK/Gradle  ->  APK
#
# Usage:
#   tools/build_apk.sh <input.iso|input.elf> [iso_entry_path] [output.apk]
#
# Requirements:
#   - cmake 3.22+, a C++20 compiler, gradle (or android/gradlew)
#   - ANDROID_HOME (or ANDROID_SDK_ROOT) pointing at an Android SDK
#   - Android NDK installed under $ANDROID_HOME/ndk (or set ANDROID_NDK_HOME)
#
# Output: out/ps3recomp.apk (debug-signed, sideloadable) unless a path is given.
set -euo pipefail

die() { echo "error: $*" >&2; exit 1; }

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
INPUT="${1:-}"
ISO_ENTRY="${2:-}"
OUT_APK="${3:-$ROOT/out/ps3recomp.apk}"

[[ -n "$INPUT" ]] || die "usage: $0 <input.iso|input.elf> [iso_entry_path] [output.apk]"
[[ -f "$INPUT" ]] || die "input not found: $INPUT"
INPUT="$(cd "$(dirname "$INPUT")" && pwd)/$(basename "$INPUT")"

case "${INPUT,,}" in
    *.pkg)
        die "PKG files are not supported. Extract the unencrypted ISO or ELF first." ;;
    *.iso|*.elf) ;;
    *) echo "warning: unknown extension, treating as ELF" >&2 ;;
esac

# Fail fast on missing tools, before spending time on the host build.
command -v cmake >/dev/null || die "cmake not found in PATH"

SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
[[ -n "$SDK" && -d "$SDK" ]] || die "set ANDROID_HOME to your Android SDK directory"
NDK="${ANDROID_NDK_HOME:-}"
if [[ -z "$NDK" ]]; then
    NDK="$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -n1 || true)"
fi
[[ -n "$NDK" && -d "$NDK" ]] || die "Android NDK not found (install it or set ANDROID_NDK_HOME)"

if [[ -x "$ROOT/android/gradlew" ]]; then
    GRADLE="$ROOT/android/gradlew"
else
    command -v gradle >/dev/null || die "gradle not found in PATH (or add android/gradlew)"
    GRADLE="$(command -v gradle)"
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# 1. Build the host recompiler.
echo "==> Building host recompiler"
cmake -S "$ROOT" -B "$ROOT/build" -DPS3RECOMP_BUILD_TESTS=OFF >/dev/null
cmake --build "$ROOT/build" --target ps3recomp -j

# 2. Lift the ELF (or the ELF inside the ISO) to C++.
echo "==> Recompiling $(basename "$INPUT")"
LIFT_ARGS=("$INPUT" "$WORK/recompiled.cpp")
[[ -n "$ISO_ENTRY" ]] && LIFT_ARGS+=("$ISO_ENTRY")
"$ROOT/build/ps3recomp" "${LIFT_ARGS[@]}"

if ! grep -q 'void entry_main(' "$WORK/recompiled.cpp"; then
    echo "warning: no entry_main found; the app will launch with an empty runtime" >&2
fi

# 3. Drop the generated code into the Android project (replacing any previous build).
GEN_DIR="$ROOT/android/app/src/main/cpp/generated"
rm -rf "$GEN_DIR"
mkdir -p "$GEN_DIR"
cp "$WORK/recompiled.cpp" "$GEN_DIR/recompiled.cpp"

# 4. Build the APK with Gradle + NDK.
echo "==> Building APK (arm64-v8a)"
export ANDROID_HOME="$SDK"
export ANDROID_NDK_HOME="$NDK"
(cd "$ROOT/android" && "$GRADLE" --no-daemon :app:assembleDebug)

BUILT="$ROOT/android/app/build/outputs/apk/debug/app-debug.apk"
[[ -f "$BUILT" ]] || die "Gradle finished but no APK at $BUILT"

mkdir -p "$(dirname "$OUT_APK")"
cp "$BUILT" "$OUT_APK"
echo "==> Done: $OUT_APK"
