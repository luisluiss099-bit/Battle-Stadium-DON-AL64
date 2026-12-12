#include "ee_kernel.hpp"
namespace al64 {
namespace {
using U32=std::uint32_t;using U64=std::uint64_t;
constexpr U32 auto_address=0xffffffffu;
constexpr U32 custom_return=0xfffffff0u,irq_return=0xffffffe0u;
constexpr U32 ram_end=static_cast<U32>(ee_ram_size);
bool in_ram(U32 a,U32 n){return U64(a)+n<=ram_end;}
bool valid_handler(const EeKernel& k,U32 address){
    if(!address||(address&3))return false;
    if(address>=0x80000000u&&address<0x80080000u){
        const auto p=address&0x1fffffffu;
        return p>=0x10000u&&(p<EeKernel::syscall_table||p>=EeKernel::syscall_table+2048);
    }
    return U64(address)+4<=k.image_end;
}
void write_word(EeMemory& m,U32 p,U32 v){const std::uint8_t b[]={std::uint8_t(v),std::uint8_t(v>>8),std::uint8_t(v>>16),std::uint8_t(v>>24)};m.write(p,b,4);}
void complete(EeCpu& c,U32 result){
    c.gpr[2].lo=U64(result)|((result&0x80000000u)?0xffffffff00000000ULL:0);
    c.pc+=4;
}
U32 pick_ready(const EeKernel& k){
    U32 best=0;
    for(U32 i=1;i<k.threads.size();++i){
        const auto& t=k.threads[i];
        if(!t.used||t.suspended||t.state!=ThreadState::ready)continue;
        if(!best||t.priority<k.threads[best].priority||
           (t.priority==k.threads[best].priority&&t.ticket<k.threads[best].ticket))best=i;
    }
    return best;
}
void ready(EeKernel& k,EeThread& t){t.state=ThreadState::ready;t.ticket=k.next_ticket++;}
void dispatch(EeKernel& k,EeCpu& c,U32 next){
    k.idle=false;k.current=next;k.threads[next].state=ThreadState::running;c=k.threads[next].context;
}
void maybe_switch(EeKernel& k,EeCpu& c,bool rotate=false){
    if(!k.thread_ready)return;
    if(k.idle){if(auto next=pick_ready(k))dispatch(k,c,next);return;}
    U32 next=pick_ready(k);auto& cur=k.threads[k.current];
    if(!next||k.threads[next].priority>cur.priority||
       (!rotate&&k.threads[next].priority==cur.priority))return;
    cur.context=c;ready(k,cur);dispatch(k,c,next);
}
void enter_irq(EeKernel& k,EeCpu& c){
    const auto& h=(k.irq_dma?k.dma_handlers[k.irq_cause]:k.irq_handlers[k.irq_cause])[k.irq_index];
    c=k.irq_saved;c.cop0_status|=2;c.gpr[4].lo=k.irq_cause;c.gpr[5].lo=h.arg;
    c.gpr[6].lo=0;c.gpr[31].lo=irq_return;c.pc=h.pc;
}
U32 pick_waiter(const EeKernel& k,U32 sem){
    U32 best=0;
    for(U32 i=1;i<k.threads.size();++i){
        const auto& t=k.threads[i];
        if(t.used&&t.state==ThreadState::waiting&&t.waiting_sema==sem&&
          (!best||t.ticket<k.threads[best].ticket))best=i;
    }
    return best;
}
}
const char* syscall_name(std::uint32_t id){
    switch(id){
    case 2:return "SetGsCrt";case 0x6b:return "SifStopDma";case 0x70:return "GsGetIMR";case 0x71:return "GsPutIMR";
    case 0x10:return "AddIntcHandler";case 0x11:return "RemoveIntcHandler";case 0x14:return "EnableIntc";case 0x15:return "DisableIntc";
    case 0x12:return "AddDmacHandler";case 0x13:return "RemoveDmacHandler";case 0x16:return "EnableDmac";case 0x17:return "DisableDmac";
    case 0x20:return "CreateThread";case 0x21:return "DeleteThread";case 0x22:return "StartThread";
    case 0x23:return "ExitThread";case 0x2b:return "RotateThreadReadyQueue";case 0x29:return "ChangeThreadPriority";case 0x2f:return "GetThreadId";case 0xffffffd1u:return "iGetThreadId";
    case 0x30:return "ReferThreadStatus";case 0xffffffcfu:return "iReferThreadStatus";case 0x32:return "SleepThread";case 0x33:return "WakeupThread";case 0xffffffccu:return "iWakeupThread";case 0x35:return "CancelWakeupThread";case 0x37:return "SuspendThread";case 0x39:return "ResumeThread";case 0x3e:return "EndOfHeap";
    case 0x3c:return "SetupThread";case 0x3d:return "SetupHeap";
    case 0x40:return "CreateSema";case 0x41:return "DeleteSema";case 0x42:return "SignalSema";
    case 0x44:return "WaitSema";case 0x45:return "PollSema";
    case 0x4a:return "SetOsdConfigParam";case 0x4b:return "GetOsdConfigParam";case 0x6e:return "SetOsdConfigParam2";case 0x6f:return "GetOsdConfigParam2";
    case 0x64:return "FlushCache";case 0x74:return "SetSyscall";case 0x73:return "SetVSyncFlag";
    case 0x76:return "SifDmaStat";case 0x77:return "SifSetDma";case 0x78:return "SifSetDChain";
    case 0x79:return "SifSetReg";case 0x7a:return "SifGetReg";case 0x7c:return "Deci2Call";case 0x7f:return "GetMemorySize";
    default:return "unknown";
    }
}
StepResult kernel_step(EeKernel& k,EeCpu& c,EeMemory& m){
    if(k.custom_active&&c.pc==custom_return&&!c.delay){
        c.pc=k.custom_return_pc;c.gpr[31]=k.custom_ra;k.custom_active=false;
        return {Stop::none,c.pc,0};
    }
    if(k.irq_active&&c.pc==irq_return&&!c.delay){
        const auto& chain=k.irq_dma?k.dma_handlers[k.irq_cause]:k.irq_handlers[k.irq_cause];
        if(!(U32(c.gpr[2].lo)&0x80000000u)&&++k.irq_index<chain.size())enter_irq(k,c);
        else{c=k.irq_saved;k.irq_active=false;maybe_switch(k,c);}
        return {Stop::none,c.pc,0};
    }
    m.timers().tick();const auto video_event=m.gs().tick();m.timers().raise(video_event);
    if((video_event&(1u<<2))&&k.vsync_flag){
        // The SDK registers a stack-local notification for each wait. Retire
        // the registration on delivery, so later vblanks cannot corrupt a reused frame.
        const U32 flag=k.vsync_flag,csr_address=k.vsync_csr;k.vsync_flag=k.vsync_csr=0;
        write_word(m,flag,1);if(csr_address){auto csr=m.gs().read(0x12001000);write_word(m,csr_address,U32(csr));write_word(m,csr_address+4,U32(csr>>32));}
    }
    if(k.iop){if(!k.iop->tick(m))return {Stop::unsupported,c.pc,0};if(video_event&&!k.iop->on_vblank(m,(video_event&(1u<<3))?1:0))return {Stop::unsupported,c.pc,0};k.iop->deliver(m);}
    const auto dma=m.dmac().pending();
    if(dma&&!c.delay&&!k.custom_active&&!k.irq_active&&(c.cop0_status&0x10801u)==0x10801u&&!(c.cop0_status&6)){
        U32 ch=0;while(ch<10&&!(dma&(1u<<ch)))++ch;
        if(ch>=10||k.dma_handlers[ch].empty())return {Stop::interrupt_pending,c.pc,0};
        k.irq_saved=c;k.irq_active=true;k.irq_dma=true;k.irq_cause=ch;k.irq_index=0;m.dmac().acknowledge(ch);enter_irq(k,c);
        return {Stop::none,c.pc,0};
    }
    const auto pending=m.timers().pending();
    if(pending&&!c.delay&&!k.custom_active&&!k.irq_active&&
        (c.cop0_status&0x10401u)==0x10401u&&!(c.cop0_status&6)){
        U32 cause=0;while(cause<15&&!(pending&(1u<<cause)))++cause;
        if(cause>=15||k.irq_handlers[cause].empty())return {Stop::interrupt_pending,c.pc,0};
        k.irq_saved=c;k.irq_active=true;k.irq_dma=false;k.irq_cause=cause;k.irq_index=0;m.timers().acknowledge(cause);enter_irq(k,c);
        return {Stop::none,c.pc,0};
    }
    if(k.idle&&!k.irq_active){maybe_switch(k,c);return {Stop::none,c.pc,0};}
    return step(c,m);
}
KernelResult handle_syscall(EeKernel& k,EeCpu& c,EeMemory& m){
    // A call in a delay slot needs exception/BD semantics that are not modelled.
    if(c.delay||k.custom_active)return KernelResult::unsupported;
    try{
        if((m.read32(c.pc)&0xfc00003fu)!=0x0000000cu)return KernelResult::invalid;
    }catch(const std::exception&){return KernelResult::invalid;}
    U32 id=U32(c.gpr[3].lo);
    if(k.irq_active){
        // Permit only SIF receive rearm from the DMA callback, no scheduling.
        if(id==0x78||id==0xffffff88u){m.dmac().arm_sif0();c.pc+=4;return KernelResult::handled;}
        if(id==0xffffffbdu){
            const U32 sem=U32(c.gpr[4].lo);
            if(!sem||sem>=k.semas.size()||!k.semas[sem].used)return KernelResult::invalid;
            auto& s=k.semas[sem];const auto waiter=pick_waiter(k,sem);
            if(waiter){auto& th=k.threads[waiter];th.waiting_sema=0;ready(k,th);}
            else{if(s.count==s.maximum)return KernelResult::invalid;++s.count;}
            complete(c,sem);return KernelResult::handled;
        }
        if(id!=0xffffffcfu&&id!=0xffffffd1u&&id!=0xffffffccu)return KernelResult::unsupported;
    }
    const U32 a=U32(c.gpr[4].lo),b=U32(c.gpr[5].lo),d=U32(c.gpr[6].lo),
              e=U32(c.gpr[7].lo),f=U32(c.gpr[8].lo);
    // Guest-visible table: SDK initialization can inspect its registered pointers.
    // Only registered IDs dispatch; no host or BIOS function pointers exist.
    if(id<k.syscall_handlers.size()&&k.syscall_handlers[id]){
        const U32 handler=m.read32(EeKernel::syscall_table+id*4);
        if(!valid_handler(k,handler))return KernelResult::unsupported;
        k.custom_active=true;k.custom_return_pc=c.pc+4;k.custom_ra=c.gpr[31];
        c.gpr[31].lo=custom_return;c.pc=handler;
        return KernelResult::handled;
    }
    U32 result=0;
    switch(id){
    case 2:
        try{m.gs().set_crt(a,b,d);}catch(const std::exception&){return KernelResult::unsupported;}
        c.pc+=4;return KernelResult::handled;
    case 0x70:result=static_cast<U32>(m.gs().read(0x12001010));break;
    case 0x71:m.gs().write(0x12001010,c.gpr[4].lo);c.pc+=4;return KernelResult::handled;
    case 0x10:case 0x12:{
        if(a>=(id==0x10?k.irq_handlers.size():k.dma_handlers.size())||!valid_handler(k,b))return KernelResult::invalid;
        auto& chain=id==0x10?k.irq_handlers[a]:k.dma_handlers[a];
        if(chain.size()>=32)return KernelResult::unsupported;
        auto pos=chain.begin();
        if(d==0xffffffffu)pos=chain.end();else if(d){pos=std::find_if(chain.begin(),chain.end(),[&](auto h){return h.id==d;});if(pos==chain.end())return KernelResult::invalid;}
        result=chain.empty()?a+1:k.next_irq_id++;
        if(std::any_of(chain.begin(),chain.end(),[&](auto h){return h.id==result;}))return KernelResult::invalid;
        chain.insert(pos,{b,e,result});break;
    }
    case 0x11:case 0x13:{
        if(a>=(id==0x11?k.irq_handlers.size():k.dma_handlers.size()))return KernelResult::invalid;
        auto& chain=id==0x11?k.irq_handlers[a]:k.dma_handlers[a];
        auto pos=std::find_if(chain.begin(),chain.end(),[&](auto h){return h.id==b;});if(pos==chain.end())return KernelResult::invalid;
        chain.erase(pos);result=b;break;
    }
    case 0x14:case 0x15:
        if(a>=15)return KernelResult::invalid;
        result=m.timers().enable(a,id==0x14)?1:0;break;
    case 0x16:case 0x17:
        if(a>=10)return KernelResult::invalid;
        result=m.dmac().enable_irq(a,id==0x16)?1:0;break;
    case 0x73:
        if((a&&((a&3)||!in_ram(a,4)))||(b&&((b&7)||!in_ram(b,8))))return KernelResult::invalid;
        k.vsync_flag=a;k.vsync_csr=b;c.pc+=4;return KernelResult::handled;
    case 0x74:
        if(!k.thread_ready||a>=k.syscall_handlers.size()||a==0x74||!valid_handler(k,b))
            return KernelResult::unsupported;
        k.syscall_handlers[a]=b;
        write_word(m,EeKernel::syscall_table+a*4,b);
        // SetSyscall is void: do not overwrite the caller's v0.
        c.pc+=4;return KernelResult::handled;
    case 0x3c:{
        if(k.thread_ready||!d||d>ram_end/2||(d&15)||!in_ram(a,1)||
           !in_ram(f,4)||(f&3)||(e&&(!in_ram(e,4)||(e&3))))
            return KernelResult::invalid;
        // PS2tek documents the automatic returned SP as RAM end minus size.
        // For this diagnostic, conservatively reserve another size below it
        // for a descending stack. Actual BIOS layout is not yet verified.
        U64 top=b==auto_address?U64(ram_end)-d:U64(b)+d;
        if(top>ram_end||top<d||(top&15)||top-d<k.image_end)
            return KernelResult::invalid;
        // Only no-argument boot is supported. Do not fabricate argv strings.
        if(e&&(e>=k.image_end||m.read32(e)!=0))return KernelResult::unsupported;
        k.stack_pointer=U32(top);k.stack_low=U32(top-d);
        k.gp=a;k.args=e;k.root=f;k.thread_ready=true;result=k.stack_pointer;
        auto& main=k.threads[1];main.used=true;main.priority=main.initial_priority=k.main_priority;main.state=ThreadState::running;main.stack=k.stack_low;main.size=d;main.gp=a;
        break;
    }
    case 0x3d:{
        if(!k.thread_ready||k.heap_ready||a<k.image_end||a>k.stack_low||(a&15))
            return KernelResult::invalid;
        // -1 means all available space; cap at the conservative stack guard.
        const U64 end=b==auto_address?k.stack_low:U64(a)+b;
        if(end>k.stack_low)return KernelResult::invalid;
        k.heap_begin=a;k.heap_end=U32(end);k.heap_ready=true;result=k.heap_end;
        break;
    }
    case 0x2f:case 0xffffffd1u:
        if(!k.thread_ready)return KernelResult::invalid;
        result=k.current;if(id==0xffffffd1u){complete(c,result);return KernelResult::handled;}break;
    case 0x30:case 0xffffffcfu:{
        const U32 tid=a?a:k.current;
        if(!k.thread_ready||tid>=k.threads.size()||!k.threads[tid].used||!b||(b&3)||!in_ram(b,48))return KernelResult::invalid;
        const auto& t=k.threads[tid];
        const U32 state=t.suspended?(t.state==ThreadState::waiting?12:8):(t.state==ThreadState::running?1:t.state==ThreadState::ready?2:t.state==ThreadState::waiting?4:16);
        const U32 wait=t.state==ThreadState::waiting?(t.waiting_sema?2:1):0;
        const U32 words[]={state,t.entry,t.stack,t.size,t.gp,t.initial_priority,t.priority,0,0,wait,t.waiting_sema,t.wakeup_count};
        for(unsigned i=0;i<12;++i)write_word(m,b+i*4,words[i]);
        result=tid;if(id==0xffffffcfu){complete(c,result);return KernelResult::handled;}break;
    }
    case 0x32:{
        if(!k.thread_ready)return KernelResult::invalid;
        auto& cur=k.threads[k.current];
        if(cur.wakeup_count){--cur.wakeup_count;result=0;break;}
        const U32 next=pick_ready(k);
        if(!next&&!k.iop)return KernelResult::would_block;
        complete(c,0);cur.context=c;cur.state=ThreadState::waiting;cur.waiting_sema=0;cur.ticket=k.next_ticket++;
        if(next)dispatch(k,c,next);else k.idle=true;return KernelResult::handled;
    }
    case 0x33:case 0x35:case 0xffffffccu:{
        if(!a||a>=k.threads.size()||!k.threads[a].used||k.threads[a].state==ThreadState::dormant)return KernelResult::invalid;
        auto& th=k.threads[a];
        if(id==0x35){result=th.wakeup_count;th.wakeup_count=0;break;}
        if(th.state==ThreadState::waiting&&!th.waiting_sema)ready(k,th);
        else{if(th.wakeup_count==0x7fffffffu)return KernelResult::invalid;++th.wakeup_count;}
        result=a;if(id==0xffffffccu){complete(c,result);return KernelResult::handled;}break;
    }
    case 0x37:case 0x39:{
        if(!k.thread_ready||!a||a>=k.threads.size()||!k.threads[a].used||k.threads[a].state==ThreadState::dormant)return KernelResult::invalid;
        auto& t=k.threads[a];
        if(id==0x37){
            if(t.suspended){result=0xffffffffu;break;}
            if(a==k.current)return KernelResult::unsupported; // BIOS self-suspend quirk not modelled
            t.suspended=true;
        }else{
            if(!t.suspended){result=0xffffffffu;break;}
            t.suspended=false;if(t.state==ThreadState::ready)ready(k,t);
        }
        result=a;break;
    }
    case 0x3e:
        if(!k.heap_ready)return KernelResult::invalid;
        result=k.heap_end;break;
    case 0x29:
        if(!k.thread_ready||b>127)return KernelResult::invalid;
        {const U32 tid=a?a:k.current;
        if(!tid||tid>=k.threads.size()||!k.threads[tid].used)return KernelResult::invalid;
        result=k.threads[tid].priority;k.threads[tid].priority=b;if(tid==1)k.main_priority=b;}
        break;
    case 0x2b:
        if(!k.thread_ready||a!=k.threads[k.current].priority)return KernelResult::unsupported;
        complete(c,0);maybe_switch(k,c,true);return KernelResult::handled;
    case 0x20:{
        if(!k.thread_ready)return KernelResult::invalid;
        if(!a||(a&3)||!in_ram(a,36))return KernelResult::invalid;
        const U32 entry=m.read32(a+4),stack=m.read32(a+8),size=m.read32(a+12),
                  gp=m.read32(a+16),priority=m.read32(a+20);
        // EE ThreadParam attr/option are not used by the BIOS kernel (PS2tek).
        if(!entry||(entry&3)||!in_ram(entry,4)||!size||(stack&15)||(size&15)||
           !in_ram(stack,size)||!in_ram(gp,1)||priority>127)
            return KernelResult::invalid;
        bool stack_allowed=stack>=k.image_end;
        for(const auto& region:k.writable_bss)
            if(stack>=region.begin&&U64(stack)+size<=region.end)stack_allowed=true;
        // A static stack can also live in initialized writable ELF data.
        for(const auto& region:k.writable_load)
            if(stack>=region.begin&&U64(stack)+size<=region.end)stack_allowed=true;
        if(!stack_allowed)return KernelResult::invalid;
        if(U64(stack)<k.stack_pointer&&U64(stack)+size>k.stack_low)return KernelResult::invalid;
        for(const auto& th:k.threads)
            if(th.used&&U64(stack)<U64(th.stack)+th.size&&U64(th.stack)<U64(stack)+size)
                return KernelResult::invalid;
        for(U32 i=2;i<k.threads.size();++i)if(!k.threads[i].used){
            k.threads[i]={true,entry,stack,size,gp,priority};k.threads[i].initial_priority=priority;result=i;break;
        }
        if(!result)return KernelResult::unsupported;
        break;
    }
    case 0x21:
        if(a<2||a>=k.threads.size()||!k.threads[a].used||k.threads[a].state!=ThreadState::dormant)return KernelResult::invalid;
        k.threads[a]={};result=a;break;
    case 0x22:{
        if(a<2||a>=k.threads.size()||!k.threads[a].used||k.threads[a].state!=ThreadState::dormant)
            return KernelResult::invalid;
        auto& th=k.threads[a];
        if(th.size<32)return KernelResult::unsupported;
        th.context={};th.wakeup_count=0;th.waiting_sema=0;th.context.pc=th.entry;
        th.context.gpr[4].lo=b;th.context.gpr[28].lo=th.gp;
        th.context.gpr[29].lo=th.stack+th.size-16;
        th.context.gpr[31].lo=0xffffffffu;
        ready(k,th);result=a;break;
    }
    case 0x23:{
        if(!k.thread_ready||k.current==1)return KernelResult::unsupported;
        const U32 next=pick_ready(k);
        if(!next)return KernelResult::would_block;
        auto& cur=k.threads[k.current];cur.context={};cur.state=ThreadState::dormant;cur.waiting_sema=0;cur.wakeup_count=0;
        dispatch(k,c,next);return KernelResult::handled;
    }
    case 0x40:{
        if(!k.thread_ready||!a||(a&3)||!in_ram(a,24))return KernelResult::invalid;
        const U32 maximum=m.read32(a+4),initial=m.read32(a+8);
        // EE semaphore attr and option are ignored by the BIOS.
        if(!maximum||maximum>0x7fffffffu||initial>maximum)return KernelResult::invalid;
        for(U32 i=1;i<k.semas.size();++i)if(!k.semas[i].used){
            k.semas[i]={true,initial,maximum};result=i;break;
        }
        if(!result)return KernelResult::unsupported;
        break;
    }
    case 0x41:case 0x42:case 0x44:case 0x45:{
        if(!a||a>=k.semas.size()||!k.semas[a].used)return KernelResult::invalid;
        auto& s=k.semas[a];result=a;
        if(id==0x41){
            if(pick_waiter(k,a))return KernelResult::unsupported;
            s={};
        }else if(id==0x42){
            const U32 waiter=pick_waiter(k,a);
            if(waiter){auto& th=k.threads[waiter];th.waiting_sema=0;ready(k,th);}
            else{if(s.count==s.maximum)return KernelResult::invalid;++s.count;}
        }else if(s.count){--s.count;}
        else if(id==0x44){
            const U32 next=pick_ready(k);
            if(!next&&!k.iop)return KernelResult::would_block;
            auto& cur=k.threads[k.current];complete(c,a);cur.context=c;
            cur.state=ThreadState::waiting;cur.waiting_sema=a;cur.ticket=k.next_ticket++;
            if(next)dispatch(k,c,next);else k.idle=true;return KernelResult::handled;
        }
        else {result=0xffffffffu;}
        break;
    }
    case 0x4a:case 0x4b:
        if(!a||(a&3)||!in_ram(a,4))return KernelResult::invalid;
        if(id==0x4a)k.osd_config=m.read32(a);else write_word(m,a,k.osd_config);
        c.pc+=4;return KernelResult::handled;
    case 0x6e:case 0x6f:
        if(!a||b>4||d>4||b>4-d||!in_ram(a,b))return KernelResult::invalid;
        if(id==0x6e){for(U32 i=0;i<b;++i)k.osd_extended[d+i]=m.read8(a+i);}
        else m.write(a,k.osd_extended.data()+d,b);
        c.pc+=4;return KernelResult::handled;
    case 0x64:
        // Synchronous unified RAM has no separate instruction/data caches.
        if(a!=0&&a!=2)return KernelResult::unsupported;
        c.pc+=4;return KernelResult::handled;
    case 0x6b:
        if(a>1)return KernelResult::unsupported;
        m.dmac().stop_sif(a);c.pc+=4;return KernelResult::handled;
    case 0x76:
        if(!k.iop||!k.iop->completed(a))return KernelResult::unsupported;
        result=0xffffffffu;break;
    case 0x77:{
        if(!k.iop)return KernelResult::unsupported;
        auto token=k.iop->submit(m,a,b);if(!token)return KernelResult::unsupported;
        result=*token;break;
    }
    case 0x78:m.dmac().arm_sif0();c.pc+=4;return KernelResult::handled;
    case 0x79:case 0x7a:
        if(!EeSifRegisters::known(a)||(id==0x79&&a==2))return KernelResult::unsupported;
        result=id==0x79?m.sif().set(a,b):m.sif().get(a);break;
    case 0x7c:{
        // DECI2 kputs only: bounded local logging, no remote debug transport.
        if(a!=0x10||!b||(b&3)||!in_ram(b,4))return KernelResult::unsupported;
        const U32 addr=m.read32(b);if(!addr||!in_ram(addr,1))return KernelResult::invalid;
        std::string message;bool terminated=false;
        for(U32 i=0;i<4096&&in_ram(addr,i+1);++i){auto ch=m.read8(addr+i);if(!ch){terminated=true;break;}message+=char(ch);}
        if(!terminated)return KernelResult::invalid;
        k.debug_log+=message;if(k.debug_log.size()>16384)k.debug_log.erase(0,k.debug_log.size()-16384);result=1;break;
    }
    case 0x7f:result=ram_end;break;
    default:return KernelResult::unsupported;
    }
    complete(c,result);
    maybe_switch(k,c);
    return KernelResult::handled;
}
}
