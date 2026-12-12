#include "ee_memory.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace al64;
void put(std::vector<std::uint8_t>& b,std::size_t off,std::uint32_t x,unsigned n=4) {
    for(unsigned i=0;i<n;++i) b.at(off+i)=std::uint8_t(x>>(8*i));
}
std::vector<std::uint8_t> fixture() {
    std::vector<std::uint8_t> b(0x84,0);
    b[0]=0x7f;b[1]='E';b[2]='L';b[3]='F';b[4]=b[5]=b[6]=1;
    put(b,16,2,2);put(b,18,8,2);put(b,20,1);put(b,24,0x1000);put(b,28,52);
    put(b,40,52,2);put(b,42,32,2);put(b,44,1,2);
    put(b,52,1);put(b,56,0x80);put(b,60,0x1000);put(b,64,0x1000);
    put(b,68,4);put(b,72,16);put(b,76,5);put(b,80,4);
    put(b,0x80,0x12345678);
    return b;
}
void require(bool ok,const char* msg) {if(!ok) throw std::runtime_error(msg);}
template<class F> void rejected(F f) {
    try {f();} catch(const std::invalid_argument&) {return;} catch(const std::out_of_range&) {return;}
    throw std::runtime_error("invalid input accepted");
}
int main(){
    auto b=fixture();
    auto image=load_elf(b);
    require(image.entry==0x1000 && image.segments==1,"entry metadata");
    require(image.memory.read32(0x1000)==0x12345678,"segment load / little endian");
    require(image.memory.read32(0x1004)==0 && image.memory.read8(0x100f)==0,"BSS");
    rejected([&]{image.memory.read32(1);});
    rejected([&]{image.memory.read32(0x02000000);});
    auto bad=b;bad.resize(60);rejected([&]{load_elf(bad);});
    bad=b;put(bad,72,3);rejected([&]{load_elf(bad);});
    bad=b;put(bad,60,0xfffffff0);rejected([&]{load_elf(bad);});
    bad=b;put(bad,24,0x1004);rejected([&]{load_elf(bad);});
    bad=b;put(bad,76,4);rejected([&]{load_elf(bad);});
    bad=b;put(bad,56,0x84);rejected([&]{load_elf(bad);});
    require(image.memory.read32(0x801000)==0,"unallocated RAM");
    require(image.memory.read32(0x80001000)==0x12345678,"KSEG0 alias");
    require(image.memory.read32(0xa0001000)==0x12345678,"KSEG1 alias");
    std::uint8_t bytes[]={3,0,0,0};
    image.memory.write(0xa0001000,bytes,4);
    require(image.memory.read32(0x1000)==3,"alias write");
    require(image.memory.read32(0x10001810)==0,"Timer 3 reset");
    image.memory.write(0x10001810,bytes,4);
    require(image.memory.read32(0x10001810)==3,"Timer 3 disabled configuration");
    bytes[0]=0x84;rejected([&]{image.memory.write(0x10001810,bytes,4);});
    require(image.memory.read32(0x10001800)==0,"Timer 3 count reset");
    auto writable=fixture();put(writable,76,7);auto wi=load_elf(writable);
    require(wi.writable_bss.size()==1&&wi.writable_bss[0].begin==0x1004&&wi.writable_bss[0].end==0x1010,"writable BSS range");
    require(image.writable_load.empty(),"read-only PT_LOAD excluded");
    require(wi.writable_load.size()==1&&wi.writable_load[0].begin==0x1000&&wi.writable_load[0].end==0x1010,"writable PT_LOAD includes initialized data and BSS");
    auto write32=[&](std::uint32_t a,std::uint32_t v){std::uint8_t b[]={std::uint8_t(v),std::uint8_t(v>>8),std::uint8_t(v>>16),std::uint8_t(v>>24)};image.memory.write(a,b,4);};
    write32(0x10003820,7);write32(0x10003810,1);require(image.memory.read32(0x10003820)==0,"VIF reset");
    write32(0x10003c10,2);require(image.memory.read32(0x10003c00)==512,"VIF force break");write32(0x10003c10,8);
    std::vector<std::uint8_t> packet(16);put(packet,0,0x01000203);put(packet,4,0x20000000);put(packet,8,0x12345678);put(packet,12,0x06008000);
    image.memory.write(0x10005000,packet.data(),16);
    require(image.memory.read32(0x10003c40)==0x0203&&image.memory.read32(0x10003c70)==0x12345678&&image.memory.read32(0x10003020)==2,"VIF configuration");
    put(packet,0,0x01000404);put(packet,4,0x14000000);rejected([&]{image.memory.write(0x10005000,packet.data(),16);});
    require(image.memory.read32(0x10003c40)==0x0203,"unsupported FIFO transaction rollback");
    write32(0x10003010,5);write32(0x10003000,8);require(image.memory.read32(0x10003020)==15,"GIF mode and stop");
    write32(0x1000e010,0x200000);require(image.memory.read32(0x1000e010)==0x200000,"DMA mask toggle");
    write32(0x1000e010,0x200000);require(image.memory.read32(0x1000e010)==0,"DMA mask toggle back");
    write32(0x10009000,0x12340045);require(image.memory.read8(0x10009000)==0x45&&image.memory.read8(0x10009001)==0&&image.memory.read8(0x10009002)==0x34&&image.memory.read8(0x10009003)==0x12,"DMAC byte lanes");
    {std::uint8_t low=0x40;image.memory.write(0x10009000,&low,1);require(image.memory.read32(0x10009000)==0x12340040,"VIF1 byte write preserves other lanes");}
    rejected([&]{write32(0x10009000,0x101);});image.memory.dmac().arm_sif0();require(image.memory.read32(0x1000c000)==0x184,"SIF receive armed");
    require(image.memory.sif().get(4)==0,"IOP not ready at reset");
    image.memory.sif().iop_publish(0x2000,0x10000);require(image.memory.read32(0x1000f210)==0x2000&&image.memory.read32(0x1000f230)==0x10000,"IOP published mailboxes");
    write32(0x1000f230,0x10000);require(image.memory.sif().get(4)==0,"SIF flag acknowledgement");
    write32(0x1000f220,0x20000);image.memory.sif().iop_ack(0x20000);require(image.memory.sif().get(3)==0,"EE flag acknowledgement");
    write32(0x70000000,0x12345678);require(image.memory.read32(0x70000000)==0x12345678&&image.memory.read32(0)!=0x12345678,"scratchpad distinct RAM");
    rejected([&]{image.memory.write(0x70003fff,bytes,4);});image.memory.zero(0x70000000,4);require(image.memory.read32(0x70000000)==0,"scratchpad zero");
    write32(0x10003000,0);
    // CNT carries STCYCL, END carries DIRECT to a real GS A+D packet.
    write32(0x4000,0x10000001);write32(0x4010,0x01000404);
    write32(0x4020,0x70000003);write32(0x403c,0x50000002);
    write32(0x4040,0x8001);write32(0x4044,0x10000000);write32(0x4048,14);
    write32(0x4050,0);write32(0x4054,0x80);write32(0x4058,0x3b);
    write32(0x10009030,0x4000);write32(0x10009000,0x105);
    require(image.memory.read32(0x10003c40)==0x0404&&image.memory.read32(0x10009030)==0x4060&&!(image.memory.read32(0x10009000)&0x100)&&(image.memory.read32(0x1000e010)&2),"VIF1 chain complete");
    // SPR tag and inline payload wrap at 16 KiB; TTE carries two actual VIF words.
    write32(0x70003ff0,0x70000001);write32(0x70003ff4,0);write32(0x70003ff8,0x01000303);write32(0x70003ffc,0);
    write32(0x70000000,0x01000202);write32(0x70000004,0);write32(0x70000008,0);write32(0x7000000c,0);
    write32(0x10009030,0x80003ff0);write32(0x10009000,0x145);
    require(image.memory.read32(0x10003c40)==0x0202&&image.memory.read32(0x10009030)==0x80000010&&image.memory.read32(0x10009010)==0x80000010,"SPR VIF inline wrap");
    // RAM REF tag points to SPR; next END tag stays in RAM.
    write32(0x4100,0x30000001);write32(0x4104,0x80000000);write32(0x4110,0x70000000);write32(0x4114,0);
    write32(0x70000000,0x01000505);write32(0x10009030,0x4100);write32(0x10009000,(image.memory.read32(0x10009000)&0xffff0000u)|0x105);
    require(image.memory.read32(0x10003c40)==0x0505&&image.memory.read32(0x10009030)==0x4120,"SPR VIF REF payload");
    // Invalid stream rolls back VIF and DMAC state.
    write32(0x4000,0x70000001);write32(0x4010,0x01000101);write32(0x4014,0x14000000);write32(0x10009030,0x4000);
    rejected([&]{write32(0x10009000,0x105);});require(image.memory.read32(0x10003c40)==0x0505&&image.memory.read32(0x10009030)==0x4000,"VIF1 chain rollback");
    // IPU initialization: table data is consumed, with completion only when full.
    EeIpu ipu;std::uint8_t iq[16];for(unsigned j=0;j<16;++j)iq[j]=j;
    require(!ipu.write(0x10002010,0x40000000)&&ipu.read(0x10002010)==0,"IPU reset");
    require(!ipu.write(0x10002000,0x50000000)&&(ipu.read(0x10002010)>>31),"IPU waits for table");
    for(unsigned j=0;j<4;++j)require(ipu.push(iq,16)==(j==3),"IPU table completion");
    require(ipu.quant(0,31)==15&&ipu.read(0x10002010)==0,"IPU quant table");
    require(!ipu.push(iq,16)&&!ipu.push(iq,16)&&ipu.write(0x10002000,0x60000000)&&ipu.vq(17)==1,"IPU VQ table");
    rejected([&]{ipu.write(0x10002000,0x10000000);});
    // FDEC peeks without consuming the returned bits, including cross-qword reads.
    EeIpu bits;std::uint8_t bv[16];for(unsigned j=0;j<16;++j)bv[j]=std::uint8_t(j+1);
    require(!bits.write(0x10002000,0x40000004)&&!bits.read(0x10002000),"FDEC waits");
    require(bits.push(bv,16)&&bits.read(0x10002000)==0x10203040&&bits.read(0x10002020)==0x104,"FDEC bit offset");
    require(bits.write(0x10002000,0x40000000)&&bits.read(0x10002000)==0x10203040,"FDEC non-consuming peek");
    // MBA increment 2 (011), increment 1 (1), then motion -1 (011).
    EeIpu vlc;std::uint8_t vl[16]={0x76};
    require(!vlc.write(0x10002000,0x30000000)&&vlc.push(vl,16),"VDEC waits for input");
    require(vlc.read(0x10002000)==0x30002&&vlc.read(0x10002020)==0x103,"MBA 2");
    require(vlc.write(0x10002000,0x30000000)&&vlc.read(0x10002000)==0x10001,"MBA 1");
    require(vlc.write(0x10002000,0x38000000)&&vlc.read(0x10002000)==0x3ffff,"motion -1");
    require(vlc.write(0x10002000,0x30000000)&&vlc.read(0x10002000)==0&&(vlc.read(0x10002010)&0x4000),"invalid prefix");
    require(vlc.write(0x10002000,0)&&!(vlc.read(0x10002010)&0x4000),"clear error on command");
    // I-picture type (01) and dual prime negative (11).
    std::uint8_t vi[16]={0x70};vlc.push(vi,16);vlc.write(0x10002010,0x01000000);
    require(vlc.write(0x10002000,0x34000000)&&vlc.read(0x10002000)==0x20011,"quantized intra macroblock");
    require(vlc.write(0x10002000,0x3c000000)&&vlc.read(0x10002000)==0x2ffff,"dual prime negative");
    // DC-only MPEG2 intra macroblock: four Y size-0/EOB and two C size-0/EOB.
    std::uint8_t mb[16]={0x94,0xa5,0x22,0x28}; // 10010 x4, 0010 x2, next 1
    EeIpu block;require(!block.write(0x10002000,0x2c010000),"BDEC waits");
    require(block.push(mb,16)&&block.can_pop(),"BDEC produces macroblock");
    std::uint8_t qword[16];for(unsigned q=0;q<48;++q){block.pop(qword);for(unsigned k=0;k<16;k+=2)require(qword[k]==128&&!qword[k+1],"BDEC DC samples");}
    require(!block.can_pop(),"BDEC output exhausted");
    write32(0x10002000,0);write32(0x1000b010,0x80003ff0);write32(0x1000b020,48);write32(0x1000b000,0x100);
    require(image.memory.read32(0x1000b020)==48&&(image.memory.read32(0x1000b000)&0x100),"IPU output waits");
    image.memory.write(0x10007010,mb,16);write32(0x10002000,0x2c010000);
    require(image.memory.read32(0x70003ff0)==0x00800080&&image.memory.read32(0x70000000)==0x00800080&&image.memory.read32(0x1000b020)==0&&!(image.memory.read32(0x1000b000)&0x100)&&(image.memory.read32(0x1000e010)&8),"IPU RAW16 DMA wraps");
    // Both coefficient tables must be prefix-free including the common long codes.
    auto prefix_free=[](const auto& short_table){
        std::vector<mpeg::Ac> entries(std::begin(short_table),std::end(short_table));entries.insert(entries.end(),std::begin(mpeg::common),std::end(mpeg::common));
        for(unsigned i=0;i<entries.size();++i)for(unsigned j=0;j<entries.size();++j)if(i!=j&&entries[i].len<=entries[j].len)require(entries[i].code!=(entries[j].code>>(entries[j].len-entries[i].len)),"MPEG AC prefix collision");
    };prefix_free(mpeg::b14);prefix_free(mpeg::b15);
    // Intra VLC format one with a 14-bit run-0 level-30 code, followed by EOB.
    EeIpu long_ac;std::uint8_t long_mb[16]={};unsigned bit=0;
    auto emit=[&](unsigned code,unsigned n){for(unsigned i=n;i>0;--i,++bit)long_mb[bit/8]|=((code>>(i-1))&1)<<(7-bit%8);};
    emit(4,3);emit(17,14);emit(0,1);emit(6,4);for(unsigned i=0;i<3;++i){emit(4,3);emit(6,4);}for(unsigned i=0;i<2;++i){emit(0,2);emit(6,4);}emit(1,1);
    std::uint8_t weights[16];std::fill_n(weights,16,16);long_ac.write(0x10002000,0x50000000);for(unsigned i=0;i<4;++i)long_ac.push(weights,16);
    long_ac.write(0x10002010,0x00200000);long_ac.write(0x10002000,0x2c100000);require(long_ac.push(long_mb,16)&&long_ac.can_pop(),"BDEC long AC VLC");
    long_ac.pop(qword);require(qword[0]!=qword[14],"BDEC AC produces spatial variation");
    // Two RAW8 macroblocks convert through backpressured DMA into RGBA32.
    std::uint8_t gray[384];std::fill_n(gray,256,16);std::fill_n(gray+256,128,128);image.memory.write(0x9000,gray,384);
    std::fill_n(gray,256,235);image.memory.write(0x9180,gray,384);
    write32(0x10002000,0);write32(0x1000b410,0x9000);write32(0x1000b420,48);write32(0x1000b400,0x101);
    write32(0x1000b010,0xa000);write32(0x1000b020,128);write32(0x1000b000,0x100);write32(0x10002000,0x70000002);
    require(image.memory.read32(0xa000)==0x80000000&&image.memory.read32(0xa3fc)==0x80000000&&image.memory.read32(0xa400)==0x80ffffff&&image.memory.read32(0xa7fc)==0x80ffffff,"IPU CSC two macroblocks");
    require(image.memory.read32(0x1000b420)==0&&image.memory.read32(0x1000b020)==0&&!(image.memory.read32(0x10002010)&0x80000000),"IPU CSC both DMA complete");
    EeIpu rgb16;rgb16.write(0x10002000,0x90010000);rgb16.write(0x10002000,0x78000001);std::fill_n(gray,256,16);
    for(unsigned j=0;j<24;++j)rgb16.push(gray+16*j,16);require(rgb16.can_pop(),"CSC RGB16 output");rgb16.pop(qword);require(qword[0]==0&&qword[1]==128,"CSC RGB16 threshold alpha");
    // A resumed REF tag drains a real RAM payload only while FIFO has room.
    for(unsigned j=0;j<10;++j)image.memory.write(0x6000+j*16,bv,16);
    write32(0x6100,0x70000000);write32(0x6104,0);
    write32(0x10002000,0);write32(0x1000b410,0x6000);write32(0x1000b420,10);write32(0x1000b430,0x6100);
    write32(0x1000f590,0x10000);write32(0x1000b400,0x30000105);
    require(image.memory.read32(0x1000b420)==10,"IPU DMA suspended");write32(0x1000f590,0);
    require(image.memory.read32(0x1000b420)==2&&(image.memory.read32(0x1000b400)&0x100)&&image.memory.read32(0x10002030)==0x01020304,"IPU DMA FIFO backpressure");
    for(unsigned j=0;j<5;++j)write32(0x10002000,0x4000003f);
    require(image.memory.read32(0x1000b420)==0&&!(image.memory.read32(0x1000b400)&0x100)&&(image.memory.read32(0x1000e010)&16)&&image.memory.read32(0x1000b430)==0x6110,"IPU DMA completion after consumption");
    write32(0x1000f000,1u<<8);write32(0x10002000,0);require(image.memory.read32(0x1000f000)&(1u<<8),"IPU command IRQ");
    // Normal SPR transfers copy actual bytes, wrap SADR, and set completion bits.
    write32(0x70003ff0,0xdeadbeef);write32(0x70000000,0x01234567);
    write32(0x1000d010,0x8000);write32(0x1000d080,0x70003ff0);write32(0x1000d020,2);write32(0x1000d000,0x100);
    require(image.memory.read32(0x8000)==0xdeadbeef&&image.memory.read32(0x8010)==0x01234567&&image.memory.read32(0x1000d020)==0&&(image.memory.read32(0x1000e010)&256),"SPR DMA from scratchpad");
    write32(0x1000d410,0x8000);write32(0x1000d480,0x100);write32(0x1000d420,2);write32(0x1000d400,0x100);
    require(image.memory.read32(0x70000100)==0xdeadbeef&&image.memory.read32(0x70000110)==0x01234567&&(image.memory.read32(0x1000e010)&512),"SPR DMA to scratchpad");
    // SPR_TO source chain with REF followed by inline END; payload wraps SADR.
    write32(0x4200,0x30000001);write32(0x4204,0x8000);
    write32(0x4210,0x70000001);write32(0x4214,0);write32(0x4220,0x12345678);
    write32(0x1000e010,512);write32(0x1000d430,0x4200);write32(0x1000d480,0x3ff0);write32(0x1000d400,0x105);
    require(image.memory.read32(0x70003ff0)==0xdeadbeef&&image.memory.read32(0x70000000)==0x12345678,"SPR_TO chain copies real payload");
    require(image.memory.read32(0x1000d430)==0x4230&&image.memory.read32(0x1000d410)==0x4230&&image.memory.read32(0x1000d480)==0x10&&image.memory.read32(0x1000d400)==0x70000005&&(image.memory.read32(0x1000e010)&512),"SPR_TO chain completion");
    // Invalid second tag cannot partially overwrite the destination.
    write32(0x4210,0x50000000);write32(0x1000d430,0x4200);write32(0x1000d480,0x100);write32(0x70000100,0xabcdef01);
    rejected([&]{write32(0x1000d400,0x105);});require(image.memory.read32(0x70000100)==0xabcdef01,"SPR_TO rollback");

    // VIF V4-32 skipping, wrapping and microprogram upload, transactional on error.
    EeGraphicsControl vg;std::vector<std::uint8_t> vpacket(40);put(vpacket,0,0x01000102);put(vpacket,4,0x6c0203ff);
    for(unsigned j=0;j<8;++j)put(vpacket,8+j*4,j+1);
    vg.stream(0x10005000,vpacket.data(),vpacket.size(),nullptr);
    require(vg.vu_data(1,1023,3)==4&&vg.vu_data(1,1,0)==5&&vg.vu_data(1,0,0)==0,"VU unpack skip and wrap");
    vpacket.resize(12);put(vpacket,0,0x4a010002);put(vpacket,4,0x11223344);put(vpacket,8,0x55667788);
    vg.stream(0x10005000,vpacket.data(),vpacket.size(),nullptr);require(vg.vu_micro(1,4)==0x11223344&&vg.vu_micro(1,5)==0x55667788,"VU MPG upload");
    vpacket.resize(16);put(vpacket,4,0xdeadbeef);put(vpacket,12,0x14000000);rejected([&]{vg.stream(0x10005000,vpacket.data(),vpacket.size(),nullptr);});require(vg.vu_micro(1,4)==0x11223344,"VU MPG rollback");
    // Mask selects data, row, column, and write-protect per lane.
    vpacket.assign(72,0);put(vpacket,0,0x01000101);put(vpacket,4,0x30000000);put(vpacket,24,0x31000000);
    for(unsigned j=0;j<4;++j){put(vpacket,8+j*4,100+j);put(vpacket,28+j*4,200+j);}
    put(vpacket,44,0x20000000);put(vpacket,48,0xe4);put(vpacket,52,0x7c0103ff);for(unsigned j=0;j<4;++j)put(vpacket,56+j*4,300+j);
    vg.stream(0x10005000,vpacket.data(),vpacket.size(),nullptr);
    require(vg.vu_data(1,1023,0)==300&&vg.vu_data(1,1023,1)==101&&vg.vu_data(1,1023,2)==200&&vg.vu_data(1,1023,3)==4,"VU mask sources");
    // V3-32 consumes exactly 12 bytes/vector; W may look ahead without consuming a command.
    vpacket.assign(36,0);put(vpacket,0,0x01000102);put(vpacket,4,0x68020010);
    for(unsigned j=0;j<6;++j)put(vpacket,8+j*4,10+j);put(vpacket,32,0x01000101);
    vg.stream(0x10005000,vpacket.data(),vpacket.size(),nullptr);
    require(vg.vu_data(1,16,0)==10&&vg.vu_data(1,16,2)==12&&vg.vu_data(1,16,3)==13&&vg.vu_data(1,18,0)==13&&vg.vu_data(1,18,2)==15&&vg.read(0x10003c40)==0x101,"V3-32 stride/lookahead");
    // Signed V4-8 and unsigned V2-16, scalar replication, 5-bit expansion.
    vpacket.assign(32,0);put(vpacket,0,0x6e010020);put(vpacket,4,0x807fff01);put(vpacket,8,0x65014021);put(vpacket,12,0x8000ffff);
    put(vpacket,16,0x61010022);put(vpacket,20,0x0000ffff);put(vpacket,24,0x6f010023);put(vpacket,28,0xffff);
    vg.stream(0x10005000,vpacket.data(),vpacket.size(),nullptr);
    require(vg.vu_data(1,32,0)==1&&vg.vu_data(1,32,1)==0xffffffffu&&vg.vu_data(1,32,3)==0xffffff80u,"signed V4-8");
    require(vg.vu_data(1,33,0)==65535&&vg.vu_data(1,33,1)==32768&&vg.vu_data(1,33,2)==65535&&vg.vu_data(1,33,3)==32768,"unsigned V2-16");
    require(vg.vu_data(1,34,0)==0xffffffffu&&vg.vu_data(1,34,3)==0xffffffffu,"scalar replication");
    require(vg.vu_data(1,35,0)==248&&vg.vu_data(1,35,3)==128,"V4-5 expansion");
    // Uploaded VU1 program: TOP, load, immediate multiply, branch, E delay-slot stores.
    EeGraphicsControl vm;std::vector<std::uint8_t> prog(4+8*8+4);
    put(prog,0,0x4a080000);
    auto vp=[&](unsigned i,std::uint32_t lo,std::uint32_t up){put(prog,4+i*8,lo);put(prog,8+i*8,up);};
    constexpr std::uint32_t vnop=0x2ff,lnop=0x8000033c;
    vp(0,0x800106bc,vnop); // XTOP vi1
    vp(1,(15u<<21)|(2u<<16)|(1u<<11),vnop); // LQ vf2,0(vi1)
    vp(2,0x40000000,0x80000000u|(15u<<21)|(2u<<11)|(3u<<6)|30); // MULi vf3,vf2,2
    vp(3,(0x20u<<25)|2,vnop); // B to pair 6
    vp(4,(1u<<25)|(15u<<21)|(1u<<16)|(3u<<11)|1,vnop); // delay slot SQ
    vp(5,0xffffffff,vnop); // must be skipped
    vp(6,lnop,0x400002ff); // E
    vp(7,(1u<<25)|(15u<<21)|(1u<<16)|(3u<<11)|2,vnop); // E delay slot SQ
    put(prog,68,0x15000000);
    std::vector<std::uint8_t> init(24);put(init,0,0x01000101);put(init,4,0x6c010000);for(unsigned k=0;k<4;++k)put(init,8+4*k,0x3f800000);
    vm.stream(0x10005000,init.data(),init.size(),nullptr);vm.stream(0x10005000,prog.data(),prog.size(),nullptr);
    require(vm.vu_data(1,1,0)==0x40000000&&vm.vu_data(1,2,3)==0x40000000,"VU1 micro branch and E delay slot");
    // XGKICK forwards a real wrapped PACKED A+D packet to GS (FINISH).
    EeVu1 vu;EeVu1::Data vd{};EeVu1::Micro mc{};EeGs vgs;
    vd[1023]={0x8001,0x10000000,14,0};vd[0]={0,0,0x61,0};
    mc[0]=(8u<<25)|(1u<<16)|1023;mc[1]=vnop;
    mc[2]=0x80000000u|(1u<<11)|(27u<<6)|60;mc[3]=0x400002ff;
    mc[4]=lnop;mc[5]=vnop;
    require(vu.run(0,0,0,vd,mc,&vgs)==3&&(vgs.read(0x12001000)&2),"VU1 XGKICK FINISH");
    // MAC sign/zero flags become visible four issued pairs after arithmetic.
    EeVu1 fv;EeVu1::Data fd{};EeVu1::Micro fc{};
    fd[0]={0xbf800000,0,0x3f800000,0xbf800000};
    auto fp=[&](unsigned i,std::uint32_t l,std::uint32_t u=0x2ff){fc[2*i]=l;fc[2*i+1]=u;};
    fp(0,(15u<<21)|(2u<<16)); // LQ vf2,0(vi0)
    fp(1,(8u<<25)|(4u<<16)|0xff); // IADDIU vi4,vi0,255
    fp(2,lnop,(15u<<21)|(2u<<11)|(3u<<6)|40); // ADD vf3,vf2,vf0 -> -1,0,1,0
    fp(3,(0x1au<<25)|(5u<<16)|(4u<<11)); // too early
    fp(4,lnop);fp(5,lnop);
    fp(6,(0x1au<<25)|(6u<<16)|(4u<<11)); // now 0x85
    fp(7,(8u<<25)|(7u<<16)|0x85);
    fp(8,(0x18u<<25)|(8u<<16)|(7u<<11));
    fp(9,(0x1bu<<25)|(9u<<16)|(4u<<11));
    fp(10,(5u<<25)|(8u<<21)|(5u<<16)|1);
    fp(11,(5u<<25)|(8u<<21)|(6u<<16)|2);
    fp(12,(5u<<25)|(8u<<21)|(8u<<16)|3,0x400002ff);
    fp(13,(5u<<25)|(8u<<21)|(9u<<16)|4);
    require(fv.run(0,0,0,fd,fc)==14&&fd[1][0]==0&&fd[2][0]==0x85&&fd[3][0]==1&&fd[4][0]==0xff,"VU1 MAC flags and issue latency");
    std::cout<<"EE memory and ELF loader checks passed\n";
}
