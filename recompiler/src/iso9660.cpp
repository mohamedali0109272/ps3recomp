#include "ps3recomp/iso9660.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

namespace ps3recomp {

namespace {

uint32_t read_le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

std::string to_lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string strip_iso_version(std::string name) {
    const size_t semi = name.find(';');
    if (semi != std::string::npos) {
        name.resize(semi);
    }
    while (!name.empty() && name.back() == '.') {
        name.pop_back();
    }
    return name;
}

} // namespace

bool Iso9660Reader::open_file(const std::string& path, std::string& err) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        err = "Failed to open ISO file: " + path;
        return false;
    }
    const std::streamsize size = ifs.tellg();
    if (size < static_cast<std::streamsize>(17 * SECTOR_SIZE)) {
        err = "File too small to be a valid ISO 9660 image";
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (!ifs.read(reinterpret_cast<char*>(data.data()), size)) {
        err = "Failed to read ISO file: " + path;
        return false;
    }
    return open_bytes(std::move(data), err);
}

bool Iso9660Reader::open_bytes(std::vector<uint8_t> data, std::string& err) {
    image_ = std::move(data);
    entries_.clear();
    return parse_pvd(err);
}

bool Iso9660Reader::parse_pvd(std::string& err) {
    const size_t pvd_off = 16 * SECTOR_SIZE;
    if (pvd_off + SECTOR_SIZE > image_.size()) {
        err = "ISO image truncated before Primary Volume Descriptor";
        return false;
    }

    const uint8_t* pvd = image_.data() + pvd_off;
    if (pvd[0] != 1 || std::memcmp(pvd + 1, "CD001", 5) != 0) {
        err = "Invalid ISO 9660 Primary Volume Descriptor (missing CD001 signature)";
        return false;
    }

    // Root directory record starts at offset 156 in PVD (34 bytes).
    const uint8_t* root = pvd + 156;
    const uint32_t root_lba = read_le32(root + 2);
    const uint32_t root_size = read_le32(root + 10);
    parse_directory(root_lba, root_size, "");
    return true;
}

void Iso9660Reader::parse_directory(uint32_t lba, uint32_t size, const std::string& prefix) {
    const uint64_t base_off = static_cast<uint64_t>(lba) * SECTOR_SIZE;
    if (base_off + size > image_.size()) {
        return;
    }

    uint32_t pos = 0;
    while (pos < size) {
        const uint8_t* rec = image_.data() + base_off + pos;
        const uint8_t rec_len = rec[0];
        if (rec_len == 0) {
            // Advance to next 2048-byte sector boundary
            const uint32_t next_sector = ((pos / SECTOR_SIZE) + 1) * SECTOR_SIZE;
            if (next_sector >= size) break;
            pos = next_sector;
            continue;
        }
        if (pos + rec_len > size || rec_len < 34) {
            break;
        }

        const uint32_t extent_lba = read_le32(rec + 2);
        const uint32_t data_len = read_le32(rec + 10);
        const uint8_t flags = rec[25];
        const uint8_t name_len = rec[32];

        if (33 + name_len <= rec_len && name_len > 0) {
            const uint8_t first_char = rec[33];
            // Skip '.' (0x00) and '..' (0x01) self/parent entries
            if (!(name_len == 1 && (first_char == 0x00 || first_char == 0x01))) {
                std::string name(reinterpret_cast<const char*>(rec + 33), name_len);
                name = strip_iso_version(std::move(name));
                const std::string full_path = prefix + "/" + name;
                const bool is_dir = (flags & 0x02u) != 0;

                entries_.push_back(IsoFileEntry{full_path, extent_lba, data_len, is_dir});
                if (is_dir && extent_lba != lba) {
                    parse_directory(extent_lba, data_len, full_path);
                }
            }
        }
        pos += rec_len;
    }
}

bool Iso9660Reader::read_entry(const std::string& path, std::vector<uint8_t>& out, std::string& err) const {
    const std::string target = to_lower(path);
    for (const auto& entry : entries_) {
        if (!entry.is_dir && to_lower(entry.path) == target) {
            const uint64_t off = static_cast<uint64_t>(entry.extent_lba) * SECTOR_SIZE;
            if (off + entry.size > image_.size()) {
                err = "ISO file entry extends past end of image: " + entry.path;
                return false;
            }
            out.assign(image_.begin() + static_cast<ptrdiff_t>(off),
                       image_.begin() + static_cast<ptrdiff_t>(off + entry.size));
            return true;
        }
    }
    err = "File not found in ISO image: " + path;
    return false;
}

bool Iso9660Reader::find_first_elf(IsoFileEntry& out) const {
    for (const auto& entry : entries_) {
        if (entry.is_dir) continue;
        const std::string lower = to_lower(entry.path);
        if (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".elf") == 0) {
            out = entry;
            return true;
        }
    }
    return false;
}

} // namespace ps3recomp
