#include "disc.hpp"
#include <array>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <cctype>
namespace al64 {
namespace {
using U8=std::uint8_t;using U32=std::uint32_t;using U64=std::uint64_t;
constexpr U32 sector=2048, max_elf=64u*1024*1024, max_directory=4u*1024*1024;
U32 le(const U8* p){return U32(p[0])|(U32(p[1])<<8)|(U32(p[2])<<16)|(U32(p[3])<<24);}
U32 be(const U8* p){return U32(p[3])|(U32(p[2])<<8)|(U32(p[1])<<16)|(U32(p[0])<<24);}
U32 both(const U8* p){auto x=le(p);if(x!=be(p+4))throw std::runtime_error("ISO endian fields disagree");return x;}
struct Extent{U32 lba,size;};
Extent extent(const U8* p,std::size_t n,U32 blocks){
    if(n<34||p[0]>n||p[0]<34||p[1]||p[26]||p[27]||(p[25]&0x80))
        throw std::runtime_error("Unsupported ISO directory record");
    auto lba=both(p+2),size=both(p+10);
    if(!size||U64(lba)*sector+size>U64(blocks)*sector)throw std::runtime_error("ISO extent outside volume");
    return {lba,size};
}
}
std::vector<U8> read_game_elf(const ReadAt& read){
    // Raw ELF: derive the bounded file-backed program extent from its header.
    // Section data is not necessary for the current loader.
    std::array<U8,52> head{};read(0,head.data(),head.size());
    if(head[0]==0x7f&&head[1]=='E'&&head[2]=='L'&&head[3]=='F'){
        if(head[4]!=1||head[5]!=1)throw std::runtime_error("Expected ELF32 LE");
        U32 off=le(head.data()+28),stride=head[42]|U32(head[43])<<8,count=head[44]|U32(head[45])<<8;
        U64 end=U64(off)+U64(stride)*count;
        if(off<52||stride<32||!count||end>max_elf)throw std::runtime_error("Invalid ELF program table");
        std::vector<U8> bytes(static_cast<std::size_t>(end));read(0,bytes.data(),bytes.size());
        for(U32 i=0;i<count;++i){const U8* p=bytes.data()+off+U64(i)*stride;
            if(le(p)==1)end=std::max(end,U64(le(p+4))+le(p+16));}
        if(end>max_elf)throw std::runtime_error("ELF exceeds diagnostic limit");
        bytes.resize(static_cast<std::size_t>(end));read(0,bytes.data(),bytes.size());return bytes;
    }
    std::array<U8,sector> vd{};
    for(U32 s=16;s<64;++s){
        read(U64(s)*sector,vd.data(),vd.size());
        if(std::string(reinterpret_cast<const char*>(vd.data()+1),5)!="CD001"||vd[6]!=1)
            throw std::runtime_error("Expected raw ISO9660 DVD (not compressed archive)");
        if(vd[0]==255)break;
        if(vd[0]!=1)continue;
        if(vd[128]!=0||vd[129]!=8||vd[130]!=8||vd[131]!=0)
            throw std::runtime_error("Unsupported ISO logical block size");
        U32 blocks=both(vd.data()+80);
        auto root=extent(vd.data()+156,sector-156,blocks);
        if(root.size>max_directory||!(vd[156+25]&2))throw std::runtime_error("Invalid ISO root");
        std::vector<U8> dir(root.size);read(U64(root.lba)*sector,dir.data(),dir.size());
        for(std::size_t i=0;i<dir.size();){
            U8 len=dir[i];
            if(!len){i=(i/sector+1)*sector;continue;}
            if(len<34||len>dir.size()-i||len>sector-i%sector||dir[i+32]>len-33)
                throw std::runtime_error("Invalid ISO directory entry");
            std::string name(reinterpret_cast<const char*>(dir.data()+i+33),dir[i+32]);
            for(char& c:name)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if(auto v=name.find(';');v!=std::string::npos)name.resize(v);
            if(name=="SLPS_256.75"&&!(dir[i+25]&2)){
                auto elf=extent(dir.data()+i,len,blocks);
                if(elf.size>max_elf)throw std::runtime_error("Game ELF too large");
                std::vector<U8> bytes(elf.size);read(U64(elf.lba)*sector,bytes.data(),bytes.size());return bytes;
            }
            i+=len;
        }
        throw std::runtime_error("SLPS_256.75 not found in ISO root");
    }
    throw std::runtime_error("ISO primary volume descriptor not found");
}
}
