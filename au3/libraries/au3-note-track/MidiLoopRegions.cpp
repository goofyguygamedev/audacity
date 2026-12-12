/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "MidiLoopRegions.h"

#include <algorithm>
#include <sstream>
#include <string>

#include "au3-xml/XMLAttributeValueView.h"
#include "au3-xml/XMLWriter.h"

namespace {
const AttachedTrackObjects::RegisteredFactory keyMidiRegions{
    [](Track& track) -> std::shared_ptr<MidiLoopRegions> { return std::make_shared<MidiLoopRegions>(track); }
};

constexpr auto RegionsAttr = "daw_regions";
constexpr auto RegionNamesAttr = "daw_region_names";

std::string encodeName(const std::string& name)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const char c : name) {
        if (c == '%' || c == ';') {
            out += '%';
            out += hex[(static_cast<unsigned char>(c) >> 4) & 0xF];
            out += hex[static_cast<unsigned char>(c) & 0xF];
        } else {
            out += c;
        }
    }
    return out;
}

std::string decodeName(const std::string& text)
{
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size()) {
            try {
                out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
                i += 2;
                continue;
            } catch (...) {
            }
        }
        out += text[i];
    }
    return out;
}
}

MidiLoopRegions& MidiLoopRegions::Get(Track& track)
{
    return track.AttachedTrackObjects::Get<MidiLoopRegions>(keyMidiRegions);
}

const MidiLoopRegions& MidiLoopRegions::Get(const Track& track)
{
    return Get(const_cast<Track&>(track));
}

MidiLoopRegions::MidiLoopRegions(Track&)
{
}

void MidiLoopRegions::CopyTo(Track& track) const
{
    Get(track).regions = regions;
}

void MidiLoopRegions::Reparent(const std::shared_ptr<Track>&)
{
}

void MidiLoopRegions::WriteXMLAttributes(XMLWriter& writer) const
{
    if (regions.empty()) {
        return;
    }
    std::ostringstream out;
    out.precision(17);
    auto curve = [&out](const std::vector<double>& points) {
        for (size_t i = 0; i < points.size(); ++i) {
            out << (i ? ":" : "") << points[i];
        }
    };
    for (const Region& r : regions) {
        out << r.start << ',' << r.end << ',' << r.loopLength << ',' << r.fadeIn << ',' << r.fadeOut << ',';
        curve(r.fadeInCurve);
        out << ',';
        curve(r.fadeOutCurve);
        // daw/main: effect curves, "id/p:p:p|id/p:p"
        out << ',';
        for (size_t i = 0; i < r.effectCurves.size(); ++i) {
            out << (i ? "|" : "") << r.effectCurves[i].id << '/';
            curve(r.effectCurves[i].points);
        }
        out << ';';
    }
    writer.WriteAttr(RegionsAttr, wxString::FromUTF8(out.str()));

    bool named = false;
    std::string names;
    for (const Region& r : regions) {
        names += encodeName(r.name) + ';';
        named = named || !r.name.empty();
    }
    if (named) {
        writer.WriteAttr(RegionNamesAttr, wxString::FromUTF8(names));
    }
}

bool MidiLoopRegions::HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView)
{
    if (attr == RegionNamesAttr) {
        // May come before or after daw_regions: keep the names and apply them to whichever is there
        m_pendingNames.clear();
        std::istringstream in(valueView.ToString());
        std::string item;
        while (std::getline(in, item, ';')) {
            m_pendingNames.push_back(decodeName(item));
        }
        ApplyPendingNames();
        return true;
    }
    if (attr != RegionsAttr) {
        return false;
    }
    regions.clear();
    std::istringstream in(valueView.ToString());
    std::string item;
    while (std::getline(in, item, ';')) {
        std::vector<std::string> fields;
        std::istringstream f(item);
        std::string field;
        while (std::getline(f, field, ',')) {
            fields.push_back(field);
        }
        if (fields.size() < 3) {
            continue;
        }
        auto num = [](const std::string& text, double fallback) {
            try {
                return text.empty() ? fallback : std::stod(text);
            } catch (...) {
                return fallback;
            }
        };
        auto curve = [&num](const std::string& text) {
            std::vector<double> points;
            std::istringstream c(text);
            std::string p;
            while (std::getline(c, p, ':')) {
                points.push_back(std::clamp(num(p, 0.5), 0.0, 1.0));
            }
            return points;
        };
        Region r;
        r.start = num(fields[0], 0.0);
        r.end = num(fields[1], 0.0);
        r.loopLength = num(fields[2], 0.0);
        if (fields.size() > 4) {
            r.fadeIn = std::max(0.0, num(fields[3], 0.0));
            r.fadeOut = std::max(0.0, num(fields[4], 0.0));
        }
        if (fields.size() > 5) {
            r.fadeInCurve = curve(fields[5]);
        }
        if (fields.size() > 6) {
            r.fadeOutCurve = curve(fields[6]);
        }
        if (fields.size() > 7) {
            std::istringstream curves(fields[7]);
            std::string one;
            while (std::getline(curves, one, '|')) {
                const auto slash = one.find('/');
                if (slash == std::string::npos) {
                    continue;
                }
                EffectCurve effectCurve;
                try {
                    effectCurve.id = std::stoull(one.substr(0, slash));
                } catch (...) {
                    continue;
                }
                effectCurve.points = curve(one.substr(slash + 1));
                if (effectCurve.id != 0 && effectCurve.points.size() >= 2) {
                    r.effectCurves.push_back(std::move(effectCurve));
                }
            }
        }
        if (r.end > r.start && r.loopLength > 0) {
            regions.push_back(r);
        } else {
            regions.push_back({}); // placeholder so names keep their order; removed below
            regions.back().loopLength = -1.0;
        }
    }
    ApplyPendingNames();
    regions.erase(std::remove_if(regions.begin(), regions.end(), [](const Region& r) { return r.loopLength < 0.0; }), regions.end());
    return true;
}

void MidiLoopRegions::ApplyPendingNames()
{
    for (size_t i = 0; i < regions.size() && i < m_pendingNames.size(); ++i) {
        regions[i].name = m_pendingNames[i];
    }
}
