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
    std::cout<<"IOP event/semaphore scheduler and resident cross-module linking checks passed\n";
}
