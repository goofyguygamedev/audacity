/*
* Audacity: A Digital Audio Editor
*
* daw/main: the "MIDI + SoundFont (game engines)" export format. An AU3 export plugin, so it shows up
* in the export dialog's format list next to WAV/MP3/OGG; it writes the package described in
* gamemusicpackage.h instead of rendering audio.
*/
#pragma once

#include "au3-import-export/ExportPlugin.h"

#include "gamemusicpackage.h"

namespace au::miditrack::gameexport {
class GameMusicExportPlugin final : public ExportPlugin
{
public:
    //! The format's id in the export dialog and settings
    static constexpr const char* FORMAT_ID = "GameMIDI";

    //! Adds the format to AU3's export plugin registry. Call before ExportPluginRegistry::Initialize().
    static void Register();
    //! How to find SoundFonts and decode SF3 samples (set by the miditrack module)
    static void SetEnvironment(GameMusicEnvironment env);

    int GetFormatCount() const override;
    FormatInfo GetFormatInfo(int index) const override;
    std::unique_ptr<ExportOptionsEditor> CreateOptionsEditor(int formatIndex, ExportOptionsEditor::Listener* listener) const override;
    std::vector<std::string> GetMimeTypes(int formatIndex) const override;
    std::unique_ptr<ExportProcessor> CreateProcessor(int format) const override;
};
}
