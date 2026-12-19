/*
* Audacity: A Digital Audio Editor
*
* daw/main: see gamemusicexportplugin.h
*/
#include "gamemusicexportplugin.h"

#include <algorithm>
#include <mutex>

#include "au3-import-export/ExportPluginRegistry.h"
#include "au3-import-export/PlainExportOptionsEditor.h"
#include "au3-project/Project.h"

using namespace au::miditrack::gameexport;

namespace {
enum : int {
    OptionIdSoundFont = 0,
    // daw/main: "Export effects" (TASK-0023)
    OptionIdBakeEffects = 1,
    OptionIdMaxBaked = 2,
    OptionIdBakeDetail = 3,
    OptionIdBakeTail = 4,
    OptionIdBakeMaster = 5,
};

constexpr int SOUNDFONT_NONE = 2;

//! The plain options, plus: the "Export effects" options only show when it's checked (and it only
//! shows when a SoundFont is written)
class GameMusicOptionsEditor final : public ExportOptionsEditor
{
public:
    explicit GameMusicOptionsEditor(Listener* listener)
        : m_plain(options(), nullptr), m_listener(listener) {}

    std::string GetName() const override { return "gamemusic"; }
    int GetOptionsCount() const override { return m_plain.GetOptionsCount(); }

    bool GetOption(int index, ExportOption& option) const override
    {
        if (!m_plain.GetOption(index, option)) {
            return false;
        }
        if (isHidden(option.id)) {
            option.flags |= ExportOption::Hidden;
        }
        return true;
    }

    bool GetValue(ExportOptionID id, ExportValue& value) const override { return m_plain.GetValue(id, value); }

    bool SetValue(ExportOptionID id, const ExportValue& value) override
    {
        std::vector<bool> before;
        for (int i = 0; i < GetOptionsCount(); ++i) {
            ExportOption o;
            before.push_back(GetOption(i, o) && (o.flags & ExportOption::Hidden));
        }
        if (!m_plain.SetValue(id, value)) {
            return false;
        }
        if (m_listener) {
            m_listener->OnExportOptionChangeBegin();
            for (int i = 0; i < GetOptionsCount(); ++i) {
                ExportOption o;
                if (GetOption(i, o) && static_cast<bool>(o.flags & ExportOption::Hidden) != before[static_cast<size_t>(i)]) {
                    m_listener->OnExportOptionChange(o);
                }
            }
            m_listener->OnExportOptionChangeEnd();
        }
        return true;
    }

    SampleRateList GetSampleRateList() const override { return m_plain.GetSampleRateList(); }
    void Store(audacity::BasicSettings& settings) const override { m_plain.Store(settings); }
    void Load(const audacity::BasicSettings& config) override { m_plain.Load(config); }

private:
    static std::initializer_list<PlainExportOptionsEditor::OptionDesc> options()
    {
        static const std::initializer_list<PlainExportOptionsEditor::OptionDesc> list {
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
            },
            {
                {
                    OptionIdBakeEffects,
                    //: Export option (checkbox): bake each MIDI track's effects into extra instruments of the SoundFont
                    TranslatableString("import-export", "Export effects"),
                    false
                },
                wxT("/FileFormats/GameMidiBakeEffects")
            },
            {
                {
                    OptionIdMaxBaked,
                    //: Export option: at most this many instruments with effects baked in are made
                    TranslatableString("import-export", "Max baked instruments"),
                    4,
                    ExportOption::TypeRange,
                    { 1, 32 }
                },
                wxT("/FileFormats/GameMidiBakeMax")
            },
            {
                {
                    OptionIdBakeDetail,
                    //: Export option: how many note lengths and loudness steps are baked (bigger file = closer sound)
                    TranslatableString("import-export", "Detail"),
                    1,
                    ExportOption::TypeEnum,
                    { 0, 1, 2 },
                    {
                        //: Export option value: few note lengths and loudness steps, 32 kHz (smallest file)
                        TranslatableString("import-export", "Compact"),
                        //: Export option value: a middle amount of note lengths and loudness steps
                        TranslatableString("import-export", "Balanced"),
                        //: Export option value: many note lengths and loudness steps (biggest file)
                        TranslatableString("import-export", "Precise"),
                    }
                },
                wxT("/FileFormats/GameMidiBakeDetail")
            },
            {
                {
                    OptionIdBakeTail,
                    //: Export option: how many seconds of an effect's tail (reverb, echoes) are kept after each note
                    TranslatableString("import-export", "Effect tail (seconds)"),
                    4,
                    ExportOption::TypeRange,
                    { 1, 10 }
                },
                wxT("/FileFormats/GameMidiBakeTail")
            },
            {
                {
                    OptionIdBakeMaster,
                    //: Export option (checkbox): also bake the master track's effects into the instruments
                    TranslatableString("import-export", "Include master effects"),
                    false
                },
                wxT("/FileFormats/GameMidiBakeMaster")
            },
        };
        return list;
    }

    bool isHidden(ExportOptionID id) const
    {
        ExportValue v;
        int soundFont = 0;
        bool bake = false;
        if (m_plain.GetValue(OptionIdSoundFont, v)) {
            if (const int* i = std::get_if<int>(&v)) {
                soundFont = *i;
            }
        }
        if (m_plain.GetValue(OptionIdBakeEffects, v)) {
            if (const bool* b = std::get_if<bool>(&v)) {
                bake = *b;
            }
        }
        switch (id) {
        case OptionIdBakeEffects:
            return soundFont == SOUNDFONT_NONE;
        case OptionIdMaxBaked:
        case OptionIdBakeDetail:
        case OptionIdBakeTail:
        case OptionIdBakeMaster:
            return soundFont == SOUNDFONT_NONE || !bake;
        default:
            return false;
        }
    }

    PlainExportOptionsEditor m_plain;
    Listener* m_listener = nullptr;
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
            const int* i = std::get_if<int>(&value);
            const bool* b = std::get_if<bool>(&value);
            if (id == OptionIdSoundFont && i) {
                m_options.soundFont = *i == 1 ? SoundFontMode::TrimmedCompressed
                                      : *i == 2 ? SoundFontMode::None : SoundFontMode::Trimmed;
            } else if (id == OptionIdBakeEffects && b) {
                m_options.bakeEffects = *b;
            } else if (id == OptionIdMaxBaked && i) {
                m_options.maxBakedInstruments = std::clamp(*i, 1, 32);
            } else if (id == OptionIdBakeDetail && i) {
                m_options.bakeDetail = *i == 0 ? BakeDetail::Compact : *i == 2 ? BakeDetail::Precise : BakeDetail::Balanced;
            } else if (id == OptionIdBakeTail && i) {
                m_options.tailSeconds = std::clamp(*i, 1, 10);
            } else if (id == OptionIdBakeMaster && b) {
                m_options.includeMasterEffects = *b;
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
        GameMusicOptions options = m_options;
        if (options.bakeEffects && options.soundFont != SoundFontMode::None) {
            //: Export progress while track effects are rendered into instruments
            delegate.SetStatusString(TranslatableString("import-export", "Baking effects into instruments"));
        }
        options.progress = [&delegate](double fraction) {
            delegate.OnProgress(std::clamp(fraction, 0.0, 1.0) * 0.95);
            return !delegate.IsCancelled() && !delegate.IsStopped();
        };
        const GameMusicResult result = exportGameMusic(*m_project, m_path, m_t0, m_t1, m_selectedOnly, options, env);
        if (result.cancelled) {
            return ExportResult::Cancelled;
        }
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
    return std::make_unique<GameMusicOptionsEditor>(listener);
}

std::vector<std::string> GameMusicExportPlugin::GetMimeTypes(int) const
{
    return { "audio/midi" };
}

std::unique_ptr<ExportProcessor> GameMusicExportPlugin::CreateProcessor(int) const
{
    return std::make_unique<GameMusicExportProcessor>();
}
