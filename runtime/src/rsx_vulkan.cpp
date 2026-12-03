#include "ps3rt/rsx_vulkan.h"

namespace ps3rt {

bool RsxVulkanBackend::initialize(void* /*native_window*/) {
    // TODO: Create VkInstance, VkSurfaceKHR (VK_KHR_android_surface), VkDevice, and swapchain.
    state_ = RsxState{};
    initialized_ = true;
    return true;
}

void RsxVulkanBackend::shutdown() {
    initialized_ = false;
}

uint32_t RsxVulkanBackend::process_fifo(const MemoryBus& mem, uint32_t get_vaddr, uint32_t put_vaddr) {
    uint32_t cursor = get_vaddr;
    uint32_t commands_processed = 0;

    while (cursor < put_vaddr) {
        const uint32_t header = mem.read32(cursor);
        cursor += 4;

        // RSX jump command: bit 29 set (0x20000000)
        if ((header & 0x20000003u) == 0x20000000u) {
            cursor = header & 0x1FFFFFFCu;
            continue;
        }

        const bool non_incrementing = (header & 0x40000000u) != 0;
        const uint32_t count = (header >> 18) & 0x7FFu;
        uint32_t method = header & 0xFFFCu;

        for (uint32_t i = 0; i < count && cursor < put_vaddr; ++i) {
            const uint32_t arg = mem.read32(cursor);
            cursor += 4;
            submit_command_word(method, arg);
            ++commands_processed;
            if (!non_incrementing) {
                method += 4;
            }
        }
    }

    return commands_processed;
}

void RsxVulkanBackend::submit_command_word(uint32_t method, uint32_t arg) {
    switch (static_cast<RsxMethod>(method)) {
    case RsxMethod::SetSurfaceColorAOffset:
        state_.color_offset = arg;
        break;
    case RsxMethod::SetSurfaceDepthOffset:
        state_.depth_offset = arg;
        break;
    case RsxMethod::SetColorClearValue:
        state_.clear_color = arg;
        break;
    case RsxMethod::ClearSurface:
        ++state_.clear_count;
        // TODO: vkCmdClearAttachments
        break;
    case RsxMethod::SetViewportHorizontal:
        state_.viewport_x = static_cast<uint16_t>(arg & 0xFFFFu);
        state_.viewport_w = static_cast<uint16_t>((arg >> 16) & 0xFFFFu);
        break;
    case RsxMethod::SetViewportVertical:
        state_.viewport_y = static_cast<uint16_t>(arg & 0xFFFFu);
        state_.viewport_h = static_cast<uint16_t>((arg >> 16) & 0xFFFFu);
        break;
    case RsxMethod::SetVertexProgramAddr:
        state_.vertex_program_addr = arg;
        break;
    case RsxMethod::DrawArrays:
        ++state_.draw_count;
        // TODO: vkCmdDraw
        break;
    default:
        break;
    }
}

void RsxVulkanBackend::present() {
    ++state_.frame_count;
    // TODO: vkQueuePresentKHR
}

} // namespace ps3rt
