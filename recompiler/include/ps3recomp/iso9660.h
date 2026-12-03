#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ps3recomp {

struct IsoFileEntry {
    std::string path;      // Normalized path, e.g. "/HOMEBREW.ELF"
    uint32_t extent_lba = 0;
    uint32_t size = 0;
    bool is_dir = false;
};

// Standard ISO 9660 (ECMA-119) reader for extracting unencrypted homebrew ELFs.
class Iso9660Reader {
public:
    static constexpr uint32_t SECTOR_SIZE = 2048;

    bool open_file(const std::string& path, std::string& err);
    bool open_bytes(std::vector<uint8_t> data, std::string& err);

    const std::vector<IsoFileEntry>& entries() const { return entries_; }
    bool read_entry(const std::string& path, std::vector<uint8_t>& out, std::string& err) const;

    // Finds the first .elf file (case-insensitive) in the ISO image.
    bool find_first_elf(IsoFileEntry& out) const;

private:
    bool parse_pvd(std::string& err);
    void parse_directory(uint32_t lba, uint32_t size, const std::string& prefix);

    std::vector<uint8_t> image_;
    std::vector<IsoFileEntry> entries_;
};

} // namespace ps3recomp
