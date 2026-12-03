#include "ps3rt/ppu_context.h"

#include <cstring>
#include <iostream>

namespace ps3rt {

namespace {

CallDispatcher g_dispatcher;

inline uint16_t bswap16(uint16_t v) {
    return static_cast<uint16_t>((v >> 8) | (v << 8));
}

inline uint32_t bswap32(uint32_t v) {
    return ((v & 0xFF000000u) >> 24) |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x000000FFu) << 24);
}

inline uint64_t bswap64(uint64_t v) {
    return ((v & 0xFF00000000000000ull) >> 56) |
           ((v & 0x00FF000000000000ull) >> 40) |
           ((v & 0x0000FF0000000000ull) >> 24) |
           ((v & 0x000000FF00000000ull) >> 8)  |
           ((v & 0x00000000FF000000ull) << 8)  |
           ((v & 0x0000000000FF0000ull) << 24) |
           ((v & 0x000000000000FF00ull) << 40) |
           ((v & 0x00000000000000FFull) << 56);
}

} // namespace

MemoryBus::MemoryBus(uint64_t base_addr, size_t size_bytes)
    : base_addr_(base_addr),
      heap_cursor_(base_addr + (size_bytes / 2)),
      ram_(size_bytes, 0) {}

uint64_t MemoryBus::alloc_region(uint64_t bytes, uint64_t align) {
    if (align == 0) align = 1;
    const uint64_t aligned = (heap_cursor_ + align - 1) & ~(align - 1);
    const uint64_t end_addr = base_addr_ + ram_.size();
    if (bytes == 0 || aligned + bytes > end_addr) {
        return 0;
    }
    heap_cursor_ = aligned + bytes;
    return aligned;
}

bool MemoryBus::free_region(uint64_t vaddr) {
    return vaddr >= base_addr_ + (ram_.size() / 2) && vaddr < base_addr_ + ram_.size();
}

bool MemoryBus::write_raw(uint64_t vaddr, const void* src, size_t len) {
    if (vaddr < base_addr_) return false;
    const uint64_t off = vaddr - base_addr_;
    if (off + len > ram_.size()) return false;
    std::memcpy(ram_.data() + off, src, len);
    return true;
}

bool MemoryBus::read_raw(uint64_t vaddr, void* dst, size_t len) const {
    if (vaddr < base_addr_) return false;
    const uint64_t off = vaddr - base_addr_;
    if (off + len > ram_.size()) return false;
    std::memcpy(dst, ram_.data() + off, len);
    return true;
}

uint8_t MemoryBus::read8(uint64_t vaddr) const {
    uint8_t v = 0;
    read_raw(vaddr, &v, sizeof(v));
    return v;
}

uint16_t MemoryBus::read16(uint64_t vaddr) const {
    uint16_t v = 0;
    read_raw(vaddr, &v, sizeof(v));
    return bswap16(v);
}

uint32_t MemoryBus::read32(uint64_t vaddr) const {
    uint32_t v = 0;
    read_raw(vaddr, &v, sizeof(v));
    return bswap32(v);
}

uint64_t MemoryBus::read64(uint64_t vaddr) const {
    uint64_t v = 0;
    read_raw(vaddr, &v, sizeof(v));
    return bswap64(v);
}

float MemoryBus::read_f32(uint64_t vaddr) const {
    const uint32_t bits = read32(vaddr);
    float f = 0.0f;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

double MemoryBus::read_f64(uint64_t vaddr) const {
    const uint64_t bits = read64(vaddr);
    double d = 0.0;
    std::memcpy(&d, &bits, sizeof(d));
    return d;
}

Vector128 MemoryBus::read_v128(uint64_t vaddr) const {
    Vector128 v;
    const uint64_t aligned = vaddr & ~0xFULL;
    v.u32[0] = read32(aligned + 0);
    v.u32[1] = read32(aligned + 4);
    v.u32[2] = read32(aligned + 8);
    v.u32[3] = read32(aligned + 12);
    return v;
}

void MemoryBus::write8(uint64_t vaddr, uint8_t val) {
    write_raw(vaddr, &val, sizeof(val));
}

void MemoryBus::write16(uint64_t vaddr, uint16_t val) {
    const uint16_t be = bswap16(val);
    write_raw(vaddr, &be, sizeof(be));
}

void MemoryBus::write32(uint64_t vaddr, uint32_t val) {
    const uint32_t be = bswap32(val);
    write_raw(vaddr, &be, sizeof(be));
}

void MemoryBus::write64(uint64_t vaddr, uint64_t val) {
    const uint64_t be = bswap64(val);
    write_raw(vaddr, &be, sizeof(be));
}

void MemoryBus::write_f32(uint64_t vaddr, float val) {
    uint32_t bits = 0;
    std::memcpy(&bits, &val, sizeof(bits));
    write32(vaddr, bits);
}

void MemoryBus::write_f64(uint64_t vaddr, double val) {
    uint64_t bits = 0;
    std::memcpy(&bits, &val, sizeof(bits));
    write64(vaddr, bits);
}

void MemoryBus::write_v128(uint64_t vaddr, const Vector128& val) {
    const uint64_t aligned = vaddr & ~0xFULL;
    write32(aligned + 0, val.u32[0]);
    write32(aligned + 4, val.u32[1]);
    write32(aligned + 8, val.u32[2]);
    write32(aligned + 12, val.u32[3]);
}

void set_call_dispatcher(CallDispatcher dispatcher) {
    g_dispatcher = std::move(dispatcher);
}

} // namespace ps3rt

void ps3rt_call(ps3rt::PpuContext& ctx, ps3rt::MemoryBus& mem, uint64_t target) {
    if (ps3rt::g_dispatcher) {
        ps3rt::g_dispatcher(ctx, mem, target);
    }
}

void ps3rt_unimplemented(uint64_t addr, uint32_t raw_insn) {
    std::cerr << "[ps3rt] Unimplemented instruction at 0x" << std::hex << addr
              << ": 0x" << raw_insn << std::dec << "\n";
}
