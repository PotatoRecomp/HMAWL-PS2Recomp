// The game's IOP sound driver (MODSD.IRX, SID 0x12346): eight ports, each playing one MIDI block of a HD/SQ/BD bank.
#include "core/log.h"
#include "cpu/ee_ops.h"
#include "hw/sound_kit.h"
#include "hw/spu2.h"
#include "kernel/hle_install.h"
#include "kernel/runtime.h"
#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace ps2 {
namespace {

constexpr uint32_t kSynth = 0x01000000u, kMidi = 0x02000000u;  // SoundKit modules
constexpr uint32_t kBind = 0, kControl = 2, kStatus = 3;       // SoundKit operations
constexpr uint32_t kPorts = 8;

// The driver can map ports to other banks, but the game never asks it to: every port plays bank and sequence 0.
struct {
    uint32_t hd, spu_base, sq;
} bank;
uint32_t volumes[kPorts];  // 0x100 is 0 dB
uint32_t blocks[kPorts];   // what each port played last
bool full = false;         // all ports are playing: the game drops new effects until one ends

int32_t kit(CpuContext& c, std::initializer_list<uint32_t> args, const uint8_t* ram = nullptr, size_t size = 0) {
    uint32_t pkt[16]{};
    std::copy(args.begin(), args.end(), pkt);
    return c.rt->sound_kit->handle_command(*c.rt->spu2, ram, size, pkt);
}

void set_volume(CpuContext& c, uint32_t port) {
    c.rt->sound_kit->set_track_gain(*c.rt->spu2, static_cast<int32_t>(port), volumes[port] / 256.0f);
}

void stop(CpuContext& c, uint32_t port) {
    kit(c, {kMidi, kControl, port, 2});
    kit(c, {kSynth, kControl, port, 31});
}

void play(CpuContext& c, uint32_t port, uint32_t block) {
    const auto& ram = c.rt->iop_ram;
    const auto word = [&](uint64_t at) {
        uint32_t v = 0;
        if (at + 4 <= ram.size()) std::memcpy(&v, ram.data() + at, 4);
        return v;
    };
    const uint64_t midi = word(bank.sq + 0x24u);
    const uint64_t size = midi + word(bank.sq + midi + 8);
    const uint64_t entry = midi + 16 + block * 4ull;
    if (!bank.hd || !bank.sq || bank.hd >= ram.size() || bank.sq + size > ram.size() || block > word(bank.sq + midi + 12) ||
        entry + 4 > size) {
        LOGW("[MODSD] port %u cannot play block %u (hd=%x sq=%x)", port, block, bank.hd, bank.sq);
        return;
    }
    // SoundKit plays the first block of a sequence, so hand it a copy whose first entry is the wanted one.
    std::vector<uint8_t> sq(ram.begin() + bank.sq, ram.begin() + bank.sq + static_cast<size_t>(size));
    std::memcpy(sq.data() + midi + 16, ram.data() + bank.sq + entry, 4);

    stop(c, port);
    kit(c, {kSynth, kBind, 3, port, bank.hd, static_cast<uint32_t>(ram.size()) - bank.hd, bank.spu_base, 0}, ram.data(), ram.size());
    kit(c, {kMidi, kBind, 0, port, 0, static_cast<uint32_t>(sq.size())}, sq.data(), sq.size());
    kit(c, {kSynth, kBind, 5, port, port});
    kit(c, {kMidi, kBind, 5, port, port});
    set_volume(c, port);
    blocks[port] = block;
    kit(c, {kMidi, kControl, port, 0});
    LOGD("[MODSD] port %u plays block %u, volume %u", port, block, volumes[port]);
}

void modsd_rpc(CpuContext& c, const hle::RpcCall& call) {
    if (!c.rt || !c.rt->spu2 || !c.rt->sound_kit) return;
    const uint32_t port = call.fno & 0x3Fu;
    const auto arg = [&](uint32_t i) { return i * 4 + 4 <= call.send_size ? mem::read32(c, call.send + i * 4) : 0u; };
    const uint32_t iop_mask = static_cast<uint32_t>(c.rt->iop_ram.size()) - 1;

    if (call.fno == 0xC0) {  // init
        bank = {};
        for (uint32_t i = 0; i < kPorts; ++i) stop(c, i), volumes[i] = 0x100;
        if (call.recv && call.recv_size >= 4) mem::write32(c, call.recv, 0);
        return;
    }
    if (call.fno == 0x2C0) {  // every frame: volumes in, "sequence is playing" out
        if (call.send_size < kPorts * 2 || call.recv_size < kPorts * 2) return;
        uint32_t playing = 0;
        for (uint32_t i = 0; i < kPorts; ++i) {
            const uint32_t volume = mem::read16(c, call.send + i * 2);
            if (volume != volumes[i]) {
                volumes[i] = volume;
                set_volume(c, i);
            }
            const bool on = kit(c, {kMidi, kStatus, i, 0}) != 0;
            playing += on;
            mem::write16(c, call.recv + i * 2, on ? 2 : 0);
        }
        if (!full && playing == kPorts) {
            const auto& b = blocks;
            LOGW("[MODSD] all ports taken by blocks %u %u %u %u %u %u %u %u: new effects are lost", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
        }
        full = playing == kPorts;
        return;
    }
    if (port >= kPorts) return;
    switch (call.fno & ~0x3Fu) {
    case 0x080: play(c, port, arg(0)); break;
    case 0x100: stop(c, port); break;
    case 0x180:
        if (port == 0) bank.sq = arg(0) & iop_mask;
        break;
    case 0x240: {  // bank upload in pieces; the last call has bit 31 set and only registers the bank
        const uint32_t size = arg(2);
        if (size & 0x80000000u) {
            if (port == 0) bank = {arg(0) & iop_mask, arg(3), bank.sq};
            LOGD("[MODSD] bank %u hd=%x spu=%x size=%x", port, arg(0), arg(3), size & 0x7FFFFFFFu);
        } else if (const uint32_t bd = arg(1) & iop_mask; uint64_t(bd) + size <= c.rt->iop_ram.size()) {
            c.rt->spu2->write_ram(arg(3), c.rt->iop_ram.data() + bd, size);
        }
        break;
    }
    case 0x3C0: break;  // raw voice volume, SoundKit sets it on every note
    default: LOGW("[MODSD] unhandled command %x", call.fno); break;
    }
}

}  // namespace
}  // namespace ps2

void install_modsd_sound() { ps2::hle::register_rpc_handler(0x12346u, ps2::modsd_rpc); }
