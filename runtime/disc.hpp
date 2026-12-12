#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <vector>
namespace al64 {
using ReadAt=std::function<void(std::uint64_t,std::uint8_t*,std::size_t)>;
// Accept a raw ELF or a 2048-byte-sector ISO9660 disc with the reference game
// executable in its root. The caller must enforce exact reads.
std::vector<std::uint8_t> read_game_elf(const ReadAt& read);
}
