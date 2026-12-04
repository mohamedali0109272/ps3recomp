#include <android/native_activity.h>
#include <android/log.h>

#include "ps3rt/ppu_context.h"
#include "ps3rt/rsx_vulkan.h"

namespace {
constexpr const char* TAG = "ps3recomp_android";
}

#if defined(PS3_HAS_RECOMPILED)
// Provided by the generated file in cpp/generated/ (written by tools/build_apk.sh).
namespace recompiled {
void entry_main(ps3rt::PpuContext& ctx, ps3rt::MemoryBus& mem);
}
#endif

extern "C" void ANativeActivity_onCreate(ANativeActivity* activity,
                                         void* /*savedState*/,
                                         size_t /*savedStateSize*/) {
    __android_log_print(ANDROID_LOG_INFO, TAG, "ps3rt Android runtime initialized");

    ps3rt::MemoryBus mem;
    ps3rt::PpuContext ctx;
    ctx.gpr[1] = 0x03F00000ULL; // Initial PPU stack pointer

    ps3rt::RsxVulkanBackend rsx;
    rsx.initialize(nullptr);

#if defined(PS3_HAS_RECOMPILED)
    recompiled::entry_main(ctx, mem);
#else
    __android_log_print(ANDROID_LOG_WARN, TAG, "No recompiled game linked; running empty runtime");
#endif
    (void)activity;
    rsx.shutdown();
}
