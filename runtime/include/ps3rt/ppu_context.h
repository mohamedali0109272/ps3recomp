#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

namespace ps3rt {

struct alignas(16) Vector128 {
    union {
        uint64_t u64[2];
        uint32_t u32[4];
        int32_t s32[4];
        float f32[4];
        uint8_t u8[16];
    };

    Vector128() : u64{0, 0} {}
};

// AltiVec/VMX -> ARM NEON (with portable scalar fallback on non-ARM hosts)
inline Vector128 vec_add_f32(const Vector128& a, const Vector128& b) {
    Vector128 r;
#ifdef __ARM_NEON
    vst1q_f32(r.f32, vaddq_f32(vld1q_f32(a.f32), vld1q_f32(b.f32)));
#else
    for (int i = 0; i < 4; ++i) r.f32[i] = a.f32[i] + b.f32[i];
#endif
    return r;
}

inline Vector128 vec_sub_f32(const Vector128& a, const Vector128& b) {
    Vector128 r;
#ifdef __ARM_NEON
    vst1q_f32(r.f32, vsubq_f32(vld1q_f32(a.f32), vld1q_f32(b.f32)));
#else
    for (int i = 0; i < 4; ++i) r.f32[i] = a.f32[i] - b.f32[i];
#endif
    return r;
}

inline Vector128 vec_madd_f32(const Vector128& a, const Vector128& c, const Vector128& b) {
    Vector128 r;
#ifdef __ARM_NEON
    vst1q_f32(r.f32, vmlaq_f32(vld1q_f32(b.f32), vld1q_f32(a.f32), vld1q_f32(c.f32)));
#else
    for (int i = 0; i < 4; ++i) r.f32[i] = a.f32[i] * c.f32[i] + b.f32[i];
#endif
    return r;
}

inline Vector128 vec_and(const Vector128& a, const Vector128& b) {
    Vector128 r;
#ifdef __ARM_NEON
    vst1q_u32(r.u32, vandq_u32(vld1q_u32(a.u32), vld1q_u32(b.u32)));
#else
    for (int i = 0; i < 4; ++i) r.u32[i] = a.u32[i] & b.u32[i];
#endif
    return r;
}

inline Vector128 vec_or(const Vector128& a, const Vector128& b) {
    Vector128 r;
#ifdef __ARM_NEON
    vst1q_u32(r.u32, vorrq_u32(vld1q_u32(a.u32), vld1q_u32(b.u32)));
#else
    for (int i = 0; i < 4; ++i) r.u32[i] = a.u32[i] | b.u32[i];
#endif
    return r;
}

inline Vector128 vec_xor(const Vector128& a, const Vector128& b) {
    Vector128 r;
#ifdef __ARM_NEON
    vst1q_u32(r.u32, veorq_u32(vld1q_u32(a.u32), vld1q_u32(b.u32)));
#else
    for (int i = 0; i < 4; ++i) r.u32[i] = a.u32[i] ^ b.u32[i];
#endif
    return r;
}

inline Vector128 vec_splat_s32(int32_t imm) {
    Vector128 r;
#ifdef __ARM_NEON
    vst1q_s32(r.s32, vdupq_n_s32(imm));
#else
    for (int i = 0; i < 4; ++i) r.s32[i] = imm;
#endif
    return r;
}

struct PpuContext {
    std::array<uint64_t, 32> gpr{};
    std::array<double, 32> fpr{};
    std::array<Vector128, 32> vr{};
    uint64_t lr = 0;
    uint64_t ctr = 0;
    uint32_t cr = 0;
    uint64_t xer = 0;
    bool exit_requested = false;
    int32_t exit_code = 0;

    void cmp_signed(uint8_t crf, int32_t a, int32_t b) {
        uint32_t bits = 0;
        if (a < b) bits = 0x8u;       // LT
        else if (a > b) bits = 0x4u;  // GT
        else bits = 0x2u;             // EQ
        const uint32_t shift = (7u - (crf & 7u)) * 4u;
        cr = (cr & ~(0xFu << shift)) | (bits << shift);
    }

    void cmp_unsigned(uint8_t crf, uint32_t a, uint32_t b) {
        uint32_t bits = 0;
        if (a < b) bits = 0x8u;
        else if (a > b) bits = 0x4u;
        else bits = 0x2u;
        const uint32_t shift = (7u - (crf & 7u)) * 4u;
        cr = (cr & ~(0xFu << shift)) | (bits << shift);
    }

    void cmp_float(uint8_t crf, double a, double b) {
        uint32_t bits = 0;
        if (a < b) bits = 0x8u;
        else if (a > b) bits = 0x4u;
        else if (a == b) bits = 0x2u;
        else bits = 0x1u; // Unordered (NaN)
        const uint32_t shift = (7u - (crf & 7u)) * 4u;
        cr = (cr & ~(0xFu << shift)) | (bits << shift);
    }

    void update_cr0(int64_t val) {
        uint32_t bits = 0;
        if (val < 0) bits = 0x8u;
        else if (val > 0) bits = 0x4u;
        else bits = 0x2u;
        cr = (cr & 0x0FFFFFFFu) | (bits << 28);
    }

    bool eval_bc(uint8_t bo, uint8_t bi) {
        bool ctr_ok = true;
        if ((bo & 0x04u) == 0) {
            ctr -= 1;
            const bool ctr_zero = (ctr == 0);
            ctr_ok = ((bo & 0x02u) != 0) ? ctr_zero : !ctr_zero;
        }
        bool cond_ok = true;
        if ((bo & 0x10u) == 0) {
            const bool bit_set = ((cr >> (31u - (bi & 31u))) & 1u) != 0;
            cond_ok = ((bo & 0x08u) != 0) ? bit_set : !bit_set;
        }
        return ctr_ok && cond_ok;
    }
};

// Big-endian virtual memory bus for recompiled PS3 code.
class MemoryBus {
public:
    explicit MemoryBus(uint64_t base_addr = 0x00010000ULL, size_t size_bytes = 64 * 1024 * 1024);

    bool write_raw(uint64_t vaddr, const void* src, size_t len);
    bool read_raw(uint64_t vaddr, void* dst, size_t len) const;

    uint8_t read8(uint64_t vaddr) const;
    uint16_t read16(uint64_t vaddr) const;
    uint32_t read32(uint64_t vaddr) const;
    uint64_t read64(uint64_t vaddr) const;
    float read_f32(uint64_t vaddr) const;
    double read_f64(uint64_t vaddr) const;
    Vector128 read_v128(uint64_t vaddr) const;

    void write8(uint64_t vaddr, uint8_t val);
    void write16(uint64_t vaddr, uint16_t val);
    void write32(uint64_t vaddr, uint32_t val);
    void write64(uint64_t vaddr, uint64_t val);
    void write_f32(uint64_t vaddr, float val);
    void write_f64(uint64_t vaddr, double val);
    void write_v128(uint64_t vaddr, const Vector128& val);

    uint64_t base_address() const { return base_addr_; }
    size_t size() const { return ram_.size(); }

    // Simple bump allocator from the upper half of guest RAM for LV2 sys_memory_allocate.
    uint64_t alloc_region(uint64_t bytes, uint64_t align = 0x1000);
    bool free_region(uint64_t vaddr);

private:
    uint64_t base_addr_;
    uint64_t heap_cursor_;
    std::vector<uint8_t> ram_;
};

using CallDispatcher = std::function<void(PpuContext&, MemoryBus&, uint64_t)>;

void set_call_dispatcher(CallDispatcher dispatcher);

} // namespace ps3rt

void ps3rt_call(ps3rt::PpuContext& ctx, ps3rt::MemoryBus& mem, uint64_t target);
void ps3rt_unimplemented(uint64_t addr, uint32_t raw_insn);
