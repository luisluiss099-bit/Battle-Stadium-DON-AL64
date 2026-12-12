#pragma once
#include "iop_cpu.hpp"
#include <array>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
namespace al64 {
// Cooperative IOP scheduler: all guest contexts remain in this instance.
class IopSync {
public:
    using U=std::uint32_t;
    enum class State {free,dormant,ready,running,event,sema,rpc,vblank,sleep,delay,finished};
    struct Thread {IopCpu cpu{};State state=State::free;U entry=0,sp=0,gp=0,priority=0,id=0,bits=0,mode=0,out=0,attr=0,option=0,stack_base=0,stack_size=0,initial_priority=0,wakeup=0;std::uint64_t ticket=0,deadline=0;};
    struct Event {bool used=false;U attr=0,bits=0;};
    struct Sema {bool used=false;U attr=0,count=0,max=0;};
    std::array<Thread,32> threads{};
    std::array<Event,64> events{};
    std::array<Sema,64> semas{};
    U current=1;
    static constexpr U return_pc=0xfffffff0u;
private:
    U bottom_,top_;
    std::uint64_t ticket_=1,next_deadline_=0;
    void ready(Thread& t){t.state=State::ready;t.ticket=ticket_++;}
    static void require(bool b){if(!b)throw std::runtime_error("invalid IOP synchronization request");}
    static bool match(U value,U mask,U mode){return (mode&1)?(value&mask)!=0:(value&mask)==mask;}
    template<class T> static U slot(const T& a){for(U i=1;i<a.size();++i)if(!a[i].used)return i;throw std::runtime_error("IOP object table full");}
    static bool ramword(U p){return !(p&3)&&p<=0x1ffffc;}
public:
    IopSync(U bottom,U top,U entry,U gp){
        require(bottom<=top&&top<=0x1f0000);
        bottom_=bottom;top_=top;
        auto& t=threads[1];t.state=State::running;t.priority=t.initial_priority=64;t.attr=0x02000000;t.entry=entry;t.gp=gp;t.stack_base=0x1ff800;t.stack_size=0x800;t.sp=0x1fffe0;t.cpu.pc=entry;t.cpu.r[28]=gp;t.cpu.r[29]=0x1fffe0;t.cpu.r[31]=return_pc;
    }
    void restart_main(U entry,U gp){
        require(threads[1].state==State::finished);
        auto& t=threads[1];t={};t.state=State::running;t.priority=t.initial_priority=64;t.attr=0x02000000;t.entry=entry;t.gp=gp;t.stack_base=0x1ff800;t.stack_size=0x800;t.sp=0x1fffe0;t.cpu.pc=entry;t.cpu.r[28]=gp;t.cpu.r[29]=0x1fffe0;t.cpu.r[31]=return_pc;current=1;
    }
    IopCpu& cpu(){return threads.at(current).cpu;}
    static void complete(IopCpu& c,U value){if(c.load_reg&&c.load_reg!=2)c.r[c.load_reg]=c.load_value;c.load_reg=0;c.r[2]=value;c.pc=c.r[31];}
    U create_thread(U attr,U entry,U size,U priority,U gp,U option=0){
        require((attr==0x02000000u||attr==0x01000000u)&&entry&&!(entry&3)&&entry<bottom_&&size>=64&&size<=0x100000&&priority>=1&&priority<=126);
        size=(size+15)&~15u;require(top_-bottom_>=size);
        U id=2;while(id<threads.size()&&threads[id].state!=State::free)++id;require(id<threads.size());
        auto& t=threads[id];t.state=State::dormant;t.entry=entry;t.priority=t.initial_priority=priority;t.attr=attr;t.option=option;t.sp=top_-16;t.gp=gp;top_-=size;t.stack_base=top_;t.stack_size=size;return id;
    }
    std::array<U,17> thread_status(U id)const{
        if(!id)id=current;
        require(id<threads.size()&&threads[id].state!=State::free);
        const auto& t=threads[id];
        const U status=t.state==State::running?1:t.state==State::ready?2:
            (t.state==State::event||t.state==State::sema||t.state==State::rpc||t.state==State::vblank||t.state==State::sleep||t.state==State::delay)?4:16;
        const U wait=t.state==State::event?4:t.state==State::sema?3:t.state==State::delay?2:(t.state==State::rpc||t.state==State::vblank||t.state==State::sleep)?1:0;
        return {t.attr,t.option,status,t.entry,t.stack_base,t.stack_size,t.gp,t.initial_priority,t.priority,wait,
            (wait==3||wait==4)?t.id:0,t.wakeup,0,0,0,0,0};
    }
    void start_thread(U id,U arg){require(id>1&&id<threads.size()&&threads[id].state==State::dormant);auto& t=threads[id];t.cpu={};t.cpu.pc=t.entry;t.cpu.r[4]=arg;t.cpu.r[28]=t.gp;t.cpu.r[29]=t.sp;t.cpu.r[31]=return_pc;ready(t);}
    U create_event(U attr,U bits){require(attr==0||attr==2);U id=slot(events);events[id]={true,attr,bits};return id;}
    U create_sema(U attr,U initial,U max){require(attr<=1&&max&&max<=0x7fffffffu&&initial<=max);U id=slot(semas);semas[id]={true,attr,initial,max};return id;}
    void event_clear(U id,U bits){require(id&&id<events.size()&&events[id].used);events[id].bits&=bits;}
    void event_set(U id,U bits,const IopCpu::Write& write){
        require(id&&id<events.size()&&events[id].used);auto& e=events[id];e.bits|=bits;
        for(;;){U best=0;for(U i=1;i<threads.size();++i){const auto& t=threads[i];if(t.state==State::event&&t.id==id&&match(e.bits,t.bits,t.mode)&&(!best||t.ticket<threads[best].ticket))best=i;}if(!best)break;
            auto& t=threads[best];if(t.out)write(t.out,e.bits,4);if(t.mode&16)e.bits=0;ready(t);
        }
    }
    void event_wait(U id,U bits,U mode,U out,const IopCpu::Write& write){
        require(id&&id<events.size()&&events[id].used&&bits&&!(mode&~17u)&&(!out||ramword(out)));
        auto& e=events[id];auto& t=threads[current];
        if(match(e.bits,bits,mode)){if(out)write(out,e.bits,4);if(mode&16)e.bits=0;complete(t.cpu,0);return;}
        if(!e.attr)for(auto& x:threads)require(x.state!=State::event||x.id!=id);
        complete(t.cpu,0);t.id=id;t.bits=bits;t.mode=mode;t.out=out;t.ticket=ticket_++;t.state=State::event;
    }
    void sema_wait(U id){require(id&&id<semas.size()&&semas[id].used);auto& s=semas[id];auto& t=threads[current];complete(t.cpu,0);if(s.count){--s.count;return;}t.id=id;t.ticket=ticket_++;t.state=State::sema;}
    void sema_signal(U id){
        require(id&&id<semas.size()&&semas[id].used);auto& s=semas[id];U best=0;
        for(U i=1;i<threads.size();++i){auto& t=threads[i];if(t.state!=State::sema||t.id!=id)continue;if(!best||(s.attr&&t.priority<threads[best].priority)||((!s.attr||t.priority==threads[best].priority)&&t.ticket<threads[best].ticket))best=i;}
        if(best)ready(threads[best]);else{require(s.count<s.max);++s.count;}
    }
    void delay_thread(std::uint64_t now,U usec){
        auto& t=threads[current];complete(t.cpu,0);
        if(!usec)return;
        t.deadline=now+(std::uint64_t(usec)*36864+999)/1000;
        t.state=State::delay;t.ticket=ticket_++;
        if(!next_deadline_||t.deadline<next_deadline_)next_deadline_=t.deadline;
    }
    bool has_delay()const{return next_deadline_!=0;}
    bool tick_delays(std::uint64_t now){
        if(!next_deadline_||now<next_deadline_)return false;
        next_deadline_=0;bool woke=false;
        for(auto& t:threads)if(t.state==State::delay){if(t.deadline<=now){t.deadline=0;ready(t);woke=true;}else if(!next_deadline_||t.deadline<next_deadline_)next_deadline_=t.deadline;}
        return woke;
    }
    void sleep_thread(){auto& t=threads[current];complete(t.cpu,0);if(t.wakeup){--t.wakeup;return;}t.state=State::sleep;t.ticket=ticket_++;}
    U wake_thread(U id){if(!id||id>=threads.size())return U(-1);auto& t=threads[id];if(t.state==State::free||t.state==State::dormant||t.state==State::finished)return U(-1);if(t.state==State::sleep)ready(t);else if(t.wakeup<0x7fffffff)++t.wakeup;else return U(-1);return 0;}
    void wait_vblank(U end){require(end<=1);auto& t=threads[current];complete(t.cpu,t.cpu.r[2]);t.id=end;t.state=State::vblank;t.ticket=ticket_++;}
    bool has_vblank(U end)const{for(auto& t:threads)if(t.state==State::vblank&&t.id==end)return true;return false;}
    void signal_vblank(U end){for(auto& t:threads)if(t.state==State::vblank&&t.id==end)ready(t);}
    void park_rpc(U queue){auto& t=threads[current];t.id=queue;t.state=State::rpc;}
    void resume_rpc(U tid,U entry,U fno,U buffer,U length,U return_address){
        require(tid>1&&tid<threads.size()&&threads[tid].state==State::rpc);
        auto& t=threads[tid];t.cpu.pc=entry;t.cpu.delay=false;t.cpu.load_reg=0;t.cpu.r[4]=fno;t.cpu.r[5]=buffer;t.cpu.r[6]=length;t.cpu.r[31]=return_address;ready(t);
    }
    void finish(){auto& t=threads[current];t.state=current==1?State::finished:State::dormant;t.wakeup=0;t.deadline=0;}
    bool schedule(bool allow_preempt=true){
        U next=0;for(U i=1;i<threads.size();++i){auto& t=threads[i];if(t.state==State::ready&&(!next||t.priority<threads[next].priority||(t.priority==threads[next].priority&&t.ticket<threads[next].ticket)))next=i;}
        auto& cur=threads[current];if(cur.state==State::running){if(!allow_preempt||!next||threads[next].priority>=cur.priority)return true;ready(cur);}
        if(!next)return false;current=next;threads[next].state=State::running;return true;
    }
    U waiting()const{U n=0;for(auto& t:threads)if(t.state==State::event||t.state==State::sema||t.state==State::rpc||t.state==State::vblank||t.state==State::sleep||t.state==State::delay)++n;return n;}
};
}
