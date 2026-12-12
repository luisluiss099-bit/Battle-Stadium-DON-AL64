#pragma once
#include <array>
#include <vector>
#include <algorithm>
#include <utility>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <cmath>
#include <cstring>
namespace al64 {
// Bounded GS software sprite and untextured triangle rasterizer; not cycle accurate.
class EeGs {
    using U=std::uint32_t;using Q=std::uint64_t;
    std::array<Q,15> display_{};
    U video_clock_=0,video_period_=0;
    std::uint64_t frame_epoch_=0;
    Q csr_=0x551b4000u,imr_=0x7f00u,busdir_=0,siglbl_=0;
    std::vector<U> vram_=std::vector<U>(1u<<20,0);
    std::array<Q,128> regs_{};
    Q vertex_=0;bool have_vertex_=false;
    Q sprite_st_=0,sprite_uv_=0;U sprite_q_=0;
    U packed_q_=0x3f800000;
    struct Transfer {U base=0,bw=0,fmt=0,x=0,y=0,w=0,h=0,index=0,partial=0,used=0;bool active=false;} transfer_;
    struct Vertex {Q xyz;U rgba;Q st,uv;U q;};
    std::array<Vertex,3> triangle_{};unsigned triangle_count_=0;
    Q primitive()const{return (regs_[0x1a]&1)?regs_[0]:(regs_[0]&7)|(regs_[0x1b]&0x7f8);}
    static U pixel_address(U base,U bw,U x,U y,bool z){
        U bx=(x>>3)&7,by=(y>>3)&3;
        U block=(bx&1)|((by&1)<<1)|((bx&2)<<1)|((by&2)<<2)|((bx&4)<<2);
        if(z)block^=24;
        U col=((y&6)<<3)|((x&6)<<1)|((y&1)<<1)|(x&1);
        return (base*2048+((y>>5)*bw+(x>>6))*2048+block*64+col)&0xfffff;
    }
    // 16-bit Z uses 64x64 pages, 16x8 blocks, and halfword columns.
    static bool z16(U fmt){return fmt==2||fmt==10;}
    static U depth_mask(U fmt){return z16(fmt)?0xffffu:fmt==1?0xffffffu:0xffffffffu;}
    static U half_address(U base,U bw,U x,U y,U fmt,bool z){
        const U bx=(x>>4)&3,by=(y>>3)&7;
        U block=fmt==10?((bx&1)<<1)|((bx&2)<<3)|(by&1)|((by&2)<<2)|(by&4):((bx&1)<<1)|((bx&2)<<2)|(by&1)|((by&2)<<1)|((by&4)<<2);
        if(z)block^=24;
        U col=((x&1)<<1)|((x&2)<<2)|((x&4)<<2)|((x&8)>>3)|((y&1)<<2)|((y&6)<<4);
        return (base*128+((y>>6)*bw+(x>>6))*4096+block*128+col)&0x1fffff;
    }
    U read_depth(U base,U bw,U x,U y,U fmt)const{
        if(z16(fmt)){U a=half_address(base*32,bw,x,y,fmt,true);return (vram_[a/2]>>((a&1)*16))&65535;}
        return vram_[pixel_address(base,bw,x,y,true)]&depth_mask(fmt);
    }
    void write_depth(U base,U bw,U x,U y,U fmt,U depth){
        if(z16(fmt)){U a=half_address(base*32,bw,x,y,fmt,true),shift=(a&1)*16;auto& dst=vram_[a/2];dst=(dst&~(65535u<<shift))|((depth&65535)<<shift);}
        else{auto& dst=vram_[pixel_address(base,bw,x,y,true)];U mask=depth_mask(fmt);dst=(dst&~mask)|(depth&mask);}
    }
    // PSMT4: 128x128 pages, 32x16 blocks; nibble address within each block.
    static U nibble_address(U base,U bw,U x,U y){
        U bx=(x>>5)&3,by=(y>>4)&7;
        U block=((bx&1)<<1)|((bx&2)<<2)|(by&1)|((by&2)<<1)|((by&4)<<2);
        U col=((y&12)<<5)|((x&1)<<3)|((x&2)<<4)|((((x>>2)^(y>>1)^(y>>2))&1)<<6)|((x&24)>>2)|((y&1)<<4)|((y>>1)&1);
        return (base*512+((y>>7)*std::max(1u,bw/2)+(x>>7))*16384+block*512+col)&0x7fffff;
    }
    // PSMT8 uses the 32-bit page block order, with 16x16 byte blocks.
    static U byte_address(U base,U bw,U x,U y){
        U bx=(x>>4)&7,by=(y>>4)&3;
        U block=(bx&1)|((by&1)<<1)|((bx&2)<<1)|((by&2)<<2)|((bx&4)<<2);
        U col=((y&12)<<4)|((x&1)<<2)|((x&2)<<3)|((((x>>2)^(y>>1)^(y>>2))&1)<<5)|((x&8)>>2)|((y&1)<<3)|((y>>1)&1);
        return (base*256+((y>>6)*std::max(1u,bw/2)+(x>>7))*8192+block*256+col)&0x3fffff;
    }
    U read_texel(U base,U bw,U fmt,U x,U y)const{
        if(fmt==19){U a=byte_address(base,bw,x,y);return (vram_[a/4]>>((a&3)*8))&255;}
        if(fmt==20){U a=nibble_address(base,bw,x,y);return (vram_[a/8]>>((a&7)*4))&15;}
        if(fmt==0||fmt==1)return vram_[(base*64+pixel_address(0,bw,x,y,false))&0xfffff]&(fmt==1?0xffffffu:0xffffffffu);
        if(z16(fmt)){U a=half_address(base,bw,x,y,fmt,false);return (vram_[a/2]>>((a&1)*16))&65535;}
        throw std::out_of_range("unsupported GS texel format "+std::to_string(fmt));
    }
    void write_texel(U base,U bw,U fmt,U x,U y,U value){
        if(fmt==19){U a=byte_address(base,bw,x,y),shift=(a&3)*8;auto& dst=vram_[a/4];dst=(dst&~(255u<<shift))|((value&255)<<shift);return;}
        if(fmt==20){U a=nibble_address(base,bw,x,y),shift=(a&7)*4;auto& dst=vram_[a/8];dst=(dst&~(15u<<shift))|((value&15)<<shift);return;}
        if(fmt==0||fmt==1){auto& dst=vram_[(base*64+pixel_address(0,bw,x,y,false))&0xfffff];U mask=fmt==1?0xffffffu:0xffffffffu;dst=(dst&~mask)|(value&mask);return;}
        if(z16(fmt)){U a=half_address(base,bw,x,y,fmt,false),shift=(a&1)*16;auto& dst=vram_[a/2];dst=(dst&~(65535u<<shift))|((value&65535)<<shift);return;}
        throw std::out_of_range("unsupported GS texture transfer format "+std::to_string(fmt));
    }
    void begin_transfer(Q value){
        if(value==3){transfer_={};return;}
        if(value!=0||transfer_.active)throw std::out_of_range("unsupported GS transfer direction/state");
        Q b=regs_[0x50],p=regs_[0x51],r=regs_[0x52];Transfer t;
        t.base=(b>>32)&0x3fff;t.bw=(b>>48)&63;t.fmt=(b>>56)&63;t.x=(p>>32)&2047;t.y=(p>>48)&2047;t.w=r&4095;t.h=(r>>32)&4095;
        if(!t.bw||!t.w||!t.h||t.w*t.h>4194304||(t.fmt!=0&&t.fmt!=1&&!z16(t.fmt)&&t.fmt!=20&&t.fmt!=19))throw std::out_of_range("unsupported GS upload format/bounds fmt="+std::to_string(t.fmt)+" w="+std::to_string(t.w)+" h="+std::to_string(t.h));
        t.active=true;transfer_=t;
    }
    void image_data(const std::uint8_t* p,std::size_t n){
        auto& t=transfer_;if(!t.active)throw std::out_of_range("GS IMAGE without active upload");
        if(t.fmt==20){for(std::size_t i=0;i<n;++i){if(!t.active){if(n-i>=16)throw std::out_of_range("excess GS indexed image data");break;}
            for(unsigned k=0;k<2&&t.active;++k){write_texel(t.base,t.bw,t.fmt,(t.x+t.index%t.w)&2047,(t.y+t.index/t.w)&2047,(p[i]>>(4*k))&15);if(++t.index==t.w*t.h)t.active=false;}}return;}
        const U bytes=t.fmt==0?4:t.fmt==1?3:t.fmt==19?1:2;
        for(std::size_t i=0;i<n;++i){
            if(!t.active){if(n-i>=16)throw std::out_of_range("excess GS image data");break;}
            t.partial|=U(p[i])<<(8*t.used++);
            if(t.used==bytes){write_texel(t.base,t.bw,t.fmt,(t.x+t.index%t.w)&2047,(t.y+t.index/t.w)&2047,t.partial);t.partial=t.used=0;if(++t.index==t.w*t.h)t.active=false;}
        }
    }
    U blend(U color,U dest,U ctx,U fmt)const{
        if((regs_[0x49]&1)&&!(color&0x80000000u))return color;
        Q alpha=regs_[0x42 + ctx];unsigned a=alpha&3,b=(alpha>>2)&3,c=(alpha>>4)&3,d=(alpha>>6)&3;
        if(a==3||b==3||c==3||d==3)throw std::out_of_range("reserved GS blend selector");
        int factor=c==0?int(color>>24):c==1?(fmt==1?128:int(dest>>24)):int((alpha>>32)&255);
        U out=color&0xff000000u;
        for(unsigned sh=0;sh<24;sh+=8){int src=(color>>sh)&255,fb=(dest>>sh)&255;auto select=[&](unsigned k){return k==0?src:k==1?fb:0;};
            int product=(select(a)-select(b))*factor;int v=(product>=0?product/128:-((-product+127)/128))+select(d);
            if(regs_[0x46]&1)v=std::clamp(v,0,255);out|=(U(v)&255)<<sh;}
        return out;
    }
    // Alpha test may independently inhibit framebuffer and depth writes.
    static bool alpha_pass(Q test,U color){
        if(!(test&1))return true;U a=color>>24,r=(test>>4)&255;
        switch((test>>1)&7){case 0:return false;case 1:return true;case 2:return a<r;case 3:return a<=r;case 4:return a==r;case 5:return a>=r;case 6:return a>r;default:return a!=r;}
    }
    void write_fragment(Q prim,U ctx,Q frame,Q zbuf,Q test,U bw,U fmt,U zfmt,U x,U y,U color,U depth){
        U fi=pixel_address(frame&511,bw,x,y,false),dest=vram_[fi];
        if((test&0x4000)&&fmt!=1&&((dest>>31)&1)!=((test>>15)&1))return;
        U zt=(test&0x10000)?(test>>17)&3:1;
        U old=zt>1?read_depth(zbuf&511,bw,x,y,zfmt):0;
        if(!zt||(zt==2&&depth<old)||(zt==3&&depth<=old))return;
        U mask=U(frame>>32)|(fmt==1?0xff000000u:0);bool write_z=!(zbuf&(1ULL<<32));
        if(!alpha_pass(test,color)){switch((test>>12)&3){case 0:return;case 1:write_z=false;break;case 2:mask=0xffffffffu;break;case 3:mask|=0xff000000u;write_z=false;break;}}
        if(prim&0x40)color=blend(color,dest,ctx,fmt);
        vram_[fi]=(dest&mask)|((color|((regs_[0x4a + ctx]&1)?0x80000000u:0u))&~mask);
        if(write_z)write_depth(zbuf&511,bw,x,y,zfmt,depth);
    }
    void sprite(Q a,Q b){
        Q prim=regs_[0];if(!(regs_[0x1a]&1))prim=(prim&7)|(regs_[0x1b]&0x7f8);
        if((prim&7)!=6||(prim&0xa0))throw std::out_of_range("unsupported GS sprite attributes prim="+std::to_string(prim));
        U ctx=(prim>>9)&1;Q frame=regs_[0x4c + ctx],zbuf=regs_[0x4e + ctx],off=regs_[0x18 + ctx],sc=regs_[0x40 + ctx],test=regs_[0x47 + ctx];
        U bw=(frame>>16)&63,fmt=(frame>>24)&63,zfmt=(zbuf>>24)&15;
        if(!bw||fmt>1||(zfmt>1&&!z16(zfmt)))throw std::out_of_range("unsupported GS sprite format/test frame="+std::to_string(frame)+" zbuf="+std::to_string(zbuf)+" test="+std::to_string(test)+" prim="+std::to_string(prim));
        int ox=off&65535,oy=(off>>32)&65535;
        auto ceil16=[](int n){return n>=0?(n+15)/16:n/16;};
        int ax=int(a&65535)-ox,ay=int((a>>16)&65535)-oy,bx=int(b&65535)-ox,by=int((b>>16)&65535)-oy;
        if(ax==bx||ay==by)return;
        int x0=std::max(int(sc&2047),ceil16(std::min(ax,bx))),x1=std::min(int((sc>>16)&2047)+1,ceil16(std::max(ax,bx)));
        int y0=std::max(int((sc>>32)&2047),ceil16(std::min(ay,by))),y1=std::min(int((sc>>48)&2047)+1,ceil16(std::max(ay,by)));
        const U color=U(regs_[1]),z=U(b>>32),zmask=depth_mask(zfmt);
        const bool fixed=prim&0x100;
        const double s0=fixed?double(sprite_uv_&0x3fff)/16:float_value(U(sprite_st_)),t0=fixed?double((sprite_uv_>>16)&0x3fff)/16:float_value(U(sprite_st_>>32));
        const double s1=fixed?double(regs_[3]&0x3fff)/16:float_value(U(regs_[2])),t1=fixed?double((regs_[3]>>16)&0x3fff)/16:float_value(U(regs_[2]>>32));
        const double q=float_value(U(regs_[1]>>32));
        if((prim&0x10)&&!fixed&&(!q||float_value(sprite_q_)!=q))throw std::out_of_range("unsupported GS sprite STQ varying/zero Q");
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            U pixel=color;
            if(prim&0x10){double s=s0+(s1-s0)*double(x*16+8-ax)/(bx-ax),t=t0+(t1-t0)*double(y*16+8-ay)/(by-ay);pixel=sample_texture(ctx,prim,color,s,t,q);}
            write_fragment(prim,ctx,frame,zbuf,test,bw,fmt,zfmt,x,y,pixel,z&zmask);
        }
    }
    // Approximate pixel-center/top-left rasterization in 12.4 fixed point.
    // Untextured triangle lists, strips and fans, with optional alpha blending.
    static double float_value(U bits){float f;std::memcpy(&f,&bits,4);return std::isfinite(f)?double(f):0.0;}
    U sample_texture(U ctx,Q prim,U color,double s,double t,double q)const{
        Q tex=regs_[6+ctx],cl=regs_[8+ctx];U base=tex&0x3fff,bw=(tex>>14)&63,fmt=(tex>>20)&63,tw=(tex>>26)&15,th=(tex>>30)&15;
        if(!bw||tw>10||th>10||(fmt>1&&!z16(fmt)&&fmt!=20&&fmt!=19))throw std::out_of_range("unsupported GS sample format TEX0="+std::to_string(tex));
        if(!(prim&0x100)){if(q==0)throw std::out_of_range("GS texture Q zero");s=s/q*(1u<<tw);t=t/q*(1u<<th);}
        auto coordinate=[](double v,U size,U mode,U lo,U hi){int i=int(std::floor(std::clamp(v,-1048576.0,1048576.0)));switch(mode){case 0:return U(i)&(size-1);case 1:return U(std::clamp(i,0,int(size)-1));case 2:return U(std::max(int(lo),std::min(int(hi),i)));default:return (U(i)&lo)|hi;}};
        U x=coordinate(s,1u<<tw,cl&3,(cl>>4)&1023,(cl>>14)&1023),y=coordinate(t,1u<<th,(cl>>2)&3,(cl>>24)&1023,(cl>>34)&1023);
        U c=read_texel(base,bw,fmt,x,y);Q ta=regs_[0x3b];
        // Initial CSM1 16-entry RGBA32 palette, sampled directly from VRAM.
        // Other palette formats, offsets and CLD cache semantics are not implemented.
        if(fmt==19||fmt==20){if(((tex>>51)&0x3ff)!=0||((tex>>61)&7)!=1)throw std::out_of_range("unsupported GS indexed CLUT configuration");
            U index=fmt==19?((c&~24u)|((c&8)<<1)|((c&16)>>1)):c;
            c=read_texel((tex>>37)&0x3fff,1,0,index&(fmt==19?15:7),index>>(fmt==19?4:3));fmt=0;}
        if(fmt==1)c|=U((ta&0x8000)&&!c?0:ta&255)<<24;
        if(z16(fmt)){U r=c&31,g=(c>>5)&31,b=(c>>10)&31,a=(c&0x8000)?(ta>>32)&255:((ta&0x8000)&&!(c&0x7fff)?0:ta&255);c=(r<<3)|(g<<11)|(b<<19)|(a<<24);}
        U tfx=(tex>>35)&3;bool tcc=(tex>>34)&1;U out=0;
        for(unsigned sh=0;sh<24;sh+=8){U a=(color>>sh)&255,b=(c>>sh)&255;U v=tfx==1?b:(a*b/128)+(tfx>=2?(color>>24):0);out|=std::min(255u,v)<<sh;}
        U a=color>>24,b=c>>24;U alpha=!tcc?a:tfx==0?std::min(255u,a*b/128):tfx==1||tfx==3?b:std::min(255u,a+b);
        return out|(alpha<<24);
    }
    void triangle(){
        const Q prim=primitive();
        if((prim&7)<3||(prim&7)>5||(prim&0xa0))throw std::out_of_range("unsupported GS triangle attributes");
        const U ctx=(prim>>9)&1;const Q frame=regs_[0x4c + ctx],zbuf=regs_[0x4e + ctx],off=regs_[0x18 + ctx],sc=regs_[0x40 + ctx],test=regs_[0x47 + ctx];
        const U bw=(frame>>16)&63,fmt=(frame>>24)&63,zfmt=(zbuf>>24)&15;
        if(!bw||fmt>1||(zfmt>1&&!z16(zfmt)))throw std::out_of_range("unsupported GS triangle format/test frame="+std::to_string(frame)+" zbuf="+std::to_string(zbuf)+" test="+std::to_string(test));
        struct P{int x,y;U z,c;double s,t,q;};
        std::array<P,3> v{};
        for(unsigned i=0;i<3;++i){const auto& t=triangle_[i];v[i]={int(t.xyz&65535)-int(off&65535),int((t.xyz>>16)&65535)-int((off>>32)&65535),U(t.xyz>>32),t.rgba,(prim&0x100)?double(t.uv&0x3fff)/16:float_value(U(t.st)),(prim&0x100)?double((t.uv>>16)&0x3fff)/16:float_value(U(t.st>>32)),float_value(t.q)};}
        const U flat=v[2].c;
        auto edge=[](const P& a,const P& b,int x,int y){return std::int64_t(b.x-a.x)*(y-a.y)-std::int64_t(b.y-a.y)*(x-a.x);};
        auto area=edge(v[0],v[1],v[2].x,v[2].y);
        if(!area)return;
        if(area<0){std::swap(v[1],v[2]);area=-area;}
        auto top_left=[](const P& a,const P& b){return b.y<a.y||(b.y==a.y&&b.x>a.x);};
        const bool tl0=top_left(v[1],v[2]),tl1=top_left(v[2],v[0]),tl2=top_left(v[0],v[1]);
        // Bounds are deliberately conservative; exact coverage is decided by edge tests.
        const int x0=std::max(int(sc&2047),std::min({v[0].x,v[1].x,v[2].x})/16-1);
        const int x1=std::min(int((sc>>16)&2047),std::max({v[0].x,v[1].x,v[2].x})/16+1);
        const int y0=std::max(int((sc>>32)&2047),std::min({v[0].y,v[1].y,v[2].y})/16-1);
        const int y1=std::min(int((sc>>48)&2047),std::max({v[0].y,v[1].y,v[2].y})/16+1);
        const U zmask=depth_mask(zfmt);
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
            const int px=x*16+8,py=y*16+8;
            const auto a=edge(v[1],v[2],px,py),b=edge(v[2],v[0],px,py),c=edge(v[0],v[1],px,py);
            if(a<0||b<0||c<0||(!a&&!tl0)||(!b&&!tl1)||(!c&&!tl2))continue;
            auto mix=[&](U i,U j,U k){const double val=(double(a)*i+double(b)*j+double(c)*k)/double(area);return U(std::max(0.0,std::min(4294967295.0,val)));};
            const U depth=mix(v[0].z,v[1].z,v[2].z)&zmask;
            U color=flat;
            if(prim&8){color=0;for(unsigned sh=0;sh<32;sh+=8)color|=(mix((v[0].c>>sh)&255,(v[1].c>>sh)&255,(v[2].c>>sh)&255)&255)<<sh;}
            if(prim&0x10){auto interp=[&](double i,double j,double k){return (double(a)*i+double(b)*j+double(c)*k)/double(area);};color=sample_texture(ctx,prim,color,interp(v[0].s,v[1].s,v[2].s),interp(v[0].t,v[1].t,v[2].t),interp(v[0].q,v[1].q,v[2].q));}
            write_fragment(prim,ctx,frame,zbuf,test,bw,fmt,zfmt,x,y,color,depth);
        }
    }
    void vertex(Q value,bool draw){
        const auto p=primitive()&7;
        if(p>=3&&p<=5){triangle_[triangle_count_++]={value,U(regs_[1]),regs_[2],regs_[3],U(regs_[1]>>32)};if(triangle_count_==3){
            if(draw)triangle();
            if(p==3)triangle_count_=0;else{if(p==4)triangle_[0]=triangle_[1];triangle_[1]=triangle_[2];triangle_count_=2;}
        }return;}
        if(p!=6)throw std::out_of_range("unsupported GS primitive");
        if(!have_vertex_){vertex_=value;sprite_st_=regs_[2];sprite_uv_=regs_[3];sprite_q_=U(regs_[1]>>32);have_vertex_=true;}else{if(draw)sprite(vertex_,value);have_vertex_=false;}
    }
    void ad(U reg,Q value){
        switch(reg){
        case 0:regs_[0]=value;have_vertex_=false;triangle_count_=0;return;
        case 4:case 0xc:regs_[0xa]=value>>56;vertex(value&0x00ffffffffffffffULL,reg==4);return;
        case 5:case 0xd:vertex(value,reg==5);return;
        case 2:case 3:case 0xa:regs_[reg]=value;return;
        // Store texture state even before texture sampling is supported.
        // Textured draw calls still reject explicitly.
        case 0x06:case 0x07:case 0x08:case 0x09:case 0x14:case 0x15:case 0x16:case 0x17:
        case 0x1c:case 0x22:case 0x34:case 0x35:case 0x36:case 0x37:case 0x3c:case 0x3d:regs_[reg]=value;return;
        case 0x3f:return; // TEXFLUSH: no texture cache in software renderer
        case 1:case 0x18:case 0x19:case 0x1a:case 0x1b:case 0x3b:case 0x40:case 0x41:case 0x42:case 0x43:case 0x44:case 0x45:case 0x46:case 0x49:case 0x4a:case 0x4b:case 0x47:case 0x48:case 0x4c:case 0x4d:case 0x4e:case 0x4f:regs_[reg]=value;return;
        case 0x50:case 0x51:case 0x52:regs_[reg]=value;return;
        case 0x53:begin_transfer(value);regs_[reg]=value;return;
        case 0x54:{std::uint8_t bytes[8];for(unsigned j=0;j<8;++j)bytes[j]=std::uint8_t(value>>(8*j));image_data(bytes,8);return;}
        case 0x61:csr_|=2;return;
        case 0x7f:return;
        default:throw std::out_of_range("unsupported GS A+D register "+std::to_string(reg)+" value "+std::to_string(value));
        }
    }
    static Q le64(const std::uint8_t* p){Q v=0;for(unsigned i=0;i<8;++i)v|=Q(p[i])<<(i*8);return v;}
    void parse(const std::uint8_t* p,std::size_t qwc){
        std::size_t i=0;bool eop=false;
        while(i<qwc){Q tag=le64(p+16*i),desc=le64(p+16*i+8);++i;
            unsigned loops=tag&32767,nreg=(tag>>60)&15;if(!nreg)nreg=16;
            const unsigned fmt=(tag>>58)&3;
            if(fmt>=2){if(loops>qwc-i)throw std::out_of_range("truncated GIF image");image_data(p+i*16,std::size_t(loops)*16);i+=loops;eop=(tag&0x8000)!=0;continue;}
            if(fmt||std::size_t(loops)*nreg>qwc-i)throw std::out_of_range("unsupported/truncated GIF packet");
            packed_q_=0x3f800000;
            if(tag&(1ULL<<46))ad(0,(tag>>47)&2047);
            for(unsigned l=0;l<loops;++l)for(unsigned r=0;r<nreg;++r,++i){
                U code=(desc>>(4*r))&15;Q value=le64(p+i*16);
                const Q hi=le64(p+i*16+8);
                if(code==14)ad(hi&255,value);
                else if(code==15){}
                else if(code==0)ad(0,value&2047);
                else if(code==1)ad(1,(value&255)|(((value>>32)&255)<<8)|((hi&255)<<16)|(((hi>>32)&255)<<24)|(Q(packed_q_)<<32));
                else if(code==2){ad(2,value);packed_q_=U(hi);}
                else if(code==3)ad(3,(value&0x3fff)|(((value>>32)&0x3fff)<<16));
                else if(code==4||code==0xc){Q xyz=(value&65535)|(((value>>32)&65535)<<16)|(((hi>>4)&0xffffff)<<32)|(((hi>>36)&255)<<56);ad((code==0xc||(hi&(1ULL<<47)))?0xc:4,xyz);}
                else if(code==5||code==0xd)ad((code==0xd||(hi&(1ULL<<47)))?0xd:5,(value&65535)|(((value>>32)&65535)<<16)|((hi&0xffffffffULL)<<32));
                else if(code>=6&&code<=9)ad(code,value);
                else throw std::out_of_range("unsupported packed GIF descriptor "+std::to_string(code)+" tag "+std::to_string(tag)+" desc "+std::to_string(desc)+" value "+std::to_string(value)+" hi "+std::to_string(hi));
            }
            eop=(tag&0x8000)!=0;
        }
        if(!eop||have_vertex_||((primitive()&7)==3&&triangle_count_))throw std::out_of_range("incomplete GIF packet");
    }
public:
    void gif_packet(const std::uint8_t* p,std::size_t qwc){EeGs next=*this;next.parse(p,qwc);*this=std::move(next);}
    U texture_pixel(U base,U bw,U fmt,U x,U y)const{return read_texel(base,bw,fmt,x,y);}
    U depth_pixel(U base,U bw,U x,U y,U fmt)const{return read_depth(base,bw,x,y,fmt);}
    Q drawing_register(U reg)const{return regs_.at(reg);}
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
        if(video_clock_>=video_period_){video_clock_=0;++frame_epoch_;return 1u<<3;}
        return 0;
    }
    std::uint64_t frame_epoch()const{return frame_epoch_;}
    void set_crt(U interlaced,U mode,U frame){
        if(interlaced>1||frame>1||(mode!=2&&mode!=3))throw std::out_of_range("Unsupported CRT mode");
        display_[2]=interlaced|(frame<<1);
        video_period_=mode==2?4920000:5898240;video_clock_=0;
    }
};
}
