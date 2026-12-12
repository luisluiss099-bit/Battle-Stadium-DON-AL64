#pragma once
#include "ee_memory.hpp"
#include "iso_disc.hpp"
#include "iop_start.hpp"
#include <memory>
#include <map>
namespace al64 {
// Native HLE endpoint for a bounded subset of the SIF command protocol.
// Native services plus a restricted resident R3000A module environment.
class IopServices {
    using U=std::uint32_t;
    static constexpr U mailbox=0x1000, heap_start=0x10000, heap_end=0x200000;
    std::vector<std::uint8_t> ram_=std::vector<std::uint8_t>(heap_end,0);
    std::shared_ptr<const IsoDisc> disc_;
    U ee_receive_=0, last_dma_=0,reboot_ticks_=0;
    bool rpc_ready_=false,cdvd_ready_=false;
    U media_mode_=0, cdvd_error_=0, loadfile_version_=0;
    std::string last_error_;
    std::vector<RomEntry> boot_modules_;
    std::map<U,U> allocations_;
    std::vector<std::uint8_t> reply_;
    std::optional<IopMachine> machine_;
    bool capture_pcm_=false;
    bool pad_connected_=false;std::uint16_t pad_buttons_=0;
    std::map<U,U> resident_modules_;
    U next_module_id_=32,timer_phase_=0;
    static constexpr U module_stack_base=0x1c0000;
    U allocate(U size,U mode=0,U requested=0);
    bool release(U addr);
public:
    explicit IopServices(std::shared_ptr<const IsoDisc> disc={}):disc_(std::move(disc)){}
    void set_pad(bool connected,std::uint16_t buttons=0){pad_connected_=connected;pad_buttons_=buttons;if(machine_)machine_->set_pad(connected,buttons);}
    std::uint64_t pad_polls()const{return machine_?machine_->pad_polls():0;}
    void capture_audio(bool enabled){capture_pcm_=enabled;if(machine_)machine_->capture_audio(enabled);}
    std::vector<std::int16_t> take_audio(){return machine_?machine_->take_audio():std::vector<std::int16_t>{};}
    void start(EeMemory& ee);
    std::optional<U> submit(EeMemory& ee,U descriptors,U count);
    bool completed(U id)const{return id&&id<=last_dma_;}
    bool deliver(EeMemory& ee);
    bool on_vblank(EeMemory& ee,unsigned end);
    bool tick(EeMemory& ee);
    std::array<std::uint64_t,3> audio_stats()const{return machine_?machine_->audio_stats():std::array<std::uint64_t,3>{};}
    bool reply_pending()const{return !reply_.empty();}
    const std::string& last_error()const{return last_error_;}
    bool rpc_ready()const{return rpc_ready_;}
    // Native read-only disc service for IOP memory.
    std::optional<IsoEntry> search_file(const std::string& name)const{return disc_?disc_->find(name):std::nullopt;}
    bool read_sectors(U lba,U count,U destination);
    std::uint8_t read8(U address)const{return ram_.at(address);}
};
}
