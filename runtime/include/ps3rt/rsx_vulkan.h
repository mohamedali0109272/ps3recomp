#pragma once

#include "ps3rt/ppu_context.h"

#include <cstdint>

namespace ps3rt {

// Common NV47 / RSX (libgcm) FIFO method IDs
enum class RsxMethod : uint32_t {
    SetSurfaceColorAOffset = 0x020C,
    SetSurfaceDepthOffset  = 0x0210,
    SetColorClearValue     = 0x1D90,
    ClearSurface           = 0x1D94,
    SetViewportHorizontal  = 0x0A00,
    SetViewportVertical    = 0x0A04,
    SetVertexProgramAddr   = 0x1E94,
    DrawArrays             = 0x1814,
};

struct RsxState {
    uint32_t color_offset = 0;
    uint32_t depth_offset = 0;
    uint32_t clear_color = 0xFF000000u;
    uint32_t vertex_program_addr = 0;
    uint16_t viewport_x = 0;
    uint16_t viewport_y = 0;
    uint16_t viewport_w = 1280;
    uint16_t viewport_h = 720;
    uint64_t clear_count = 0;
    uint64_t draw_count = 0;
    uint64_t frame_count = 0;
};

// Translates RSX (libgcm) FIFO command buffers into Vulkan state & draw calls on Android.
class RsxVulkanBackend {
public:
    bool initialize(void* native_window);
    void shutdown();

    // Parses an RSX FIFO ring buffer range [get_vaddr, put_vaddr) from big-endian MemoryBus.
    uint32_t process_fifo(const MemoryBus& mem, uint32_t get_vaddr, uint32_t put_vaddr);
    void submit_command_word(uint32_t method, uint32_t arg);
    void present();

    bool is_initialized() const { return initialized_; }
    const RsxState& state() const { return state_; }

private:
    bool initialized_ = false;
    RsxState state_{};
};

} // namespace ps3rt
