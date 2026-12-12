/*
* Audacity: A Digital Audio Editor
*
* daw/main: optional sound packs: SoundFonts the user picks in the Sound packs window and downloads
* into their SoundFonts folder. Nothing is downloaded unless the user asks (ADR-0022).
*/
#pragma once

#include <string>
#include <vector>

#include "framework/global/async/notification.h"
#include "framework/global/io/path.h"
#include "framework/global/modularity/imoduleinterface.h"

#include "soundpackstypes.h"

namespace au::soundpacks {
class ISoundPacks : MODULE_GLOBAL_INTERFACE
{
    INTERFACE_ID(ISoundPacks)

public:
    virtual ~ISoundPacks() = default;

    //! The catalogue, in its own order
    virtual std::vector<SoundPack> packs() const = 0;
    virtual SoundPackState state(const std::string& id) const = 0;

    //! Starts downloading a pack into the user's SoundFonts folder; the file is checked (size and
    //! SHA-256) before it replaces anything
    virtual void download(const std::string& id) = 0;
    virtual void cancel(const std::string& id) = 0;
    //! Deletes an installed pack (not a built-in one) and its licence note
    virtual bool remove(const std::string& id) = 0;

    //! Where downloaded packs go
    virtual muse::io::path_t installDir() const = 0;

    //! A pack's state changed (progress included)
    virtual muse::async::Notification changed() const = 0;
};
}
