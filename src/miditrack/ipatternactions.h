/*
* Audacity: A Digital Audio Editor
*
* daw/main: adding and previewing preset patterns, shared by the MIDI header and the Library panel
*/
#pragma once

#include <optional>
#include <string>

#include "framework/global/async/notification.h"
#include "framework/global/modularity/imoduleinterface.h"
#include "framework/global/types/ret.h"

#include "trackedit/trackedittypes.h"

#include "midilibrarytypes.h"

namespace au::miditrack {
class IPatternActions : MODULE_CONTEXT_INTERFACE
{
    INTERFACE_ID(IPatternActions)

public:
    virtual ~IPatternActions() = default;

    //! Adds the pattern to a MIDI track at atTime: into the track's key (else the project's; a project
    //! with no key gets C major first), at the project tempo, in a named loop box. A track with no sound
    //! picked by the user gets the one that suits the pattern. One undo step.
    virtual muse::Ret insertPattern(trackedit::TrackId trackId, const MidiPattern& pattern, double atTime) = 0;

    //! Loops the pattern as insertPattern would add it, with the track's sound if the user picked one,
    //! else one that suits the pattern (trackId may be INVALID_TRACK). Stops any other preview.
    virtual bool startPreview(trackedit::TrackId trackId, const MidiPattern& pattern) = 0;
    virtual void stopPreview() = 0;
    //! Starts loading the SoundFont a preview for this track would use
    virtual void preparePreview(trackedit::TrackId trackId) = 0;

    //! Loops soundPreviewNotes (a scale and a chord, or a beat on a drum kit, bank 128) with one preset
    //! of a SoundFont; a preset missing from it falls back to the first one. Stops any other preview.
    virtual bool startSoundPreview(const std::string& soundFontPath, int bank, int program) = 0;
    //! Starts loading a SoundFont for previews (e.g. when a sound menu opens)
    virtual void prepareSoundPreview(const std::string& soundFontPath) = 0;

    //! The path of the pattern playing now, or soundPreviewKey() of the sound; empty when none
    virtual std::string previewingPattern() const = 0;
    virtual muse::async::Notification previewChanged() const = 0;

    //! Asks the Library panel to show one genre with no other filters ("" = everything). The panel takes
    //! the request when it is told, or when it is made later (a dock opened for the first time).
    virtual void requestLibraryGenre(const std::string& genre) = 0;
    virtual std::optional<std::string> takeLibraryGenreRequest() = 0;
    virtual muse::async::Notification libraryGenreRequested() const = 0;
};
}
