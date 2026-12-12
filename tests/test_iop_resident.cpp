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
    auto stat=s.thread_status(t);check(stat[0]==0x02000000&&stat[2]==16&&stat[3]==0x20100&&stat[5]==0x100&&stat[6]==0x30000&&stat[7]==32);
    s.cpu().r[16]=123;s.cpu().r[31]=0x20008;s.start_thread(t,77);check(s.schedule()&&s.current==t&&s.cpu().r[4]==77);
    s.cpu().r[31]=0x20108;s.cpu().r[17]=456;s.event_wait(e,3,16,0x1000,write);
    check(s.schedule()&&s.current==1&&s.cpu().r[16]==123&&s.waiting()==1);
    stat=s.thread_status(t);check(stat[2]==4&&stat[9]==4&&stat[10]==e);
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
    IopImage duplicate;duplicate.base=duplicate.entry=0x23000;duplicate.name="duplicate";duplicate.bytes.resize(256);
    put(duplicate.bytes,0,0x03e08021);put(duplicate.bytes,4,0x3c040002);put(duplicate.bytes,8,0x34843080);put(duplicate.bytes,12,jal(duplicate.base+0x60));put(duplicate.bytes,16,0);put(duplicate.bytes,20,0x02000008);put(duplicate.bytes,24,0x24020001);
    duplicate.imports.emplace(duplicate.base+0x60,IopImport{"loadcore",0x101,6});put(duplicate.bytes,0x80,0x41c00000);put(duplicate.bytes,0x88,0x101);duplicate.bytes[0x8c]='l';duplicate.bytes[0x8d]='i';duplicate.bytes[0x8e]='b';
    auto candidate=m;auto candidate_ram=ram;
    x=candidate.load(duplicate,candidate_ram);check(x.stop==IopStartResult::Stop::returned&&x.result==1&&x.clean_duplicate_exit&&x.libraries.at("lib")==a.base+0x80);
    // A write outside the candidate image/stack must prevent transactional discard.
    put(duplicate.bytes,20,0xac001000);put(duplicate.bytes,24,0x02000008);put(duplicate.bytes,28,0x24020001);
    candidate=m;candidate_ram=ram;x=candidate.load(duplicate,candidate_ram);
    check(x.stop==IopStartResult::Stop::returned&&x.result==1&&!x.clean_duplicate_exit);
    IopSync vbwait(0x1c0000,0x1f0000,0x20000,0);vbwait.cpu().r[31]=0x20010;vbwait.wait_vblank(1);
    check(!vbwait.schedule()&&vbwait.has_vblank(1));vbwait.signal_vblank(0);check(!vbwait.schedule());
    vbwait.signal_vblank(1);check(vbwait.schedule()&&vbwait.cpu().pc==0x20010);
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
    // Register memory-card callbacks and exercise driver init/deinit code.
    IopMachine mc;IopImage v;v.base=v.entry=0x40000;v.name="cardtest";v.bytes.resize(0x500);
    auto ins=[&](U p,U w){put(v.bytes,p,w);};
    auto addimp=[&](U p,const char* lib,U ord){v.imports.emplace(v.base+p,IopImport{lib,0x101,std::uint16_t(ord)});};
    addimp(0x300,"secrman",4);addimp(0x308,"secrman",5);addimp(0x310,"modload",13);addimp(0x318,"ioman",20);addimp(0x320,"ioman",21);addimp(0x328,"sysclib",14);addimp(0x330,"cdvdman",50);
    ins(0,0x03e08021);U off=4;
    auto arg=[&](U reg,U value){ins(off,0x3c000000|(reg<<16)|(value>>16));off+=4;ins(off,0x34000000|(reg<<21)|(reg<<16)|(value&65535));off+=4;};
    auto call=[&](U p){ins(off,jal(v.base+p));off+=4;ins(off,0);off+=4;};
    arg(4,v.base+0x200);call(0x300);arg(4,v.base+0x220);call(0x308);arg(4,v.base+0x200);call(0x310);
    arg(4,v.base+0x410);arg(5,0x5a);arg(6,4);call(0x328);
    arg(4,v.base+0x380);call(0x318);arg(4,0xfffffff5u);call(0x330);
    ins(off,0x02000008);ins(off+4,0x24020002);
    // init callback writes a marker through the guest device descriptor.
    ins(0x200,0x24080077);ins(0x204,0xac880008);ins(0x208,0x03e00008);ins(0x20c,0x24020000);
    ins(0x220,0x24080055);ins(0x224,0xac880008);ins(0x228,0x03e00008);ins(0x22c,0x24020000);
    ins(0x380,v.base+0x3c0);ins(0x390,v.base+0x3a0);ins(0x3a0,v.base+0x200);ins(0x3a4,v.base+0x220);v.bytes[0x3c0]='m';v.bytes[0x3c1]='c';
    x=mc.load(v,ram);check(x.stop==IopStartResult::Stop::returned&&x.result==2&&mc.has_driver("mc"));
    check(mc.card_command_callback()==v.base+0x200&&mc.card_device_callback()==v.base+0x220&&mc.module_path_callback()==v.base+0x200);
    check(ram[v.base+0x388]==0x77&&ram[v.base+0x410]==0x5a&&ram[v.base+0x413]==0x5a);
    IopImage del;del.base=del.entry=0x42000;del.name="delete";del.bytes.resize(64);
    put(del.bytes,0,0x03e08021);put(del.bytes,4,0x3c040004);put(del.bytes,8,0x348403c0);put(del.bytes,12,jal(del.base+0x30));put(del.bytes,16,0);put(del.bytes,20,0x02000008);put(del.bytes,24,0);
    del.imports.emplace(del.base+0x30,IopImport{"ioman",0x101,21});x=mc.load(del,ram);check(x.stop==IopStartResult::Stop::returned&&x.result==0&&!mc.has_driver("mc")&&ram[v.base+0x388]==0x55);
    IopMachine vb;IopImage vbi;vbi.base=vbi.entry=0x44000;vbi.name="vblank";vbi.bytes.resize(256);
    put(vbi.bytes,0,0x03e08021);put(vbi.bytes,4,0x24040000);put(vbi.bytes,8,0x24050010);
    put(vbi.bytes,12,0x3c060004);put(vbi.bytes,16,0x34c64080);put(vbi.bytes,20,0x3c070004);put(vbi.bytes,24,0x34e740c0);
    put(vbi.bytes,28,jal(vbi.base+0x70));put(vbi.bytes,32,0);put(vbi.bytes,36,0x02000008);put(vbi.bytes,40,0x24020000);
    vbi.imports.emplace(vbi.base+0x70,IopImport{"vblank",0x101,8});
    // Callback multiplies 3 by 7 and writes its result to the registered argument.
    put(vbi.bytes,0x80,0x24080003);put(vbi.bytes,0x84,0x24090007);put(vbi.bytes,0x88,0x01090018);put(vbi.bytes,0x8c,0x00005012);
    put(vbi.bytes,0x90,0xac8a0000);put(vbi.bytes,0x94,0x03e00008);put(vbi.bytes,0x98,0x24020001);
    x=vb.load(vbi,ram);check(x.stop==IopStartResult::Stop::returned&&vb.has_vblank(0)&&!vb.has_vblank(1)&&ram[vbi.base+0xc0]==0);
    check(vb.on_vblank(0,ram,err)&&ram[vbi.base+0xc0]==21);
    // Guest thread status and data DMA; completion is staged until the EE
    // receive chain is armed, and ordinary data copies do not raise a command IRQ.
    IopMachine dm;dm.set_sif_initialized(true);IopImage di;di.base=di.entry=0x46000;di.name="dma";di.bytes.resize(512);
    put(di.bytes,0,0x03e08021);put(di.bytes,4,0x24040000);put(di.bytes,8,0x3c050004);put(di.bytes,12,0x34a56100);
    put(di.bytes,16,jal(di.base+0x70));put(di.bytes,20,0);put(di.bytes,24,0x3c040004);put(di.bytes,28,0x34846180);put(di.bytes,32,0x24050001);
    put(di.bytes,36,jal(di.base+0x78));put(di.bytes,40,0);put(di.bytes,44,0x02000008);put(di.bytes,48,0);
    di.imports.emplace(di.base+0x70,IopImport{"thbase",0x101,22});di.imports.emplace(di.base+0x78,IopImport{"sifman",0x101,7});
    put(di.bytes,0x180,di.base+0x190);put(di.bytes,0x184,0x80002000);put(di.bytes,0x188,16);put(di.bytes,0x18c,0);
    for(unsigned i=0;i<16;++i)di.bytes[0x190+i]=B(3*i+1);
    x=dm.load(di,ram);check(x.stop==IopStartResult::Stop::returned&&x.result==1);
    check(ram[di.base+0x108]==1&&ram[di.base+0x10c]==0&&ram[di.base+0x10e]==4&&ram[di.base+0x11c]==64);
    EeMemory ee;check(dm.pending_dma()&&!dm.flush_dma(ee)&&ee.read8(0x2000)==0);
    auto delayed=dm;check(delayed.pending_dma()&&!delayed.flush_dma(ee));
    ee.dmac().arm_sif0();check(delayed.flush_dma(ee)&&!delayed.pending_dma()&&ee.dmac().sif0_armed());
    check(delayed.flush_dma(ee)&&dm.pending_dma());
    for(unsigned i=0;i<16;++i)check(ee.read8(0x2000+i)==3*i+1);
    // Guest allocations share the host/module reservation map and obey 256-byte alignment.
    IopAllocations heap{{0x10000,0x210},{0x48000,0x100},{0x1c0000,0x40000}};
    IopMachine alloc;IopImage hi;hi.base=hi.entry=0x48000;hi.name="heap";hi.bytes.resize(256);
    put(hi.bytes,0,0x03e08021);put(hi.bytes,4,0x24040000);put(hi.bytes,8,0x24050101);put(hi.bytes,12,0x24060000);
    put(hi.bytes,16,jal(hi.base+0x70));put(hi.bytes,20,0);put(hi.bytes,24,0x02000008);put(hi.bytes,28,0);
    hi.imports.emplace(hi.base+0x70,IopImport{"sysmem",0x101,4});
    x=alloc.load(hi,ram,{},100000,&heap);check(x.stop==IopStartResult::Stop::returned&&x.result==0x10300&&heap.at(x.result)==0x200&&alloc.owns_allocation(x.result));
    check(iop_allocate(heap,ram,256,2,0x10300)==0);
    IopImage hf;hf.base=hf.entry=0x49000;hf.name="free";hf.bytes.resize(256);heap.emplace(hf.base,256);
    put(hf.bytes,0,0x03e08021);put(hf.bytes,4,0x3c040001);put(hf.bytes,8,0x34840300);
    put(hf.bytes,12,jal(hf.base+0x70));put(hf.bytes,16,0);put(hf.bytes,20,0x02000008);put(hf.bytes,24,0);
    hf.imports.emplace(hf.base+0x70,IopImport{"sysmem",0x101,5});
    x=alloc.load(hf,ram,{},100000,&heap);check(x.stop==IopStartResult::Stop::returned&&x.result==0&&!heap.count(0x10300)&&!alloc.owns_allocation(0x10300));
    // A timer runs guest code, updates the compare period and returns cleanly.
    IopMachine tm;IopImage ti;ti.base=ti.entry=0x51000;ti.name="timer";ti.bytes.resize(0x200);
    auto tiw=[&](U off,U v){put(ti.bytes,off,v);};
    auto tim=[&](U off,U ord){ti.imports.emplace(ti.base+off,IopImport{"timrman",0x101,std::uint16_t(ord)});};
    tim(0x100,4);tim(0x104,20);tim(0x108,22);tim(0x10c,23);
    tiw(0,0x03e08021);tiw(4,0x24040001);tiw(8,0x24050020);tiw(12,0x24060100);tiw(16,jal(ti.base+0x100));tiw(20,0);tiw(24,0x00408821);
    tiw(28,0x02202021);tiw(32,0x24050004);tiw(36,0x3c060005);tiw(40,0x34c61080);tiw(44,0x24070000);tiw(48,jal(ti.base+0x104));tiw(52,0);
    tiw(56,0x02202021);tiw(60,0x24050001);tiw(64,0x24060000);tiw(68,0x24070100);tiw(72,jal(ti.base+0x108));tiw(76,0);
    tiw(80,0x02202021);tiw(84,jal(ti.base+0x10c));tiw(88,0);tiw(92,0x02000008);tiw(96,0x24020000);
    tiw(0x80,0x3c080005);tiw(0x84,0x35081180);tiw(0x88,0x8d090000);tiw(0x8c,0);tiw(0x90,0x25290001);tiw(0x94,0xad090000);tiw(0x98,0x03e00008);tiw(0x9c,0x24020008);
    x=tm.load(ti,ram);check(x.stop==IopStartResult::Stop::returned&&x.result==0);
    std::string timer_error;tm.tick_timers(1000);check(!tm.timer_pending());tm.tick_timers(24);check(tm.timer_pending());
    check(tm.on_timer(ram,timer_error)&&ram[0x51180]==1&&!tm.timer_pending());tm.tick_timers(2000);check(!tm.timer_pending());tm.tick_timers(48);check(tm.timer_pending());
    check(tm.on_timer(ram,timer_error)&&ram[0x51180]==2);
    IopSync sw(0x1c0000,0x1f0000,0x20000,0);sw.cpu().r[31]=0x20010;check(sw.wake_thread(1)==0);sw.sleep_thread();check(sw.schedule()&&sw.cpu().pc==0x20010&&sw.threads[1].wakeup==0);sw.cpu().r[31]=0x20020;sw.sleep_thread();check(!sw.schedule()&&sw.thread_status(1)[9]==1);check(sw.wake_thread(1)==0&&sw.schedule()&&sw.cpu().pc==0x20020);
    // DelayThread is a timed wait, not an immediate return or a host sleep.
    IopSync ds(0x1c0000,0x1f0000,0x20000,0);ds.cpu().r[31]=0x20020;
    ds.delay_thread(10,300);check(ds.has_delay()&&!ds.schedule()&&ds.thread_status(1)[9]==2);
    check(!ds.tick_delays(11069)&&!ds.schedule());check(ds.tick_delays(11070)&&ds.schedule()&&!ds.has_delay()&&ds.cpu().pc==0x20020);
    IopMachine dmdelay;IopImage didelay;didelay.base=didelay.entry=0x56000;didelay.name="delay";didelay.bytes.resize(256);
    put(didelay.bytes,0,0x03e08021);put(didelay.bytes,4,0x2404012c);put(didelay.bytes,8,jal(didelay.base+0x70));put(didelay.bytes,12,0);put(didelay.bytes,16,0x02000008);put(didelay.bytes,20,0x24020000);
    didelay.imports.emplace(didelay.base+0x70,IopImport{"thbase",0x101,33});
    x=dmdelay.load(didelay,ram);check(x.stop==IopStartResult::Stop::returned&&x.steps>=11060&&x.result==0);
    // Alarm callback runs guest code, re-arms once, then stops on zero return.
    IopMachine am;IopImage ai_alarm;ai_alarm.base=ai_alarm.entry=0x57000;ai_alarm.name="alarm";ai_alarm.bytes.resize(512);
    auto alw=[&](U off,U w){put(ai_alarm.bytes,off,w);};
    alw(0,0x03e08021);alw(4,0x3c040005);alw(8,0x34847180);alw(12,0x3c050005);alw(16,0x34a57080);alw(20,0x3c060005);alw(24,0x34c67188);alw(28,jal(0x57100));alw(32,0);alw(36,0x02000008);alw(40,0);
    alw(0x80,0x8c880000);alw(0x84,0);alw(0x88,0x25080001);alw(0x8c,0xac880000);alw(0x90,0x2d020002);alw(0x94,0x00021200);alw(0x98,0x03e00008);alw(0x9c,0);
    alw(0x180,1024);ai_alarm.imports.emplace(0x57100,IopImport{"thbase",0x101,35});
    x=am.load(ai_alarm,ram);check(x.stop==IopStartResult::Stop::returned&&x.result==0&&!am.alarm_pending());
    am.tick_timers(1024);check(am.alarm_pending());x=am.run(ram);check(x.stop==IopStartResult::Stop::returned&&ram[0x57188]==1);
    am.tick_timers(256);check(am.alarm_pending());x=am.run(ram);check(x.stop==IopStartResult::Stop::returned&&ram[0x57188]==2);
    am.tick_timers(4096);check(!am.alarm_pending());
    IopSync restart(0x1c0000,0x1f0000,0x20000,0);auto worker=restart.create_thread(0x02000000,0x21000,0x400,10,0x22000);
    restart.start_thread(worker,1);check(restart.schedule()&&restart.current==worker);restart.cpu().r[16]=123;restart.finish();check(restart.schedule()&&restart.current==1);
    restart.start_thread(worker,2);check(restart.schedule()&&restart.current==worker&&restart.cpu().r[4]==2&&restart.cpu().r[16]==0&&restart.cpu().r[28]==0x22000);
    // Enable DMA IRQ before registering the callback, then queue two transfers.
    // The second waits for the PCM consumer to release both physical buffers.
    IopMachine ad;IopImage ai;ai.base=ai.entry=0x52000;ai.name="adma";ai.bytes.resize(0x2000);
    U ap=0;auto aw=[&](U w){put(ai.bytes,ap,w);ap+=4;};
    auto ali=[&](U reg,U value){aw(0x3c000000|(reg<<16)|(value>>16));aw(0x34000000|(reg<<21)|(reg<<16)|(value&65535));};
    auto acall=[&](U off){aw(jal(ai.base+off));aw(0);};
    auto ast=[&](U addr,U value,bool half=false){ali(8,addr);ali(9,value);aw((half?0xa5000000u:0xad000000u)|(9<<16));};
    ai.imports.emplace(ai.base+0x280,IopImport{"intrman",0x101,6});ai.imports.emplace(ai.base+0x288,IopImport{"intrman",0x101,4});ai.imports.emplace(ai.base+0x290,IopImport{"dmacman",0x101,34});
    aw(0x03e08021);ali(4,0x24);acall(0x280);ali(4,0x24);ali(5,1);ali(6,ai.base+0x200);ali(7,ai.base+0x300);acall(0x288);ali(4,4);acall(0x290);
    ast(0x1f9001b0,1,true);ast(0x1f900760,0x3fff,true);ast(0x1f900762,0x3fff,true);ast(0x1f90076c,0x3fff,true);ast(0x1f90076e,0x3fff,true);
    for(U addr:{0x53000u,0x53800u}){ast(0x1f8010c0,addr);ast(0x1f8010c4,0x00200010);ast(0x1f8010c8,0x01000201);}
    aw(0x02000008);aw(0x24020000);check(ap<=0x200);
    // IRQ callback increments a word at its argument and returns.
    put(ai.bytes,0x200,0x8c880000);put(ai.bytes,0x204,0);put(ai.bytes,0x208,0x25080001);put(ai.bytes,0x20c,0xac880000);put(ai.bytes,0x210,0x03e00008);put(ai.bytes,0x214,0x24020001);
    for(U j=0x1000;j<0x2000;j+=2){ai.bytes[j]=0;ai.bytes[j+1]=0x20;}
    x=ad.load(ai,ram);check(x.stop==IopStartResult::Stop::returned&&ram[ai.base+0x300]==1&&!ad.device_irq_pending());
    ad.capture_audio(true);ad.tick_audio(768*256,ram);check(!ad.device_irq_pending());
    ad.tick_audio(768*256,ram);check(ad.device_irq_pending());
    x=ad.run(ram);check(x.stop==IopStartResult::Stop::returned&&ram[ai.base+0x300]==2&&!ad.device_irq_pending());
    auto stats=ad.audio_stats();check(stats[0]>=512&&stats[1]>=512&&stats[2]>0);
    auto pcm=ad.take_audio();check(pcm.size()>=1024&&std::any_of(pcm.begin(),pcm.end(),[](auto s){return s!=0;})&&ad.take_audio().empty());
    std::cout<<"IOP event/semaphore scheduler, resident linking and guest RPC callback checks passed\n";
}
