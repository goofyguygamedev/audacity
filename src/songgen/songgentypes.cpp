/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song generator: names for the UI
*/
#include "songgentypes.h"

#include "framework/global/translation.h"

using namespace au::songgen;

std::string au::songgen::moodName(Mood mood)
{
    switch (mood) {
    case Mood::Any: return muse::trc("songgen", "Any mood");
    case Mood::Chill: return muse::trc("songgen", "Chill");
    case Mood::Happy: return muse::trc("songgen", "Happy");
    case Mood::Dark: return muse::trc("songgen", "Dark");
    case Mood::Epic: return muse::trc("songgen", "Epic");
    case Mood::Dreamy: return muse::trc("songgen", "Dreamy");
    case Mood::Energetic: return muse::trc("songgen", "Energetic");
    }
    return {};
}

std::string au::songgen::formName(SongForm form)
{
    switch (form) {
    //: Random song shape: whatever suits the genre
    case SongForm::Auto: return muse::trc("songgen", "Suits the genre");
    case SongForm::VerseChorus: return muse::trc("songgen", "Verse and chorus");
    case SongForm::BuildAndDrop: return muse::trc("songgen", "Build and drop");
    case SongForm::BeatTape: return muse::trc("songgen", "Beat tape (verses and hooks)");
    case SongForm::Evolving: return muse::trc("songgen", "Slowly evolving");
    case SongForm::GameLoop: return muse::trc("songgen", "Game loop (no ending)");
    case SongForm::Jam: return muse::trc("songgen", "Jam (head, solos, head)");
    case SongForm::Loop: return muse::trc("songgen", "Just a loop");
    }
    return {};
}

std::string au::songgen::lengthName(SongLength length)
{
    switch (length) {
    case SongLength::Short: return muse::trc("songgen", "Short");
    case SongLength::Medium: return muse::trc("songgen", "Medium");
    case SongLength::Long: return muse::trc("songgen", "Long");
    }
    return {};
}

std::string au::songgen::soundStyleName(SoundStyle style)
{
    switch (style) {
    case SoundStyle::Genre: return muse::trc("songgen", "Suit the genre");
    case SoundStyle::Surprise: return muse::trc("songgen", "Surprise me");
    case SoundStyle::Wild: return muse::trc("songgen", "Totally wild");
    }
    return {};
}

std::string au::songgen::partName(Part part)
{
    switch (part) {
    case Part::Drums: return muse::trc("songgen", "Drums");
    case Part::Percussion: return muse::trc("songgen", "Percussion");
    case Part::Bass: return muse::trc("songgen", "Bass");
    case Part::Chords: return muse::trc("songgen", "Chords");
    case Part::Pad: return muse::trc("songgen", "Pad");
    //: A track that plays the main melody
    case Part::Melody: return muse::trc("songgen", "Lead");
    //: A track that plays a second melody
    case Part::Counter: return muse::trc("songgen", "Counter melody");
    case Part::Arp: return muse::trc("songgen", "Arp");
    case Part::Drone: return muse::trc("songgen", "Drone");
    case Part::Count: break;
    }
    return {};
}

std::string au::songgen::sectionName(SectionKind kind)
{
    switch (kind) {
    case SectionKind::Intro: return muse::trc("songgen", "Intro");
    case SectionKind::Verse: return muse::trc("songgen", "Verse");
    case SectionKind::PreChorus: return muse::trc("songgen", "Pre-chorus");
    case SectionKind::Chorus: return muse::trc("songgen", "Chorus");
    case SectionKind::Bridge: return muse::trc("songgen", "Bridge");
    case SectionKind::Build: return muse::trc("songgen", "Build");
    case SectionKind::Drop: return muse::trc("songgen", "Drop");
    case SectionKind::Breakdown: return muse::trc("songgen", "Breakdown");
    case SectionKind::Hook: return muse::trc("songgen", "Hook");
    case SectionKind::Head: return muse::trc("songgen", "Head");
    case SectionKind::Solo: return muse::trc("songgen", "Solo");
    case SectionKind::ThemeA: return muse::trc("songgen", "Theme A");
    case SectionKind::ThemeB: return muse::trc("songgen", "Theme B");
    case SectionKind::Climax: return muse::trc("songgen", "Climax");
    case SectionKind::Loop: return muse::trc("songgen", "Loop");
    case SectionKind::Outro: return muse::trc("songgen", "Outro");
    }
    return {};
}

std::string au::songgen::sectionLabel(const SongPlan& plan, const PlanSection& section)
{
    int count = 0;
    for (const PlanSection& s : plan.sections) {
        count += s.kind == section.kind ? 1 : 0;
    }
    std::string name = sectionName(section.kind);
    if (count > 1) {
        name += " " + std::to_string(section.number);
    }
    return name;
}

std::string au::songgen::keyName(int tonic, bool minor)
{
    static const char* major[] = { "C", "D♭", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B" };
    static const char* minorNames[] = { "C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "G♯", "A", "B♭", "B" };
    if (tonic < 0 || tonic > 11) {
        return muse::trc("songgen", "No key");
    }
    //: Musical key, e.g. "C♯ minor"; %1 is the note name
    return minor ? muse::qtrc("songgen", "%1 minor").arg(QString::fromUtf8(minorNames[tonic])).toStdString()
                 //: Musical key, e.g. "E♭ major"; %1 is the note name
                 : muse::qtrc("songgen", "%1 major").arg(QString::fromUtf8(major[tonic])).toStdString();
}
