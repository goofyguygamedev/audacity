/*
* Audacity: A Digital Audio Editor
*
* daw/main: see gamemusicexportplugin.h
*/
#include "gamemusicexportplugin.h"

#include <mutex>

#include "au3-import-export/ExportPluginRegistry.h"
#include "au3-import-export/PlainExportOptionsEditor.h"
#include "au3-project/Project.h"

using namespace au::miditrack::gameexport;

namespace {
enum : int {
    OptionIdSoundFont = 0,
};

std::mutex& environmentMutex()
{
    static std::mutex mutex;
    return mutex;
}

GameMusicEnvironment& environment()
{
    static GameMusicEnvironment env;
    return env;
}

class GameMusicExportProcessor final : public ExportProcessor
{
public:
    bool Initialize(AudacityProject& project, const Parameters& parameters, const wxFileNameWrapper& filename, double t0, double t1,
                    bool selectedOnly, double /*rate*/, unsigned /*channels*/, MixerOptions::Downmix* /*mixerSpec*/,
                    const Tags* /*tags*/) override
    {
        m_project = &project;
        m_path = filename.GetFullPath().ToStdString(wxConvUTF8);
        m_t0 = t0;
        m_t1 = t1;
        m_selectedOnly = selectedOnly;
        for (const auto& [id, value] : parameters) {
            if (id == OptionIdSoundFont) {
                if (const int* mode = std::get_if<int>(&value)) {
                    m_options.soundFont = *mode == 1 ? SoundFontMode::TrimmedCompressed
                                          : *mode == 2 ? SoundFontMode::None : SoundFontMode::Trimmed;
                }
            }
        }
        return true;
    }

    ExportResult Process(ExportProcessorDelegate& delegate) override
    {
        delegate.SetStatusString(TranslatableString("import-export", "Exporting MIDI and SoundFont"));
        GameMusicEnvironment env;
        {
            std::lock_guard lock(environmentMutex());
            env = environment();
        }
        const GameMusicResult result = exportGameMusic(*m_project, m_path, m_t0, m_t1, m_selectedOnly, m_options, env);
        delegate.OnProgress(1.0);
        if (!result.ok) {
            // Shown to the user by the exporter
            throw ExportException(wxString::FromUTF8(result.error));
        }
        return ExportResult::Success;
    }

private:
    AudacityProject* m_project = nullptr;
    std::string m_path;
    double m_t0 = 0.0;
    double m_t1 = 0.0;
    bool m_selectedOnly = false;
    GameMusicOptions m_options;
};
}

void GameMusicExportPlugin::Register()
{
    static ExportPluginRegistry::RegisteredPlugin plugin {
        FORMAT_ID,
        [] { return std::make_unique<GameMusicExportPlugin>(); }
    };
}

void GameMusicExportPlugin::SetEnvironment(GameMusicEnvironment env)
{
    std::lock_guard lock(environmentMutex());
    environment() = std::move(env);
}

int GameMusicExportPlugin::GetFormatCount() const
{
    return 1;
}

FormatInfo GameMusicExportPlugin::GetFormatInfo(int) const
{
    return {
        FORMAT_ID,
        //: An export format: a MIDI file plus the instruments it uses, for playing music in games
        TranslatableString("import-export", "MIDI + SoundFont, for game engines"),
        { "mid" },
        2u,
        false
    };
}

std::unique_ptr<ExportOptionsEditor> GameMusicExportPlugin::CreateOptionsEditor(int, ExportOptionsEditor::Listener* listener) const
{
    return std::make_unique<PlainExportOptionsEditor>(std::initializer_list<PlainExportOptionsEditor::OptionDesc> {
        {
            {
                OptionIdSoundFont,
                //: Export option: which instruments (SoundFont) to save next to the MIDI file
                TranslatableString("import-export", "Instruments"),
                0,
                ExportOption::TypeEnum,
                { 0, 1, 2 },
                {
                    //: Export option value: save a SoundFont with only the instruments the song uses
                    TranslatableString("import-export", "Trimmed SoundFont (.sf2)"),
                    //: Export option value: the same SoundFont, compressed (smaller, but fewer game engines can read it)
                    TranslatableString("import-export", "Trimmed SoundFont, compressed (.sf3)"),
                    //: Export option value: save no SoundFont; the game plays the MIDI with its own General MIDI SoundFont
                    TranslatableString("import-export", "None (use any GM SoundFont)"),
                }
            },
            wxT("/FileFormats/GameMidiSoundFont")
        }
    }, listener);
}

std::vector<std::string> GameMusicExportPlugin::GetMimeTypes(int) const
{
    return { "audio/midi" };
}

std::unique_ptr<ExportProcessor> GameMusicExportPlugin::CreateProcessor(int) const
{
    return std::make_unique<GameMusicExportProcessor>();
}
