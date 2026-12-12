/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator for the open project (ADR-0023)
*/
#pragma once

#include <string>
#include <vector>

#include "framework/global/async/notification.h"
#include "framework/global/modularity/imoduleinterface.h"
#include "framework/global/types/ret.h"

#include "songgentypes.h"

namespace au::songgen {
class ISongGenerator : MODULE_CONTEXT_INTERFACE
{
    INTERFACE_ID(ISongGenerator)

public:
    virtual ~ISongGenerator() = default;

    //! Genres that can make a song, sorted
    virtual std::vector<std::string> genres() const = 0;
    //! The project's tempo, time signature and key, and whether it has tracks
    virtual ProjectMusic projectMusic() const = 0;

    //! The plan these options make (fills options.project from the project first)
    virtual SongPlan plan(const SongOptions& options) const = 0;

    //! Adds the song to the project as new MIDI tracks (and a label track with its sections), as one
    //! undo step. With replaceLast, first undoes the last song made here if nothing changed since.
    virtual muse::Ret create(const SongPlan& plan, const SongOptions& options, bool replaceLast) = 0;

    //! Everything at random (options from a fresh seed), added at once
    virtual muse::Ret createTrueRandom() = 0;

    //! The last song made here is still the latest undo step, so it can be replaced
    virtual bool canReplaceLast() const = 0;
    virtual std::string lastTitle() const = 0;
    virtual muse::async::Notification lastChanged() const = 0;

    //! A new seed (never 0)
    virtual uint64_t newSeed() = 0;
};
}
