#include "Bridge.hpp"

#include "../Runtime.hpp"
#include "../../vendor/xyzbot-1.17.0/src/core/State.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <utility>

namespace subbot::xyzbot {
namespace {

bool convertIntoSubbot(xyz::Macro const& source, std::string* error) {
    if (source.inputs.size() > subbot::kMaxMacroEvents) {
        if (error) *error = "Macro exceeds Subbot's 500,000-event safety limit.";
        return false;
    }

    std::vector<subbot::MacroEvent> converted;
    converted.reserve(source.inputs.size());
    for (auto const& input : source.inputs) {
        if (input.button < 1 || input.button > 3 ||
            !std::isfinite(input.fraction) ||
            input.fraction < 0.0 || input.fraction >= 1.0) {
            if (error) *error = "Macro contains an invalid button or CBF timestamp.";
            return false;
        }
        converted.push_back({
            static_cast<std::uint64_t>(input.tick),
            input.fraction,
            static_cast<int>(input.button),
            input.p2,
            input.down
        });
    }

    std::stable_sort(converted.begin(), converted.end(),
        [](subbot::MacroEvent const& a, subbot::MacroEvent const& b) {
            return a.tick < b.tick ||
                (a.tick == b.tick && a.fraction < b.fraction);
        });

    auto& runtime = subbot::state();
    runtime.macro = std::move(converted);
    runtime.recording = false;
    runtime.playing = false;
    runtime.playbackIndex = 0;
    runtime.playbackStartStep = runtime.timelineTick;
    if (error) error->clear();
    return true;
}

bool convertFromSubbot(xyz::Macro& target, std::string* error) {
    auto const& runtime = subbot::state();
    if (runtime.macro.empty()) {
        if (error) *error = "There are no recorded events to export.";
        return false;
    }
    if (runtime.macro.size() > subbot::kMaxMacroEvents) {
        if (error) *error = "Macro exceeds the configured event limit.";
        return false;
    }

    target = xyz::Macro{};
    target.tps = static_cast<std::uint32_t>(subbot::kBasePhysicsRate);
    target.ticks = 0;
    target.inputs.reserve(runtime.macro.size());

    for (auto const& event : runtime.macro) {
        if (event.tick > std::numeric_limits<std::uint32_t>::max() ||
            event.button < 1 || event.button > 3 ||
            !std::isfinite(event.fraction) ||
            event.fraction < 0.0 || event.fraction >= 1.0) {
            if (error) *error = "Macro contains a value outside the XYZ format range.";
            return false;
        }
        target.inputs.push_back({
            static_cast<std::uint32_t>(event.tick),
            static_cast<std::uint8_t>(event.button),
            event.down,
            event.player2,
            event.fraction
        });
        target.ticks = std::max(
            target.ticks,
            static_cast<std::uint32_t>(event.tick)
        );
    }
    if (error) error->clear();
    return true;
}

} // namespace

std::vector<std::string> listMacros() {
    return xyz::listMacros();
}

bool importNamed(std::string const& name, std::string* error) {
    xyz::Macro source;
    if (!xyz::loadMacro(source, name)) {
        if (error) *error = "Unable to read " + name + ".xyz from the xyzBot macro folder.";
        return false;
    }
    return convertIntoSubbot(source, error);
}

bool importFile(std::string const& path, std::string* error) {
    xyz::Macro source;
    if (!xyz::importMacro(source, std::filesystem::path(path))) {
        if (error) *error = xyz::importError();
        return false;
    }
    return convertIntoSubbot(source, error);
}

bool exportNamed(std::string const& name, std::string* savedName,
                 std::string* error) {
    xyz::Macro target;
    if (!convertFromSubbot(target, error)) return false;
    const auto uniqueName = xyz::uniqueMacroName(name.empty() ? "Subbot1 CBF" : name);
    if (!xyz::saveMacro(target, uniqueName)) {
        if (error) *error = "Unable to write the .xyz macro file.";
        return false;
    }
    if (savedName) *savedName = uniqueName;
    if (error) error->clear();
    return true;
}

} // namespace subbot::xyzbot
