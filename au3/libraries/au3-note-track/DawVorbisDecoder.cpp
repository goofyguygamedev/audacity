/*
* Audacity: A Digital Audio Editor
*
* daw/main: lets FluidSynth read .sf3 SoundFonts (Ogg Vorbis compressed samples), using the
* public-domain stb_vorbis decoder that ships in the muse framework.
* Compiled outside unity batches (stb_vorbis defines many short macros).
*/
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4456 4457 4245 4701 4244 4100)
#endif
#include "thirdparty/stb/stb_vorbis.c"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include "vorbis_decode.h"

namespace {
class StbVorbisDecoder : public muse::audio::fluid::IVorbisDecoder
{
public:
    int decode_memory(const unsigned char* mem, unsigned int len, short** output, unsigned int* channels,
                      unsigned int* sample_rate) override
    {
        int c = 0;
        int rate = 0;
        const int samples = stb_vorbis_decode_memory(mem, static_cast<int>(len), &c, &rate, output);
        if (channels) {
            *channels = static_cast<unsigned int>(c);
        }
        if (sample_rate) {
            *sample_rate = static_cast<unsigned int>(rate);
        }
        return samples;
    }
};
}

namespace notetracksynth {
void RegisterVorbisDecoder()
{
    static StbVorbisDecoder decoder;
    muse::audio::fluid::FluidVorbisDecoder::decoder = &decoder;
}
}
