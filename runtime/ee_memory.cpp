#include "ee_memory.hpp"
#include <utility>

namespace al64 {
namespace {
using Bytes = std::vector<std::uint8_t>;
std::uint32_t u32(const Bytes& b, std::size_t i) {
    return std::uint32_t(b.at(i)) | (std::uint32_t(b.at(i+1)) << 8) |
           (std::uint32_t(b.at(i+2)) << 16) | (std::uint32_t(b.at(i+3)) << 24);
}
std::uint16_t u16(const Bytes& b, std::size_t i) {
    return std::uint16_t(b.at(i)) | (std::uint16_t(b.at(i+1)) << 8);
}
struct Segment { std::uint32_t off, addr, filesz, memsz, flags; };
}
LoadedElf load_elf(const std::vector<std::uint8_t>& b) {
    if (b.size() < 52 || b[0]!=0x7f || b[1]!='E' || b[2]!='L' || b[3]!='F' ||
        b[4]!=1 || b[5]!=1 || b[6]!=1 || u16(b,16)!=2 || u16(b,18)!=8 ||
        u32(b,20)!=1 || u16(b,40)!=52)
        throw std::invalid_argument("expected ELF32 LE MIPS executable");
    const auto entry=u32(b,24), phoff=u32(b,28);
    const auto entsize=u16(b,42), count=u16(b,44);
    if ((entry & 3) || entsize < 32 || !count || phoff < 52 ||
        std::uint64_t(phoff)+std::uint64_t(entsize)*count > b.size())
        throw std::invalid_argument("invalid ELF program header table or entry");
    std::vector<Segment> segments;
    bool executable_entry=false;
    for (std::size_t i=0;i<count;++i) {
        const auto p=std::size_t(phoff)+i*entsize;
        if (u32(b,p)!=1) continue;
        const Segment s{u32(b,p+4),u32(b,p+8),u32(b,p+16),u32(b,p+20),u32(b,p+24)};
        if (s.filesz>s.memsz || std::uint64_t(s.off)+s.filesz>b.size() ||
            std::uint64_t(s.addr)+s.memsz>ee_ram_size)
            throw std::invalid_argument("invalid PT_LOAD range");
        if (!s.memsz) continue;
        // Reject overlaps instead of silently changing load order semantics.
        for (const auto& prev:segments)
            if (std::uint64_t(s.addr)<std::uint64_t(prev.addr)+prev.memsz &&
                std::uint64_t(prev.addr)<std::uint64_t(s.addr)+s.memsz)
                throw std::invalid_argument("overlapping PT_LOAD segments");
        if ((s.flags&1) && entry>=s.addr &&
            std::uint64_t(entry)+4<=std::uint64_t(s.addr)+s.filesz)
            executable_entry=true;
        segments.push_back(s);
    }
    if (!executable_entry) throw std::invalid_argument("entry not in executable file-backed segment");
    LoadedElf image{EeMemory{},entry,segments.size()};
    for (const auto& s:segments) {
        image.image_end=std::max(image.image_end,s.addr+s.memsz);
        if(s.flags&2)image.writable_load.push_back({s.addr,s.addr+s.memsz});
        if((s.flags&2)&&s.filesz<s.memsz)image.writable_bss.push_back({s.addr+s.filesz,s.addr+s.memsz});
        image.memory.write(s.addr,b.data()+s.off,s.filesz);
        image.memory.zero(s.addr+s.filesz,s.memsz-s.filesz);
    }
    return image;
}
}
