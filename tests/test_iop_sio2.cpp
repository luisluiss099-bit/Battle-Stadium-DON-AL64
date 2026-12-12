#include "iop_sio2.hpp"
#include <iostream>
using namespace al64;
void check(bool ok){if(!ok)throw std::runtime_error("SIO2 check failed");}
int main(){
    IopSio2 s;
    s.write(0x1f808200,(3u<<8)|(3u<<18)|0x40u,4);
    s.write(0x1f808260,0x21,1);s.write(0x1f808260,0x12,1);s.write(0x1f808260,0,1);
    s.write(0x1f808268,0x201,4);
    check(s.pending_irq()&&s.read(0x1f80826c,4)==0x1d100&&s.read(0x1f808274,4)==0x30000);
    for(unsigned i=0;i<3;++i)check(s.read(0x1f808264,1)==0xff);
    check(s.read(0x1f808274,4)==0);s.write(0x1f808280,3,4);check(!s.pending_irq());
    bool bad=false;try{s.read(0x1f808264,1);}catch(const std::out_of_range&){bad=true;}check(bad);
    s.write(0x1f808200,(1u<<8)|(1u<<18)|0x10,4);s.write(0x1f808260,0,1);
    bad=false;try{s.write(0x1f808268,1,4);}catch(const std::out_of_range&){bad=true;}check(bad&&!s.pending_irq());
    s.write(0x1f808268,0xc,4);check(s.read(0x1f808274,4)==0);
    std::vector<std::uint8_t> tx(288,0x81);
    s.dma_input(tx.data(),144,2);s.dma_output(144,2);
    s.write(0x1f808200,(140u<<8)|(140u<<18)|0x30u,4);
    s.write(0x1f808204,(140u<<8)|(140u<<18)|0x31u,4);
    s.write(0x1f808268,0x201,4);
    auto out=s.take_dma_output();check(out.size()==288&&std::all_of(out.begin(),out.end(),[](auto b){return b==0xff;})&&s.pending_irq());
    check(s.take_dma_output().empty());
    IopSio2 pad;pad.set_pad(true,0x4000);
    auto poll=[&](std::initializer_list<std::uint8_t> cmd){pad.write(0x1f808268,0xc,4);pad.write(0x1f808200,(unsigned(cmd.size())<<8)|(unsigned(cmd.size())<<18)|0x40,4);for(auto b:cmd)pad.write(0x1f808260,b,1);pad.write(0x1f808268,0x201,4);std::vector<std::uint8_t> r;for(unsigned i=0;i<cmd.size();++i)r.push_back(pad.read(0x1f808264,1));return r;};
    auto r=poll({1,0x42,0,0,0});check(r==std::vector<std::uint8_t>({255,0x41,0x5a,255,0xbf})&&pad.read(0x1f80826c,4)==0x1100);
    r=poll({1,0x43,0,1,0});check(r[1]==0x41);
    r=poll({1,0x45,0,0,0,0,0,0,0});check(r[1]==0xf3&&r[3]==3);
    r=poll({1,0x44,0,1,3,0,0,0,0});check(r[1]==0xf3);
    r=poll({1,0x43,0,0,0,0,0,0,0});check(r[1]==0xf3);
    pad.set_pad(true,0x2000,{10,20,30,40});r=poll({1,0x42,0,0,0,0,0,0,0});check(r==std::vector<std::uint8_t>({255,0x73,0x5a,255,0xdf,10,20,30,40}));
    r=poll({0x81,0x42,0,0,0});check(r[1]==255&&pad.read(0x1f80826c,4)==0x1d100);
    IopSio2 mixed;mixed.set_pad(true,0x2000);
    for(unsigned port=0;port<2;++port){mixed.write(0x1f808200+4*port,(5u<<8)|(5u<<18)|0x40|port,4);for(auto b:{1,0x42,0,0,0})mixed.write(0x1f808260,b,1);}
    mixed.write(0x1f808268,0x201,4);check(mixed.read(0x1f80826c,4)==0x2d200);
    for(auto b:{255,0x41,0x5a,255,0xdf,255,255,255,255,255})check(mixed.read(0x1f808264,1)==unsigned(b));
    std::cout<<"SIO2 disconnected PIO, IRQ and bounds passed\n";
}
