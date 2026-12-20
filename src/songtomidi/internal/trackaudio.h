/*
* Audacity: A Digital Audio Editor
*
* daw/main: an audio track's sound for the converter (ADR-0029)
*/
#pragma once

#include <atomic>
#include <memory>
#include <vector>

struct PlayableSequence;

namespace au::songtomidi {
//! [start, end) as it's heard (stretched and pitched clips included), channels summed to mono, without
//! the track's effects, volume and mute. Any thread, like an export. Ends early when `stop` is set.
//! `sequence`: from PlayableSequenceFactory::Create, which must be called on the main thread
std::vector<float> readTrackAudio(const std::shared_ptr<PlayableSequence>& sequence, double start, double end, double rate,
                                  const std::atomic<bool>& stop);
}
