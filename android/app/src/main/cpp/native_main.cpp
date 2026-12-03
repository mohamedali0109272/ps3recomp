#include <android/native_activity.h>
#include <android/log.h>

#include "ps3rt/ppu_context.h"
#include "ps3rt/rsx_vulkan.h"

namespace {
constexpr const char* TAG = "ps3recomp_android";
}

extern "C" void ANativeActivity_onCreate(ANativeActivity* activity,
                                         void* /*savedState*/,
                                         size_t /*savedStateSize*/) {
    __android_log_print(ANDROID_LOG_INFO, TAG, "ps3rt Android runtime initialized");

    ps3rt::MemoryBus mem;
    ps3rt::PpuContext ctx;
    ctx.gpr[1] = 0x03F00000ULL; // Initial PPU stack pointer

    ps3rt::RsxVulkanBackend rsx;
    rsx.initialize(nullptr);

    // Link recompiled C++ output here and call recompiled::entry_main(ctx, mem).
    (void)activity;
    rsx.shutdown();
}
