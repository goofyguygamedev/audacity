/*
* Audacity: A Digital Audio Editor
*
* daw/main: a track's input source and record arm, saved with the project.
*/
#include "au3trackinputattachment.h"

#include "au3-xml/XMLAttributeValueView.h"
#include "au3-xml/XMLWriter.h"

using namespace au::record;
using namespace au::au3;

namespace {
const AttachedTrackObjects::RegisteredFactory keyTrackInput{
    [](Au3Track& track) -> std::shared_ptr<Au3TrackInputAttachment> { return std::make_shared<Au3TrackInputAttachment>(track); }
};

// Fork-only attributes ("daw_" prefix); upstream Audacity ignores unknown track attributes
constexpr auto InputKindAttr = "daw_input_kind";
constexpr auto InputDeviceAttr = "daw_input_device";
constexpr auto ArmedAttr = "daw_armed";
}

Au3TrackInputAttachment& Au3TrackInputAttachment::Get(Au3Track& track)
{
    return track.AttachedTrackObjects::Get<Au3TrackInputAttachment>(keyTrackInput);
}

const Au3TrackInputAttachment& Au3TrackInputAttachment::Get(const Au3Track& track)
{
    return Get(const_cast<Au3Track&>(track));
}

Au3TrackInputAttachment::Au3TrackInputAttachment(Au3Track& track)
    : m_track{track.shared_from_this()}
{
}

void Au3TrackInputAttachment::Reparent(const std::shared_ptr<Au3Track>& parent)
{
    m_track = parent;
}

void Au3TrackInputAttachment::CopyTo(Au3Track& track) const
{
    auto& other = Get(track);
    other.input = input;
    other.armed = armed;
}

void Au3TrackInputAttachment::WriteXMLAttributes(XMLWriter& writer) const
{
    if (input.kind == TrackInputKind::Default && !armed) {
        return; // keep plain tracks byte-identical to upstream files
    }
    writer.WriteAttr(InputKindAttr, static_cast<int>(input.kind));
    writer.WriteAttr(InputDeviceAttr, wxString::FromUTF8(input.device));
    writer.WriteAttr(ArmedAttr, armed ? 1 : 0);
}

bool Au3TrackInputAttachment::HandleXMLAttribute(const std::string_view& attr, const XMLAttributeValueView& valueView)
{
    int n = 0;
    if (attr == InputKindAttr && valueView.TryGet(n)) {
        input.kind = (n == 1 || n == 2) ? static_cast<TrackInputKind>(n) : TrackInputKind::Default;
        return true;
    }
    if (attr == InputDeviceAttr) {
        input.device = valueView.ToString();
        return true;
    }
    if (attr == ArmedAttr && valueView.TryGet(n)) {
        armed = n != 0;
        return true;
    }
    return false;
}
