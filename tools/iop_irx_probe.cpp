#include "iop_start.hpp"
#include <fstream>
#include <iostream>
int main(int argc,char**argv){
    if(argc!=2){std::cerr<<"usage: iop_irx_probe local.irx\n";return 2;}
    try{
        std::ifstream f(argv[1],std::ios::binary|std::ios::ate);if(!f||f.tellg()<0||f.tellg()>0x200000)throw std::runtime_error("invalid IRX input size");
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(f.tellg()));f.seekg(0);if(!f.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))throw std::runtime_error("short IRX read");
        auto image=al64::relocate_irx(bytes,0x20000);auto r=al64::trial_iop_start(image);
        std::cout<<"IRX "<<image.name<<" imports="<<image.imports.size()<<" steps="<<r.steps<<" stop="<<int(r.stop)<<" detail="<<r.detail<<" pc=0x"<<std::hex<<r.pc<<" sio2=0x"<<r.sio2_control<<" result="<<std::dec<<r.result<<" waiting="<<r.waiting<<" libraries="<<std::dec<<r.libraries.size()<<"\n";
        return r.stop==al64::IopStartResult::Stop::returned?0:1;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 2;}
}
