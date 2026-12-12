#include "iso_disc.hpp"
#include <fstream>
#include <iostream>
int main(int argc,char**argv){
    if(argc!=2){std::cerr<<"usage: iop_inspect local.iso\n";return 2;}
    try{
        std::ifstream f(argv[1],std::ios::binary);if(!f)throw std::runtime_error("cannot open ISO");
        al64::IsoDisc disc([&](std::uint64_t off,std::uint8_t* dst,std::size_t n){f.clear();f.seekg(off);if(!f.read(reinterpret_cast<char*>(dst),n))throw std::runtime_error("short read");});
        auto e=disc.find("MODULES/IOPRP300.IMG");if(!e||e->directory||e->size>4*1024*1024)throw std::runtime_error("IOPRP absent or unsupported");
        std::vector<std::uint8_t> b(e->size);disc.read_file(*e,0,b.data(),b.size());
        for(auto& r:al64::read_iop_romdir(b))std::cout<<r.name<<" offset="<<r.offset<<" size="<<r.size<<"\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
