/*
* Audacity: A Digital Audio Editor
*
* daw/main: see vorbisencoder.h
*/
#include "vorbisencoder.h"

#include <algorithm>
#include <atomic>

#include <vorbis/vorbisenc.h>

namespace {
void appendPage(std::vector<uint8_t>& out, const ogg_page& page)
{
    out.insert(out.end(), page.header, page.header + page.header_len);
    out.insert(out.end(), page.body, page.body + page.body_len);
}

bool encodeOnce(const int16_t* pcm, size_t count, uint32_t sampleRate, std::vector<uint8_t>& out, float quality)
{
    static std::atomic<int> serial { 1 };
    out.clear();

    vorbis_info info;
    vorbis_info_init(&info);
    if (vorbis_encode_init_vbr(&info, 1, static_cast<long>(sampleRate), quality) != 0) {
        vorbis_info_clear(&info);
        return false;
    }
    vorbis_comment comment;
    vorbis_comment_init(&comment);
    vorbis_dsp_state dsp;
    vorbis_block block;
    ogg_stream_state stream;
    vorbis_analysis_init(&dsp, &info);
    vorbis_block_init(&dsp, &block);
    ogg_stream_init(&stream, serial++);

    ogg_packet header, headerComment, headerCode;
    vorbis_analysis_headerout(&dsp, &comment, &header, &headerComment, &headerCode);
    ogg_stream_packetin(&stream, &header);
    ogg_stream_packetin(&stream, &headerComment);
    ogg_stream_packetin(&stream, &headerCode);
    ogg_page page;
    while (ogg_stream_flush(&stream, &page) > 0) {
        appendPage(out, page);
    }

    constexpr size_t CHUNK = 1024;
    size_t pos = 0;
    bool finished = false;
    while (!finished) {
        if (pos < count) {
            const size_t n = std::min(CHUNK, count - pos);
            float** buffer = vorbis_analysis_buffer(&dsp, static_cast<int>(n));
            for (size_t i = 0; i < n; ++i) {
                buffer[0][i] = static_cast<float>(pcm[pos + i]) / 32768.0f;
            }
            vorbis_analysis_wrote(&dsp, static_cast<int>(n));
            pos += n;
        } else {
            vorbis_analysis_wrote(&dsp, 0); // end of stream
            finished = true;
        }
        while (vorbis_analysis_blockout(&dsp, &block) == 1) {
            vorbis_analysis(&block, nullptr);
            vorbis_bitrate_addblock(&block);
            ogg_packet packet;
            while (vorbis_bitrate_flushpacket(&dsp, &packet) > 0) {
                ogg_stream_packetin(&stream, &packet);
                while (ogg_stream_pageout(&stream, &page) > 0) {
                    appendPage(out, page);
                }
            }
        }
    }
    while (ogg_stream_flush(&stream, &page) > 0) {
        appendPage(out, page);
    }

    ogg_stream_clear(&stream);
    vorbis_block_clear(&block);
    vorbis_dsp_clear(&dsp);
    vorbis_comment_clear(&comment);
    vorbis_info_clear(&info);
    return !out.empty();
}
}

bool au::miditrack::gameexport::encodeVorbis(const int16_t* pcm, size_t count, uint32_t sampleRate, std::vector<uint8_t>& out,
                                             float quality)
{
    if (sampleRate == 0) {
        return false;
    }
    // Some rate/quality pairs have no libvorbis setup: try lower qualities before giving up
    for (float q : { quality, 0.3f, 0.0f }) {
        if (encodeOnce(pcm, count, sampleRate, out, q)) {
            return true;
        }
    }
    return false;
}
