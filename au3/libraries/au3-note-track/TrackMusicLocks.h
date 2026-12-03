/*
* Audacity: A Digital Audio Editor
*
* daw/main: per-track locks against following the project key and tempo, saved with the project
* as fork-only "daw_lock_key" / "daw_lock_tempo" attributes (on any track kind).
*/
#pragma once

#include <memory>

#include "au3-track/Track.h"
#include "au3-track/TrackAttachment.h"

class NOTE_TRACK_API TrackMusicLocks final : public TrackAttachment
{
public:
    static TrackMusicLocks& Get(Track& track);
    static const TrackMusicLocks& Get(const Track& track);

    explicit TrackMusicLocks(Track& track);

    void CopyTo(Track& track) const override;
    void Reparent(const std::shared_ptr<Track>& parent) override;
    void WriteXMLAttributes(XMLWriter& writer) const override;
    bool HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView) override;

    bool keyLocked = false;   //!< don't transpose this track when the project key changes
    bool tempoLocked = false; //!< don't re-time this track when the project tempo changes

    //! The track's own key and tempo (MIDI tracks): -1 / 0 = not set, i.e. the project's
    int trackTonic = -1;
    bool trackMinor = false;
    double trackTempo = 0.0;
};
