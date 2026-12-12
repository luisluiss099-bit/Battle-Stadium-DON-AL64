#pragma once
#include "iop_cpu.hpp"
#include "iop_irx.hpp"
#include "iop_sync.hpp"
#include "ee_memory.hpp"
#include "iop_sio2.hpp"
#include "iop_spu2.hpp"
#include "iop_heap.hpp"
#include <set>
#include <optional>
#include <cstring>
#include <cstdlib>
namespace al64 {
struct IopStartResult {
    enum class Stop {returned,import,bus,opcode,budget,quiescent,blocked,rpc_done,irq_done};
    Stop stop=Stop::budget;
    std::uint32_t pc=0, steps=0, result=0, sio2_control=0, waiting=0;
    std::string detail;
    bool clean_duplicate_exit=false;
    std::map<std::string,std::uint32_t> libraries;
};
// Shared, resident IOP state. All state is copyable for transactional loads.
class IopMachine {
    using U=std::uint32_t;using B=std::uint8_t;
    struct Irq {U mode=0,handler=0,arg=0;bool enabled=false;U gp=0;};
    struct Library {U table=0,version=0;std::vector<U> entries;};
    std::array<Irq,64> irq{};
    std::array<U,16> dma_priority{};
    std::array<bool,16> dma_enabled{};
    struct SioDma{U address=0,block=0,count=0;bool configured=false,armed=false;};
    std::array<SioDma,2> sio_dma{};
    std::array<std::array<U,3>,2> spu_dma{};
    std::array<bool,2> spu_dma_irq{};
    std::array<U,2> spu_dma_remaining{};
    U sample_phase=0;
    std::uint64_t audio_frames=0,audio_nonzero=0;
    U audio_peak=0;
    bool capture_pcm_=false;
    std::vector<std::int16_t> pcm_;
    struct HardTimer {U prescale=0,mode=0,count=0,compare=0,phase=0,handler=0,arg=0,gp=0;bool running=false,pending=false;};
    std::array<HardTimer,6> hard_timers{};
    IopSync sync;
    bool intr_enabled=true,started=false,sif_initialized=false,rpc_initialized=false;
    struct Queue {U tid=0,head=0;};
    struct Server {U sid=0,addr=0,func=0,buf=0,queue=0;};
    struct ActiveRpc {U tid,queue;IopCpu saved;};
    std::map<U,Queue> queues;
    std::map<U,Server> servers;
    std::optional<ActiveRpc> active_rpc;
    static constexpr U rpc_return=0xffffffe0u;
    U stack_bottom;
    IopSio2 sio2;
    IopSpu2 spu2;
    std::optional<IopCpu> irq_saved;
    U irq_thread=0;
    bool external_irq=false;
    unsigned timer_irq=0;
    std::uint64_t system_ticks=0;
    struct Alarm {U handler=0,arg=0,gp=0;std::uint64_t deadline=0;};
    std::array<Alarm,32> alarms{};
    std::uint64_t next_alarm=0;
    unsigned active_alarm=0;
    void refresh_alarms(){next_alarm=0;for(const auto& a:alarms)if(a.handler&&a.deadline&&(!next_alarm||a.deadline<next_alarm))next_alarm=a.deadline;}
    bool alarm_due()const{return next_alarm&&next_alarm<=system_ticks;}
    bool begin_alarm(){
        auto& c=sync.cpu();if(!alarm_due()||irq_saved||!intr_enabled||(sync.threads[sync.current].state==IopSync::State::running&&c.delay))return false;
        for(unsigned i=0;i<alarms.size();++i){auto& a=alarms[i];if(!a.handler||!a.deadline||a.deadline>system_ticks)continue;
            active_alarm=i+1;a.deadline=0;refresh_alarms();irq_saved=c;irq_thread=sync.current;c={};c.pc=a.handler;c.r[4]=a.arg;c.r[28]=a.gp;c.r[29]=0x1f8000;c.r[31]=irq_return;return true;}
        return false;
    }
    struct VblankHandler {U end,priority,pc,arg,gp;};
    std::vector<VblankHandler> vblank_handlers;
    static constexpr U irq_return=0xffffffc0u;
    U spu_bus_address=0x1f900000u,spu_bus_delay=0,spu_bus2_address=0x1f900800u,spu_bus2_delay=0;
    U mc_command_handler=0,mc_device_handler=0,kelf_path_handler=0,cdvd_event=0;
    struct DriverCall {IopCpu saved;std::string name;U device;bool add;};
    std::map<std::string,U> drivers;
    std::map<U,DriverCall> driver_calls;
    static constexpr U driver_return=0xffffffd0u;
    std::map<U,IopImport> imports;
    std::set<U> guest_allocations;
    std::map<std::string,Library> libraries;
    std::vector<std::pair<U,U>> images;
    struct DmaWrite {U dest;std::vector<B> bytes;};
    std::vector<DmaWrite> outbound;
    std::string debug_log_;
    U last_dma=0;
    std::size_t outbound_bytes=0;
    void finish_spu_dma(unsigned core){spu2.dma_complete(core);spu_dma[core][1]&=65535;spu_dma[core][2]&=~0x1000000u;spu_dma_irq[core]=true;}
    void pump_spu_dma(unsigned core,const std::vector<B>& ram){
        if(!spu_dma_remaining[core])return;
        if(!spu2.auto_dma(core))throw std::out_of_range("SPU2 AutoDMA disabled during transfer");
        while(spu_dma_remaining[core]&&spu2.auto_dma_free(core)){
            const auto addr=spu_dma[core][0];spu2.dma_write(core,ram.data()+addr,1024);
            spu_dma[core][0]+=1024;spu_dma_remaining[core]-=1024;
            U block=spu_dma[core][1]&65535;
            spu_dma[core][1]=block|((spu_dma_remaining[core]/(block*4))<<16);
        }
        if(!spu_dma_remaining[core])finish_spu_dma(core);
    }
    bool begin_spu_irq(){
        auto& c=sync.cpu();if(irq_saved||!intr_enabled||(sync.threads[sync.current].state==IopSync::State::running&&c.delay))return false;
        for(unsigned core=0;core<2;++core){const U line=core?0x28:0x24;
            if(!spu_dma_irq[core]||!irq[line].enabled||!irq[line].handler)continue;
            spu_dma_irq[core]=false;irq_saved=c;irq_thread=sync.current;c={};c.pc=irq[line].handler;c.r[4]=irq[line].arg;c.r[28]=irq[line].gp;c.r[29]=0x1f8000;c.r[31]=irq_return;return true;
        }
        return false;
    }
    bool mapped(U addr,U n)const{for(auto& [base,end]:images)if(addr>=base&&std::uint64_t(addr)+n<=end)return true;return false;}
public:
    explicit IopMachine(U bottom=0x1c0000):sync(bottom,0x1f0000,0,0),stack_bottom(bottom){}
    void set_pad(bool connected,std::uint16_t buttons=0){sio2.set_pad(connected,buttons);}
    std::uint64_t pad_polls()const{return sio2.pad_polls();}
    bool delay_ready=false;
    bool delayed_worker_ready()const{return delay_ready;}
    bool alarm_pending()const{return intr_enabled&&!irq_saved&&alarm_due();}
    void tick_timers(U cycles){system_ticks+=cycles;delay_ready|=sync.tick_delays(system_ticks);for(unsigned i=0;i<6;++i){auto& t=hard_timers[i];if(!t.running)continue;const auto elapsed=std::uint64_t(t.phase)+cycles;t.phase=U(elapsed%t.prescale);const auto next=std::uint64_t(t.count)+elapsed/t.prescale;
        if(t.handler&&t.compare&&next>=t.compare){t.pending=true;t.count=U(next%t.compare);}else t.count=U(next);if(i<3)t.count&=65535;}}
    bool device_irq_pending()const{if(!intr_enabled||irq_saved)return false;for(unsigned core=0;core<2;++core){U line=core?0x28:0x24;if(spu_dma_irq[core]&&irq[line].enabled&&irq[line].handler)return true;}return false;}
    void capture_audio(bool enable){capture_pcm_=enable;if(!enable)pcm_.clear();}
    std::vector<std::int16_t> take_audio(){auto out=std::move(pcm_);pcm_.clear();return out;}
    void tick_audio(U cycles,const std::vector<B>& ram){
        const auto elapsed=std::uint64_t(sample_phase)+cycles;sample_phase=U(elapsed%768);
        for(auto frames=elapsed/768;frames;--frames){auto f=spu2.render_frame();if(capture_pcm_&&pcm_.size()<16384){pcm_.push_back(f[0]);pcm_.push_back(f[1]);}++audio_frames;if(f[0]||f[1])++audio_nonzero;audio_peak=std::max({audio_peak,U(std::abs(int(f[0]))),U(std::abs(int(f[1])))});for(unsigned i=0;i<2;++i)pump_spu_dma(i,ram);}
    }
    std::array<std::uint64_t,3> audio_stats()const{return {audio_frames,audio_nonzero,audio_peak};}
    bool timer_pending()const{for(auto& t:hard_timers)if(t.pending)return true;return false;}
    bool on_timer(std::vector<B>& ram,std::string& error,IopAllocations* heap=nullptr){
        if(!intr_enabled||irq_saved||active_rpc)return true;
        for(unsigned i=0;i<6;++i){auto& t=hard_timers[i];if(!t.pending)continue;t.pending=false;
            auto& c=sync.cpu();irq_saved=c;irq_thread=sync.current;external_irq=true;timer_irq=i+1;
            c={};c.pc=t.handler;c.r[4]=t.arg;c.r[28]=t.gp;c.r[29]=0x1f8000;c.r[31]=irq_return;
            auto r=run(ram,100000,nullptr,heap);if(r.stop!=IopStartResult::Stop::irq_done){error="IOP timer IRQ pc="+std::to_string(r.pc)+" "+r.detail;return false;}
        }
        auto r=run(ram,100000,nullptr,heap);if(r.stop!=IopStartResult::Stop::quiescent&&r.stop!=IopStartResult::Stop::returned){error="IOP timer worker pc="+std::to_string(r.pc)+" "+r.detail;return false;}return true;
    }
    bool has_running_timer()const{for(auto& t:hard_timers)if(t.running)return true;return false;}
    bool owns_allocation(U addr)const{return guest_allocations.count(addr)!=0;}
    const std::string& debug_log()const{return debug_log_;}
    bool has_vblank(unsigned end)const{return sync.has_vblank(end)||std::any_of(vblank_handlers.begin(),vblank_handlers.end(),[&](const auto& h){return h.end==end;});}
    bool on_vblank(unsigned end,std::vector<B>& ram,std::string& error,IopAllocations* heap=nullptr){
        if(!intr_enabled||irq_saved||active_rpc){error="IOP VBLANK while busy";return false;}
        auto handlers=vblank_handlers;
        for(auto& h:handlers){if(h.end!=end)continue;
            auto& c=sync.cpu();irq_saved=c;irq_thread=sync.current;external_irq=true;
            c={};c.pc=h.pc;c.r[4]=h.arg;c.r[28]=h.gp;c.r[29]=0x1f8000;c.r[31]=irq_return;
            auto r=run(ram,100000,nullptr,heap);if(r.stop!=IopStartResult::Stop::irq_done){error="IOP VBLANK handler: "+r.detail;return false;}
        }
        sync.signal_vblank(end);
        auto r=run(ram,100000,nullptr,heap);if(r.stop!=IopStartResult::Stop::quiescent&&r.stop!=IopStartResult::Stop::returned){error="IOP VBLANK worker stop="+std::to_string(int(r.stop))+" pc="+std::to_string(r.pc)+" "+r.detail;return false;}return true;
    }
    // Commit the staged ordinary SIF0 data writes only after a guest run succeeds.
    // No command/IRQ attributes are supported here; the receive chain stays armed.
    bool pending_dma()const{return !outbound.empty();}
    bool flush_dma(EeMemory& ee){
        if(outbound.empty())return true;
        if(!ee.dmac().sif0_armed())return false;
        for(const auto& t:outbound)ee.write(t.dest,t.bytes.data(),t.bytes.size());
        outbound.clear();outbound_bytes=0;return true;
    }
    void set_sif_initialized(bool enabled){sif_initialized=enabled;}
    U card_command_callback()const{return mc_command_handler;}
    U card_device_callback()const{return mc_device_handler;}
    U module_path_callback()const{return kelf_path_handler;}
    bool has_driver(const std::string& name)const{return drivers.count(name)!=0;}
    struct RpcBinding {U server,buffer;};
    std::optional<RpcBinding> binding(U sid)const{for(const auto& [addr,srv]:servers)if(srv.sid==sid)return RpcBinding{addr,srv.buf};return {};}
    std::optional<RpcBinding> server_binding(U addr)const{auto it=servers.find(addr);if(it==servers.end())return {};return RpcBinding{addr,it->second.buf};}
    std::optional<std::vector<B>> invoke(U server,U fno,const std::vector<B>& data,U send,U receive,std::vector<B>& ram,std::string& error,IopAllocations* heap=nullptr){
        auto it=servers.find(server);
        if(it==servers.end()||active_rpc||send>data.size()||send>65536||receive>65536||!mapped(it->second.buf,send)){error="invalid resident RPC bounds";return {};}
        const auto& s=it->second;auto q=queues.find(s.queue);
        if(q==queues.end()||sync.threads[q->second.tid].state!=IopSync::State::rpc){error="RPC queue not waiting";return {};}
        const U tid=q->second.tid;active_rpc=ActiveRpc{tid,s.queue,sync.threads[tid].cpu};
        std::copy_n(data.begin(),send,ram.begin()+s.buf);sync.resume_rpc(tid,s.func,fno,s.buf,send,rpc_return);
        auto r=run(ram,100000,nullptr,heap);
        if(r.stop!=IopStartResult::Stop::rpc_done||active_rpc||(receive&&(!r.result||!mapped(r.result,receive)))){error="resident RPC stop="+std::to_string(int(r.stop))+" pc="+std::to_string(r.pc)+" "+r.detail;return {};}
        return receive?std::vector<B>(ram.begin()+r.result,ram.begin()+r.result+receive):std::vector<B>{};
    }
    IopStartResult load(const IopImage& image,std::vector<B>& ram,const std::vector<B>& args={},unsigned limit=100000,IopAllocations* heap=nullptr){
    IopStartResult out;
    const auto end=std::uint64_t(image.base)+image.bytes.size();
    if(ram.size()!=0x200000||end>stack_bottom||image.base<0x10000||args.size()>252||(!args.empty()&&args.back()))throw std::runtime_error("IOP resident layout/args");
    for(auto& [base,prev_end]:images)if(image.base<prev_end&&end>base)throw std::runtime_error("IOP image overlap");
    images.emplace_back(image.base,U(end));imports.insert(image.imports.begin(),image.imports.end());
    std::copy(image.bytes.begin(),image.bytes.end(),ram.begin()+image.base);
    if(!started){sync.finish();started=true;}sync.restart_main(image.entry,image.gp);
    // _start receives argv[0] (module name), then supplied NUL-separated arguments.
    U str=0x1ff400,table=0x1ff000,argc=0;
    auto arg=[&](const B* p,std::size_t n){if(argc>=64||str+n+1>0x1ff800)throw std::runtime_error("IOP argv bounds");for(unsigned i=0;i<4;++i)ram[table+argc*4+i]=B(str>>(i*8));++argc;std::copy_n(p,n,ram.begin()+str);str+=n;ram[str++]=0;};
    arg(reinterpret_cast<const B*>(image.name.data()),image.name.size());
    for(std::size_t i=0;i<args.size();){auto e=std::find(args.begin()+i,args.end(),0);arg(args.data()+i,e-(args.begin()+i));i=e-args.begin()+1;}
    std::fill_n(ram.begin()+table+argc*4,4,0);sync.cpu().r[4]=argc;sync.cpu().r[5]=table;
    return run(ram,limit,&image,heap);
    }
    IopStartResult run(std::vector<B>& ram,unsigned limit=100000,const IopImage* startup=nullptr,IopAllocations* heap=nullptr){
    IopStartResult out;
    bool local_only=startup!=nullptr;const bool initial_intr=intr_enabled;unsigned calls=0,duplicates=0,suspends=0,resumes=0;
    auto snapshot=[&](){out.clean_duplicate_exit=local_only&&intr_enabled==initial_intr&&duplicates==1&&((calls==1&&!suspends&&!resumes)||(calls==3&&suspends==1&&resumes==1))&&out.result==1&&(out.stop==IopStartResult::Stop::returned||out.stop==IopStartResult::Stop::quiescent);out.sio2_control=sio2.control();out.waiting=sync.waiting();for(auto& [name,lib]:libraries)out.libraries.emplace(name,lib.table);return out;};
    auto physical=[](U a){return a>=0x80000000&&a<0xc0000000?a&0x1fffffffu:a;};
    U last_bus_address=0,last_bus_value=0;unsigned last_bus_width=0;bool last_bus_write=false;
    auto read=[&](U a,unsigned n){a=physical(a);last_bus_address=a;last_bus_width=n;last_bus_write=false;if(a==0x1f801404&&n==4)return spu_bus_address;if(a==0x1f801014&&n==4)return spu_bus_delay;if(a==0x1f80140c&&n==4)return spu_bus2_address;if(a==0x1f801414&&n==4)return spu_bus2_delay;if((a==0x1f8010f0||a==0x1f801570)&&n==4){U v=0;unsigned base=a==0x1f8010f0?0:7;for(unsigned i=0;i<7;++i)v|=(dma_priority[base+i]|(dma_enabled[base+i]?8u:0u))<<(4*i);return v;}if((n==4||n==2)&&((a>=0x1f8010c0&&a<=0x1f8010ca)||(a>=0x1f801500&&a<=0x1f80150a))&&!(a&(n-1))){U core=a>=0x1f801500,off=a-(core?0x1f801500:0x1f8010c0),v=spu_dma[core][off/4];return n==4?v:(v>>((off&2)*8))&0xffff;}if(IopSpu2::handles(a))return spu2.read(a,n);if(IopSio2::handles(a))return sio2.read(a,n);if(a&(n-1)||std::uint64_t(a)+n>ram.size())throw std::out_of_range("IOP bus");U v=0;for(unsigned i=0;i<n;++i)v|=U(ram[a+i])<<(8*i);return v;};
    auto write=[&](U a,U v,unsigned n){a=physical(a);last_bus_address=a;last_bus_value=v;last_bus_width=n;last_bus_write=true;if(startup&&!(a>=startup->base&&std::uint64_t(a)+n<=std::uint64_t(startup->base)+startup->bytes.size())&&!(a>=0x1ff800&&std::uint64_t(a)+n<=0x200000))local_only=false;if(a==0x1f801404&&n==4){if((v&0x1fffffffu)!=0x1f900000u)throw std::out_of_range("SPU2 remap unsupported");spu_bus_address=v;return;}if(a==0x1f801014&&n==4){spu_bus_delay=v;return;}if(a==0x1f80140c&&n==4){if((v&0x1fffffffu)!=0x1f900800u)throw std::out_of_range("SPU2 secondary remap unsupported");spu_bus2_address=v;return;}if(a==0x1f801414&&n==4){spu_bus2_delay=v;return;}if((a==0x1f8010f0||a==0x1f801570)&&n==4){unsigned base=a==0x1f8010f0?0:7;for(unsigned i=0;i<7;++i){dma_priority[base+i]=(v>>(4*i))&7;dma_enabled[base+i]=(v>>(4*i+3))&1;}return;}if((n==4||n==2)&&((a>=0x1f8010c0&&a<=0x1f8010ca)||(a>=0x1f801500&&a<=0x1f80150a))&&!(a&(n-1))){U core=a>=0x1f801500,off=a-(core?0x1f801500:0x1f8010c0),index=off/4,shift=(off&2)*8;if(n==2)v=(spu_dma[core][index]&~(0xffffu<<shift))|((v&0xffff)<<shift);if(spu_dma_remaining[core])throw std::out_of_range("SPU2 DMA register write while busy");if(index==2&&(v&0x1000000)){
        const U madr=spu_dma[core][0]&0xffffffu,bcr=spu_dma[core][1];const std::uint64_t bytes=std::uint64_t(bcr&65535)*(bcr>>16)*4;
        if(v!=0x1000201||!dma_enabled[core?7:4]||!bytes||(madr&3)||madr>ram.size()||bytes>ram.size()-madr)throw std::out_of_range("unsupported SPU2 DMA transfer");
        spu2.dma_begin(core);if(spu2.auto_dma(core)){if(bytes%1024||1024%((bcr&65535)*4))throw std::out_of_range("unsupported partial AutoDMA block");spu_dma[core][0]=madr;spu_dma[core][2]=v;spu_dma_remaining[core]=U(bytes);pump_spu_dma(core,ram);}
        else{spu2.dma_write(core,ram.data()+madr,std::size_t(bytes));spu_dma[core][0]=madr+U(bytes);spu_dma[core][2]=v;finish_spu_dma(core);}return;
    }spu_dma[core][index]=v;return;}if(IopSpu2::handles(a)){spu2.write(a,v,n);return;}if(IopSio2::handles(a)){sio2.write(a,v,n);if(a==0x1f808268&&n==4){if(v&1){auto out=sio2.take_dma_output();if(sio_dma[1].armed){auto& d=sio_dma[1];if(out.size()!=d.block*d.count)throw std::out_of_range("SIO2 DMA output size");std::copy(out.begin(),out.end(),ram.begin()+d.address);}else if(!out.empty())throw std::out_of_range("SIO2 DMA output unarmed");for(auto& d:sio_dma)d.armed=false;}else if(v&0xc){for(auto& d:sio_dma)d.armed=false;}}return;}if(a&(n-1)||std::uint64_t(a)+n>ram.size())throw std::out_of_range("IOP bus");for(unsigned i=0;i<n;++i)ram[a+i]=B(v>>(8*i));};
    for(;out.steps<limit;++out.steps){
        tick_timers(1);delay_ready=false;try{tick_audio(1,ram);}catch(const std::exception& ex){out.stop=IopStartResult::Stop::bus;out.detail=ex.what();return snapshot();}
        if(!irq_saved&&!sync.schedule(intr_enabled)){
            if(begin_spu_irq()||begin_alarm())continue;
            if((sync.has_delay()||next_alarm)&&(active_rpc||sync.threads[1].state!=IopSync::State::finished))continue;
            out.waiting=sync.waiting();
            out.stop=sync.threads[1].state==IopSync::State::finished?(out.waiting?IopStartResult::Stop::quiescent:IopStartResult::Stop::returned):IopStartResult::Stop::blocked;
            return snapshot();
        }
        auto& c=sync.cpu();out.pc=c.pc;
        if(sync.current!=1||(startup&&c.pc!=IopSync::return_pc&&(c.pc<startup->base||std::uint64_t(c.pc)+4>std::uint64_t(startup->base)+startup->bytes.size())))local_only=false;
        if(c.pc==irq_return){
            if(!irq_saved||irq_thread!=sync.current||c.delay){out.stop=IopStartResult::Stop::bus;out.detail="invalid IOP IRQ return";return snapshot();}
            if(active_alarm){auto& a=alarms[active_alarm-1];if(a.handler&&c.r[2])a.deadline=system_ticks+c.r[2];else a={};active_alarm=0;refresh_alarms();}
            if(timer_irq){auto& t=hard_timers[timer_irq-1];if(c.r[2])t.compare=c.r[2];else t.running=false;timer_irq=0;}
            c=*irq_saved;irq_saved.reset();if(external_irq){external_irq=false;out.stop=IopStartResult::Stop::irq_done;return snapshot();}continue;
        }
        if(begin_spu_irq()||begin_alarm())continue;
        if(!irq_saved&&intr_enabled&&!c.delay&&sio2.pending_irq()&&irq[17].enabled&&irq[17].handler){
            irq_saved=c;irq_thread=sync.current;c.pc=irq[17].handler;c.r[4]=irq[17].arg;c.r[29]=0x1f8000;c.r[31]=irq_return;c.load_reg=0;continue;
        }
        if(c.pc==driver_return){
            auto it=driver_calls.find(sync.current);
            if(it==driver_calls.end()||c.delay){out.stop=IopStartResult::Stop::bus;out.detail="invalid driver return";return snapshot();}
            auto call=it->second;driver_calls.erase(it);U result=c.r[2];
            if(result==0){if(call.add)drivers.emplace(call.name,call.device);else drivers.erase(call.name);}
            c=call.saved;IopSync::complete(c,result);continue;
        }
        if(c.pc==rpc_return){
            if(!active_rpc||active_rpc->tid!=sync.current||c.delay){out.stop=IopStartResult::Stop::bus;out.detail="invalid RPC return";return snapshot();}
            out.result=c.r[2];c=active_rpc->saved;sync.park_rpc(active_rpc->queue);active_rpc.reset();out.stop=IopStartResult::Stop::rpc_done;return snapshot();
        }
        if(c.pc==IopSync::return_pc){if(irq_saved){out.stop=IopStartResult::Stop::bus;out.detail="invalid IRQ exit";return snapshot();}if(sync.current==1)out.result=c.r[2];sync.finish();if(!sync.schedule(intr_enabled)){out.waiting=sync.waiting();out.stop=sync.threads[1].state==IopSync::State::finished?(out.waiting?IopStartResult::Stop::quiescent:IopStartResult::Stop::returned):IopStartResult::Stop::blocked;return snapshot();}continue;}
        if(auto it=imports.find(c.pc);it!=imports.end()){
            const auto& imp=it->second;++calls;
            if(imp.library=="loadcore"&&imp.ordinal==6&&!c.delay){
                const U table=c.r[4];
                try{
                    if(!mapped(table,36)||(table&3)||read(table,4)!=0x41c00000||read(table+4,4)!=0)throw std::runtime_error("bad export header");
                    std::string name;for(unsigned j=0;j<8;++j){char ch=char(read(table+12+j,1));if(!ch)break;name+=ch;}
                    if(name.empty())throw std::runtime_error("empty export name");
                    if(libraries.count(name)){++duplicates;IopSync::complete(c,0xffffffffu);continue;}
                    Library lib{table,read(table+8,4)&0xffffu,{}};
                    for(unsigned j=0;j<256;++j){U slot=table+20+4*j;if(!mapped(slot,4))throw std::runtime_error("export table bounds");U ptr=read(slot,4);if(!ptr)break;if((ptr&3)||!mapped(ptr,4))throw std::runtime_error("bad export pointer");lib.entries.push_back(ptr);}
                    if(lib.entries.size()<4||lib.entries.size()==256)throw std::runtime_error("export table length");
                    libraries.emplace(name,std::move(lib));
                    if(c.load_reg&&c.load_reg!=2)c.r[c.load_reg]=c.load_value;
                    c.load_reg=0;c.r[2]=0;c.pc=c.r[31];continue;
                }catch(const std::exception& ex){out.stop=IopStartResult::Stop::bus;out.detail=ex.what();return snapshot();}
            }
            if(!c.delay){
                if(auto lib=libraries.find(imp.library);lib!=libraries.end()){
                    if((lib->second.version>>8)!=(imp.version>>8)||lib->second.version<imp.version||imp.ordinal>=lib->second.entries.size()){out.stop=IopStartResult::Stop::import;out.detail=imp.library+": version/ordinal";return snapshot();}
                    if(c.load_reg)c.r[c.load_reg]=c.load_value;c.load_reg=0;c.pc=lib->second.entries[imp.ordinal];continue;
                }
                if(irq_saved&&!((imp.library=="thevent"&&imp.ordinal==7)||(imp.library=="thsemap"&&imp.ordinal==7)||(imp.library=="thbase"&&(imp.ordinal==26||imp.ordinal==36||imp.ordinal==38))||(imp.library=="intrman"&&imp.ordinal==23))){out.stop=IopStartResult::Stop::import;out.detail="unsupported IRQ import "+imp.library+":"+std::to_string(imp.ordinal);return snapshot();}
                const U a=c.r[4],b=c.r[5],d=c.r[6],e=c.r[7];
                auto complete=[&](U result){IopSync::complete(c,result);};
                auto check=[](bool ok){if(!ok)throw std::runtime_error("invalid IOP service arguments");};
                try{
                    if(imp.library=="loadcore"&&(imp.ordinal==4||imp.ordinal==5)){complete(c.r[2]);continue;} // unified RAM, no caches
                    else if(imp.library=="loadcore"&&imp.ordinal==27){
                        // Original LOADCORE updates the two reboot handling bits
                        // in an export table. The reboot policy is not executed.
                        check(mapped(a,20)&&!(a&3)&&(read(a,4)==0x41c00000u||std::any_of(libraries.begin(),libraries.end(),[&](const auto& item){return item.second.table==a;})));
                        write(a+10,(read(a+10,2)&~6u)|(b&6u),2);complete(0);continue;
                    }else if(imp.library=="sifman"&&imp.ordinal==29){complete(sif_initialized?1:0);continue;
                    }else if(imp.library=="sifman"&&imp.ordinal==7){
                        check(sif_initialized&&b&&b<=32&&!(a&3)&&std::uint64_t(a)+b*16<=ram.size()&&last_dma<0x7fffffffu);
                        std::vector<DmaWrite> batch;std::size_t total=outbound_bytes;
                        for(U j=0;j<b;++j){const U p=a+j*16,src=physical(read(p,4)),dest=read(p+4,4),len=read(p+8,4),attr=read(p+12,4);
                            U dst=physical(dest);if((dest>=0x20000000u&&dest<0x22000000u)||(dest>=0x30100000u&&dest<0x32000000u))dst=dest&0x01ffffffu;
                            check(!attr&&len&&!(src&3)&&!(dst&15)&&!(len&15)&&std::uint64_t(src)+len<=ram.size()&&std::uint64_t(dst)+len<=ee_ram_size&&total+len<=0x100000u);
                            batch.push_back({dst,std::vector<B>(ram.begin()+src,ram.begin()+src+len)});total+=len;
                        }
                        for(auto& t:batch)outbound.push_back(std::move(t));outbound_bytes=total;complete(++last_dma);continue;
                    }else if(imp.library=="sifman"&&imp.ordinal==8){
                        check(a&&a<=last_dma);complete(0xffffffffu);continue; // synchronous staged copy
                    }else if(imp.library=="vblank"&&(imp.ordinal==4||imp.ordinal==5)){
                        check(intr_enabled&&!irq_saved);sync.wait_vblank(imp.ordinal-4);continue;
                    }else if(imp.library=="vblank"&&(imp.ordinal==8||imp.ordinal==9)){
                        check(a<=1);
                        if(imp.ordinal==8){check(b<=127&&mapped(d,4)&&!(d&3)&&vblank_handlers.size()<32);
                            check(std::none_of(vblank_handlers.begin(),vblank_handlers.end(),[&](const auto& h){return h.end==a&&h.pc==d;}));
                            vblank_handlers.push_back({a,b,d,e,c.r[28]});std::stable_sort(vblank_handlers.begin(),vblank_handlers.end(),[](const auto& x,const auto& y){return x.priority<y.priority;});
                        }else{auto h=std::find_if(vblank_handlers.begin(),vblank_handlers.end(),[&](const auto& x){return x.end==a&&x.pc==b;});check(h!=vblank_handlers.end());vblank_handlers.erase(h);}
                        complete(0);continue;
                    }else if(imp.library=="cdvdman"&&imp.ordinal==50&&a==0xfffffff5u){
                        // sceCdSC(-11): shared event object initialized by CDVDMAN.
                        if(!cdvd_event)cdvd_event=sync.create_event(2,0x29);
                        complete(cdvd_event);continue;
                    }else if(imp.library=="secrman"&&(imp.ordinal==4||imp.ordinal==5)){
                        check(!a||(!(a&3)&&mapped(a,4)));
                        if(imp.ordinal==4)mc_command_handler=a;else mc_device_handler=a;
                        complete(c.r[2]);continue;
                    }else if(imp.library=="modload"&&imp.ordinal==13){
                        check(!a||(!(a&3)&&mapped(a,4)));kelf_path_handler=a;complete(c.r[2]);continue;
                    }else if(imp.library=="ioman"&&(imp.ordinal==20||imp.ordinal==21)){
                        const bool add=imp.ordinal==20;
                        check(!driver_calls.count(sync.current));
                        if(add)check(mapped(a,20)&&!(a&3));
                        U p=add?read(a,4):a;std::string name;
                        for(unsigned j=0;j<32;++j){check(mapped(p+j,1));auto ch=read(p+j,1);if(!ch)break;name+=char(ch);}
                        check(!name.empty()&&name.size()<32);
                        auto found=drivers.find(name);
                        if((add&&found!=drivers.end())||(!add&&found==drivers.end())){complete(0xffffffffu);continue;}
                        U device=add?a:found->second,ops=read(device+16,4);
                        check(mapped(ops,8)&&!(ops&3));U fn=read(ops+(add?0:4),4);
                        check(mapped(fn,4)&&!(fn&3));
                        driver_calls.emplace(sync.current,DriverCall{c,name,device,add});
                        if(c.load_reg)c.r[c.load_reg]=c.load_value;c.load_reg=0;
                        c.r[4]=device;c.r[31]=driver_return;c.pc=fn;continue;
                    }else if(imp.library=="sysmem"&&imp.ordinal==4&&heap){
                        const U ptr=iop_allocate(*heap,ram,b,a,d,256);if(ptr){guest_allocations.insert(ptr);local_only=false;}complete(ptr);continue;
                    }else if(imp.library=="sysmem"&&imp.ordinal==5&&heap){
                        if(!guest_allocations.count(a)||!heap->erase(a)){complete(0xffffffffu);continue;}
                        guest_allocations.erase(a);local_only=false;complete(0);continue;
                    }else if(((imp.library=="sysmem"&&imp.ordinal==14)||(imp.library=="stdio"&&imp.ordinal==4))){
                        // Bounded guest debug output; never use guest text as a host format string.
                        auto str=[&](U addr){check(addr<ram.size());auto limit=ram.begin()+std::min<std::size_t>(ram.size(),std::size_t(addr)+1024);auto end=std::find(ram.begin()+addr,limit,0);check(end!=limit);return std::string(ram.begin()+addr,end);};
                        auto fmt=str(a);std::string message;unsigned arg=0;
                        auto next=[&](){if(arg<3)return c.r[5+arg++];const U sp=c.r[29];U off=16+(arg++-3)*4;check(sp<=ram.size()&&off<=ram.size()-sp&&4<=ram.size()-sp-off);return read(sp+off,4);};
                        for(std::size_t j=0;j<fmt.size();++j){char ch=fmt[j];if(ch!='%'){message+=ch;continue;}check(++j<fmt.size());ch=fmt[j];if(ch=='%')message+='%';else if(ch=='s')message+=str(next());else if(ch=='c')message+=char(next());else if(ch=='u')message+=std::to_string(next());else if(ch=='d'||ch=='i'){U v=next();message+=std::to_string(std::int64_t(v)-(v&0x80000000u?0x100000000LL:0));}else if(ch=='x'||ch=='X'){U v=next();std::string digits;const char* table=ch=='x'?"0123456789abcdef":"0123456789ABCDEF";do{digits+=table[v&15];v>>=4;}while(v);message.append(digits.rbegin(),digits.rend());}else check(false);check(message.size()<=4096);}
                        debug_log_+=message;if(debug_log_.size()>8192)debug_log_.erase(0,debug_log_.size()-8192);
                        complete(U(message.size()));continue;
                    }else if(imp.library=="sysclib"){
                        auto range=[&](U p,U n){return p<=ram.size()&&n<=ram.size()-p;};
                        switch(imp.ordinal){
                        case 8:{U ch=a&255,flags=0;bool upper=ch>='A'&&ch<='Z',lower=ch>='a'&&ch<='z',digit=ch>='0'&&ch<='9';
                            if(upper)flags|=1;if(lower)flags|=2;if(digit)flags|=4;if(ch==' '||(ch>=9&&ch<=13))flags|=8;if(ch>=33&&ch<=126&&!upper&&!lower&&!digit)flags|=16;if(ch<32||ch==127)flags|=32;if((ch>='A'&&ch<='F')||(ch>='a'&&ch<='f'))flags|=64;if(ch==' ')flags|=128;complete(flags);continue;}
                        case 22:case 29:{
                            U lim=imp.ordinal==29?d:static_cast<U>(ram.size());U result=0;bool ended=lim==0;
                            for(U j=0;j<lim;++j){check(range(a,j+1)&&range(b,j+1));U x=ram[a+j],y=ram[b+j];if(x!=y){result=x-y;ended=true;break;}if(!x){ended=true;break;}if(j+1==lim&&imp.ordinal==29)ended=true;}
                            check(ended);complete(result);continue;
                        }
                        case 36:{check(a<ram.size()&&(d==0||(d>=2&&d<=36))&&(!b||(!(b&3)&&range(b,4))));
                            auto limit=ram.begin()+std::min<std::size_t>(ram.size(),std::size_t(a)+4096);auto end=std::find(ram.begin()+a,limit,0);check(end!=limit);
                            std::string text(ram.begin()+a,end);char* tail=nullptr;auto value=std::strtoll(text.c_str(),&tail,int(d));
                            if(b)write(b,a+U(tail-text.c_str()),4);complete(U(std::max(-2147483648LL,std::min(2147483647LL,value))));continue;}
                        case 27:{check(a<ram.size());auto end=std::find(ram.begin()+a,ram.end(),0);check(end!=ram.end());complete(U(end-(ram.begin()+a)));continue;}
                        case 14:check(range(a,d));std::fill_n(ram.begin()+a,d,B(b));complete(a);continue;
                        case 17:check(range(a,b));std::fill_n(ram.begin()+a,b,0);complete(c.r[2]);continue;
                        case 12:case 13:check(range(a,d)&&range(b,d));std::memmove(ram.data()+a,ram.data()+b,d);complete(a);continue;
                        case 11:{check(range(a,d)&&range(b,d));int v=std::memcmp(ram.data()+a,ram.data()+b,d);complete(U(v<0?-1:v>0?1:0));continue;}
                        }
                    }else if(imp.library=="sifcmd"){
                        switch(imp.ordinal){
                        case 14:check(sif_initialized&&a==0);rpc_initialized=true;complete(0);continue;
                        case 19:{
                            check(rpc_initialized&&b==sync.current&&b>1&&mapped(a,24)&&!(a&3)&&!queues.count(a));
                            queues.emplace(a,Queue{b,0});for(unsigned j=0;j<6;++j)write(a+j*4,j==0?b:0,4);complete(a);continue;
                        }
                        case 17:{
                            const U sp=c.r[29];check(sp<=0x1fffe0u&&sp>=stack_bottom&&!(sp&3));
                            const U cf=read(sp+16,4),cb=read(sp+20,4),qd=read(sp+24,4);
                            auto q=queues.find(qd);
                            check(rpc_initialized&&!cf&&!cb&&q!=queues.end()&&q->second.tid==sync.current&&mapped(a,68)&&!(a&3)&&mapped(d,4)&&!(d&3)&&mapped(e,4)&&!(e&3)&&!servers.count(a)&&!binding(b));
                            servers.emplace(a,Server{b,a,d,e,qd});
                            const U words[]={b,d,e,0,0,0,0,0,0,0,0,0,0,0,q->second.head,0,qd};
                            for(unsigned j=0;j<17;++j)write(a+j*4,words[j],4);
                            q->second.head=a;write(qd+8,a,4);complete(0);continue;
                        }
                        case 22:{auto q=queues.find(a);check(q!=queues.end()&&q->second.tid==sync.current&&q->second.head);sync.park_rpc(a);continue;}
                        }
                    }else if(imp.library=="thevent"){
                        switch(imp.ordinal){
                        case 4:complete(sync.create_event(read(a,4),read(a+8,4)));continue;
                        case 6:case 7:sync.event_set(a,b,write);complete(0);continue;
                        case 8:case 9:sync.event_clear(a,b);complete(0);continue;
                        case 10:sync.event_wait(a,b,d,e,write);continue;
                        }
                    }else if(imp.library=="thbase"){
                        switch(imp.ordinal){
                        case 4:check(mapped(read(a+8,4),4));complete(sync.create_thread(read(a,4),read(a+8,4),read(a+12,4),read(a+16,4),c.r[28],read(a+4,4)));continue;
                        case 6:sync.start_thread(a,b);complete(0);continue;
                        case 8:check(sync.current!=1);sync.finish();continue;
                        case 20:complete(sync.current);continue;
                        case 24:sync.sleep_thread();continue;
                        case 25:case 26:complete(sync.wake_thread(a));continue;
                        case 33:check(intr_enabled&&!irq_saved);sync.delay_thread(system_ticks,a);continue;
                        case 34:check(a&&!(a&3)&&a<=ram.size()-8);write(a,U(system_ticks),4);write(a+4,U(system_ticks>>32),4);complete(0);continue;
                        case 35:case 36:{
                            check(a&&!(a&3)&&a<=ram.size()-8&&b&&!(b&3)&&mapped(b,4));
                            const auto ticks=std::uint64_t(read(a,4))|(std::uint64_t(read(a+4,4))<<32);
                            check(ticks&&ticks<=UINT64_MAX-system_ticks);
                            auto it=std::find_if(alarms.begin(),alarms.end(),[](auto x){return !x.handler;});
                            if(it==alarms.end()){complete(U(-1));continue;}
                            *it={b,d,c.r[28],system_ticks+ticks};refresh_alarms();complete(0);continue;
                        }
                        case 37:case 38:{
                            auto it=std::find_if(alarms.begin(),alarms.end(),[&](auto x){return x.handler==a&&x.arg==b&&x.handler;});
                            if(it==alarms.end()){complete(U(-1));continue;}
                            if(active_alarm&&unsigned(it-alarms.begin())+1==active_alarm){complete(U(-1));continue;}
                            *it={};refresh_alarms();complete(0);continue;
                        }
                        case 39:{check(b&&!(b&3)&&b<=ram.size()-8);auto ticks=std::uint64_t(a)*36864/1000;write(b,U(ticks),4);write(b+4,U(ticks>>32),4);complete(c.r[2]);continue;}
                        case 40:{check(a&&!(a&3)&&a<=ram.size()-8&&(!b||(!(b&3)&&b<=ram.size()-4))&&(!d||(!(d&3)&&d<=ram.size()-4)));auto ticks=std::uint64_t(read(a,4))|(std::uint64_t(read(a+4,4))<<32);if(b)write(b,U(ticks/36864000),4);if(d)write(d,U((ticks%36864000)*1000/36864),4);complete(c.r[2]);continue;}
                        case 22:{
                            check(b&&!(b&3)&&b<=ram.size()&&68<=ram.size()-b);
                            const auto status=sync.thread_status(a);
                            for(unsigned i=0;i<status.size();++i)write(b+i*4,status[i],4);
                            complete(0);continue;
                        }
                        }
                    }else if(imp.library=="thsemap"){
                        switch(imp.ordinal){
                        case 4:complete(sync.create_sema(read(a,4),read(a+8,4),read(a+12,4)));continue;
                        case 6:case 7:sync.sema_signal(a);complete(0);continue;
                        case 8:sync.sema_wait(a);continue;
                        }
                    }else if(imp.library=="intrman"){
                        switch(imp.ordinal){
                        case 4:check(a<irq.size()&&!irq[a].handler&&mapped(d,4)&&!(d&3)&&b<=2);irq[a]={b,d,e,irq[a].enabled,c.r[28]};complete(0);continue;
                        case 5:if(a>=irq.size()){complete(U(-101));continue;}if(!irq[a].handler){complete(U(-105));continue;}irq[a]={};complete(0);continue;
                        case 6:check(a<irq.size());irq[a].enabled=true;complete(0);continue;
                        case 7:check(a<irq.size());if(b)write(b,irq[a].enabled?1:0,4);irq[a].enabled=false;complete(0);continue;
                        case 17:++suspends;write(a,intr_enabled?1:0,4);intr_enabled=false;complete(0);continue;
                        case 18:++resumes;check(a<=1);intr_enabled=a!=0;complete(0);continue;
                        case 23:complete(irq_saved?1:0);continue;
                        }
                    }else if(imp.library=="timrman"){
                        // Only system-clock timers. IDs are one-based hardware indices.
                        if(imp.ordinal==4){
                            check(a==1&&(b==16||b==32)&&(d==1||d==8||d==16||d==256));
                            U result=0;for(unsigned i=0;i<6;++i){if((i<3?16u:32u)!=b||hard_timers[i].prescale)continue;
                                if((i<2||i==3)&&d!=1)continue;if(i==2&&d!=1&&d!=8)continue;if(i>=4&&d==8)continue;
                                hard_timers[i].prescale=d;result=i+1;break;}
                            complete(result);continue;
                        }
                        check(a&&a<=hard_timers.size()&&hard_timers[a-1].prescale);
                        auto& t=hard_timers[a-1];
                        switch(imp.ordinal){
                        case 6:t={};complete(0);continue;
                        case 7:check(b==0);t.mode=b;t.count=0;complete(c.r[2]);continue;
                        case 8:complete(t.mode);continue;
                        case 9:t.count=a<=3?b&65535:b;complete(c.r[2]);continue;
                        case 10:complete(t.count);continue;
                        case 11:t.compare=a<=3?b&65535:b;complete(c.r[2]);continue;
                        case 12:complete(t.compare);continue;
                        case 16:complete(a<=3?a+3:a+11);continue;
                        case 20:check(b&&mapped(d,4)&&!(d&3));t.compare=b;t.handler=d;t.arg=e;t.gp=c.r[28];complete(0);continue;
                        case 22:check(b==1&&d==0&&e==t.prescale);t.count=t.phase=t.mode=0;t.running=false;complete(0);continue;
                        case 23:t.running=true;complete(0);continue;
                        case 24:t.running=false;complete(0);continue;
                        }
                    }else if(imp.library=="dmacman"){
                        switch(imp.ordinal){
                        case 28:{check(a==11||a==12);auto addr=physical(b);auto& ch=sio_dma[a-11];check(!ch.armed&&!(addr&3)&&d&&e&&std::uint64_t(d)*e<=1024&&std::uint64_t(addr)+std::uint64_t(d)*e*4<=ram.size());check(read(c.r[29]+16,4)==(a==11?1u:0u));ch={addr,d*4,e,true,false};complete(1);continue;}
                        case 32:{check(a==11||a==12);auto& ch=sio_dma[a-11];check(dma_enabled[a]&&ch.configured&&!ch.armed);if(a==11)sio2.dma_input(ram.data()+ch.address,ch.block,ch.count);else sio2.dma_output(ch.block,ch.count);ch.armed=true;complete(0);continue;}
                        case 33:check(a<dma_priority.size()&&b<8);dma_priority[a]=b;complete(0);continue;
                        case 34:case 35:check(a<dma_enabled.size());dma_enabled[a]=imp.ordinal==34;complete(0);continue;
                        }
                    }
                }catch(const std::exception& ex){out.stop=IopStartResult::Stop::bus;out.detail=imp.library+":"+std::to_string(imp.ordinal)+" "+ex.what();return snapshot();}
            }
            out.stop=IopStartResult::Stop::import;out.detail=imp.library+":"+std::to_string(imp.ordinal)+" a0="+std::to_string(c.r[4])+" a1="+std::to_string(c.r[5])+" a2="+std::to_string(c.r[6])+" a3="+std::to_string(c.r[7]);return snapshot();
        }
        if(!mapped(c.pc,4)){out.stop=IopStartResult::Stop::bus;out.detail="PC outside loaded modules";return snapshot();}
        auto s=c.step(read,write);if(s!=IopCpu::Stop::none){out.stop=s==IopCpu::Stop::bus?IopStartResult::Stop::bus:IopStartResult::Stop::opcode;if(s==IopCpu::Stop::bus)out.detail=std::string(last_bus_write?"write":"read")+" address="+std::to_string(last_bus_address)+" width="+std::to_string(last_bus_width)+" value="+std::to_string(last_bus_value)+" spu0madr="+std::to_string(spu_dma[0][0])+" bcr="+std::to_string(spu_dma[0][1]);else out.detail="opcode="+std::to_string(read(c.pc,4));return snapshot();}
    }
    out.pc=sync.cpu().pc;out.detail="budget dma0="+std::to_string(spu_dma_remaining[0])+" dma1="+std::to_string(spu_dma_remaining[1])+" intr="+std::to_string(intr_enabled)+" irq="+std::to_string(bool(irq_saved));return snapshot();
    }
};
inline IopStartResult trial_iop_start(const IopImage& image,unsigned limit=100000){
    std::vector<std::uint8_t> ram(0x200000);IopMachine machine;
    return machine.load(image,ram,{},limit);
}
}
