#include "ExportPluginRegistry.h"

#include "ExportPlugin.h"

#include <algorithm> // daw/main

namespace {
const auto PathStart = L"Exporters";
}

auto ExportPluginRegistry::ExportPluginRegistryItem::Registry()
-> Registry::GroupItem<Traits>&
{
    static Registry::GroupItem<Traits> registry{ PathStart };
    return registry;
}

ExportPluginRegistry::ExportPluginRegistryItem::ExportPluginRegistryItem(
    const Identifier& id, Factory factory)
    : SingleItem{id}
    , mFactory{std::move(factory)}
{}

ExportPluginRegistry::ExportPluginRegistry() = default;

ExportPluginRegistry::ConstIterator& ExportPluginRegistry::ConstIterator::operator++()
{
    ++mFormatIndex;
    if (mFormatIndex >= (*mPluginIt)->GetFormatCount()) {
        mFormatIndex = 0;
        ++mPluginIt;
    }
    return *this;
}

ExportPluginRegistry::~ExportPluginRegistry() = default;

ExportPluginRegistry::RegisteredPlugin::RegisteredPlugin(
    const Identifier& id,
    const Factory& factory,
    const Registry::Placement& placement)
    : RegisteredItem{
                     factory ? std::make_unique< ExportPluginRegistryItem >(id, factory) : nullptr,
                     placement
                     }
{
}

ExportPluginRegistry& ExportPluginRegistry::Get()
{
    static ExportPluginRegistry registry;
    return registry;
}

void ExportPluginRegistry::Initialize()
{
    using namespace Registry;
    static OrderingPreferenceInitializer init{
        PathStart,
        { { wxT(""), wxT("PCM,MP3,OGG,Opus,FLAC,WavPack,FFmpeg,MP2,CommandLine") } },
    };

    // visit the registry to collect the plug-ins properly
    // sorted
    // daw/main: AU4 calls this from Au3WrapModule::onAllInited (before the built-in formats
    // are registered, but after miditrack's) and again from every ExporterContext::onInit.
    // Appending on each call listed a format twice; now each call rebuilds the list in
    // registry order and keeps the plugin objects of formats that were already listed.
    ExportPlugins plugins;
    std::vector<Identifier> ids;
    GroupItem<Traits> top{ PathStart };
    Registry::Visit(
        [&](const ExportPluginRegistryItem& item, auto&){
        if (std::find(ids.begin(), ids.end(), item.name) != ids.end()) {
            return;
        }
        const auto old = std::find(mPluginIds.begin(), mPluginIds.end(), item.name);
        if (old != mPluginIds.end() && mPlugins[old - mPluginIds.begin()]) {
            plugins.push_back(std::move(mPlugins[old - mPluginIds.begin()]));
        } else {
            plugins.emplace_back(item.mFactory());
        }
        ids.push_back(item.name);
    },
        &top, &ExportPluginRegistryItem::Registry());
    mPlugins = std::move(plugins);
    mPluginIds = std::move(ids);
}

std::tuple<ExportPlugin*, int>
ExportPluginRegistry::FindFormat(const wxString& format, bool compareWithCase) const
{
    for (auto t: *this) {
        const auto [plugin, formatIndex] = t;
        if (plugin->GetFormatInfo(formatIndex).format.IsSameAs(format, compareWithCase)) {
            return t;
        }
    }
    return {};
}
