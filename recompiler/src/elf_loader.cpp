#include "ps3recomp/elf_loader.h"

#include <cstring>
#include <fstream>
#include <sstream>

namespace ps3recomp {

namespace {

constexpr uint8_t ELFCLASS64 = 2;
constexpr uint8_t ELFDATA2MSB = 2;
constexpr uint16_t EM_PPC64 = 21;
constexpr uint32_t PT_LOAD = 1;

#pragma pack(push, 1)
struct RawElf64Ehdr {
    uint8_t e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
};

struct RawElf64Phdr {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
};

struct RawElf64Shdr {
    uint32_t sh_name;
    uint32_t sh_type;
    uint64_t sh_flags;
    uint64_t sh_addr;
    uint64_t sh_offset;
    uint64_t sh_size;
    uint32_t sh_link;
    uint32_t sh_info;
    uint64_t sh_addralign;
    uint64_t sh_entsize;
};
#pragma pack(pop)

template <typename T>
bool read_struct(const std::vector<uint8_t>& bytes, size_t offset, T& out) {
    if (offset + sizeof(T) > bytes.size()) {
        return false;
    }
    std::memcpy(&out, bytes.data() + offset, sizeof(T));
    return true;
}

} // namespace

const uint8_t* Ps3ElfImage::map_vaddr(uint64_t vaddr, size_t len) const {
    for (const auto& seg : segments) {
        if (seg.type != PT_LOAD) {
            continue;
        }
        if (vaddr >= seg.vaddr && (vaddr - seg.vaddr) + len <= seg.data.size()) {
            return seg.data.data() + (vaddr - seg.vaddr);
        }
    }
    return nullptr;
}

bool Ps3ElfImage::read_u32(uint64_t vaddr, uint32_t& out) const {
    const uint8_t* ptr = map_vaddr(vaddr, sizeof(uint32_t));
    if (!ptr) {
        return false;
    }
    uint32_t raw = 0;
    std::memcpy(&raw, ptr, sizeof(uint32_t));
    out = bswap32(raw);
    return true;
}

bool Ps3ElfImage::read_u64(uint64_t vaddr, uint64_t& out) const {
    const uint8_t* ptr = map_vaddr(vaddr, sizeof(uint64_t));
    if (!ptr) {
        return false;
    }
    uint64_t raw = 0;
    std::memcpy(&raw, ptr, sizeof(uint64_t));
    out = bswap64(raw);
    return true;
}

bool ElfLoader::load_from_file(const std::string& path, Ps3ElfImage& out, std::string& err) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        err = "Failed to open ELF file: " + path;
        return false;
    }
    const std::streamsize size = ifs.tellg();
    if (size < 0) {
        err = "Failed to determine ELF file size: " + path;
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (size > 0 && !ifs.read(reinterpret_cast<char*>(bytes.data()), size)) {
        err = "Failed to read ELF file: " + path;
        return false;
    }
    return load_from_bytes(bytes, out, err);
}

bool ElfLoader::load_from_bytes(const std::vector<uint8_t>& bytes, Ps3ElfImage& out, std::string& err) {
    out = Ps3ElfImage{};

    RawElf64Ehdr ehdr{};
    if (!read_struct(bytes, 0, ehdr)) {
        err = "File too small for ELF64 header";
        return false;
    }

    if (ehdr.e_ident[0] != 0x7F || ehdr.e_ident[1] != 'E' ||
        ehdr.e_ident[2] != 'L' || ehdr.e_ident[3] != 'F') {
        err = "Invalid ELF magic (expected unencrypted ELF; SELF/SPRX containers are not supported)";
        return false;
    }

    if (ehdr.e_ident[4] != ELFCLASS64) {
        err = "Unsupported ELF class (expected 64-bit ELFCLASS64)";
        return false;
    }
    if (ehdr.e_ident[5] != ELFDATA2MSB) {
        err = "Unsupported ELF endianness (expected Big-Endian ELFDATA2MSB)";
        return false;
    }

    const uint16_t machine = bswap16(ehdr.e_machine);
    if (machine != EM_PPC64) {
        err = "Unsupported ELF machine (expected EM_PPC64 = 21)";
        return false;
    }

    out.machine = machine;
    out.entry_opd_addr = bswap64(ehdr.e_entry);

    const uint64_t phoff = bswap64(ehdr.e_phoff);
    const uint16_t phentsize = bswap16(ehdr.e_phentsize);
    const uint16_t phnum = bswap16(ehdr.e_phnum);

    for (uint16_t i = 0; i < phnum; ++i) {
        RawElf64Phdr ph{};
        const size_t off = static_cast<size_t>(phoff) + static_cast<size_t>(i) * phentsize;
        if (!read_struct(bytes, off, ph)) {
            err = "Truncated program header table";
            return false;
        }
        ElfSegment seg;
        seg.type = bswap32(ph.p_type);
        seg.flags = bswap32(ph.p_flags);
        seg.offset = bswap64(ph.p_offset);
        seg.vaddr = bswap64(ph.p_vaddr);
        seg.paddr = bswap64(ph.p_paddr);
        seg.filesz = bswap64(ph.p_filesz);
        seg.memsz = bswap64(ph.p_memsz);
        seg.align = bswap64(ph.p_align);

        if (seg.type == PT_LOAD && seg.memsz > 0) {
            if (seg.offset + seg.filesz > bytes.size()) {
                err = "Segment extends past end of file";
                return false;
            }
            seg.data.assign(static_cast<size_t>(seg.memsz), 0);
            if (seg.filesz > 0) {
                std::memcpy(seg.data.data(), bytes.data() + seg.offset, static_cast<size_t>(seg.filesz));
            }
        }
        out.segments.push_back(std::move(seg));
    }

    const uint64_t shoff = bswap64(ehdr.e_shoff);
    const uint16_t shentsize = bswap16(ehdr.e_shentsize);
    const uint16_t shnum = bswap16(ehdr.e_shnum);
    const uint16_t shstrndx = bswap16(ehdr.e_shstrndx);

    std::vector<RawElf64Shdr> raw_shdrs;
    raw_shdrs.reserve(shnum);
    for (uint16_t i = 0; i < shnum; ++i) {
        RawElf64Shdr sh{};
        const size_t off = static_cast<size_t>(shoff) + static_cast<size_t>(i) * shentsize;
        if (!read_struct(bytes, off, sh)) {
            err = "Truncated section header table";
            return false;
        }
        raw_shdrs.push_back(sh);
    }

    std::string shstrtab;
    if (shstrndx < raw_shdrs.size()) {
        const uint64_t str_off = bswap64(raw_shdrs[shstrndx].sh_offset);
        const uint64_t str_sz = bswap64(raw_shdrs[shstrndx].sh_size);
        if (str_off + str_sz <= bytes.size()) {
            shstrtab.assign(reinterpret_cast<const char*>(bytes.data() + str_off),
                            static_cast<size_t>(str_sz));
        }
    }

    for (const auto& sh : raw_shdrs) {
        ElfSection sec;
        const uint32_t name_off = bswap32(sh.sh_name);
        if (name_off < shstrtab.size()) {
            sec.name = std::string(shstrtab.c_str() + name_off);
        }
        sec.type = bswap32(sh.sh_type);
        sec.flags = bswap64(sh.sh_flags);
        sec.addr = bswap64(sh.sh_addr);
        sec.offset = bswap64(sh.sh_offset);
        sec.size = bswap64(sh.sh_size);
        out.sections.push_back(std::move(sec));
    }

    // Resolve entry point via OPD if e_entry points inside a mapped .opd descriptor,
    // otherwise treat e_entry as a direct code address.
    uint64_t opd_entry = 0;
    uint64_t opd_toc = 0;
    bool has_opd_section = false;
    for (const auto& sec : out.sections) {
        if (sec.name == ".opd" && sec.size >= 16) {
            has_opd_section = true;
            const size_t count = static_cast<size_t>(sec.size / 16);
            for (size_t i = 0; i < count; ++i) {
                const uint64_t desc_addr = sec.addr + i * 16;
                uint64_t fn = 0;
                uint64_t toc = 0;
                if (out.read_u64(desc_addr, fn) && out.read_u64(desc_addr + 8, toc)) {
                    PpuFunctionDesc desc;
                    desc.entry_addr = fn;
                    desc.toc_base = toc;
                    std::ostringstream oss;
                    oss << "sub_" << std::hex << fn;
                    desc.name = oss.str();
                    out.functions.push_back(std::move(desc));
                }
            }
        }
    }

    if (has_opd_section && out.read_u64(out.entry_opd_addr, opd_entry) &&
        out.read_u64(out.entry_opd_addr + 8, opd_toc)) {
        out.resolved_entry = opd_entry;
        out.initial_toc = opd_toc;
    } else {
        out.resolved_entry = out.entry_opd_addr;
        out.initial_toc = 0;
        if (out.resolved_entry != 0) {
            PpuFunctionDesc desc;
            desc.entry_addr = out.resolved_entry;
            desc.toc_base = 0;
            desc.name = "entry_main";
            out.functions.push_back(std::move(desc));
        }
    }

    return true;
}

} // namespace ps3recomp
