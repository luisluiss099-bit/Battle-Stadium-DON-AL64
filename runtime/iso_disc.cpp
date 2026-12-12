#include "iso_disc.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>
namespace al64 {
namespace {
using U=std::uint32_t;using B=std::uint8_t;using Q=std::uint64_t;
constexpr U sector=2048;
U le(const B* p){return U(p[0])|(U(p[1])<<8)|(U(p[2])<<16)|(U(p[3])<<24);}
U dual(const B* p){U x=le(p),y=U(p[7])|(U(p[6])<<8)|(U(p[5])<<16)|(U(p[4])<<24);if(x!=y)throw std::runtime_error("ISO endian mismatch");return x;}
IsoEntry record(const B* p,std::size_t n,U blocks){
    if(n<34||p[0]<34||p[0]>n||p[1]||p[26]||p[27]||(p[25]&0x80)||p[32]>p[0]-33)throw std::runtime_error("Unsupported ISO record");
    IsoEntry e{dual(p+2),dual(p+10),(p[25]&2)!=0};
    e.name.assign(reinterpret_cast<const char*>(p+33),p[32]);
    const unsigned year=1900u+p[18];e.date={p[25],p[23],p[22],p[21],p[20],p[19],B(year),B(year>>8)};
    if(Q(e.lba)*sector+e.size>Q(blocks)*sector)throw std::runtime_error("ISO extent outside volume");return e;
}
std::string norm(std::string s){for(char& c:s){if(c>='a'&&c<='z')c-=32;}auto i=s.find(';');if(i!=s.npos)s.resize(i);return s;}
}
IsoDisc::IsoDisc(ReadAt read):read_(std::move(read)){
    std::array<B,sector> p{};
    for(U i=16;i<64;++i){read_(Q(i)*sector,p.data(),p.size());
        if(std::string(reinterpret_cast<const char*>(p.data()+1),5)!="CD001"||p[6]!=1)throw std::runtime_error("Not ISO9660");
        if(p[0]==255)break;if(p[0]!=1)continue;
        if(p[128]||p[129]!=8||p[130]!=8||p[131])throw std::runtime_error("Not 2048-byte ISO");
        blocks_=dual(p.data()+80);root_=record(p.data()+156,p.size()-156,blocks_);
        if(!root_.directory||!root_.size)throw std::runtime_error("Invalid ISO root");return;
    }
    throw std::runtime_error("ISO primary descriptor absent");
}
void IsoDisc::read_file(const IsoEntry& e,U off,B* dst,std::size_t n)const{
    if(off>e.size||n>e.size-off||Q(e.lba)*sector+e.size>Q(blocks_)*sector)throw std::out_of_range("ISO file bounds");
    if(n)read_(Q(e.lba)*sector+off,dst,n);
}
void IsoDisc::read_sectors(U lba,U count,B* dst)const{
    if(lba>blocks_||count>blocks_-lba||count>32768)throw std::out_of_range("ISO sector bounds");
    if(count)read_(Q(lba)*sector,dst,std::size_t(count)*sector);
}
std::optional<IsoEntry> IsoDisc::find(const std::string& path)const{
    auto s=path;for(char& c:s)if(c=='\\')c='/';
    if(auto colon=s.find(':');colon!=s.npos){auto dev=norm(s.substr(0,colon));if(dev!="CDROM0"&&dev!="CDROM")return {};s.erase(0,colon+1);}
    IsoEntry e=root_;std::size_t start=0;unsigned depth=0;
    while(start<s.size()){
        if(s[start]=='/'){++start;continue;}
        auto end=s.find('/',start);if(end==s.npos)end=s.size();auto name=norm(s.substr(start,end-start));start=end;
        if(name.empty()||name=="."||name==".."||++depth>32||!e.directory||e.size>4*1024*1024)return {};
        std::vector<B> dir(e.size);read_file(e,0,dir.data(),dir.size());bool found=false;
        for(std::size_t i=0;i<dir.size();){auto n=dir[i];if(!n){i=(i/sector+1)*sector;continue;}
            if(n>dir.size()-i||n>sector-i%sector)throw std::runtime_error("ISO directory bounds");
            auto candidate=record(dir.data()+i,n,blocks_);
            auto len=dir[i+32];auto child=norm(std::string(reinterpret_cast<const char*>(dir.data()+i+33),len));
            if(child==name){e=candidate;found=true;break;}i+=n;
        }
        if(!found)return {};
    }
    return e;
}
std::vector<RomEntry> read_iop_romdir(const std::vector<B>& img){
    // Reboot images (not full BIOS dumps): zero-length RESET at offset zero.
    if(img.size()<48||std::string(reinterpret_cast<const char*>(img.data()),5)!="RESET"||le(img.data()+12)!=0||std::string(reinterpret_cast<const char*>(img.data()+16),6)!="ROMDIR")throw std::runtime_error("Not an IOPRP ROMDIR image");
    auto dirsize=le(img.data()+28);if(dirsize<48||dirsize%16||dirsize>img.size()||dirsize>65536)throw std::runtime_error("Invalid ROMDIR length");
    std::vector<RomEntry> out;Q offset=0;bool end=false;
    for(U i=0;i<dirsize;i+=16){const B* p=img.data()+i;if(!p[0]){end=true;break;}
        auto len=std::find(p,p+10,0)-p;std::string name(reinterpret_cast<const char*>(p),len);U size=le(p+12);
        if(offset+size>img.size()||std::any_of(out.begin(),out.end(),[&](auto& e){return e.name==name;}))throw std::runtime_error("Invalid ROMDIR file extent/name");
        out.push_back({name,U(offset),size});offset+=(Q(size)+15)&~Q(15);
    }
    if(!end||out.size()<3||out[2].name!="EXTINFO")throw std::runtime_error("Incomplete ROMDIR");return out;
}
}
