/*
* Audacity: A Digital Audio Editor
*
* daw/main: Ogg Vorbis encoding of SoundFont samples, for SF3 output (libvorbis, BSD licence,
* already used by the OGG export).
*/
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace au::miditrack::gameexport {
//! One mono Ogg Vorbis stream from 16-bit PCM. `quality` is libvorbis VBR quality (-0.1 .. 1.0).
bool encodeVorbis(const int16_t* pcm, size_t count, uint32_t sampleRate, std::vector<uint8_t>& out, float quality = 0.5f);
}
