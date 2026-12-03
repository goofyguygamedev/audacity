/*
* Audacity: A Digital Audio Editor
*
* daw/main: tests for the musical key dropdown mapping.
*/
#include <gtest/gtest.h>

#include "view/toolbars/playbacktoolbarkeyitem.h"

using au::playback::PlaybackToolBarKeyItem;
using au::trackedit::MusicalKey;

TEST(MusicalKey, IndexRoundTripsForEveryOption)
{
    for (int i = 0; i < PlaybackToolBarKeyItem::OptionCount; ++i) {
        EXPECT_EQ(PlaybackToolBarKeyItem::indexForKey(PlaybackToolBarKeyItem::keyForIndex(i)), i) << "index " << i;
    }
}

TEST(MusicalKey, IndexLayout)
{
    EXPECT_FALSE(PlaybackToolBarKeyItem::keyForIndex(0).isSet());
    EXPECT_EQ(PlaybackToolBarKeyItem::keyForIndex(1), (MusicalKey { 0, false }));   // C major
    EXPECT_EQ(PlaybackToolBarKeyItem::keyForIndex(12), (MusicalKey { 11, false })); // B major
    EXPECT_EQ(PlaybackToolBarKeyItem::keyForIndex(13), (MusicalKey { 0, true }));   // C minor
    EXPECT_EQ(PlaybackToolBarKeyItem::keyForIndex(22), (MusicalKey { 9, true }));   // A minor
}

TEST(MusicalKey, OutOfRangeMeansNoKey)
{
    EXPECT_EQ(PlaybackToolBarKeyItem::indexForKey(MusicalKey { 12, false }), 0);
    EXPECT_EQ(PlaybackToolBarKeyItem::indexForKey(MusicalKey { -5, true }), 0);
    EXPECT_FALSE(PlaybackToolBarKeyItem::keyForIndex(-1).isSet());
    EXPECT_FALSE(PlaybackToolBarKeyItem::keyForIndex(PlaybackToolBarKeyItem::OptionCount).isSet());
}

TEST(MusicalKey, Names)
{
    EXPECT_EQ(PlaybackToolBarKeyItem::keyName(MusicalKey { 1, false }), QString::fromUtf16(u"D♭ major"));
    EXPECT_EQ(PlaybackToolBarKeyItem::keyName(MusicalKey { 1, true }), QString::fromUtf16(u"C♯ minor"));
    EXPECT_EQ(PlaybackToolBarKeyItem::keyName(MusicalKey { 9, true }), QString("A minor"));
}
