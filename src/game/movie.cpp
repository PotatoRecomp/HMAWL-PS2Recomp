// CRI Sofdec movies: the dreams, the title demo and the staff roll (DATA0002.AFS).
// The game's mwPly library decodes on the IPU, which the SDK does not emulate, and would wait for it forever.
// FFmpeg decodes here instead, behind the same mwPly calls. The game still uploads and draws each picture
// itself, so its fades, its picture position and its skip button are the original code.
#include "cpu/ee_abi.h"
#include "core/log.h"
#include "kernel/runtime.h"
#include "audio/audio.h"
#include "elf/iso9660.h"
#include "video/libav.h"
extern "C" {
#include <libavformat/avformat.h>
}

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>

namespace {
using Audio = ps2::host::AudioEngine;
using Clock = std::chrono::steady_clock;
constexpr uint32_t kVoice = 0x53464401;
constexpr uint32_t kMwPlyVtable = 0x4BEEC8; // the game calls Destroy, Stop, GetStat and GetTime through it
enum : uint32_t { kStatPlaying = 2, kStatPlayEnd = 3 };

struct Sofdec {
    ps2::Runtime& rt;
    uint32_t handle, picture, picture_end; // guest addresses, inside the work area the game allocated
    ps2::host::IsoFileEntry archive;
    uint32_t offset = 0, remaining = 0;
    AVIOContext* io = nullptr;
    AVFormatContext* demux = nullptr;
    AVCodecContext* decoder = nullptr;
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    SwsContext* scaler = nullptr;
    Audio::AdxStreamState adx;
    std::vector<int16_t> pcm;
    std::vector<uint32_t> pixels;
    Clock::time_point previous;
    double elapsed = 0;
    uint32_t pictures = 0;
    bool draining = false;
    bool finished = false;

    ~Sofdec() {
        if (rt.audio) rt.audio->stop_voice(kVoice);
        sws_freeContext(scaler);
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&decoder);
        avformat_close_input(&demux);
        if (io) av_freep(&io->buffer);
        avio_context_free(&io);
    }

    static int read(void* opaque, uint8_t* dst, int size) {
        auto& s = *static_cast<Sofdec*>(opaque);
        if (!s.remaining) return AVERROR_EOF;
        const auto n = s.rt.iso->read_file_bytes(s.archive, s.offset, dst, std::min<uint32_t>(size, s.remaining));
        if (!n) return AVERROR(EIO);
        s.offset += static_cast<uint32_t>(n);
        s.remaining -= static_cast<uint32_t>(n);
        return static_cast<int>(n);
    }

    bool open(uint32_t file) {
        const auto afs = rt.iso ? rt.iso->find_file("DATA0002.AFS") : std::nullopt;
        if (!afs || !packet || !frame) return false;
        archive = *afs;
        uint32_t count = 0, entry[2]{};
        if (rt.iso->read_file_bytes(archive, 4, reinterpret_cast<uint8_t*>(&count), 4) != 4 || file >= count ||
            rt.iso->read_file_bytes(archive, 8 + file * 8, reinterpret_cast<uint8_t*>(entry), 8) != 8) return false;
        offset = entry[0];
        remaining = entry[1];
        if (!remaining || offset > archive.size || remaining > archive.size - offset) return false;

        constexpr int block = 65536;
        auto* buffer = static_cast<uint8_t*>(av_malloc(block));
        if (!buffer) return false;
        io = avio_alloc_context(buffer, block, 0, this, read, nullptr, nullptr);
        if (!io) { av_free(buffer); return false; }
        demux = avformat_alloc_context();
        if (!demux) return false;
        demux->pb = io;
        demux->flags |= AVFMT_FLAG_CUSTOM_IO;
        if (avformat_open_input(&demux, nullptr, av_find_input_format("mpeg"), nullptr) < 0) return false;
        const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_MPEG2VIDEO); // reads MPEG-1 too
        decoder = avcodec_alloc_context3(codec);
        if (!codec || !decoder || avcodec_open2(decoder, codec, nullptr) < 0) return false;
        previous = Clock::now();
        return true;
    }

    bool decode() {
        while (true) {
            const int rc = avcodec_receive_frame(decoder, frame);
            if (!rc) return true;
            if (rc != AVERROR(EAGAIN) || draining) return false;
            if (av_read_frame(demux, packet) < 0) {
                draining = true;
                avcodec_send_packet(decoder, nullptr);
                continue;
            }
            const int stream = demux->streams[packet->stream_index]->id;
            if (stream == 0x1e0) avcodec_send_packet(decoder, packet);
            else if (stream == 0x1c0) audio(packet->data, packet->size);
            av_packet_unref(packet);
        }
    }

    void audio(const uint8_t* data, size_t len) {
        if (!rt.audio || (adx.valid && adx.decoded_samples >= adx.total_samples)) return;
        if (!adx.valid && Audio::parse_adx_header(data, len, adx)) {
            data += adx.data_offset;
            len -= adx.data_offset;
        }
        bool eof = false;
        if (adx.valid) Audio::decode_adx_chunk(adx, data, len, pcm, eof);
    }

    // Is a new picture due? Then it is in guest memory at `picture`.
    bool advance(ps2::CpuContext& ctx) {
        if (finished || !decoder) return false;
        const auto now = Clock::now();
        elapsed += std::min(0.25, std::chrono::duration<double>(now - previous).count()); // no jump after a pause
        previous = now;
        const auto due = 1 + static_cast<uint32_t>(elapsed * 30000 / 1001); // every movie on the disc
        if (pictures >= due) return false;
        while (!finished && pictures < due) {
            if (decode()) ++pictures;
            else finished = true;
        }
        if (!pcm.empty()) {
            rt.audio->push_stream_pcm16(kVoice, pcm.data(), pcm.size() / 2, adx.sample_rate);
            pcm.clear();
        }
        if (finished) {
            LOGI("Sofdec: end, %u pictures, %u ADX samples", pictures, adx.decoded_samples);
            return false;
        }
        const int w = frame->width, h = frame->height;
        scaler = sws_getCachedContext(scaler, w, h, static_cast<AVPixelFormat>(frame->format), w, h, AV_PIX_FMT_RGBA,
                                      SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!scaler || w % 16 || picture + uint64_t{4} * w * h > picture_end) {
            LOGW("Sofdec: cannot show a %dx%d picture", w, h);
            finished = true;
            return false;
        }
        pixels.resize(static_cast<size_t>(w) * h);
        uint8_t* dst[4] = {reinterpret_cast<uint8_t*>(pixels.data())};
        const int stride[4] = {w * 4};
        sws_scale(scaler, frame->data, frame->linesize, 0, h, dst, stride);
        // the IPU's layout: columns 16 pixels wide, alpha 0x80 = opaque
        uint32_t out = picture;
        for (int column = 0; column < w; column += 16)
            for (int y = 0; y < h; ++y)
                for (int x = column; x < column + 16; ++x, out += 4)
                    ps2::mem::write32(ctx, out, (pixels[static_cast<size_t>(y) * w + x] & 0xFFFFFF) | 0x80000000);
        return true;
    }
};
std::unique_ptr<Sofdec> movie; // the game never has two
std::atomic<bool> showing = false; // for other threads

Sofdec* find(const ps2::CpuContext& ctx) {
    return movie && movie->handle == ctx.gpr[4].u32[0] ? movie.get() : nullptr;
}
}

bool movie_showing() { return showing; }

EE_FUNC(sub_00146160) { // mwPlyCreateSofdec(cprm)
    const uint32_t cprm = ctx.gpr[4].u32[0];
    const uint32_t work = ps2::mem::read32(ctx, cprm + 0x18), size = ps2::mem::read32(ctx, cprm + 0x1C);
    const uint32_t handle = (work + 63) & ~63u;
    movie.reset();
    ctx.gpr[2].u64[0] = 0;
    if (!work) return;
    ps2::mem::write32(ctx, handle, kMwPlyVtable);
    movie.reset(new Sofdec{*ctx.rt, handle, handle + 64, work + size});
    showing = true;
    ctx.gpr[2].u64[0] = handle;
}

EE_FUNC(sub_001489F0) { // mwPlyStartAfs(handle, partition, file)
    Sofdec* m = find(ctx);
    if (!m) return;
    const uint32_t file = ctx.gpr[6].u32[0];
    m->finished = !m->open(file); // a movie that cannot play ends at once, and the game goes on
    if (m->finished) LOGW("Sofdec: cannot open movie %u of partition %u", file, ctx.gpr[5].u32[0]);
    else LOGI("Sofdec: movie %u of partition %u", file, ctx.gpr[5].u32[0]);
}

EE_FUNC(sub_00146D58) { // mwPlyGetCurFrm(handle, frame)
    Sofdec* m = find(ctx);
    const uint32_t out = ctx.gpr[5].u32[0];
    const bool fresh = m && m->advance(ctx);
    ps2::mem::write32(ctx, out, fresh ? m->picture : 0);
    if (!fresh) return; // the game shows the last one again
    ps2::mem::write32(ctx, out + 8, m->frame->width);
    ps2::mem::write32(ctx, out + 12, m->frame->height);
}

EE_FUNC(sub_00147828) {} // mwPlyRelCurFrm(handle)

EE_FUNC(sub_00149540) { // mwPlyGetStat(handle)
    const Sofdec* m = find(ctx);
    ctx.gpr[2].u64[0] = m && !m->finished ? kStatPlaying : kStatPlayEnd;
}

EE_FUNC(sub_00149898) { // mwPlyGetTime(handle, count, per_second)
    const Sofdec* m = find(ctx);
    ps2::mem::write32(ctx, ctx.gpr[5].u32[0], m ? m->pictures * 1001 : 0);
    ps2::mem::write32(ctx, ctx.gpr[6].u32[0], 30000);
}

EE_FUNC(sub_00148868) { // mwPlyStop(handle)
    if (Sofdec* m = find(ctx)) m->finished = true;
}

EE_FUNC(sub_001466B0) { // mwPlyDestroy(handle)
    if (!find(ctx)) return;
    movie.reset();
    showing = false;
}
