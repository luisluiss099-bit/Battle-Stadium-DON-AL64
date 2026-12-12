#include "ee_cpu.hpp"
#include "ee_kernel.hpp"
#include "game_session.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <iterator>
#include <string>
// Host verification of the same scanout/input path used by the Android JNI.
// Game data and captured frames stay local; never include them in releases.
namespace {
using U64=std::uint64_t;
U64 parse_steps(const char* arg){
    std::string value(arg);std::size_t pos=0;
    if(value.empty()||value.find_first_not_of("0123456789")!=std::string::npos)
        throw std::invalid_argument("expected unsigned decimal iteration count");
    auto n=std::stoull(value,&pos);
    if(pos!=value.size()||!n)throw std::invalid_argument("iteration count must be positive");
    return n;
}
void dump_session_frame(al64::GameSession& game,const std::string& prefix){
    auto frame=game.frame();
    if(frame.argb.empty()){
        std::cout<<"checkpoint="<<game.iterations()<<" no new scanout\n";
        return;
    }
    auto path=prefix+"-"+std::to_string(game.iterations())+".ppm";
    std::ofstream out(path,std::ios::binary);
    if(!out)throw std::runtime_error("cannot open scanout output");
    out<<"P6\n"<<frame.width<<" "<<frame.height<<"\n255\n";
    std::vector<char> rgb;rgb.reserve(frame.argb.size()*3);
    for(auto p:frame.argb){
        rgb.push_back(static_cast<char>((p>>16)&255));
        rgb.push_back(static_cast<char>((p>>8)&255));
        rgb.push_back(static_cast<char>(p&255));
    }
    out.write(rgb.data(),static_cast<std::streamsize>(rgb.size()));
    out.close();
    if(!out)throw std::runtime_error("cannot write scanout");
    std::cout<<"checkpoint="<<game.iterations()<<" scanout="<<frame.width<<"x"<<frame.height<<" "<<path<<"\n";
}
int session_probe(int argc,char** argv){
    if(argc!=6&&argc!=7){
        std::cerr<<"usage: ee_probe --session local.iso-or-elf max_steps capture_every output_prefix [start_at]\n";
        return 2;
    }
    const auto budget=parse_steps(argv[3]), interval=parse_steps(argv[4]);
    const auto start=argc==7?parse_steps(argv[6]):budget;
    const U64 pulse_on=10000000, pulse_period=100000000;
    std::ifstream in(argv[2],std::ios::binary);
    if(!in)throw std::runtime_error("cannot open local ISO or ELF");
    al64::GameSession game([&](U64 off,std::uint8_t* dst,std::size_t n){
        in.clear();in.seekg(static_cast<std::streamoff>(off));
        if(!in.read(reinterpret_cast<char*>(dst),static_cast<std::streamsize>(n)))
            throw std::runtime_error("short disc read");
    });
    U64 next=std::min(interval,budget), audio_samples=0, nonzero=0;
    unsigned peak=0;
    while(game.iterations()<budget){
        const auto now=game.iterations();
        U64 step=std::min<U64>(1000000,next-now);
        bool pressed=false;
        if(now<start)step=std::min(step,start-now);
        else if(argc==7){
            const auto phase=(now-start)%pulse_period;
            pressed=phase<pulse_on;
            step=std::min(step,(pressed?pulse_on:pulse_period)-phase);
        }
        game.set_buttons(pressed?8:0);
        const bool ok=game.run(static_cast<unsigned>(step));
        const auto pcm=game.audio();
        audio_samples+=pcm.size();
        for(auto p:pcm){
            if(p)++nonzero;
            const unsigned magnitude=p<0?unsigned(-int(p)):unsigned(p);
            peak=std::max(peak,magnitude);
        }
        if(!ok||game.iterations()==next){
            dump_session_frame(game,argv[5]);
            std::cout<<"audio_samples="<<audio_samples<<" nonzero="<<nonzero<<" peak="<<peak<<"\n"<<std::flush;
            if(!ok){std::cout<<game.fault()<<"\n";return 1;}
            if(next==budget)break;
            next+=std::min(interval,budget-next);
        }
    }
    std::cout<<"session iteration budget reached: "<<game.iterations()<<"\n";
    return 0;
}
}
int main(int argc,char**argv){
    if(argc>1&&std::string(argv[1])=="--session"){
        try{return session_probe(argc,argv);}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 2;}
    }
    if(argc!=2&&argc!=3){std::cerr<<"usage: ee_probe local.iso-or-elf [max_steps]\n";return 2;}
    try{
        unsigned long count=argc==3?std::stoul(argv[2]):1000;
        if(!count||count>500000000)throw std::invalid_argument("max_steps outside 1..500000000");
        std::ifstream f(argv[1],std::ios::binary);if(!f)throw std::runtime_error("cannot open ELF");
        auto read=[&](std::uint64_t off,std::uint8_t* dst,std::size_t n){f.clear();f.seekg(off);if(!f.read(reinterpret_cast<char*>(dst),n))throw std::runtime_error("Short read");};
        auto image=al64::load_elf(al64::read_game_elf(read));al64::EeCpu cpu;cpu.pc=image.entry;
        al64::EeKernel kernel(image.image_end,image.writable_bss,image.writable_load);
        std::uint8_t magic[4];read(0,magic,4);std::shared_ptr<const al64::IsoDisc> disc;
        if(!(magic[0]==0x7f&&magic[1]=='E'&&magic[2]=='L'&&magic[3]=='F'))disc=std::make_shared<al64::IsoDisc>(read);
        kernel.iop.emplace(disc);kernel.iop->start(image.memory);
        for(unsigned long n=0;n<count;++n){
            auto s=al64::kernel_step(kernel,cpu,image.memory);
            if(s.stop==al64::Stop::syscall){
                const auto id=cpu.gpr[3].lo;
                const auto caller=kernel.current;
                const auto a0=cpu.gpr[4].lo,a1=cpu.gpr[5].lo;
                const auto k=al64::handle_syscall(kernel,cpu,image.memory);
                std::cout<<"syscall=0x"<<std::hex<<id<<" ("<<al64::syscall_name(static_cast<std::uint32_t>(id))<<") pc=0x"<<s.pc<<" result="<<static_cast<int>(k)<<" thread="<<std::dec<<caller<<" next="<<kernel.current<<std::hex<<" active_v0=0x"<<cpu.gpr[2].lo<<" a0="<<a0<<" a1="<<a1<<std::dec<<" steps="<<n<<"\n";
                if(k==al64::KernelResult::handled)continue;
            }
            if(s.stop!=al64::Stop::none){
                std::cout<<"steps="<<n<<" stop="<<static_cast<int>(s.stop)<<" pc=0x"<<std::hex<<s.pc
                         <<" word=0x"<<s.word<<" delay="<<cpu.delay<<"\n";
                if(s.stop==al64::Stop::memory_fault){std::cout<<"EE fault: "<<image.memory.last_fault()<<"\n";
                    for(auto a:{0x10009000u,0x10009010u,0x10009020u,0x10009030u})std::cout<<std::hex<<a<<"="<<image.memory.read32(a)<<" ";std::cout<<"\n";}
                if(s.stop==al64::Stop::syscall){
                    std::cout<<"syscall=0x"<<cpu.gpr[3].lo;
                    for(unsigned reg=4;reg<=8;++reg)std::cout<<" arg"<<reg-4<<"=0x"<<cpu.gpr[reg].lo;
                    std::cout<<"\n";
                    if(static_cast<std::uint32_t>(cpu.gpr[3].lo)==0x20){
                        const auto a=static_cast<std::uint32_t>(cpu.gpr[4].lo);
                        try{for(unsigned j=0;j<9;++j)std::cout<<"thread["<<j<<"]=0x"<<image.memory.read32(a+j*4)<<" ";std::cout<<"\n";}catch(const std::exception&){}
                    }
                }
                for(unsigned r=0;r<32;++r)std::cout<<"r"<<std::dec<<r<<"=0x"<<std::hex<<cpu.gpr[r].lo<<" "<<(r%4==3?"\n":"");
                for(unsigned r=0;r<32;++r)std::cout<<"f"<<std::dec<<r<<"=0x"<<std::hex<<cpu.fpr[r]<<" "<<(r%4==3?"\n":"");
                std::cout<<"hi=0x"<<cpu.hi<<" lo=0x"<<cpu.lo<<"\n";
                if(kernel.iop){auto a=kernel.iop->audio_stats();std::cout<<std::dec<<"audio_frames="<<a[0]<<" nonzero="<<a[1]<<" peak="<<a[2]<<"\n";}
                if(kernel.iop&&!kernel.iop->last_error().empty())std::cout<<kernel.iop->last_error()<<"\n";
                return 1;
            }
        }
        std::cout<<"step budget reached: "<<count<<" pc=0x"<<std::hex<<cpu.pc<<" idle="<<kernel.idle<<" irq="<<kernel.irq_active<<" cop0="<<cpu.cop0_status<<" word="<<image.memory.read32(cpu.pc)<<"\n";
        for(auto& t:kernel.threads)if(t.used)std::cout<<"thread "<<(&t-kernel.threads.data())<<" state "<<int(t.state)<<" suspended "<<t.suspended<<" priority "<<t.priority<<" pc "<<t.context.pc<<" sem "<<t.waiting_sema<<"\n";
        for(unsigned i=0;i<4;++i){auto base=0x10000000+0x800*i;std::cout<<"timer "<<i<<" count "<<image.memory.read32(base)<<" mode "<<image.memory.read32(base+0x10)<<" cmp "<<image.memory.read32(base+0x20)<<"\n";}
        std::cout<<"intc "<<image.memory.read32(0x1000f000)<<" mask "<<image.memory.read32(0x1000f010)<<"\n";
        if(kernel.iop){auto a=kernel.iop->audio_stats();std::cout<<std::dec<<"audio_frames="<<a[0]<<" nonzero="<<a[1]<<" peak="<<a[2]<<"\n";}
        std::cout<<"debug="<<kernel.debug_log<<"\n";
    }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 2;}
}
