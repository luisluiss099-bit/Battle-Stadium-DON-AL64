#include "iop_services.hpp"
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
U IopServices::allocate(U size){
    if(!size||size>heap_end-heap_start)return 0;
    size=(size+15)&~15u;U addr=heap_start;
    for(const auto& [base,len]:allocations_){if(Q(addr)+size<=base)break;addr=base+len;}
    if(!range(addr,size,heap_end))return 0;
    allocations_.emplace(addr,size);std::fill_n(ram_.begin()+addr,size,0);return addr;
}
bool IopServices::release(U addr){return allocations_.erase(addr)==1;}
bool IopServices::read_sectors(U lba,U count,U destination){
    if(!disc_||!count||Q(count)*2048>heap_end||!range(destination,count*2048,heap_end))return false;
    Bytes data(std::size_t(count)*2048);try{disc_->read_sectors(lba,count,data.data());}catch(const std::exception&){return false;}
    std::copy(data.begin(),data.end(),ram_.begin()+destination);return true;
}
std::optional<U> IopServices::submit(EeMemory& ee,U descriptors,U count){
    descriptors=physical(descriptors);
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
            boot_modules_=std::move(modules);
        }catch(const std::exception&){return {};}
        // Reset the native HLE services after validation. BOOTEND refers only
        // to this native service environment; no IRX instruction execution.
        std::fill(ram_.begin(),ram_.end(),0);allocations_.clear();reply_.clear();
        ee_receive_=0;rpc_ready_=false;cdvd_ready_=false;media_mode_=0;
        ee.sif().iop_reset();reboot_ticks_=64;
        return ++last_dma_;
    }else if(cid==0x80000009u){
        if(!rpc_ready_||count!=1||psize<36)return {};
        const U sid=get(cmd.data,32);
        U server=0,buff=0;
        switch(sid){case 0x80000597u:server=0x2400;buff=0x3400;break;case 0x80000593u:server=0x2300;buff=0x3300;break;case 0x80000592u:server=0x2000;buff=0x3000;break;
            case 0x8000059au:server=0x2100;buff=0x3100;break;
            case 0x80000003u:server=0x2200;buff=0x3200;break;
            default:return {};}
        if(sid!=0x80000003u&&!disc_)return {};
        response.resize(64);put(response,0,64);put(response,8,0x80000008u);
        for(unsigned i=16;i<=28;i+=4)put(response,i,get(cmd.data,i));
        put(response,32,cid);put(response,36,server);put(response,40,buff);
    }else if(cid==0x8000000au){
        if(!rpc_ready_||!ee_receive_||psize<56)return {};
        const U fno=get(cmd.data,32),send=get(cmd.data,36),recv=physical(get(cmd.data,40)),n=get(cmd.data,44),rmode=get(cmd.data,48),server=get(cmd.data,52);
        if(!rmode||(n&&!recv)||n>64||!range(recv,n,ee_ram_size)||send!=dsize)return {};
        const Bytes empty;const Bytes& data=count==2?tx[0].data:empty;
        U buff=server==0x2000?0x3000:server==0x2100?0x3100:server==0x2200?0x3200:server==0x2300?0x3300:server==0x2400?0x3400:0;
        if(!buff||(send&&(count!=2||tx[0].dest!=buff)))return {};
        Bytes result(n);
        if(server==0x2000&&disc_&&fno==0&&send==4&&n>=4){
            U mode=get(data,0);if(mode!=0&&mode!=1&&mode!=5)return {};
            cdvd_ready_=mode!=5;put(result,0,1);
            // Native service ABI version 0x100 (no extended commands advertised).
            if(n>=12){put(result,4,0x100);put(result,8,0x100);}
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
        }else if(server==0x2100&&disc_&&fno==0&&send==4&&n>=4){put(result,0,cdvd_ready_?2:6);}
        else if(server==0x2200&&send==4&&n>=4&&(fno==1||fno==2)){
            put(result,0,fno==1?allocate(get(data,0)):(release(get(data,0))?0:0xffffffffu));
        }else return {};
        if(n)ee.write(recv,result.data(),n);
        response.resize(64);put(response,0,64);put(response,8,0x80000008u);
        for(unsigned i=16;i<=28;i+=4)put(response,i,get(cmd.data,i));
        put(response,32,cid);put(response,36,server);
    }else return {}; // unimplemented RPCs and reset explicitly stop
    for(auto& t:tx)std::copy(t.data.begin(),t.data.end(),ram_.begin()+t.dest);
    ee_receive_=new_receive;rpc_ready_=new_rpc;reply_=std::move(response);
    return ++last_dma_;
}
bool IopServices::deliver(EeMemory& ee){
    if(reboot_ticks_&&!--reboot_ticks_)ee.sif().iop_publish(mailbox,0x70000);
    if(reply_.empty()||!ee.dmac().sif0_armed())return false;
    ee.write(ee_receive_,reply_.data(),reply_.size());reply_.clear();ee.dmac().complete_sif0();return true;
}
}
