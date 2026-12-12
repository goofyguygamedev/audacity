/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "MidiTrackSound.h"

#include <algorithm>

#include "au3-xml/XMLAttributeValueView.h"
#include "au3-xml/XMLWriter.h"

namespace {
const AttachedTrackObjects::RegisteredFactory keyMidiTrackSound{
    [](Track& track) -> std::shared_ptr<MidiTrackSound> { return std::make_shared<MidiTrackSound>(track); }
};

constexpr auto SoundFontAttr = "daw_soundfont";
constexpr auto BankAttr = "daw_bank";
constexpr auto ProgramAttr = "daw_program";
constexpr auto VolumeAttr = "daw_volume";
constexpr auto PanAttr = "daw_pan";
constexpr auto ChosenAttr = "daw_sound_chosen";
}

MidiTrackSound& MidiTrackSound::Get(Track& track)
{
    return track.AttachedTrackObjects::Get<MidiTrackSound>(keyMidiTrackSound);
}

const MidiTrackSound& MidiTrackSound::Get(const Track& track)
{
    return Get(const_cast<Track&>(track));
}

MidiTrackSound::MidiTrackSound(Track&)
{
}

void MidiTrackSound::CopyTo(Track& track) const
{
    auto& other = Get(track);
    other.soundFont = soundFont;
    other.bank = bank.load();
    other.program = program.load();
    other.volume = volume.load();
    other.pan = pan.load();
    other.chosen = chosen;
}

void MidiTrackSound::Reparent(const std::shared_ptr<Track>&)
{
}

void MidiTrackSound::WriteXMLAttributes(XMLWriter& writer) const
{
    if (isDefault()) {
        return; // keep other tracks byte-identical to upstream files
    }
    writer.WriteAttr(SoundFontAttr, wxString::FromUTF8(soundFont));
    writer.WriteAttr(BankAttr, bank.load());
    writer.WriteAttr(ProgramAttr, program.load());
    writer.WriteAttr(VolumeAttr, static_cast<double>(volume.load()));
    writer.WriteAttr(PanAttr, static_cast<double>(pan.load()));
    if (chosen) {
        writer.WriteAttr(ChosenAttr, true);
    }
}

bool MidiTrackSound::HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView)
{
    int n = 0;
    if (attr == SoundFontAttr) {
        soundFont = valueView.ToString();
        return true;
    }
    if (attr == BankAttr && valueView.TryGet(n)) {
        bank = (n >= 0 && n <= 128) ? n : 0;
        return true;
    }
    bool b = false;
    if (attr == ChosenAttr && valueView.TryGet(b)) {
        chosen = b;
        return true;
    }
    if (attr == ProgramAttr && valueView.TryGet(n)) {
        program = (n >= 0 && n <= 127) ? n : 0;
        return true;
    }
    double d = 0.0;
    if (attr == VolumeAttr && valueView.TryGet(d)) {
        volume = static_cast<float>(std::clamp(d, 0.0, 4.0));
        return true;
    }
    if (attr == PanAttr && valueView.TryGet(d)) {
        pan = static_cast<float>(std::clamp(d, -1.0, 1.0));
        return true;
    }
    return false;
}
