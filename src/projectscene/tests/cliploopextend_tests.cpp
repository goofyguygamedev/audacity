/*
 * Audacity: A Digital Audio Editor
 */
// daw/main: the loop-extend handle of audio clips

#include <gtest/gtest.h>

#include "view/tracksitemsview/cliploopextend.h"

using namespace au::projectscene::cliploop;

namespace {
constexpr double unit = 2.0; // one loop: 2 s
constexpr double start = 1.0; // the clip starts at 1 s
}

TEST(ClipLoopExtend, SnapOff_RoundsToWholeLoops)
{
    EXPECT_DOUBLE_EQ(loopLength(2.0, unit, start, noLimit), 2.0);
    EXPECT_DOUBLE_EQ(loopLength(2.9, unit, start, noLimit), 2.0);
    EXPECT_DOUBLE_EQ(loopLength(3.1, unit, start, noLimit), 4.0);
    EXPECT_DOUBLE_EQ(loopLength(9.2, unit, start, noLimit), 10.0);
}

TEST(ClipLoopExtend, SnapOff_NeverLessThanOneLoop)
{
    EXPECT_DOUBLE_EQ(loopLength(0.5, unit, start, noLimit), 2.0);
    EXPECT_DOUBLE_EQ(loopLength(-3.0, unit, start, noLimit), 2.0);
}

TEST(ClipLoopExtend, SnapOff_StopsBeforeTheNextClip)
{
    // Next clip 7 s after the start: 3 whole loops fit
    EXPECT_DOUBLE_EQ(loopLength(20.0, unit, start, 7.0), 6.0);
    // Exactly 3 loops fit
    EXPECT_DOUBLE_EQ(loopLength(20.0, unit, start, 6.0), 6.0);
    // Not even one more: stays one loop
    EXPECT_DOUBLE_EQ(loopLength(20.0, unit, start, 1.0), 2.0);
}

TEST(ClipLoopExtend, SnapOn_EndsOnTheGrid_LastRepeatPartial)
{
    const auto grid = regularGrid(0.5);
    // Clip end at 1 + 3.2 = 4.2 s snaps to 4.0 s: 3 s long, 1.5 loops
    EXPECT_DOUBLE_EQ(loopLength(3.2, unit, start, noLimit, grid), 3.0);
    // 1 + 4.4 = 5.4 snaps to 5.5
    EXPECT_DOUBLE_EQ(loopLength(4.4, unit, start, noLimit, grid), 4.5);
}

TEST(ClipLoopExtend, SnapOn_GridOffsetFromClipStart)
{
    // Clip starting off the grid: the end still lands on the grid
    const auto grid = regularGrid(1.0);
    EXPECT_DOUBLE_EQ(loopLength(3.2, unit, 0.25, noLimit, grid), 3.0 - 0.25);
}

TEST(ClipLoopExtend, SnapOn_ClampedToOneLoopAndToTheNextClip)
{
    const auto grid = regularGrid(0.5);
    EXPECT_DOUBLE_EQ(loopLength(0.4, unit, start, noLimit, grid), 2.0);
    EXPECT_DOUBLE_EQ(loopLength(10.0, unit, start, 5.25, grid), 5.25);
}

TEST(ClipLoopExtend, NoLoopUnit_ReturnsRawLength)
{
    EXPECT_DOUBLE_EQ(loopLength(3.3, 0.0, start, noLimit), 3.3);
}

TEST(ClipLoopExtend, RepeatCount)
{
    EXPECT_EQ(repeatCount(2.0, unit), 1);
    EXPECT_EQ(repeatCount(2.1, unit), 2);
    EXPECT_EQ(repeatCount(6.0, unit), 3);
    // Floating-point multiples aren't one repeat too many
    EXPECT_EQ(repeatCount(0.1 * 3, 0.1), 3);
    EXPECT_EQ(repeatCount(1.0, 0.0), 1);
}
