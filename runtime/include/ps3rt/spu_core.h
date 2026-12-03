#pragma once

#include "ps3rt/ppu_context.h"

#include <array>
#include <cstdint>

namespace ps3rt {

constexpr size_t SPU_LS_SIZE = 256 * 1024; // 256 KB Local Store

// Cell SPU (Synergistic Processing Unit) core with 256 KB Local Store and MFC DMA.
class SpuCore {
public:
    SpuCore();

    void reset();
    void load_local_store(uint32_t ls_addr, const void* data, size_t len);
    uint32_t read_ls32(uint32_t ls_addr) const;
    void write_ls32(uint32_t ls_addr, uint32_t val);
    Vector128 read_ls128(uint32_t ls_addr) const;
    void write_ls128(uint32_t ls_addr, const Vector128& val);

    // Executes a single instruction at pc_; returns false on STOP or invalid opcode.
    bool step(MemoryBus& main_mem);
    // Runs up to max_steps instructions until STOP.
    uint32_t run(MemoryBus& main_mem, uint32_t max_steps = 100000);

    std::array<Vector128, 128> gpr{};
    std::array<uint8_t, SPU_LS_SIZE> ls{};
    uint32_t pc = 0;
    bool stopped = false;
    uint32_t stop_signal = 0;

private:
    // MFC DMA channel registers
    uint32_t mfc_lsa_ = 0;
    uint32_t mfc_eah_ = 0;
    uint32_t mfc_eal_ = 0;
    uint32_t mfc_size_ = 0;
    uint32_t mfc_tag_ = 0;

    void execute_mfc_cmd(uint32_t cmd, MemoryBus& main_mem);
};

} // namespace ps3rt
