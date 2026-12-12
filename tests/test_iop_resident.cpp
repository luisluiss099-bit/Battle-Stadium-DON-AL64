#include "iop_start.hpp"
#include <iostream>
using namespace al64;using U=std::uint32_t;using B=std::uint8_t;
void check_at(bool ok,int line){if(!ok)throw std::runtime_error("IOP resident line "+std::to_string(line));}
#define check(b) check_at((b),__LINE__)
void put(std::vector<B>& b,U p,U v,unsigned n=4){for(unsigned i=0;i<n;++i)b.at(p+i)=B(v>>(8*i));}
U jal(U p){return 0x0c000000u|(p>>2);}
int main(){
    IopSync s(0x1c0000,0x1f0000,0x20000,0x30000);
    auto e=s.create_event(2,0),sem=s.create_sema(0,0,1),t=s.create_thread(0x02000000,0x20100,0x100,32,0x30000);
    std::vector<B> ram(0x200000);
    auto write=[&](U a,U v,unsigned n){put(ram,a,v,n);};
    s.cpu().r[16]=123;s.cpu().r[31]=0x20008;s.start_thread(t,77);check(s.schedule()&&s.current==t&&s.cpu().r[4]==77);
    s.cpu().r[31]=0x20108;s.cpu().r[17]=456;s.event_wait(e,3,16,0x1000,write);
    check(s.schedule()&&s.current==1&&s.cpu().r[16]==123&&s.waiting()==1);
    s.event_set(e,1,write);check(s.schedule()&&s.current==1);
    s.event_set(e,2,write);check(s.schedule()&&s.current==t&&s.cpu().pc==0x20108&&s.cpu().r[17]==456&&ram[0x1000]==3&&s.events[e].bits==0);
    s.cpu().r[31]=0x20110;s.sema_wait(sem);check(s.schedule()&&s.current==1);
    s.sema_signal(sem);check(s.schedule()&&s.current==t&&s.cpu().pc==0x20110&&s.semas[sem].count==0);
    s.finish();check(s.schedule()&&s.current==1);s.cpu().r[31]=0x20010;s.event_wait(e,1,1,0,write);check(!s.schedule()&&s.waiting()==1);
    s.event_set(e,1,write);check(s.schedule()&&s.current==1&&s.cpu().pc==0x20010);
    bool invalid=false;try{s.create_thread(0,0x20000,256,32,0);}catch(const std::exception&){invalid=true;}check(invalid);
    // Two separate images share RAM and link imports to real registered exports.
    IopMachine m;IopImage a;a.base=a.entry=0x20000;a.name="one";a.bytes.resize(256);
    put(a.bytes,0,0x03e08021); // save ra
    put(a.bytes,4,0x3c040002);put(a.bytes,8,0x34840080); // a0 export table
    put(a.bytes,12,jal(a.base+0x60));put(a.bytes,16,0);put(a.bytes,20,0x02000008);put(a.bytes,24,0x24020000);
    put(a.bytes,0x40,0x2402002a);put(a.bytes,0x44,0x03e00008);put(a.bytes,0x48,0);
    a.imports.emplace(a.base+0x60,IopImport{"loadcore",0x101,6});
    put(a.bytes,0x80,0x41c00000);put(a.bytes,0x88,0x101);a.bytes[0x8c]='l';a.bytes[0x8d]='i';a.bytes[0x8e]='b';
    for(unsigned j=0;j<4;++j)put(a.bytes,0x94+4*j,a.base+0x40);
    auto x=m.load(a,ram);check(x.stop==IopStartResult::Stop::returned&&x.result==0&&x.libraries.at("lib")==a.base+0x80);
    IopImage b;b.base=b.entry=0x22000;b.name="two";b.bytes.resize(128);
    put(b.bytes,0,0x03e08021);put(b.bytes,4,jal(b.base+0x40));put(b.bytes,8,0);put(b.bytes,12,0x02000008);put(b.bytes,16,0);
    b.imports.emplace(b.base+0x40,IopImport{"lib",0x101,3});
    x=m.load(b,ram);check(x.stop==IopStartResult::Stop::returned&&x.result==42&&x.libraries.count("lib"));
    invalid=false;try{m.load(a,ram);}catch(const std::exception&){invalid=true;}check(invalid);
    // A real guest RPC server thread registers a handler, parks, then
    // handles two requests in its saved CPU context. No host result stub.
    IopMachine rpc;rpc.set_sif_initialized(true);IopImage q;q.base=q.entry=0x30000;q.name="rpc";q.bytes.resize(0x600);
    auto emit=[&](U p,U w){put(q.bytes,p,w);};
    auto imp=[&](U off,const char* lib,U ordinal){q.imports.emplace(q.base+off,IopImport{lib,0x101,std::uint16_t(ordinal)});};
    imp(0x400,"sifcmd",14);imp(0x408,"thbase",4);imp(0x410,"thbase",6);imp(0x418,"thbase",20);imp(0x420,"sifcmd",19);imp(0x428,"sifcmd",17);imp(0x430,"sifcmd",22);
    emit(0,0x03e08021);emit(4,0x24040000);emit(8,jal(q.base+0x400));emit(12,0);
    emit(16,0x3c040003);emit(20,0x34840480);emit(24,jal(q.base+0x408));emit(28,0);
    emit(32,0x00402021);emit(36,0x24050000);emit(40,jal(q.base+0x410));emit(44,0);
    emit(48,0x02000008);emit(52,0x24020000);
    // worker: get id; initialize queue; register callback; enter RPC loop.
    emit(0x100,jal(q.base+0x418));emit(0x104,0);emit(0x108,0x00402821);emit(0x10c,0x3c040003);emit(0x110,0x348404a0);emit(0x114,jal(q.base+0x420));emit(0x118,0);
    emit(0x11c,0x27bdffc0);emit(0x120,0xafa00010);emit(0x124,0xafa00014);emit(0x128,0x3c080003);emit(0x12c,0x350804a0);emit(0x130,0xafa80018);
    emit(0x134,0x3c040003);emit(0x138,0x348404c0);emit(0x13c,0x24051234);emit(0x140,0x3c060003);emit(0x144,0x34c60200);emit(0x148,0x3c070003);emit(0x14c,0x34e70510);emit(0x150,jal(q.base+0x428));emit(0x154,0);
    emit(0x158,0x3c040003);emit(0x15c,0x348404a0);emit(0x160,jal(q.base+0x430));emit(0x164,0);
    // callback returns (input word + fno) in the original buffer.
    emit(0x200,0x8ca80000);emit(0x204,0);emit(0x208,0x01044021);emit(0x20c,0xaca80000);emit(0x210,0x00a01021);emit(0x214,0x03e00008);emit(0x218,0);
    emit(0x480,0x02000000);emit(0x488,q.base+0x100);emit(0x48c,0x400);emit(0x490,32);
    x=rpc.load(q,ram);check(x.stop==IopStartResult::Stop::quiescent&&x.result==0&&x.waiting==1);
    auto bind=rpc.binding(0x1234);check(bind&&bind->server==q.base+0x4c0&&bind->buffer==q.base+0x510);
    std::string err;auto bytes=rpc.invoke(bind->server,3,{7,0,0,0},4,4,ram,err);check(bytes&&*bytes==std::vector<B>({10,0,0,0}));
    bytes=rpc.invoke(bind->server,5,{11,0,0,0},4,4,ram,err);check(bytes&&*bytes==std::vector<B>({16,0,0,0}));
    check(!rpc.invoke(bind->server,0,{},4,4,ram,err));
    std::cout<<"IOP event/semaphore scheduler, resident linking and guest RPC callback checks passed\n";
}
