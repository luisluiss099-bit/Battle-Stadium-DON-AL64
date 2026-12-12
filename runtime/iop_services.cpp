#include "iop_services.hpp"
#include "iop_start.hpp"
#include <algorithm>
#include <array>
namespace al64 {
namespace {
using U=std::uint32_t;using B=std::uint8_t;using Q=std::uint64_t;using Bytes=std::vector<B>;
U get(const Bytes& b,unsigned off){return U(b.at(off))|(U(b.at(off+1))<<8)|(U(b.at(off+2))<<16)|(U(b.at(off+3))<<24);}
void put(Bytes& b,unsigned off,U x){for(unsigned i=0;i<4;++i)b.at(off+i)=B(x>>(i*8));}
U physical(U a){if((a>=0x20000000u&&a<0x22000000u)||(a>=0x30100000u&&a<0x32000000u))return a&0x01ffffffu;return a>=0x80000000u&&a<0xc0000000u?a&0x1fffffffu:a;}
bool range(U a,U n,U limit){return Q(a)+n<=limit;}
}
void IopServices::start(EeMemory& ee){
    // CMDINIT means our native command endpoint is accepting packets.
    // Do not assert BOOTEND or claim any original module has executed.
    ee.sif().iop_publish(mailbox,0x20000);
}
U IopServices::allocate(U size,U mode,U requested){
    return iop_allocate(allocations_,ram_,size,mode,requested);
}
bool IopServices::release(U addr){return !(machine_&&(addr==module_stack_base||machine_->owns_allocation(addr)))&&!resident_modules_.count(addr)&&allocations_.erase(addr)==1;}
bool IopServices::read_sectors(U lba,U count,U destination){
    if(!disc_||!count||Q(count)*2048>heap_end||!range(destination,count*2048,heap_end))return false;
    Bytes data(std::size_t(count)*2048);try{disc_->read_sectors(lba,count,data.data());}catch(const std::exception&){return false;}
    std::copy(data.begin(),data.end(),ram_.begin()+destination);return true;
}
std::optional<U> IopServices::submit(EeMemory& ee,U descriptors,U count){
    last_error_.clear();descriptors=physical(descriptors);
    if(reboot_ticks_||!count||count>2||(descriptors&3)||!range(descriptors,count*16,ee_ram_size)||last_dma_==0x7fffffffu)return {};
    struct Transfer {U dest,attr;Bytes data;};std::vector<Transfer> tx;
    for(U i=0;i<count;++i){U p=descriptors+i*16,src=physical(ee.read32(p)),dst=ee.read32(p+4),n=ee.read32(p+8),attr=ee.read32(p+12);
        if(!n||n>heap_end||!range(src,n,ee_ram_size)||!range(dst,n,heap_end)||(attr&~0x46u))return {};
        Transfer t{dst,attr,Bytes(n)};for(U j=0;j<n;++j)t.data[j]=ee.read8(src+j);tx.push_back(std::move(t));
    }
    const auto& cmd=tx.back();
    if(cmd.dest!=mailbox){
        // Ordinary EE->IOP payload copies, with no command/interrupt attribute.
        for(auto& t:tx)if(t.attr||t.dest<heap_start)return {};
        for(auto& t:tx)std::copy(t.data.begin(),t.data.end(),ram_.begin()+t.dest);
        return ++last_dma_;
    }
    if(cmd.data.size()<16||cmd.data.size()>112||(cmd.attr&0x44)!=0x44||!reply_.empty())return {};
    const U header=get(cmd.data,0),psize=header&255,dsize=header>>8,cid=get(cmd.data,8),opt=get(cmd.data,12);
    if(psize<16||psize>cmd.data.size())return {};
    if(count==2){if(!dsize||tx[0].attr||tx[0].dest!=get(cmd.data,4)||dsize>tx[0].data.size()||tx[0].dest<0x3000)return {};}
    else if(dsize)return {};
    Bytes response;
    U new_receive=ee_receive_;bool new_rpc=rpc_ready_;
    if(cid==0x80000000u||(cid==0x80000002u&&opt==0)){
        if(psize<20||count!=1)return {};
        new_receive=physical(get(cmd.data,16));if(!new_receive||(new_receive&15)||!range(new_receive,128,ee_ram_size))return {};
    }else if(cid==0x80000002u&&opt==1){
        if(count!=1||!ee_receive_)return {};
        new_rpc=true;response.resize(24);put(response,0,24);put(response,8,0x80000001u);put(response,16,0);put(response,20,1);
    }else if(cid==0x80000003u){
        if(!disc_||count!=1||psize<24||opt||get(cmd.data,20))return {};
        U len=get(cmd.data,16);if(!len||len>psize-24)return {};
        std::string arg(reinterpret_cast<const char*>(cmd.data.data()+24),len);
        if(auto end=arg.find('\0');end!=arg.npos)arg.resize(end);
        const std::string prefix="rom0:UDNL ";if(arg.compare(0,prefix.size(),prefix))return {};
        try{
            auto file=disc_->find(arg.substr(prefix.size()));if(!file||file->directory||file->size>4*1024*1024)return {};
            Bytes data(file->size);disc_->read_file(*file,0,data.data(),data.size());auto modules=read_iop_romdir(data);
            for(const char* name:{"SYSMEM","SIFMAN","SIFCMD","CDVDMAN","CDVDFSV","FILEIO","LOADCORE"}){
                auto it=std::find_if(modules.begin(),modules.end(),[&](const auto& e){return e.name==name;});
                if(it==modules.end()||it->size<52||get(data,it->offset)!=0x464c457fu)return {};
            }
            const auto loadfile=std::find_if(modules.begin(),modules.end(),[](const auto& e){return e.name=="LOADFILE";});
            if(loadfile==modules.end())return {};
            const std::string marker="PsIIloadfile";
            auto end=data.begin()+loadfile->offset+loadfile->size;
            auto mark=std::search(data.begin()+loadfile->offset,end,marker.begin(),marker.end());
            loadfile_version_=0;
            if(mark!=end&&end-mark>=16){auto ver=mark+marker.size();if(std::all_of(ver,ver+4,[](B v){return v>='0'&&v<='9';}))for(unsigned i=0;i<4;++i)loadfile_version_|=U(ver[i])<<(8*i);}
            boot_modules_=std::move(modules);
        }catch(const std::exception&){return {};}
        // Reset the native HLE services after validation. BOOTEND refers only
        // to this native service environment; no IRX instruction execution.
        std::fill(ram_.begin(),ram_.end(),0);allocations_.clear();reply_.clear();machine_.reset();resident_modules_.clear();next_module_id_=32;
        ee_receive_=0;rpc_ready_=false;cdvd_ready_=false;media_mode_=0;cdvd_error_=0;
        ee.sif().iop_reset();reboot_ticks_=64;
        return ++last_dma_;
    }else if(cid==0x80000009u){
        if(!rpc_ready_||count!=1||psize<36)return {};
        const U sid=get(cmd.data,32);
        U server=0,buff=0;
        switch(sid){case 0x80000006u:if(!loadfile_version_)return {};server=0x2700;buff=0x4000;break;case 0x8000059cu:server=0x2600;buff=0x3800;break;case 0x80000595u:server=0x2500;buff=0x3600;break;case 0x80000597u:server=0x2400;buff=0x3400;break;case 0x80000593u:server=0x2300;buff=0x3300;break;case 0x80000592u:server=0x2000;buff=0x3000;break;
            case 0x8000059au:server=0x2100;buff=0x3100;break;
            case 0x80000003u:server=0x2200;buff=0x3200;break;
            default:{if(!machine_)return {};auto binding=machine_->binding(sid);if(!binding)return {};server=binding->server;buff=binding->buffer;break;}}
        if(sid!=0x80000003u&&!disc_)return {};
        response.resize(64);put(response,0,64);put(response,8,0x80000008u);
        for(unsigned i=16;i<=28;i+=4)put(response,i,get(cmd.data,i));
        put(response,32,cid);put(response,36,server);put(response,40,buff);
    }else if(cid==0x8000000au){
        if(!rpc_ready_||!ee_receive_||psize<56)return {};
        const U fno=get(cmd.data,32),send=get(cmd.data,36),recv=physical(get(cmd.data,40)),n=get(cmd.data,44),rmode=get(cmd.data,48),server=get(cmd.data,52);
        if(!rmode||(n&&!recv)||n>65536||!range(recv,n,ee_ram_size)||send!=dsize)return {};
        const Bytes empty;const Bytes& data=count==2?tx[0].data:empty;
        U buff=server==0x2000?0x3000:server==0x2100?0x3100:server==0x2200?0x3200:server==0x2300?0x3300:server==0x2400?0x3400:server==0x2500?0x3600:server==0x2600?0x3800:server==0x2700?0x4000:0;
        auto dynamic=machine_?machine_->server_binding(server):std::nullopt;
        if(!buff&&dynamic)buff=dynamic->buffer;
        if(!buff||(!dynamic&&n>64)||(send&&(count!=2||tx[0].dest!=buff)))return {};
        Bytes result(n);
        if(server==0x2000&&disc_&&fno==0&&send==4&&n>=4){
            U mode=get(data,0);if(mode!=0&&mode!=1&&mode!=5)return {};
            cdvd_ready_=mode!=5;put(result,0,1);
            // Native service ABI version 0x100 (no extended commands advertised).
            if(n>=12){put(result,4,0x100);put(result,8,0x100);}
        }else if(server==0x2700&&fno==0xff&&send==0&&n==4&&loadfile_version_){
            put(result,0,loadfile_version_);
        }else if(server==0x2700&&((fno==2&&send==12)||(fno==3&&(send==8||send==12)))&&n==4){
            U addr=get(data,0),type=get(data,4);if(type>2)return {};U len=1u<<type;
            if(addr<heap_start||!range(addr,len,heap_end)||(addr&(len-1)))return {};
            if(fno==2){U val=get(data,8);for(U i=0;i<len;++i)ram_[addr+i]=B(val>>(8*i));}
            else{U val=0;for(U i=0;i<len;++i)val|=U(ram_[addr+i])<<(8*i);put(result,0,val);}
        }else if(server==0x2300&&disc_&&fno==4&&send==0&&n==4){
            put(result,0,cdvd_error_);
        }else if(server==0x2300&&disc_&&fno==3&&send==0&&n==4){
            put(result,0,0x14); // DVD image
        }else if(server==0x2500&&disc_&&fno==0xe&&send==0&&n==4){
            put(result,0,cdvd_ready_?2:6);
        }else if(server==0x2500&&disc_&&fno==1&&(send==20||send==24)&&n==0){
            const U lba=get(data,0),sectors=get(data,4),dst=physical(get(data,8)),mode=get(data,12),alignment=physical(get(data,16));
            const U progress=send==24?physical(get(data,20)):0;
            const Q bytes=Q(sectors)*2048;
            if((mode&0xff0000u)||!alignment||!range(alignment,48,ee_ram_size)||(progress&&!range(progress,4,ee_ram_size))||bytes>ee_ram_size||(bytes&&(!dst||!range(dst,U(bytes),ee_ram_size))))return {};
            const auto overlaps=[](U a,Q an,U b,Q bn){return an&&bn&&Q(a)<Q(b)+bn&&Q(b)<Q(a)+an;};
            if(overlaps(dst,bytes,alignment,48)||(progress&&(overlaps(dst,bytes,progress,4)||overlaps(alignment,48,progress,4))))return {};
            // Unified guest RAM: no cache-line DMA fixups are needed. Report
            // zero edge fragments to the original callback, after real reads.
            Bytes payload(static_cast<std::size_t>(bytes));
            cdvd_error_=0;
            if(!cdvd_ready_)cdvd_error_=0x13;
            else if(lba>disc_->blocks()||sectors>disc_->blocks()-lba)cdvd_error_=0x20;
            else try{disc_->read_sectors(lba,sectors,payload.data());}catch(const std::exception&){cdvd_error_=0x30;}
            if(!cdvd_error_&&bytes)ee.write(dst,payload.data(),payload.size());
            std::array<B,48> edge{};ee.write(alignment,edge.data(),edge.size());
            if(progress){Bytes pos(4);put(pos,0,cdvd_error_?0:U(bytes));ee.write(progress,pos.data(),4);}
        }else if(server==0x2300&&disc_&&fno==0x22&&send==4&&n>=4){
            auto mode=get(data,0);if(mode>2)return {};media_mode_=mode;put(result,0,1);
        }else if(server==0x2400&&disc_&&fno==0&&(send==292||send==300)&&n==4){
            const U nameoff=send==292?32:36,destoff=nameoff+256;
            auto end=std::find(data.begin()+nameoff,data.begin()+destoff,0);
            if(end==data.begin()+destoff||(send==300&&get(data,296)))return {};
            std::string path(data.begin()+nameoff,end);U dst=physical(get(data,destoff));
            if(!dst||!range(dst,nameoff,ee_ram_size))return {};
            std::optional<IsoEntry> file;try{file=disc_->find(path);}catch(const std::exception&){return {};}
            if(file&&!file->directory){
                Bytes info(nameoff);put(info,0,file->lba);put(info,4,file->size);
                std::copy_n(file->name.begin(),std::min<std::size_t>(15,file->name.size()),info.begin()+8);
                std::copy(file->date.begin(),file->date.end(),info.begin()+24);ee.write(dst,info.data(),info.size());put(result,0,1);
            }else put(result,0,0);
        }else if((server==0x2100||server==0x2600)&&disc_&&fno==0&&send==4&&n>=4&&get(data,0)<=1){put(result,0,cdvd_ready_?2:6);}
        else if(server==0x2200&&fno==4&&send==12&&n==4){put(result,0,allocate(get(data,0),get(data,4),get(data,8)));}
        else if(server==0x2200&&send==4&&n>=4&&(fno==1||fno==2)){
            put(result,0,fno==1?allocate(get(data,0)):(release(get(data,0))?0:0xffffffffu));
        }else if(server==0x2700&&fno==6&&send==512&&n==8){
            const U addr=get(data,0);auto it=allocations_.find(addr);
            if(it==allocations_.end()){last_error_="LOADFILE: invalid module allocation";return {};}
            try{
                const U arglen=get(data,4);if(arglen>252){last_error_="LOADFILE argument length";return {};}
                Bytes args(data.begin()+260,data.begin()+260+arglen),raw(ram_.begin()+addr,ram_.begin()+addr+it->second);
                auto estimate=relocate_irx(raw,0x10000);
                auto alloc=allocations_;auto ram=ram_;auto machine=machine_.value_or(IopMachine{});machine.set_pad(pad_connected_,pad_buttons_);machine.capture_audio(capture_pcm_);
                const U size=(U(estimate.bytes.size())+15)&~15u;
                if(!machine_){
                    for(const auto& [base,len]:alloc)if(Q(base)+len>module_stack_base)throw std::runtime_error("IOP stack reservation overlaps allocation");
                    alloc.emplace(module_stack_base,heap_end-module_stack_base);
                }
                U base=heap_start;
                for(const auto& [p,len]:alloc){if(Q(base)+size<=p)break;base=p+len;}
                if(Q(base)+size>module_stack_base)throw std::runtime_error("IOP module heap exhausted");
                alloc.emplace(base,size);
                auto image=relocate_irx(raw,base);machine.set_sif_initialized(rpc_ready_);auto startup=machine.load(image,ram,args,100000,&alloc);
                if(startup.clean_duplicate_exit&&machine_){
                    // Only duplicate export registration and balanced IRQ suspension ran,
                    // no other thread ran,
                    // and all writes stayed in the candidate image/main stack.
                    // The original entry returned MODULE_NO_RESIDENT_END. Discard
                    // its transient state, retain the first resident library, and
                    // report the actual module entry result and transient ID.
                    put(result,0,next_module_id_++);put(result,4,startup.result);
                }else{
                    if((startup.stop!=IopStartResult::Stop::returned&&startup.stop!=IopStartResult::Stop::quiescent)||(startup.result!=0&&startup.result!=2)){
                        last_error_="IRX "+image.name+" steps="+std::to_string(startup.steps)+" stop="+std::to_string(static_cast<int>(startup.stop))+" result="+std::to_string(startup.result)+" "+startup.detail;return {};
                    }
                    if(!machine.flush_dma(ee)){last_error_="SIF0 receive chain not armed";return {};}
                    machine_=std::move(machine);ram_=std::move(ram);allocations_=std::move(alloc);
                    const U id=next_module_id_++;resident_modules_.emplace(base,id);put(result,0,id);put(result,4,startup.result);
                }
            }catch(const std::exception& e){last_error_=e.what();return {};}
        }else if(dynamic){
            auto machine=*machine_;auto ram=ram_;auto alloc=allocations_;
            auto bytes=machine.invoke(server,fno,data,send,n,ram,last_error_,&alloc);if(!bytes){last_error_+=" server="+std::to_string(server)+" fno="+std::to_string(fno)+" send="+std::to_string(send)+" recv="+std::to_string(n);return {};}
            if(!machine.flush_dma(ee)){last_error_="SIF0 receive chain not armed";return {};}
            result=std::move(*bytes);machine_=std::move(machine);ram_=std::move(ram);allocations_=std::move(alloc);
        }else return {};
        if(n)ee.write(recv,result.data(),n);
        response.resize(64);put(response,0,64);put(response,8,0x80000008u);
        for(unsigned i=16;i<=28;i+=4)put(response,i,get(cmd.data,i));
        put(response,32,cid);put(response,36,server);
    }else return {}; // unimplemented RPCs and reset explicitly stop
    // The resident callback may have modified its request buffer; do not
    // overwrite those writes with the original payload on completion.
    for(auto& t:tx)if(t.dest==mailbox||cid!=0x8000000au||!machine_||!machine_->server_binding(get(cmd.data,52)))std::copy(t.data.begin(),t.data.end(),ram_.begin()+t.dest);
    ee_receive_=new_receive;rpc_ready_=new_rpc;reply_=std::move(response);
    return ++last_dma_;
}
bool IopServices::tick(EeMemory& ee){
    if(!machine_)return true;
    if(++timer_phase_!=8)return true;timer_phase_=0;machine_->tick_timers(1);
    try{machine_->tick_audio(1,ram_);}catch(const std::exception& e){last_error_=e.what();return false;}
    if(!machine_->timer_pending()&&!machine_->device_irq_pending()&&!machine_->delayed_worker_ready()&&!machine_->alarm_pending())return true;
    auto machine=*machine_;auto ram=ram_;auto alloc=allocations_;
    if(machine.timer_pending()&&!machine.on_timer(ram,last_error_,&alloc))return false;
    if(machine.device_irq_pending()||machine.delayed_worker_ready()||machine.alarm_pending()){auto r=machine.run(ram,100000,nullptr,&alloc);if(r.stop!=IopStartResult::Stop::quiescent&&r.stop!=IopStartResult::Stop::returned){last_error_="IOP device worker pc="+std::to_string(r.pc)+" "+r.detail;return false;}}
    // An asynchronous worker may finish while the EE is servicing a prior SIF0 interrupt.
    // Keep the staged payload until the receive chain is rearmed.
    machine.flush_dma(ee);
    machine_=std::move(machine);ram_=std::move(ram);allocations_=std::move(alloc);return true;
}
bool IopServices::on_vblank(EeMemory& ee,unsigned end){
    if(!machine_||!machine_->has_vblank(end))return true;
    auto machine=*machine_;auto ram=ram_;auto alloc=allocations_;
    if(!machine.on_vblank(end,ram,last_error_,&alloc))return false;
    machine.flush_dma(ee);
    machine_=std::move(machine);ram_=std::move(ram);allocations_=std::move(alloc);return true;
}
bool IopServices::deliver(EeMemory& ee){
    if(reboot_ticks_&&!--reboot_ticks_)ee.sif().iop_publish(mailbox,0x70000);
    if(!ee.dmac().sif0_armed())return false;
    if(machine_&&!machine_->flush_dma(ee))return false;
    if(reply_.empty())return false;
    ee.write(ee_receive_,reply_.data(),reply_.size());reply_.clear();ee.dmac().complete_sif0();return true;
}
}
