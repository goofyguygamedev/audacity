/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

namespace au::effects {
// daw/main: name of the docked Effects strip at the bottom of the project page (ADR-0034).
// The appshell's dock panel uses this objectName; EffectViewController opens it by this name.
inline constexpr const char* EFFECTS_DOCK_PANEL_NAME = "effectsDockPanel";
}
