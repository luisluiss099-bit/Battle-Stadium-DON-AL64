#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace al64 {
// Initial register model, sound RAM PIO, and dry ADPCM PCM generation.
// Bounded DMA writes and MEMIN PCM blocks; no accurate ADSR, effects or sample IRQ.
class IopSpu2 {
    using U=std::uint32_t;using H=std::uint16_t;
    std::array<H,1024> regs_{};
    std::vector<H> ram_=std::vector<H>(1u<<20,0);
    std::array<U,2> tsa_{};
    std::array<H,2> dma_status_{};
    struct Adma {unsigned head=0,queued=0,pos=0;};
    std::array<Adma,2> adma_{};
    struct Voice {
        bool active=false,ended=true;
        U addr=0,loop=0,phase=0,pos=28,flags=0;
        int prev1=0,prev2=0;
        std::array<std::int16_t,28> pcm{};
    };
    std::array<std::array<Voice,24>,2> voices_{};
    static int clamp16(int x){return std::max(-32768,std::min(32767,x));}
    static int sar(int n,unsigned shift){if(!shift)return n;return n>=0?n/(1<<shift):-((-n+(1<<shift)-1)/(1<<shift));}
    static int volume(H x){return int(x&0x3fff)-(x&0x4000?0x4000:0);}
    U address(unsigned core,unsigned voice,unsigned offset)const{
        U p=core*0x400+0x1c0+voice*12+offset;
        return ((U(regs_[p/2]&15)<<16)|regs_[p/2+1])&0xfffff;
    }
    void key_on(unsigned core,U mask){
        for(unsigned i=0;i<24;++i)if(mask&(1u<<i)){
            auto& v=voices_[core][i];v={};v.active=true;v.ended=false;v.addr=address(core,i,0)&~7u;v.loop=address(core,i,4)&~7u;
        }
    }
    void key_off(unsigned core,U mask){
        for(unsigned i=0;i<24;++i)if(mask&(1u<<i)){voices_[core][i].active=false;voices_[core][i].ended=true;}
    }
    bool next_block(Voice& v){
        if(v.flags&1){v.ended=true;if(!(v.flags&2)){v.active=false;return false;}v.addr=v.loop;}
        H hdr=ram_[v.addr];unsigned shift=hdr&15,filter=(hdr>>4)&15;v.flags=(hdr>>8)&7;
        if(shift>12)shift=9; // documented reserved shift fallback
        if(filter>4)throw std::out_of_range("SPU2 ADPCM predictor unsupported");
        static constexpr int coeff[5][2]={{0,0},{60,0},{115,-52},{98,-55},{122,-60}};
        if(v.flags&4)v.loop=v.addr;
        for(unsigned i=0;i<28;++i){
            const U packed=ram_[(v.addr+1+i/4)&0xfffff];int nib=(packed>>((i%4)*4))&15;if(nib>=8)nib-=16;
            int x=clamp16(sar(nib*4096,shift)+sar(v.prev1*coeff[filter][0]+v.prev2*coeff[filter][1]+32,6));
            v.pcm[i]=static_cast<std::int16_t>(x);v.prev2=v.prev1;v.prev1=x;
        }
        v.addr=(v.addr+8)&0xfffff;v.pos=0;return true;
    }
    int voice_sample(Voice& v,U pitch){
        if(!v.active)return 0;
        if(v.pos==28&&!next_block(v))return 0;
        int sample=v.pcm[v.pos];v.phase+=std::min<U>(pitch,0x3fff);
        while(v.phase>=0x1000&&v.active){v.phase-=0x1000;++v.pos;if(v.pos==28&&!next_block(v))break;}
        return sample;
    }
    U end_mask(unsigned core)const{U mask=0;for(unsigned i=0;i<24;++i)if(voices_[core][i].ended)mask|=1u<<i;return mask;}

    static U index(U addr){return addr-0x1f900000u;}
    static bool config(U off){
        const U c=off&0x3ff;
        return c<0x180||(c>=0x180&&c<=0x19e)||(c>=0x1c0&&c<=0x33e)||
               (off>=0x760&&off<=0x7ae)||off==0x7c0||off==0x7c6||off==0x7c8||off==0x7ca||c==0x1ae;
    }
    void store_tsa(unsigned core){const auto base=core*0x400;regs_[(base+0x1a8)/2]=H(tsa_[core]>>16);regs_[(base+0x1aa)/2]=H(tsa_[core]);}
public:
    void dma_begin(unsigned core){dma_status_.at(core)=0x400;}
    void dma_complete(unsigned core){dma_status_.at(core)=0x80;}
    bool auto_dma(unsigned core)const{return (regs_.at((core*0x400+0x1b0)/2)&(1u<<core))!=0;}
    unsigned auto_dma_free(unsigned core)const{return 2-adma_.at(core).queued;}
    // Full 1024-byte MEMIN blocks are planar: 256 left then 256 right samples.
    // The two physical buffers are never overwritten before their samples are consumed.
    void dma_write(unsigned core,const std::uint8_t* src,std::size_t n){
        if(core>1||!src||!n||(n&1)||n>2*1024*1024)throw std::out_of_range("SPU2 DMA bounds");
        auto word=[&](std::size_t i){return H(U(src[i])|(U(src[i+1])<<8));};
        if(regs_[(core*0x400+0x1b0)/2]&(1u<<core)){
            auto& q=adma_[core];if((n%1024)||n/1024>2-q.queued)throw std::out_of_range("SPU2 AutoDMA buffer full or partial block unsupported");
            for(std::size_t off=0;off<n;off+=1024){U slot=(q.head+q.queued)%2,base=0x2000+core*0x400+slot*0x100;
                for(unsigned i=0;i<256;++i){ram_[base+i]=word(off+i*2);ram_[base+0x200+i]=word(off+512+i*2);}++q.queued;}
        }else{
            if((regs_[(core*0x400+0x19a)/2]&0x30)!=0x20)throw std::out_of_range("SPU2 normal DMA write mode");
            for(std::size_t i=0;i<n;i+=2){ram_[tsa_[core]]=word(i);tsa_[core]=(tsa_[core]+1)&0xfffff;}store_tsa(core);
        }
    }
    static bool handles(U a){return a>=0x1f900000u&&a<0x1f900800u;}
    U read(U addr,unsigned n)const{
        if(!handles(addr)||n!=2||(addr&1))throw std::out_of_range("SPU2 register width");
        U off=index(addr),c=off&0x3ff;
        if(c==0x344)return dma_status_[off/0x400];
        if(c==0x340)return end_mask(off/0x400)&0xffff;
        if(c==0x342)return end_mask(off/0x400)>>16;
        if(off==0x7c2)return 0; // no SPU2 interrupt generated yet
        if(config(off)||(c>=0x1a0&&c<=0x1a6)||c==0x1a8||c==0x1aa||c==0x1b0)return regs_[off/2];
        throw std::out_of_range("unsupported SPU2 register read");
    }
    void write(U addr,U value,unsigned n){
        if(!handles(addr)||n!=2||(addr&1))throw std::out_of_range("SPU2 register width");
        U off=index(addr),c=off&0x3ff,core=off/0x400;H v=H(value);
        if(c==0x1a8||c==0x1aa){if(c==0x1a8)tsa_[core]=(tsa_[core]&0xffff)|((U(v)&15)<<16);else tsa_[core]=(tsa_[core]&0xf0000)|v;store_tsa(core);return;}
        if(c==0x1ac){ram_[tsa_[core]]=v;tsa_[core]=(tsa_[core]+1)&0xfffff;store_tsa(core);return;}
        if(c==0x1a0||c==0x1a2){regs_[off/2]=v;key_on(core,c==0x1a2?(U(v)&255)<<16:U(v));return;}
        if(c==0x1a4||c==0x1a6){regs_[off/2]=v;key_off(core,c==0x1a6?(U(v)&255)<<16:U(v));return;}
        if(c==0x340||c==0x342){U mask=c==0x342?(U(v)&255)<<16:U(v);for(unsigned i=0;i<24;++i)if(mask&(1u<<i))voices_[core][i].ended=false;return;}
        if(c==0x1b0){if(v&~(1u<<core))throw std::out_of_range("SPU2 AutoDMA mode unsupported");if(!v)adma_[core]={};regs_[off/2]=v;return;}
        if(off==0x7c2){if(v)throw std::out_of_range("SPU2 IRQ status write");return;}
        if(c==0x19a&&(v&0x30)==0x30)throw std::out_of_range("SPU2 DMA read unsupported");
        if(config(off)){regs_[off/2]=v;if(c==0x19a&&!(v&0x8000))dma_status_[core]=0;return;}
        throw std::out_of_range("unsupported SPU2 register write");
    }
    // One 48-kHz frame, nearest-neighbor pitch, fixed gain, dry path only.
    // Not called by the Android UI; enables deterministic PCM tests/inspection.
    std::array<std::int16_t,2> render_frame(){
        int left=0,right=0;
        for(unsigned core=0;core<2;++core){
            U base=core*0x400,master=0x760+core*40;
            int l=0,r=0;U ml=(U(regs_[(base+0x18a)/2]&255)<<16)|regs_[(base+0x188)/2];
            U mr=(U(regs_[(base+0x192)/2]&255)<<16)|regs_[(base+0x190)/2];
            for(unsigned i=0;i<24;++i){U p=base+i*16;int sample=voice_sample(voices_[core][i],regs_[(p+4)/2]);
                if((ml&(1u<<i))&&!(regs_[p/2]&0x8000))l+=sample*volume(regs_[p/2])/16384;
                if((mr&(1u<<i))&&!(regs_[(p+2)/2]&0x8000))r+=sample*volume(regs_[(p+2)/2])/16384;
            }
            auto& q=adma_[core];
            if(q.queued){U p=0x2000+core*0x400+q.head*0x100+q.pos;
                auto signed_word=[](H x){return int(x)-(x&0x8000?65536:0);};
                l+=signed_word(ram_[p])*volume(regs_[(master+12)/2])/16384;
                r+=signed_word(ram_[p+0x200])*volume(regs_[(master+14)/2])/16384;
                if(++q.pos==256){q.pos=0;q.head^=1;--q.queued;}
            }
            if(!(regs_[master/2]&0x8000))left+=clamp16(l)*volume(regs_[master/2])/16384;
            if(!(regs_[(master+2)/2]&0x8000))right+=clamp16(r)*volume(regs_[(master+2)/2])/16384;
        }
        return {static_cast<std::int16_t>(clamp16(left)),static_cast<std::int16_t>(clamp16(right))};
    }
    H sound_word(U word)const{return ram_.at(word);}
};
}
