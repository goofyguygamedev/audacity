/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "TrackMusicLocks.h"

#include "au3-xml/XMLAttributeValueView.h"
#include "au3-xml/XMLWriter.h"

namespace {
const AttachedTrackObjects::RegisteredFactory keyTrackMusicLocks{
    [](Track& track) -> std::shared_ptr<TrackMusicLocks> { return std::make_shared<TrackMusicLocks>(track); }
};

constexpr auto KeyLockAttr = "daw_lock_key";
constexpr auto TempoLockAttr = "daw_lock_tempo";
constexpr auto TonicAttr = "daw_track_tonic";
constexpr auto MinorAttr = "daw_track_minor";
constexpr auto TempoAttr = "daw_track_tempo";
}

TrackMusicLocks& TrackMusicLocks::Get(Track& track)
{
    return track.AttachedTrackObjects::Get<TrackMusicLocks>(keyTrackMusicLocks);
}

const TrackMusicLocks& TrackMusicLocks::Get(const Track& track)
{
    return Get(const_cast<Track&>(track));
}

TrackMusicLocks::TrackMusicLocks(Track&)
{
}

void TrackMusicLocks::CopyTo(Track& track) const
{
    auto& other = Get(track);
    other.keyLocked = keyLocked;
    other.tempoLocked = tempoLocked;
    other.trackTonic = trackTonic;
    other.trackMinor = trackMinor;
    other.trackTempo = trackTempo;
}

void TrackMusicLocks::Reparent(const std::shared_ptr<Track>&)
{
}

void TrackMusicLocks::WriteXMLAttributes(XMLWriter& writer) const
{
    if (keyLocked) {
        writer.WriteAttr(KeyLockAttr, 1);
    }
    if (tempoLocked) {
        writer.WriteAttr(TempoLockAttr, 1);
    }
    if (trackTonic >= 0) {
        writer.WriteAttr(TonicAttr, trackTonic);
        writer.WriteAttr(MinorAttr, trackMinor ? 1 : 0);
    }
    if (trackTempo > 0.0) {
        writer.WriteAttr(TempoAttr, trackTempo);
    }
}

bool TrackMusicLocks::HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView)
{
    int n = 0;
    if (attr == KeyLockAttr && valueView.TryGet(n)) {
        keyLocked = n != 0;
        return true;
    }
    if (attr == TempoLockAttr && valueView.TryGet(n)) {
        tempoLocked = n != 0;
        return true;
    }
    if (attr == TonicAttr && valueView.TryGet(n)) {
        trackTonic = (n >= 0 && n <= 11) ? n : -1;
        return true;
    }
    if (attr == MinorAttr && valueView.TryGet(n)) {
        trackMinor = n != 0;
        return true;
    }
    double d = 0.0;
    if (attr == TempoAttr && valueView.TryGet(d)) {
        trackTempo = (d >= 1.0 && d <= 999.0) ? d : 0.0;
        return true;
    }
    return false;
}
