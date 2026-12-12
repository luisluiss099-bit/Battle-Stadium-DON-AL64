#include "iop_services.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace al64;using U=std::uint32_t;using B=std::uint8_t;
void check_at(bool ok,int line){if(!ok)throw std::runtime_error("CDVD RPC line "+std::to_string(line));}
#define check(b) check_at((b),__LINE__)
void word(EeMemory& m,U p,U v){B b[4];for(unsigned i=0;i<4;++i)b[i]=B(v>>(i*8));m.write(p,b,4);}
void dual(std::vector<B>& b,U p,U v){for(unsigned i=0;i<4;++i){b.at(p+i)=B(v>>(i*8));b.at(p+4+i)=B(v>>((3-i)*8));}}
int main(){
    std::vector<B> iso(24*2048);U p=16*2048;iso[p]=1;std::memcpy(iso.data()+p+1,"CD001",5);iso[p+6]=1;dual(iso,p+80,24);iso[p+129]=iso[p+130]=8;
    U root=p+156;iso[root]=34;dual(iso,root+2,20);dual(iso,root+10,2048);iso[root+25]=2;iso[root+32]=1;
    for(U i=0;i<2048;++i)iso[21*2048+i]=B(i*7+3);
    auto disc=std::make_shared<IsoDisc>([&](std::uint64_t off,B* dst,std::size_t n){if(off>iso.size()||n>iso.size()-off)throw std::runtime_error("short read");std::copy_n(iso.data()+off,n,dst);});
    EeMemory m;IopServices iop(disc);iop.start(m);
    auto cmd=[&](U cid,U opt,U psize,U server,U data_size,U dst){m.zero(0x2000,64);word(m,0x2000,psize|(data_size<<8));word(m,0x2004,dst);word(m,0x2008,cid);word(m,0x200c,opt);word(m,0x2034,server);};
    auto desc=[&](U p,U src,U dest,U len,U attr){word(m,p,src);word(m,p+4,dest);word(m,p+8,len);word(m,p+12,attr);};
    auto submit=[&](U n){auto token=iop.submit(m,0x3000,n);if(token){m.dmac().arm_sif0();iop.deliver(m);}return bool(token);};
    cmd(0x80000002,0,20,0,0,0);word(m,0x2010,0x4000);desc(0x3000,0x2000,0x1000,64,0x44);check(submit(1));
    cmd(0x80000002,1,20,0,0,0);check(submit(1));check(iop.rpc_ready());
    auto bind=[&](U sid,U server,U buff){cmd(0x80000009,0,36,0,0,0);word(m,0x2020,sid);desc(0x3000,0x2000,0x1000,64,0x44);check(submit(1));check(m.read32(0x4024)==server&&m.read32(0x4028)==buff);};
    auto rpc=[&](U server,U buff,U fno,std::initializer_list<U> args,U ret){U n=args.size()*4;cmd(0x8000000a,0,56,server,n,n?buff:0);word(m,0x2020,fno);word(m,0x2024,n);word(m,0x2028,ret?0x6000:0);word(m,0x202c,ret);word(m,0x2030,1);U i=0;for(U v:args)word(m,0x5000+4*i++,v);if(n){desc(0x3000,0x5000,buff,n,0);desc(0x3010,0x2000,0x1000,64,0x44);}else desc(0x3000,0x2000,0x1000,64,0x44);return submit(n?2:1);};
    bind(0x80000592,0x2000,0x3000);check(rpc(0x2000,0x3000,0,{0},12));
    bind(0x8000059c,0x2600,0x3800);check(rpc(0x2600,0x3800,0,{0},4)&&m.read32(0x6000)==2);
    bind(0x80000595,0x2500,0x3600);check(rpc(0x2500,0x3600,0xe,{},4)&&m.read32(0x6000)==2);
    bind(0x80000593,0x2300,0x3300);check(rpc(0x2300,0x3300,4,{},4)&&m.read32(0x6000)==0);
    word(m,0x8000,0xaaaaaaaa);check(rpc(0x2500,0x3600,1,{21,1,0x7003,0,0x8008,0x8040},0));
    for(U j=0;j<2048;++j)check(m.read8(0x7003+j)==iso[21*2048+j]);
    check(m.read8(0x7002)==0&&m.read8(0x7803)==0&&m.read32(0x8000)==0xaaaaaaaa&&m.read32(0x8040)==2048);
    check(!rpc(0x2500,0x3600,1,{21,1,0x7003,0,0x7100,0x8040},0));
    check(rpc(0x2500,0x3600,1,{24,1,0x7003,0,0x8008,0x8040},0));check(m.read32(0x8040)==0&&m.read8(0x7003)==3);
    check(rpc(0x2300,0x3300,4,{},4)&&m.read32(0x6000)==0x20);
    bind(0x80000003,0x2200,0x3200);check(rpc(0x2200,0x3200,4,{32,0,0},4)&&m.read32(0x6000)==0x10000);
    check(rpc(0x2200,0x3200,4,{32,1,0},4)&&m.read32(0x6000)==0x1fffe0);
    check(rpc(0x2200,0x3200,4,{32,2,0x10010},4)&&m.read32(0x6000)==0);
    check(rpc(0x2200,0x3200,4,{32,2,0x10040},4)&&m.read32(0x6000)==0x10040);
    std::cout<<"CDVD RPC real sector transfer and IOP heap checks passed\n";
}
