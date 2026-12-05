// shield_scan: summarises a PS2 game executable (ELF) and finds widescreen candidates.
//
//   shield_scan <SLUS_210.40> [output_dir]
//
// Prints a pasteable summary, and when output_dir is given also writes:
//   summary.txt                      the same summary
//   widescreen_candidates.ini        data patches for runtime_patches.ini (applied at start-up)
//   widescreen_candidates.toml       code patches for config/shield_patches.toml (need a recompile)
//
// Reads only the file you point it at. Nothing is sent anywhere.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    struct Segment
    {
        uint32_t type, offset, vaddr, filesz, memsz, flags;
    };

    struct Section
    {
        std::string name;
        uint32_t type, flags, addr, offset, size;
    };

    struct Elf
    {
        std::vector<uint8_t> bytes;
        uint32_t entry = 0;
        uint16_t machine = 0;
        uint32_t eflags = 0;
        std::vector<Segment> segments;
        std::vector<Section> sections;
    };

    constexpr uint32_t PT_LOAD = 1;
    constexpr uint32_t PF_X = 1;
    constexpr uint32_t SHT_SYMTAB = 2;
    constexpr uint32_t SHF_EXECINSTR = 4;

    uint16_t rd16(const std::vector<uint8_t> &b, size_t o)
    {
        return static_cast<uint16_t>(b[o] | (b[o + 1] << 8));
    }

    uint32_t rd32(const std::vector<uint8_t> &b, size_t o)
    {
        return static_cast<uint32_t>(b[o]) | (static_cast<uint32_t>(b[o + 1]) << 8) |
               (static_cast<uint32_t>(b[o + 2]) << 16) | (static_cast<uint32_t>(b[o + 3]) << 24);
    }

    std::string hex32(uint32_t v)
    {
        std::ostringstream s;
        s << "0x" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << v;
        return s.str();
    }

    uint32_t crc32(const std::vector<uint8_t> &data)
    {
        static std::array<uint32_t, 256> table = []
        {
            std::array<uint32_t, 256> t{};
            for (uint32_t i = 0; i < 256; ++i)
            {
                uint32_t c = i;
                for (int k = 0; k < 8; ++k)
                    c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                t[i] = c;
            }
            return t;
        }();
        uint32_t c = 0xFFFFFFFFu;
        for (uint8_t byte : data)
            c = table[(c ^ byte) & 0xFF] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    }

    float asFloat(uint32_t bits)
    {
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }

    uint32_t asBits(float f)
    {
        uint32_t u;
        std::memcpy(&u, &f, 4);
        return u;
    }

    bool parseElf(const std::string &path, Elf &elf, std::string &error)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
        {
            error = "cannot open " + path;
            return false;
        }
        elf.bytes.assign(std::istreambuf_iterator<char>(in), {});
        const auto &b = elf.bytes;
        if (b.size() < 52 || b[0] != 0x7F || b[1] != 'E' || b[2] != 'L' || b[3] != 'F')
        {
            error = "not an ELF file";
            return false;
        }
        if (b[4] != 1 || b[5] != 1)
        {
            error = "expected a 32-bit little-endian ELF (PS2 EE)";
            return false;
        }

        elf.machine = rd16(b, 18);
        elf.entry = rd32(b, 24);
        const uint32_t phoff = rd32(b, 28);
        const uint32_t shoff = rd32(b, 32);
        elf.eflags = rd32(b, 36);
        const uint16_t phentsize = rd16(b, 42);
        const uint16_t phnum = rd16(b, 44);
        const uint16_t shentsize = rd16(b, 46);
        const uint16_t shnum = rd16(b, 48);
        const uint16_t shstrndx = rd16(b, 50);

        for (uint16_t i = 0; i < phnum; ++i)
        {
            const size_t o = static_cast<size_t>(phoff) + static_cast<size_t>(i) * phentsize;
            if (o + 32 > b.size())
                break;
            elf.segments.push_back({rd32(b, o), rd32(b, o + 4), rd32(b, o + 8),
                                    rd32(b, o + 16), rd32(b, o + 20), rd32(b, o + 24)});
        }

        if (shoff != 0 && shnum != 0 && shentsize >= 40)
        {
            std::vector<std::array<uint32_t, 6>> raw;
            for (uint16_t i = 0; i < shnum; ++i)
            {
                const size_t o = static_cast<size_t>(shoff) + static_cast<size_t>(i) * shentsize;
                if (o + 40 > b.size())
                    break;
                raw.push_back({rd32(b, o), rd32(b, o + 4), rd32(b, o + 8), rd32(b, o + 12),
                               rd32(b, o + 16), rd32(b, o + 20)});
            }
            uint32_t strOff = 0;
            uint32_t strSize = 0;
            if (shstrndx < raw.size())
            {
                strOff = raw[shstrndx][4];
                strSize = raw[shstrndx][5];
            }
            for (const auto &r : raw)
            {
                Section s;
                if (strSize && r[0] < strSize && static_cast<size_t>(strOff) + r[0] < b.size())
                {
                    const char *p = reinterpret_cast<const char *>(&b[strOff + r[0]]);
                    s.name.assign(p, strnlen(p, b.size() - (strOff + r[0])));
                }
                s.type = r[1];
                s.flags = r[2];
                s.addr = r[3];
                s.offset = r[4];
                s.size = r[5];
                elf.sections.push_back(s);
            }
        }
        return true;
    }

    // File offset -> guest address, using the loadable segments.
    bool offsetToVaddr(const Elf &elf, size_t off, uint32_t &vaddr, bool &executable)
    {
        for (const auto &seg : elf.segments)
        {
            if (seg.type != PT_LOAD)
                continue;
            if (off >= seg.offset && off < static_cast<size_t>(seg.offset) + seg.filesz)
            {
                vaddr = seg.vaddr + static_cast<uint32_t>(off - seg.offset);
                executable = (seg.flags & PF_X) != 0;
                return true;
            }
        }
        return false;
    }

    std::string sectionFor(const Elf &elf, uint32_t vaddr, bool &isCode)
    {
        for (const auto &s : elf.sections)
        {
            if (s.addr != 0 && s.size != 0 && vaddr >= s.addr && vaddr < s.addr + s.size)
            {
                isCode = (s.flags & SHF_EXECINSTR) != 0;
                return s.name.empty() ? "?" : s.name;
            }
        }
        return "";
    }

    struct AspectConstant
    {
        uint32_t bits;
        const char *meaning;
    };

    // Values a 4:3 game commonly uses for its projection or viewport.
    const std::vector<AspectConstant> kAspectConstants = {
        {0x3FAAAAABu, "4/3 (1.3333) aspect"},
        {0x3FAAAAAAu, "4/3 (1.3333) aspect, rounded down"},
        {0x3F400000u, "3/4 (0.75) inverse aspect"},
        {0x3FB6DB6Eu, "640/448 (1.4286) framebuffer ratio"},
        {0x3FB6DB6Du, "640/448 (1.4286) framebuffer ratio, rounded down"},
        {0x3F333333u, "448/640 (0.7) inverse framebuffer ratio"},
        {0x3F924925u, "512/448 (1.1429) PAL/NTSC height ratio"},
        {0x3F924924u, "512/448 (1.1429) PAL/NTSC height ratio, rounded down"},
    };

    // 4:3 -> 16:9 means horizontal values grow by 4/3, inverse values shrink by 3/4.
    uint32_t widescreenValue(uint32_t bits)
    {
        const float v = asFloat(bits);
        const float scaled = (v >= 1.0f) ? v * (4.0f / 3.0f) : v * (3.0f / 4.0f);
        return asBits(scaled);
    }

    struct DataHit
    {
        uint32_t vaddr;
        uint32_t bits;
        std::string section;
        bool inCode;
    };

    struct CodeHit
    {
        uint32_t luiAddr;
        uint32_t luiWord;
        uint32_t loAddr;  // 0 if the low half is zero (lui only)
        uint32_t loWord;
        uint32_t value;
        int reg;
    };

    std::vector<DataHit> findDataHits(const Elf &elf)
    {
        std::vector<DataHit> hits;
        const auto &b = elf.bytes;
        for (size_t off = 0; off + 4 <= b.size(); off += 4)
        {
            const uint32_t w = rd32(b, off);
            bool known = false;
            for (const auto &c : kAspectConstants)
                known |= (c.bits == w);
            if (!known)
                continue;
            uint32_t vaddr = 0;
            bool exec = false;
            if (!offsetToVaddr(elf, off, vaddr, exec))
                continue;
            bool sectionCode = exec;
            std::string sec = sectionFor(elf, vaddr, sectionCode);
            hits.push_back({vaddr, w, sec, elf.sections.empty() ? exec : sectionCode});
        }
        return hits;
    }

    // lui rt, hi  followed within 6 instructions by  ori/addiu rt, rt, lo
    std::vector<CodeHit> findCodeHits(const Elf &elf)
    {
        std::set<uint16_t> highs;
        for (const auto &c : kAspectConstants)
        {
            highs.insert(static_cast<uint16_t>(c.bits >> 16));
            if (c.bits & 0x8000u) // built with addiu, whose negative low half borrows one
                highs.insert(static_cast<uint16_t>((c.bits >> 16) + 1));
        }

        std::vector<CodeHit> hits;
        const auto &b = elf.bytes;
        for (const auto &seg : elf.segments)
        {
            if (seg.type != PT_LOAD || !(seg.flags & PF_X))
                continue;
            const size_t begin = seg.offset;
            const size_t end = std::min(b.size(), static_cast<size_t>(seg.offset) + seg.filesz);
            for (size_t off = begin; off + 4 <= end; off += 4)
            {
                const uint32_t w = rd32(b, off);
                if ((w & 0xFFE00000u) != 0x3C000000u) // lui with rs == 0
                    continue;
                const uint16_t hi = static_cast<uint16_t>(w & 0xFFFF);
                if (!highs.count(hi))
                    continue;
                const int rt = static_cast<int>((w >> 16) & 31);
                const uint32_t luiAddr = seg.vaddr + static_cast<uint32_t>(off - seg.offset);

                CodeHit hit{luiAddr, w, 0, 0, static_cast<uint32_t>(hi) << 16, rt};
                for (size_t k = 1; k <= 6 && off + 4 * k + 4 <= end; ++k)
                {
                    const uint32_t n = rd32(b, off + 4 * k);
                    const uint32_t op = n >> 26;
                    const int nrs = static_cast<int>((n >> 21) & 31);
                    const int nrt = static_cast<int>((n >> 16) & 31);
                    if ((op == 0x0D /*ori*/ || op == 0x09 /*addiu*/) && nrs == rt && nrt == rt)
                    {
                        const uint16_t lo = static_cast<uint16_t>(n & 0xFFFF);
                        uint32_t value = (static_cast<uint32_t>(hi) << 16);
                        value = (op == 0x0D) ? (value | lo) : value + static_cast<uint32_t>(static_cast<int16_t>(lo));
                        hit.loAddr = luiAddr + static_cast<uint32_t>(4 * k);
                        hit.loWord = n;
                        hit.value = value;
                        break;
                    }
                    // Stop if something else overwrites the register first.
                    const bool writesRt = (op == 0x0F && nrt == rt) ||
                                          ((op >= 0x08 && op <= 0x0E) && nrt == rt) ||
                                          (op == 0x00 && static_cast<int>((n >> 11) & 31) == rt && n != 0);
                    if (writesRt)
                        break;
                }

                bool known = false;
                for (const auto &c : kAspectConstants)
                    known |= (c.bits == hit.value);
                if (known)
                    hits.push_back(hit);
            }
        }
        return hits;
    }

    std::string meaningOf(uint32_t bits)
    {
        for (const auto &c : kAspectConstants)
        {
            if (c.bits == bits)
                return c.meaning;
        }
        return "";
    }

    std::vector<std::string> findModuleStrings(const Elf &elf)
    {
        std::set<std::string> found;
        const auto &b = elf.bytes;
        std::string cur;
        auto flush = [&]
        {
            if (cur.size() >= 5)
            {
                std::string upper = cur;
                std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);
                if (upper.find(".IRX") != std::string::npos || upper.find(".ELF") != std::string::npos ||
                    upper.find(".BIN") != std::string::npos || upper.find("CDROM0:") != std::string::npos ||
                    upper.find("HOST0:") != std::string::npos)
                    found.insert(cur);
            }
            cur.clear();
        };
        for (uint8_t c : b)
        {
            if (c >= 0x20 && c < 0x7F)
                cur.push_back(static_cast<char>(c));
            else
                flush();
        }
        flush();
        return {found.begin(), found.end()};
    }

    std::string segFlags(uint32_t f)
    {
        std::string s;
        s += (f & 4) ? 'R' : '-';
        s += (f & 2) ? 'W' : '-';
        s += (f & 1) ? 'X' : '-';
        return s;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: shield_scan <SLUS_210.40> [output_dir]\n";
        return 2;
    }

    Elf elf;
    std::string error;
    if (!parseElf(argv[1], elf, error))
    {
        std::cerr << "shield_scan: " << error << "\n";
        return 1;
    }

    std::ostringstream out;
    out << "=== shield_scan summary ===\n";
    out << "file: " << std::filesystem::path(argv[1]).filename().string() << "\n";
    out << "size: " << elf.bytes.size() << " bytes\n";
    out << "crc32: " << hex32(crc32(elf.bytes)) << "\n";
    out << "machine: " << elf.machine << (elf.machine == 8 ? " (MIPS)" : " (unexpected, PS2 is MIPS = 8)") << "\n";
    out << "entry: " << hex32(elf.entry) << "\n";
    out << "e_flags: " << hex32(elf.eflags) << "\n\n";

    out << "program headers:\n";
    for (const auto &s : elf.segments)
    {
        out << "  type=" << s.type << " vaddr=" << hex32(s.vaddr) << " offset=" << hex32(s.offset)
            << " filesz=" << hex32(s.filesz) << " memsz=" << hex32(s.memsz) << " " << segFlags(s.flags) << "\n";
    }

    bool hasSymtab = false;
    out << "\nsections (" << elf.sections.size() << "):\n";
    for (const auto &s : elf.sections)
    {
        if (s.name.empty() && s.size == 0)
            continue;
        if (s.type == SHT_SYMTAB)
            hasSymtab = true;
        out << "  " << std::left << std::setw(14) << (s.name.empty() ? "?" : s.name) << std::right
            << " addr=" << hex32(s.addr) << " size=" << hex32(s.size)
            << ((s.flags & SHF_EXECINSTR) ? " code" : "") << "\n";
    }
    out << "symbols: " << (hasSymtab ? "present (ps2_analyzer can name functions)" : "stripped (use the Ghidra export route)") << "\n";

    const auto modules = findModuleStrings(elf);
    out << "\nmodule / file references (" << modules.size() << "):\n";
    for (const auto &m : modules)
        out << "  " << m << "\n";

    const auto dataHits = findDataHits(elf);
    const auto codeHits = findCodeHits(elf);

    out << "\naspect-ratio constants stored as data (" << dataHits.size() << "):\n";
    for (const auto &h : dataHits)
    {
        out << "  " << hex32(h.vaddr) << "  " << hex32(h.bits) << "  " << meaningOf(h.bits)
            << (h.section.empty() ? "" : "  [" + h.section + "]") << (h.inCode ? "  (inside code)" : "") << "\n";
    }

    out << "\naspect-ratio constants built in code (" << codeHits.size() << "):\n";
    for (const auto &h : codeHits)
    {
        out << "  " << hex32(h.luiAddr) << "  " << hex32(h.value) << "  " << meaningOf(h.value)
            << "  reg=$" << h.reg << (h.loAddr ? "" : "  (lui only)") << "\n";
    }
    out << "\n";

    std::cout << out.str();

    if (argc >= 3)
    {
        const std::filesystem::path dir = argv[2];
        std::filesystem::create_directories(dir);
        std::ofstream(dir / "summary.txt") << out.str();

        std::ofstream ini(dir / "widescreen_candidates.ini");
        ini << "# Widescreen candidates found in data. Copy ONE line at a time into\n"
            << "# runtime_patches.ini (next to the game exe), start the game with the\n"
            << "# widescreen option on, and see whether the 3D view widens correctly.\n"
            << "# group      address      expected     replacement\n";
        for (const auto &h : dataHits)
        {
            ini << "# widescreen " << hex32(h.vaddr) << "  " << hex32(h.bits) << "  " << hex32(widescreenValue(h.bits))
                << "   ; " << meaningOf(h.bits) << (h.section.empty() ? "" : " in " + h.section) << "\n";
        }

        std::ofstream toml(dir / "widescreen_candidates.toml");
        toml << "# Widescreen candidates built into code. These are baked into the recompiled\n"
             << "# C++, so they must go in config/shield_patches.toml and need a recompile.\n"
             << "# Uncomment one candidate (both lines if it has two) at a time.\n";
        for (const auto &h : codeHits)
        {
            const uint32_t ws = widescreenValue(h.value);
            const uint16_t lo = static_cast<uint16_t>(ws & 0xFFFF);
            uint32_t luiHalf = ws >> 16;
            // addiu sign-extends its immediate, so a low half >= 0x8000 borrows from the lui half.
            if (h.loAddr && (h.loWord >> 26) == 0x09 && (lo & 0x8000))
                luiHalf = (luiHalf + 1) & 0xFFFF;

            toml << "\n# " << hex32(h.luiAddr) << ": " << meaningOf(h.value) << " -> " << hex32(ws) << "\n";
            toml << "# { address = \"" << hex32(h.luiAddr) << "\", value = \""
                 << hex32((h.luiWord & 0xFFFF0000u) | luiHalf) << "\" },\n";
            if (h.loAddr)
            {
                toml << "# { address = \"" << hex32(h.loAddr) << "\", value = \""
                     << hex32((h.loWord & 0xFFFF0000u) | lo) << "\" },\n";
            }
            else if (lo != 0)
            {
                toml << "#   note: no low-half instruction, so the patched value is rounded to "
                     << hex32(ws & 0xFFFF0000u) << "\n";
            }
        }
        std::cout << "wrote summary.txt, widescreen_candidates.ini, widescreen_candidates.toml to "
                  << dir.string() << "\n";
    }
    return 0;
}
