#pragma once
#include "iop_cpu.hpp"
#include "iop_irx.hpp"
#include "iop_sync.hpp"
namespace al64 {
struct IopStartResult {
    enum class Stop {returned,import,bus,opcode,budget,quiescent,blocked};
    Stop stop=Stop::budget;
    std::uint32_t pc=0, steps=0, result=0, sio2_control=0, waiting=0;
    std::string detail;
    std::map<std::string,std::uint32_t> libraries;
};
// Shared, resident IOP state. All state is copyable for transactional loads.
class IopMachine {
    using U=std::uint32_t;using B=std::uint8_t;
    struct Irq {U mode=0,handler=0,arg=0;bool enabled=false;};
    struct Library {U table=0,version=0;std::vector<U> entries;};
    std::array<Irq,64> irq{};
    std::array<U,16> dma_priority{};
    std::array<bool,16> dma_enabled{};
    IopSync sync;
    bool intr_enabled=true,started=false,sif_initialized=false;
    U sio2_control=0,stack_bottom;
    std::map<U,IopImport> imports;
    std::map<std::string,Library> libraries;
    std::vector<std::pair<U,U>> images;
    bool mapped(U addr,U n)const{for(auto& [base,end]:images)if(addr>=base&&std::uint64_t(addr)+n<=end)return true;return false;}
public:
    explicit IopMachine(U bottom=0x1c0000):sync(bottom,0x1f0000,0,0),stack_bottom(bottom){}
    void set_sif_initialized(bool enabled){sif_initialized=enabled;}
    IopStartResult load(const IopImage& image,std::vector<B>& ram,const std::vector<B>& args={},unsigned limit=100000){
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
    return run(ram,limit);
    }
    IopStartResult run(std::vector<B>& ram,unsigned limit=100000){
    IopStartResult out;
    auto snapshot=[&](){out.sio2_control=sio2_control;out.waiting=sync.waiting();for(auto& [name,lib]:libraries)out.libraries.emplace(name,lib.table);return out;};
    auto physical=[](U a){return a>=0x80000000&&a<0xc0000000?a&0x1fffffffu:a;};
    auto read=[&](U a,unsigned n){a=physical(a);if(a==0x1f808268&&n==4)return sio2_control;if(a&(n-1)||std::uint64_t(a)+n>ram.size())throw std::out_of_range("IOP bus");U v=0;for(unsigned i=0;i<n;++i)v|=U(ram[a+i])<<(8*i);return v;};
    auto write=[&](U a,U v,unsigned n){a=physical(a);if(a==0x1f808268&&n==4){sio2_control=v&0xfffu;return;}if(a&(n-1)||std::uint64_t(a)+n>ram.size())throw std::out_of_range("IOP bus");for(unsigned i=0;i<n;++i)ram[a+i]=B(v>>(8*i));};
    for(;out.steps<limit;++out.steps){
        if(!sync.schedule(intr_enabled)){
            out.waiting=sync.waiting();
            out.stop=sync.threads[1].state==IopSync::State::finished?(out.waiting?IopStartResult::Stop::quiescent:IopStartResult::Stop::returned):IopStartResult::Stop::blocked;
            return snapshot();
        }
        auto& c=sync.cpu();out.pc=c.pc;
        if(c.pc==IopSync::return_pc){if(sync.current==1)out.result=c.r[2];sync.finish();if(!sync.schedule(intr_enabled)){out.waiting=sync.waiting();out.stop=sync.threads[1].state==IopSync::State::finished?(out.waiting?IopStartResult::Stop::quiescent:IopStartResult::Stop::returned):IopStartResult::Stop::blocked;return snapshot();}continue;}
        if(auto it=imports.find(c.pc);it!=imports.end()){
            const auto& imp=it->second;
            if(imp.library=="loadcore"&&imp.ordinal==6&&!c.delay){
                const U table=c.r[4];
                try{
                    if(!mapped(table,36)||(table&3)||read(table,4)!=0x41c00000||read(table+4,4)!=0)throw std::runtime_error("bad export header");
                    std::string name;for(unsigned j=0;j<8;++j){char ch=char(read(table+12+j,1));if(!ch)break;name+=ch;}
                    if(name.empty()||libraries.count(name))throw std::runtime_error("duplicate/empty export name");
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
                const U a=c.r[4],b=c.r[5],d=c.r[6],e=c.r[7];
                auto complete=[&](U result){IopSync::complete(c,result);};
                auto check=[](bool ok){if(!ok)throw std::runtime_error("invalid IOP service arguments");};
                try{
                    if(imp.library=="loadcore"&&imp.ordinal==27){
                        // Original LOADCORE updates the two reboot handling bits
                        // in an export table. The reboot policy is not executed.
                        check(mapped(a,20)&&!(a&3)&&(read(a,4)==0x41c00000u||std::any_of(libraries.begin(),libraries.end(),[&](const auto& item){return item.second.table==a;})));
                        write(a+10,(read(a+10,2)&~6u)|(b&6u),2);complete(0);continue;
                    }else if(imp.library=="sifman"&&imp.ordinal==29){complete(sif_initialized?1:0);continue;
                    }else if(imp.library=="thevent"){
                        switch(imp.ordinal){
                        case 4:complete(sync.create_event(read(a,4),read(a+8,4)));continue;
                        case 6:case 7:sync.event_set(a,b,write);complete(0);continue;
                        case 8:case 9:sync.event_clear(a,b);complete(0);continue;
                        case 10:sync.event_wait(a,b,d,e,write);continue;
                        }
                    }else if(imp.library=="thbase"){
                        switch(imp.ordinal){
                        case 4:check(mapped(read(a+8,4),4));complete(sync.create_thread(read(a,4),read(a+8,4),read(a+12,4),read(a+16,4),c.r[28]));continue;
                        case 6:sync.start_thread(a,b);complete(0);continue;
                        case 8:check(sync.current!=1);sync.finish();continue;
                        case 20:complete(sync.current);continue;
                        }
                    }else if(imp.library=="thsemap"){
                        switch(imp.ordinal){
                        case 4:complete(sync.create_sema(read(a,4),read(a+8,4),read(a+12,4)));continue;
                        case 6:case 7:sync.sema_signal(a);complete(0);continue;
                        case 8:sync.sema_wait(a);continue;
                        }
                    }else if(imp.library=="intrman"){
                        switch(imp.ordinal){
                        case 4:check(a<irq.size()&&!irq[a].handler&&mapped(d,4)&&!(d&3)&&b<=2);irq[a]={b,d,e,false};complete(0);continue;
                        case 5:check(a<irq.size()&&irq[a].handler);irq[a]={};complete(0);continue;
                        case 6:check(a<irq.size());irq[a].enabled=true;complete(0);continue;
                        case 7:check(a<irq.size());if(b)write(b,irq[a].enabled?1:0,4);irq[a].enabled=false;complete(0);continue;
                        case 17:write(a,intr_enabled?1:0,4);intr_enabled=false;complete(0);continue;
                        case 18:check(a<=1);intr_enabled=a!=0;complete(0);continue;
                        }
                    }else if(imp.library=="dmacman"){
                        switch(imp.ordinal){
                        case 33:check(a<dma_priority.size()&&b<8);dma_priority[a]=b;complete(0);continue;
                        case 34:case 35:check(a<dma_enabled.size());dma_enabled[a]=imp.ordinal==34;complete(0);continue;
                        }
                    }
                }catch(const std::exception& ex){out.stop=IopStartResult::Stop::bus;out.detail=imp.library+":"+std::to_string(imp.ordinal)+" "+ex.what();return snapshot();}
            }
            out.stop=IopStartResult::Stop::import;out.detail=imp.library+":"+std::to_string(imp.ordinal)+" a0="+std::to_string(c.r[4])+" a1="+std::to_string(c.r[5]);return snapshot();
        }
        if(!mapped(c.pc,4)){out.stop=IopStartResult::Stop::bus;out.detail="PC outside loaded modules";return snapshot();}
        auto s=c.step(read,write);if(s!=IopCpu::Stop::none){out.stop=s==IopCpu::Stop::bus?IopStartResult::Stop::bus:IopStartResult::Stop::opcode;return snapshot();}
    }
    out.pc=sync.cpu().pc;return snapshot();
    }
};
inline IopStartResult trial_iop_start(const IopImage& image,unsigned limit=100000){
    std::vector<std::uint8_t> ram(0x200000);IopMachine machine;
    return machine.load(image,ram,{},limit);
}
}
