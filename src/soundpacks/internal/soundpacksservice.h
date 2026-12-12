/*
* Audacity: A Digital Audio Editor
*
* daw/main: optional sound packs (ADR-0022)
*/
#pragma once

#include <map>
#include <memory>

#include <QFile>

#include "framework/global/async/asyncable.h"
#include "framework/global/iglobalconfiguration.h"
#include "framework/global/modularity/ioc.h"
#include "framework/global/progress.h"
#include "framework/network/inetworkmanagercreator.h"

#include "miditrack/imidilibrary.h"

#include "../isoundpacks.h"

namespace au::soundpacks {
class SoundPacksService : public ISoundPacks, public muse::async::Asyncable
{
    muse::GlobalInject<muse::IGlobalConfiguration> globalConfiguration;
    muse::GlobalInject<muse::network::INetworkManagerCreator> networkManagerCreator;
    muse::GlobalInject<miditrack::IMidiLibrary> midiLibrary;

public:
    std::vector<SoundPack> packs() const override;
    SoundPackState state(const std::string& id) const override;
    void download(const std::string& id) override;
    void cancel(const std::string& id) override;
    bool remove(const std::string& id) override;
    muse::io::path_t installDir() const override;
    muse::async::Notification changed() const override;

    void cancelAll();

private:
    struct Active {
        muse::network::INetworkManagerPtr manager;
        std::shared_ptr<QFile> file;
        muse::Progress progress;
    };

    void ensureLoaded() const;
    const SoundPack* find(const std::string& id) const;
    QString installedPath(const SoundPack& pack) const;
    QString builtInPath(const SoundPack& pack) const;
    void finish(const std::string& id, const muse::ProgressResult& result);
    void fail(const std::string& id, const std::string& error);

    mutable bool m_loaded = false;
    mutable std::vector<SoundPack> m_packs;
    std::map<std::string, Active> m_active;
    std::map<std::string, SoundPackState> m_progress; //!< downloading or failed packs
    muse::async::Notification m_changed;
};
}
