/*
* Audacity: A Digital Audio Editor
*
* daw/main: developer tool: audio to MIDI from the command line, to measure it on many files
*
*   songtomidi_transcribe <weights> <part 0-3> <timing 0-2> <rate> <mono.f32> [tempo] [sensitivity] [projectTempo]
*
* Prints the tempo, then one "start duration pitch velocity" line per note.
*/
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

#include "../internal/transcriber.h"

int main(int argc, char** argv)
{
    using namespace au::songtomidi;
    if (argc < 6) {
        std::fprintf(stderr, "usage: %s weights part timing rate mono.f32 [tempo] [sensitivity] [projectTempo]\n", argv[0]);
        return 2;
    }
    PitchModel model;
    if (!model.load(argv[1])) {
        std::fprintf(stderr, "can't read %s\n", argv[1]);
        return 1;
    }
    TranscribeSettings settings;
    settings.part = static_cast<Part>(std::atoi(argv[2]));
    settings.timing = static_cast<Timing>(std::atoi(argv[3]));
    const double rate = std::atof(argv[4]);
    std::vector<float> audio(static_cast<size_t>(std::filesystem::file_size(argv[5]) / sizeof(float)));
    std::ifstream(argv[5], std::ios::binary).read(reinterpret_cast<char*>(audio.data()),
                                                  static_cast<std::streamsize>(audio.size() * sizeof(float)));
    settings.tempo = argc > 6 ? std::atof(argv[6]) : 0.0;
    settings.sensitivity = argc > 7 ? std::atof(argv[7]) : 0.5;
    settings.projectTempo = argc > 8 ? std::atof(argv[8]) : 120.0;
    const auto began = std::chrono::steady_clock::now();
    const Transcription t = transcribe(audio, rate, settings, model);
    std::fprintf(stderr, "%.2f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count());
    std::printf("%.4f %d\n", t.tempo, t.clearBeat ? 1 : 0);
    for (const HeardNote& n : t.notes) {
        std::printf("%.4f %.4f %d %d\n", n.start, n.duration, n.pitch, n.velocity);
    }
    return 0;
}
