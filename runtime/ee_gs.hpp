#pragma once
#include <array>
#include <vector>
#include <algorithm>
#include <utility>
#include <cstdint>
#include <stdexcept>
namespace al64 {
// Bounded GS software sprite rasterizer and privileged control state.
class EeGs {
    using U=std::uint32_t;using Q=std::uint64_t;
    std::array<Q,15> display_{};
    U video_clock_=0,video_period_=0;
    Q csr_=0x551b4000u,imr_=0x7f00u,busdir_=0,siglbl_=0;
    std::vector<U> vram_=std::vector<U>(1u<<20,0);
    std::array<Q,128> regs_{};
    Q vertex_=0;bool have_vertex_=false;
    static U pixel_address(U base,U bw,U x,U y,bool z){
        U bx=(x>>3)&7,by=(y>>3)&3;
        U block=(bx&1)|((by&1)<<1)|((bx&2)<<1)|((by&2)<<2)|((bx&4)<<2);
        if(z)block^=24;
        U col=((y&6)<<3)|((x&6)<<1)|((y&1)<<1)|(x&1);
        return (base*2048+((y>>5)*bw+(x>>6))*2048+block*64+col)&0xfffff;
    }
    void sprite(Q a,Q b){
        Q prim=regs_[0];if(!(regs_[0x1a]&1))prim=(prim&7)|(regs_[0x1b]&0x7f8);
        if((prim&7)!=6||(prim&0xf0))throw std::out_of_range("unsupported GS primitive attributes");
        U ctx=(prim>>9)&1;Q frame=regs_[0x4c + ctx],zbuf=regs_[0x4e + ctx],off=regs_[0x18+ctx],sc=regs_[0x40+ctx],test=regs_[0x47+ctx];
        U bw=(frame>>16)&63,fmt=(frame>>24)&63,zfmt=(zbuf>>24)&15;
        if(!bw||fmt>1||(zfmt>1&&(!(zbuf&(1ULL<<32))||((test>>17)&3)!=1))||(test&0x4001)||!(test&0x10000))throw std::out_of_range("unsupported GS sprite format/test");
        int ox=off&65535,oy=(off>>32)&65535;
        auto ceil16=[](int n){return n>=0?(n+15)/16:n/16;};
        int x0=std::max(int(sc&2047),ceil16(int(a&65535)-ox)),x1=std::min(int((sc>>16)&2047)+1,ceil16(int(b&65535)-ox));
        int y0=std::max(int((sc>>32)&2047),ceil16(int((a>>16)&65535)-oy)),y1=std::min(int((sc>>48)&2047)+1,ceil16(int((b>>16)&65535)-oy));
        U color=U(regs_[1]),mask=U(frame>>32)|(fmt==1?0xff000000u:0),z=U(b>>32),zmask=zfmt==1?0xffffffu:0xffffffffu;
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            U zi=pixel_address(zbuf&511,bw,x,y,true),fi=pixel_address(frame&511,bw,x,y,false);
            U zt=(test>>17)&3,old=zt>1?vram_[zi]&zmask:0,depth=z&zmask;
            if(!zt||(zt==2&&depth<old)||(zt==3&&depth<=old))continue;
            vram_[fi]=(vram_[fi]&mask)|(color&~mask);
            if(!(zbuf&(1ULL<<32)))vram_[zi]=(vram_[zi]&~zmask)|depth;
        }
    }
    void ad(U reg,Q value){
        switch(reg){
        case 0:regs_[0]=value;have_vertex_=false;return;
        case 5:if(!have_vertex_){vertex_=value;have_vertex_=true;}else{sprite(vertex_,value);have_vertex_=false;}return;
        case 1:case 0x18:case 0x19:case 0x1a:case 0x1b:case 0x3b:case 0x40:case 0x41:case 0x42:case 0x43:case 0x45:case 0x46:case 0x47:case 0x48:case 0x4c:case 0x4d:case 0x4e:case 0x4f:regs_[reg]=value;return;
        case 0x61:csr_|=2;return;
        case 0x7f:return;
        default:throw std::out_of_range("unsupported GS A+D register");
        }
    }
    static Q le64(const std::uint8_t* p){Q v=0;for(unsigned i=0;i<8;++i)v|=Q(p[i])<<(i*8);return v;}
    void parse(const std::uint8_t* p,std::size_t qwc){
        std::size_t i=0;bool eop=false;
        while(i<qwc){Q tag=le64(p+16*i),desc=le64(p+16*i+8);++i;
            unsigned loops=tag&32767,nreg=(tag>>60)&15;if(!nreg)nreg=16;
            if(((tag>>58)&3)||std::size_t(loops)*nreg>qwc-i)throw std::out_of_range("unsupported/truncated GIF packet");
            if(tag&(1ULL<<46))ad(0,(tag>>47)&2047);
            for(unsigned l=0;l<loops;++l)for(unsigned r=0;r<nreg;++r,++i){
                U code=(desc>>(4*r))&15;Q value=le64(p+i*16);
                if(code==14)ad(le64(p+i*16+8)&255,value);else if(code==15){}else throw std::out_of_range("unsupported packed GIF descriptor");
            }
            eop=(tag&0x8000)!=0;
        }
        if(!eop||have_vertex_)throw std::out_of_range("incomplete GIF packet");
    }
public:
    void gif_packet(const std::uint8_t* p,std::size_t qwc){EeGs next=*this;next.parse(p,qwc);*this=std::move(next);}
    U framebuffer_pixel(U base,U bw,U x,U y)const{return vram_[pixel_address(base,bw,x,y,false)];}
    static bool handles(U a){U p=a&~7u;return (p>=0x12000000u&&p<=0x120000e0u&&!(p&15))||p==0x12001000u||p==0x12001010u||p==0x12001040u||p==0x12001080u;}
    Q read(U a)const{
        if(a>=0x12000000u&&a<=0x120000e0u&&!(a&15))return display_[(a-0x12000000u)/16];
        switch(a){case 0x12001000:return csr_;case 0x12001010:return imr_;case 0x12001040:return busdir_;case 0x12001080:return siglbl_;default:throw std::out_of_range("GS privileged address");}
    }
    void write(U a,Q v){
        if(a>=0x12000000u&&a<=0x120000e0u&&!(a&15)){display_[(a-0x12000000u)/16]=v;return;}
        switch(a){
        case 0x12001000:if(v&0x200u){csr_=0x551b4000u;imr_=0x7f00u;busdir_=0;siglbl_=0;}csr_&=~(v&31);return;
        case 0x12001010:imr_=(v&0x1f00u)|0x6000u;return;
        case 0x12001040:if(v>1)throw std::out_of_range("GS BUSDIR");busdir_=v;return;
        case 0x12001080:siglbl_=v;return;
        default:throw std::out_of_range("GS privileged address");
        }
    }
    // Approximate EE-cycle clock: VBLANK start/end events, no scanline renderer.
    U tick(){
        if(!video_period_)return 0;
        if(++video_clock_==video_period_*9/10){csr_|=8;csr_^=0x2000;return 1u<<2;}
        if(video_clock_>=video_period_){video_clock_=0;return 1u<<3;}
        return 0;
    }
    void set_crt(U interlaced,U mode,U frame){
        if(interlaced>1||frame>1||(mode!=2&&mode!=3))throw std::out_of_range("Unsupported CRT mode");
        display_[2]=interlaced|(frame<<1);
        video_period_=mode==2?4920000:5898240;video_clock_=0;
    }
};
}
