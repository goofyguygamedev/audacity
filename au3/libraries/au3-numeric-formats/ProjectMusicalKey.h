/*  SPDX-License-Identifier: GPL-2.0-or-later */
/**********************************************************************

 Audacity: A Digital Audio Editor

 @file ProjectMusicalKey.h
 @brief The project's musical key (tonic + major/minor), saved with the project.

 daw/main fork addition, modelled on ProjectTimeSignature.

 **********************************************************************/
#pragma once

#include "au3-registries/ClientData.h"
#include "au3-utility/Observer.h"

class AudacityProject;

struct MusicalKeyChangedMessage final
{
    int newTonic {};
    bool newMinor {};
};

class NUMERIC_FORMATS_API ProjectMusicalKey final : public ClientData::Base, public Observer::Publisher<MusicalKeyChangedMessage>
{
public:
    //! Tonic value meaning "no key set"
    static constexpr int NoKey = -1;

    static ProjectMusicalKey& Get(AudacityProject& project);
    static const ProjectMusicalKey& Get(const AudacityProject& project);

    ProjectMusicalKey();
    ~ProjectMusicalKey() override;

    //! Pitch class of the tonic: 0 = C ... 11 = B, or NoKey
    int GetTonic() const;
    bool IsMinor() const;

    //! Out-of-range tonics are stored as NoKey. Publishes only when something changes.
    void SetKey(int tonic, bool minor);

private:
    int mTonic { NoKey };
    bool mMinor { false };
};
