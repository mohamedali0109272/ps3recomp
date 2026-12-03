#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ps3recomp {

// Big-endian byte-swap helpers for parsing PS3 ELF structures.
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

struct ElfSegment {
    uint32_t type = 0;
    uint32_t flags = 0;
    uint64_t offset = 0;
    uint64_t vaddr = 0;
    uint64_t paddr = 0;
    uint64_t filesz = 0;
    uint64_t memsz = 0;
    uint64_t align = 0;
    std::vector<uint8_t> data;
};

struct ElfSection {
    std::string name;
    uint32_t type = 0;
    uint64_t flags = 0;
    uint64_t addr = 0;
    uint64_t offset = 0;
    uint64_t size = 0;
};

struct PpuFunctionDesc {
    uint64_t entry_addr = 0;
    uint64_t toc_base = 0;
    std::string name;
};

struct Ps3ElfImage {
    uint16_t machine = 0;       // Expected: EM_PPC64 (21)
    uint64_t entry_opd_addr = 0;
    uint64_t resolved_entry = 0;
    uint64_t initial_toc = 0;
    std::vector<ElfSegment> segments;
    std::vector<ElfSection> sections;
    std::vector<PpuFunctionDesc> functions;

    // Reads a 32-bit big-endian word at virtual address.
    bool read_u32(uint64_t vaddr, uint32_t& out) const;
    // Reads a 64-bit big-endian word at virtual address.
    bool read_u64(uint64_t vaddr, uint64_t& out) const;
    // Returns pointer to raw bytes at vaddr if mapped in a PT_LOAD segment.
    const uint8_t* map_vaddr(uint64_t vaddr, size_t len) const;
};

class ElfLoader {
public:
    static bool load_from_file(const std::string& path, Ps3ElfImage& out, std::string& err);
    static bool load_from_bytes(const std::vector<uint8_t>& bytes, Ps3ElfImage& out, std::string& err);
};

} // namespace ps3recomp
