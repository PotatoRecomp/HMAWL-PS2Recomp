// disc_extract <disc.chd|iso|cue>                   list every file on the disc
// disc_extract <disc> <path on disc> <output file>  extract one file
// disc_extract <disc> --iso <output.iso>            write a plain 2048-byte-per-sector ISO
//
// build.bat needs the ELF before CMake can configure, and 7-Zip cannot open a CHD.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "elf/iso9660.h"

using ps2::host::Iso9660Reader;
using ps2::host::IsoFileEntry;

static void list(Iso9660Reader& disc, uint32_t lsn, uint32_t size, const std::string& prefix, int depth) {
    std::vector<uint8_t> dir((size + 2047u) & ~2047u);
    if (depth > 16 || !disc.read_sectors(lsn, static_cast<uint32_t>(dir.size() / 2048u), dir.data())) return;
    for (size_t p = 0; p + 34 <= dir.size();) {
        const uint8_t len = dir[p];
        if (len == 0) { p = (p / 2048u + 1u) * 2048u; continue; }
        if (p + len > dir.size() || 33u + dir[p + 32] > len) return;
        uint32_t l, s;
        std::memcpy(&l, &dir[p + 2], 4);
        std::memcpy(&s, &dir[p + 10], 4);
        const std::string name(reinterpret_cast<char*>(&dir[p + 33]), dir[p + 32]);
        if (name.size() > 1 || (name[0] != 0 && name[0] != 1)) {
            const bool is_dir = dir[p + 25] & 2;
            std::printf("%8u %10u %s%s%s\n", l, s, prefix.c_str(), name.c_str(), is_dir ? "/" : "");
            if (is_dir) list(disc, l, s, prefix + name + "/", depth + 1);
        }
        p += len;
    }
}

int main(int argc, char** argv) {
    if (argc != 2 && argc != 4) return std::fprintf(stderr, "disc_extract <disc> [<path>|--iso <output>]\n"), 2;
    Iso9660Reader disc;
    std::string err;
    if (!disc.open(argv[1], err)) return std::fprintf(stderr, "%s\n", err.c_str()), 1;

    uint8_t pvd[2048];
    if (!disc.read_sectors(16, 1, pvd)) return std::fprintf(stderr, "cannot read the volume descriptor\n"), 1;
    uint32_t sectors, root_lsn, root_size;
    std::memcpy(&sectors, pvd + 80, 4);
    std::memcpy(&root_lsn, pvd + 158, 4);
    std::memcpy(&root_size, pvd + 166, 4);
    if (argc == 2) return list(disc, root_lsn, root_size, "", 0), 0;

    std::ofstream out(argv[3], std::ios::binary);
    std::vector<uint8_t> buf(512u * 2048u);
    if (std::strcmp(argv[2], "--iso") == 0) {
        for (uint32_t s = 0; s < sectors;) {
            const uint32_t n = sectors - s < 512u ? sectors - s : 512u;
            if (!disc.read_sectors(s, n, buf.data())) return std::fprintf(stderr, "read error at sector %u\n", s), 1;
            out.write(reinterpret_cast<char*>(buf.data()), n * 2048ll);
            s += n;
        }
    } else {
        const auto file = disc.find_file(argv[2]);
        if (!file) return std::fprintf(stderr, "%s is not on the disc\n", argv[2]), 1;
        for (uint64_t at = 0; at < file->size;) {
            const size_t got = disc.read_file_bytes(*file, at, buf.data(), buf.size());
            if (got == 0) return std::fprintf(stderr, "read error at byte %llu\n", static_cast<unsigned long long>(at)), 1;
            out.write(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(got));
            at += got;
        }
    }
    out.close();
    return out ? 0 : (std::fprintf(stderr, "cannot write %s\n", argv[3]), 1);
}
