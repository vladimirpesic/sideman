#include "Preferences.h"

#include "common/Json.h"
#include "common/StorageLocations.h"

#include <array>
#include <utility>

namespace sideman
{
namespace
{
constexpr std::array<std::pair<Preferences::Theme, std::string_view>, 3> themes{{
    {Preferences::Theme::dark, "dark"},
    {Preferences::Theme::light, "light"},
    {Preferences::Theme::matchSystem, "system"},
}};

constexpr std::array<std::pair<ui::ReduceMotionSetting, std::string_view>, 3> motions{{
    {ui::ReduceMotionSetting::matchSystem, "system"},
    {ui::ReduceMotionSetting::on, "on"},
    {ui::ReduceMotionSetting::off, "off"},
}};

template <typename Value, std::size_t count>
std::string_view nameOf(const std::array<std::pair<Value, std::string_view>, count>& names, Value value)
{
    for (const auto& [candidate, name] : names)
    {
        if (candidate == value)
            return name;
    }
    return names.front().second;
}

template <typename Value, std::size_t count>
Value valueOf(const std::array<std::pair<Value, std::string_view>, count>& names,
              const std::optional<std::string>& name, Value fallback)
{
    for (const auto& [candidate, text] : names)
    {
        if (name == text)
            return candidate;
    }
    return fallback;
}

juce::File defaultFile()
{
    const auto locations = StorageLocations::resolve(processEnvironment());
    return locations.ok() ? locations.value().appData.getChildFile("preferences.json") : juce::File();
}
} // namespace

Preferences::Preferences()
    : Preferences(defaultFile())
{
}

Preferences::Preferences(juce::File storedIn)
    : file(std::move(storedIn))
{
    if (file.existsAsFile())
        current = parse(file.loadFileAsString().toStdString());
}

void Preferences::set(const Values& values)
{
    if (values == current)
        return;
    current = values;
    // Written beside and moved into place, so that a crash never leaves half a file.
    if (file != juce::File() && file.getParentDirectory().createDirectory())
    {
        const auto temporary = file.getSiblingFile(file.getFileName() + ".new");
        if (temporary.replaceWithText(juce::String(serialise(current))))
            static_cast<void>(temporary.moveFileTo(file));
    }
    broadcaster.sendChangeMessage();
}

std::string Preferences::serialise(const Values& values)
{
    const json::Writer writer;
    writer.root()
        .set("version", 1)
        .set("theme", std::string(nameOf(themes, values.theme)))
        .set("reduce_motion", std::string(nameOf(motions, values.reduceMotion)))
        .set("auto_select", values.autoSelect)
        .set("tips", values.tips)
        .set("tour_seen", values.tourSeen)
        .set("notes_auto", values.notesAuto)
        .set("midi_quantised", values.midiQuantised)
        .set("pitch_bends", values.pitchBends);
    return writer.toString();
}

Preferences::Values Preferences::parse(std::string_view json)
{
    Values values;
    const auto document = json::Document::parse(json);
    if (!document.ok())
        return values;
    const auto root = document.value().root();
    values.theme = valueOf(themes, root["theme"].asString(), values.theme);
    values.reduceMotion = valueOf(motions, root["reduce_motion"].asString(), values.reduceMotion);
    values.autoSelect = root["auto_select"].asBool().value_or(values.autoSelect);
    values.tips = root["tips"].asBool().value_or(values.tips);
    values.tourSeen = root["tour_seen"].asBool().value_or(values.tourSeen);
    values.notesAuto = root["notes_auto"].asBool().value_or(values.notesAuto);
    values.midiQuantised = root["midi_quantised"].asBool().value_or(values.midiQuantised);
    values.pitchBends = root["pitch_bends"].asBool().value_or(values.pitchBends);
    return values;
}
} // namespace sideman
