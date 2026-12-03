/*  SPDX-License-Identifier: GPL-2.0-or-later */
/**********************************************************************

 Audacity: A Digital Audio Editor

 @file ProjectMusicalKey.cpp

 daw/main fork addition, modelled on ProjectTimeSignature.

 **********************************************************************/
#include "ProjectMusicalKey.h"

#include "au3-project/Project.h"
#include "au3-xml/XMLAttributeValueView.h"
#include "au3-xml/XMLWriter.h"

// Distinct names: this library is built as a unity build together with ProjectTimeSignature.cpp
namespace {
const AttachedProjectObjects::RegisteredFactory sMusicalKeyFactory
{
    [](AudacityProject&)
    { return std::make_shared<ProjectMusicalKey>(); }
};
}

ProjectMusicalKey& ProjectMusicalKey::Get(AudacityProject& project)
{
    return project.AttachedObjects::Get<ProjectMusicalKey&>(sMusicalKeyFactory);
}

const ProjectMusicalKey& ProjectMusicalKey::Get(const AudacityProject& project)
{
    return Get(const_cast<AudacityProject&>(project));
}

ProjectMusicalKey::ProjectMusicalKey() = default;
ProjectMusicalKey::~ProjectMusicalKey() = default;

int ProjectMusicalKey::GetTonic() const
{
    return mTonic;
}

bool ProjectMusicalKey::IsMinor() const
{
    return mMinor;
}

void ProjectMusicalKey::SetKey(int tonic, bool minor)
{
    if (tonic < 0 || tonic > 11) {
        tonic = NoKey; // the mode is kept, so the two file attributes can load in any order
    }
    if (tonic == mTonic && minor == mMinor) {
        return;
    }
    mTonic = tonic;
    mMinor = minor;
    Publish(MusicalKeyChangedMessage { mTonic, mMinor });
}

// Saved as attributes of the <project> tag. Upstream Audacity ignores unknown project attributes,
// so projects with a key still open there.
namespace {
ProjectFileIORegistry::AttributeWriterEntry sMusicalKeyWriter {
    [](const AudacityProject& project, XMLWriter& xmlFile){
        const auto& key = ProjectMusicalKey::Get(project);
        xmlFile.WriteAttr(wxT("daw_key_tonic"), key.GetTonic());
        xmlFile.WriteAttr(wxT("daw_key_minor"), key.IsMinor() ? 1 : 0);
    }
};

ProjectFileIORegistry::AttributeReaderEntries sMusicalKeyReaders {
    (ProjectMusicalKey & (*)(AudacityProject&)) & ProjectMusicalKey::Get,
    {
        { "daw_key_tonic", [](auto& key, auto value)
            { key.SetKey(value.Get(ProjectMusicalKey::NoKey), key.IsMinor()); } },
        { "daw_key_minor", [](auto& key, auto value)
            { key.SetKey(key.GetTonic(), value.Get(0) != 0); } },
    }
};
}
