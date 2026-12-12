#pragma once
#include "disc.hpp"
#include <string>
#include <array>
#include <optional>
namespace al64 {
struct IsoEntry {std::uint32_t lba,size;bool directory;std::string name{};std::array<std::uint8_t,8> date{};};
// Read-only ISO9660, single extent, 2048-byte logical blocks.
class IsoDisc {
    ReadAt read_;
    std::uint32_t blocks_=0;
    IsoEntry root_{};
public:
    explicit IsoDisc(ReadAt read);
    std::optional<IsoEntry> find(const std::string& path)const;
    void read_file(const IsoEntry& entry,std::uint32_t offset,std::uint8_t* dst,std::size_t n)const;
    void read_sectors(std::uint32_t lba,std::uint32_t count,std::uint8_t* dst)const;
    std::uint32_t blocks()const{return blocks_;}
};
struct RomEntry {std::string name;std::uint32_t offset,size;};
std::vector<RomEntry> read_iop_romdir(const std::vector<std::uint8_t>& image);
}
