#pragma once
#include "ee_kernel.hpp"
#include <sstream>
namespace al64 {
// A single owned runtime session. All methods are called from one host thread.
// Frontends provide input and consume scanout/PCM; no game-specific state overrides.
struct Scanout {unsigned width=0,height=0;std::vector<std::uint32_t> argb;};
inline Scanout capture_scanout(const EeGs& gs){
    const auto pmode=gs.read(0x12000000);
    // Single display circuit output. Full PMODE dual-circuit blending is pending.
    unsigned c=(pmode&1)?0:(pmode&2)?1:2;
    if(c==2)return {};
    auto fb=gs.read(0x12000070+c*0x20),d=gs.read(0x12000080+c*0x20);
    unsigned base=fb&511,bw=(fb>>9)&63,fmt=(fb>>15)&31,x=(fb>>32)&2047,y=(fb>>43)&2047;
    unsigned w=(((d>>32)&4095)+1)/(((d>>23)&15)+1),h=(((d>>44)&2047)+1)/(((d>>27)&3)+1);
    // Interlaced frame mode reads a half-height framebuffer. Bob presentation
    // repeats each source row, rather than reading into an adjacent buffer.
    // Field history/weaving and dual-circuit blending are not modeled here.
    const bool half=(gs.read(0x12000020)&3)==3;
    unsigned source_height=half?(h+1)/2:h;
    if(!bw||fmt>1||!w||!h||w>1024||h>1024||x+w>2048||y+source_height>2048)return {};
    Scanout f;f.width=w;f.height=h;f.argb.resize(std::size_t(w)*h);
    for(unsigned j=0;j<h;++j)for(unsigned i=0;i<w;++i){auto p=gs.framebuffer_pixel(base,bw,x+i,y+(half?j/2:j));f.argb[std::size_t(j)*w+i]=0xff000000u|((p&255)<<16)|(p&0xff00)|((p>>16)&255);}
    return f;
}
class GameSession {
    LoadedElf image_;
    EeCpu cpu_;
    EeKernel kernel_;
    std::uint64_t iterations_=0,shown_=0;
    std::string fault_;
public:
    explicit GameSession(const ReadAt& read):image_(load_elf(read_game_elf(read))),kernel_(image_.image_end,image_.writable_bss,image_.writable_load){
        std::uint8_t magic[4];read(0,magic,4);
        std::shared_ptr<const IsoDisc> disc;
        if(!(magic[0]==0x7f&&magic[1]=='E'&&magic[2]=='L'&&magic[3]=='F'))disc=std::make_shared<IsoDisc>(read);
        cpu_.pc=image_.entry;kernel_.iop.emplace(disc);kernel_.iop->set_pad(true);kernel_.iop->capture_audio(true);kernel_.iop->start(image_.memory);
    }
    void set_buttons(std::uint16_t mask){kernel_.iop->set_pad(true,mask);}
    bool run(unsigned limit){
        if(!limit||limit>10000000)throw std::invalid_argument("session slice limit");
        if(!fault_.empty())return false;
        for(unsigned n=0;n<limit;++n){
            auto s=kernel_step(kernel_,cpu_,image_.memory);++iterations_;
            if(s.stop==Stop::none)continue;
            if(s.stop==Stop::syscall&&handle_syscall(kernel_,cpu_,image_.memory)==KernelResult::handled)continue;
            std::ostringstream out;out<<"Runtime stopped at iteration "<<iterations_<<" reason="<<int(s.stop)<<" PC=0x"<<std::hex<<s.pc<<" opcode=0x"<<s.word;
            if(!kernel_.iop->last_error().empty())out<<" "<<kernel_.iop->last_error();
            if(s.stop==Stop::memory_fault)out<<" "<<image_.memory.last_fault();
            fault_=out.str();return false;
        }
        return true;
    }
    const std::string& fault()const{return fault_;}
    std::uint64_t iterations()const{return iterations_;}
    Scanout frame(){const auto epoch=image_.memory.gs().frame_epoch();if(epoch==shown_)return {};shown_=epoch;return capture_scanout(image_.memory.gs());}
    std::vector<std::int16_t> audio(){return kernel_.iop->take_audio();}
};
}
