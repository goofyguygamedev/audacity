/*
* Audacity: A Digital Audio Editor
*
* daw/main: optional sound packs (ADR-0022)
*/
#include "soundpackstypes.h"

#include <algorithm>
#include <cctype>
#include <set>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace au::soundpacks;

namespace {
std::string text(const QJsonObject& o, const char* key)
{
    return o.value(QLatin1String(key)).toString().trimmed().toStdString();
}

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool isHex64(const std::string& s)
{
    return s.size() == 64 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c); });
}
}

bool au::soundpacks::isSafeSoundPackFileName(const std::string& name)
{
    if (name.size() < 5 || name.size() > 120 || name.front() == '.' || name.front() == ' ' || name.back() == ' ') {
        return false;
    }
    const std::string ext = lower(name.substr(name.size() - 4));
    if (ext != ".sf2" && ext != ".sf3") {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == ' ' || c == '+' || c == '(' || c == ')';
    }) && name.find("..") == std::string::npos;
}

std::vector<SoundPack> au::soundpacks::parseSoundPackCatalog(const QByteArray& json, int* skipped)
{
    std::vector<SoundPack> packs;
    int dropped = 0;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject() || doc.object().value("version").toInt() != 1) {
        if (skipped) {
            *skipped = 0;
        }
        return packs;
    }
    std::set<std::string> ids, files;
    for (const QJsonValue& value : doc.object().value("packs").toArray()) {
        const QJsonObject o = value.toObject();
        SoundPack p;
        p.id = text(o, "id");
        p.name = text(o, "name");
        p.category = text(o, "category");
        p.description = text(o, "description");
        p.author = text(o, "author");
        p.license = text(o, "license");
        p.licenseUrl = text(o, "licenseUrl");
        p.homepage = text(o, "homepage");
        p.attribution = text(o, "attribution");
        p.file = text(o, "file");
        p.url = text(o, "url");
        p.sha256 = lower(text(o, "sha256"));
        p.size = static_cast<int64_t>(o.value("size").toDouble());
        for (const QJsonValue& h : o.value("highlights").toArray()) {
            if (!h.toString().trimmed().isEmpty()) {
                p.highlights.push_back(h.toString().trimmed().toStdString());
            }
        }
        const bool ok = !p.id.empty() && !p.name.empty() && isSafeSoundPackFileName(p.file)
                        && p.url.rfind("https://", 0) == 0 && isHex64(p.sha256) && p.size > 0
                        && !ids.count(p.id) && !files.count(lower(p.file));
        if (!ok) {
            ++dropped;
            continue;
        }
        if (p.category.empty()) {
            p.category = "Other";
        }
        ids.insert(p.id);
        files.insert(lower(p.file));
        packs.push_back(std::move(p));
    }
    if (skipped) {
        *skipped = dropped;
    }
    return packs;
}

std::string au::soundpacks::soundPackLicenseText(const SoundPack& pack)
{
    std::string t = pack.name + "\n";
    if (!pack.author.empty()) {
        t += "By " + pack.author + "\n";
    }
    if (!pack.license.empty()) {
        t += "Licence: " + pack.license + (pack.licenseUrl.empty() ? "" : " (" + pack.licenseUrl + ")") + "\n";
    }
    if (!pack.homepage.empty()) {
        t += "Home page: " + pack.homepage + "\n";
    }
    if (!pack.attribution.empty()) {
        t += "\n" + pack.attribution + "\n";
    }
    t += "\nDownloaded from " + pack.url + " by the Sound packs window (optional; remove it there or delete this file and "
         + pack.file + ").\n";
    return t;
}
