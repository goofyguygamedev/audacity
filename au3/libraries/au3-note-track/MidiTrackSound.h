/*
* Audacity: A Digital Audio Editor
*
* daw/main: which sound a MIDI track plays with (a SoundFont file plus a bank/program in it),
* saved with the project as fork-only "daw_" attributes. Upstream Audacity ignores them.
*/
#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "au3-track/Track.h"
#include "au3-track/TrackAttachment.h"

class NOTE_TRACK_API MidiTrackSound final : public TrackAttachment
{
public:
    static MidiTrackSound& Get(Track& track);
    static const MidiTrackSound& Get(const Track& track);

    explicit MidiTrackSound(Track& track);

    void CopyTo(Track& track) const override;
    void Reparent(const std::shared_ptr<Track>& parent) override;
    void WriteXMLAttributes(XMLWriter& writer) const override;
    bool HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView) override;

    //! UTF-8 path of the SoundFont (.sf2/.sf3); empty means the app's default SoundFont
    std::string soundFont;
    //! 0..127 for melodic instruments, 128 for drum kits (SoundFont convention).
    //! Atomic: the synth reads them while playing, so an instrument change is heard right away.
    std::atomic<int> bank { 0 };
    std::atomic<int> program { 0 };
    //! Track volume (linear gain) and pan (-1 left .. 1 right), read live by the synth
    std::atomic<float> volume { 1.0f };
    std::atomic<float> pan { 0.0f };
    //! The user picked this sound (instrument or SoundFont menu, or a sampled instrument), so adding
    //! a pattern must not replace it (e.g. a drum pattern switching the track to a drum kit)
    bool chosen = false;

    bool isDefault() const { return soundFont.empty() && bank == 0 && program == 0 && volume == 1.0f && pan == 0.0f && !chosen; }
    bool isDrums() const { return bank == 128; }
};
