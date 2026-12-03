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
        out << ';';
    }
    writer.WriteAttr(RegionsAttr, wxString::FromUTF8(out.str()));
}

bool MidiLoopRegions::HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView)
{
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
        if (r.end > r.start && r.loopLength > 0) {
            regions.push_back(r);
        }
    }
    return true;
}
