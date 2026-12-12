/*
* Audacity: A Digital Audio Editor
*
* daw/main: daw_sf3pack, a developer tool that compresses a SoundFont to SF3 (Ogg Vorbis samples),
* keeping every preset with its bank and program. Used to make the optional sound packs (ADR-0022).
*
*   daw_sf3pack <in.sf2> <out.sf3> [--quality 0.4] [--name "..."] [--copyright "..."] [--comment "..."]
*                [--rename "Old preset=New preset"]...
*/
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "internal/gameexport/soundfontsubset.h"
#include "internal/gameexport/vorbisencoder.h"

using namespace au::miditrack::gameexport;

int main(int argc, char** argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: daw_sf3pack <in.sf2> <out.sf3> [--quality q] [--name s] [--copyright s] [--comment s]\n");
        return 2;
    }
    const std::string in = argv[1];
    const std::string out = argv[2];
    float quality = 0.4f;
    std::string name, copyright, comment;
    std::vector<std::pair<std::string, std::string> > renames;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string flag = argv[i];
        const std::string value = argv[i + 1];
        if (flag == "--quality") {
            quality = static_cast<float>(std::atof(value.c_str()));
        } else if (flag == "--name") {
            name = value;
        } else if (flag == "--copyright") {
            copyright = value;
        } else if (flag == "--comment") {
            comment = value;
        } else if (flag == "--rename" && value.find('=') != std::string::npos) {
            renames.emplace_back(value.substr(0, value.find('=')), value.substr(value.find('=') + 1));
        } else {
            std::fprintf(stderr, "unknown option %s\n", flag.c_str());
            return 2;
        }
    }

    std::string error;
    const auto source = SoundFontFile::load(in, &error);
    if (!source) {
        std::fprintf(stderr, "can't read %s: %s\n", in.c_str(), error.c_str());
        return 1;
    }
    if (source->isSf3()) {
        std::fprintf(stderr, "%s is already SF3\n", in.c_str());
        return 1;
    }

    SoundFontSubsetBuilder builder;
    builder.setCompressed([quality](const int16_t* pcm, size_t count, uint32_t rate, std::vector<uint8_t>& data) {
        return encodeVorbis(pcm, count, rate, data, quality);
    });
    for (const auto& [id, value] : source->info()) {
        if (id != "ifil" && id != "isng") {
            builder.setInfo(id, value);
        }
    }
    if (!name.empty()) {
        builder.setInfo("INAM", name);
    }
    if (!copyright.empty()) {
        builder.setInfo("ICOP", copyright);
    }
    if (!comment.empty()) {
        builder.setInfo("ICMT", comment);
    }
    for (const auto& [from, to] : renames) {
        bool found = false;
        for (size_t i = 0; i + 1 < source->phdr.size(); ++i) {
            if (std::string(source->phdr[i].name, strnlen(source->phdr[i].name, 20)) == from) {
                std::memset(source->phdr[i].name, 0, 20);
                std::memcpy(source->phdr[i].name, to.data(), std::min<size_t>(to.size(), 20));
                found = true;
            }
        }
        if (!found) {
            std::fprintf(stderr, "no preset named %s\n", from.c_str());
            return 1;
        }
    }
    const auto& presets = source->presets();
    for (size_t i = 0; i < presets.size(); ++i) {
        builder.addPreset(source, i, presets[i].bank, presets[i].program);
    }
    if (!builder.write(out, &error)) {
        std::fprintf(stderr, "can't write %s: %s\n", out.c_str(), error.c_str());
        return 1;
    }
    std::printf("%s: %zu presets -> %s\n", in.c_str(), presets.size(), out.c_str());
    return 0;
}
