#pragma once

#include "ui/Motion.h"

#include <juce_events/juce_events.h>

#include <string>
#include <string_view>

namespace sideman
{
// Sideman's own settings for this user (UX_SPEC §6.13: Takes, Appearance, Help; task P7.7), kept in
// <app data>/preferences.json and shared by every Sideman window in the process: a change in one window reaches the
// others through changes(). The engine's settings (device, quality, memory) live in the engine. Message thread only.
class Preferences
{
public:
    enum class Theme
    {
        dark,
        light,
        matchSystem,
    };

    struct Values
    {
        Theme theme = Theme::dark;
        ui::ReduceMotionSetting reduceMotion = ui::ReduceMotionSetting::matchSystem;
        bool autoSelect = true; // Hear the first take automatically
        bool tips = true;       // Show tips and hints
        bool tourSeen = false;  // the first-session tour has been shown

        bool operator==(const Values&) const = default;
    };

    // The file in Sideman's app data folder; the defaults when it cannot be resolved or read.
    Preferences();
    // For tests: the file to use.
    explicit Preferences(juce::File storedIn);

    [[nodiscard]] const Values& values() const noexcept { return current; }

    // Saves and announces the new values.
    void set(const Values& values);

    [[nodiscard]] juce::ChangeBroadcaster& changes() noexcept { return broadcaster; }

    // The JSON form; parse() keeps the default for anything missing or unknown.
    [[nodiscard]] static std::string serialise(const Values& values);
    [[nodiscard]] static Values parse(std::string_view json);

private:
    juce::File file;
    Values current;
    juce::ChangeBroadcaster broadcaster;
};
} // namespace sideman
