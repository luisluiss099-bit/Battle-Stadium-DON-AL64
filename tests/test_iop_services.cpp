#include "iop_services.hpp"
#include <iostream>
#include <stdexcept>
#include <cstring>
using namespace al64;using U=std::uint32_t;using B=std::uint8_t;
void check(bool b){if(!b)throw std::runtime_error("IOP service check failed");}
void word(EeMemory&m,U a,U w){B b[4];for(unsigned i=0;i<4;++i)b[i]=B(w>>(8*i));m.write(a,b,4);}
int main(){
    EeMemory m;IopServices iop;iop.start(m);check(m.sif().get(4)==0x20000);
    auto send=[&](U cid,U opt,U payload){word(m,0x2000,20);word(m,0x2004,0);word(m,0x2008,cid);word(m,0x200c,opt);word(m,0x2010,payload);word(m,0x3000,0x2000);word(m,0x3004,0x1000);word(m,0x3008,32);word(m,0x300c,0x44);return iop.submit(m,0x3000,1);};
    check(bool(send(0x80000002,0,0x4000)));check(bool(send(0x80000002,1,0)));check(iop.rpc_ready()&&iop.reply_pending());check(!iop.deliver(m));m.dmac().arm_sif0();check(iop.deliver(m));check(m.read32(0x4008)==0x80000001&&m.read32(0x4014)==1);check(!send(0x80001234,0,0));check(!iop.read_sectors(0,1,0x10000));
    std::vector<B> rom(64);std::memcpy(rom.data(),"RESET",5);std::memcpy(rom.data()+16,"ROMDIR",6);rom[28]=64;std::memcpy(rom.data()+32,"EXTINFO",7);auto list=read_iop_romdir(rom);check(list.size()==3&&list[2].offset==64);rom[28]=63;bool rejected=false;try{read_iop_romdir(rom);}catch(const std::runtime_error&){rejected=true;}check(rejected);
    std::cout<<"IOP handshake and ROMDIR checks passed\n";
}
