#include "Design/play.hpp"
#include "Sim/combat.hpp"
#include "Tests/require.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace model;

namespace {
const std::array<std::string_view, 5> holds = {"thrust", "reverse", "roll_left", "roll_right",
                                               "fire"};
const std::array<std::string_view, 3> presses = {"next_target", "jump", "pause"};

ControlScheme scheme() {
    ControlScheme result{};
    result.persistent_mouse = {FlightAxis::YAW, FlightAxis::PITCH, 8, 160};
    auto add = [&](std::string_view id, ActionKind kind, PhysicalKey key) {
        ControlAction action{};
        action.id.value = id;
        action.kind = kind;
        action.bindings.push_back(Binding{InputDevice::KEYBOARD, key, std::nullopt});
        if (id == "fire")
            action.bindings.push_back(Binding{InputDevice::MOUSE, std::nullopt, MouseButton::LEFT});
        result.actions.push_back(std::move(action));
    };
    constexpr std::array<PhysicalKey, 8> keys = {
        PhysicalKey::KEY_W, PhysicalKey::KEY_S, PhysicalKey::KEY_Q, PhysicalKey::KEY_E,
        PhysicalKey::SPACE, PhysicalKey::TAB,   PhysicalKey::KEY_J, PhysicalKey::ESCAPE};
    std::size_t index = 0;
    for (const auto id : holds)
        add(id, ActionKind::HOLD, keys[index++]);
    for (const auto id : presses)
        add(id, ActionKind::PRESS, keys[index++]);
    return result;
}
void rejects(const ControlScheme &controls, std::string_view diagnostic) {
    try {
        validate_controls(controls);
    } catch (const std::invalid_argument &error) {
        require(std::string(error.what()).find(diagnostic) != std::string::npos,
                "wrong control diagnostic");
        return;
    }
    require(false, "invalid controls accepted");
}
void text_templates() {
    int resolved = 0;
    const auto rendered = render_text("literal {field} end", [&](std::string_view token) {
        require(token == "field", "template token");
        ++resolved;
        return std::string("value");
    });
    require(rendered == "literal value end" && resolved == 1, "single template resolution");
    for (const auto *invalid : {"{}", "{open", "close}", "{outer{inner}}"}) {
        try {
            (void)render_text(invalid, [](std::string_view) { return std::string{}; });
        } catch (const std::invalid_argument &) {
            continue;
        }
        require(false, "malformed template accepted");
    }
}
void cooldowns() {
    double left = 0;
    require(sim::ready(left, 2, true, 0.125), "first shot");
    require(!sim::ready(left, 2, false, 0.125), "release");
    require(!sim::ready(left, 2, true, 0.25), "not yet");
    require(sim::ready(left, 2, true, 0.125), "exact deadline");
    require(!sim::ready(left, 0, true, 1), "zero rate disabled");
    for (const double rate : {2.0, 5.0}) {
        double cooldown = 0;
        std::vector<int> ticks;
        for (int i = 0; i < 120; ++i)
            if (sim::ready(cooldown, static_cast<float>(rate), true, 1.0 / 60))
                ticks.push_back(i);
        const std::vector<int> expected =
            rate == 2 ? std::vector<int>{0, 30, 60, 90}
                      : std::vector<int>{0, 12, 24, 36, 48, 60, 72, 84, 96, 108};
        require(ticks == expected, "stable shot tick indices");
    }
    model::Amount hp{5};
    sim::damage(hp, model::Amount{12});
    require(hp.value == 0, "overkill clamps at zero");
}
void controls() {
    const auto valid = scheme();
    validate_controls(valid);
    auto edited = valid;
    edited.actions.pop_back();
    rejects(edited, "pause");
    edited = valid;
    edited.actions[0].kind = ActionKind::PRESS;
    rejects(edited, "thrust");
    edited = valid;
    edited.actions[0].bindings.clear();
    rejects(edited, "thrust");
}
void mouse_stick() {
    auto edited = scheme();
    edited.persistent_mouse.neutral_px = 0;
    validate_controls(edited);
    edited = scheme();
    edited.persistent_mouse.full_px = 128;
    validate_controls(edited);
    edited = scheme();
    edited.persistent_mouse.neutral_px = std::numeric_limits<float>::quiet_NaN();
    rejects(edited, "persistent_mouse.neutral_px");
    edited = scheme();
    edited.persistent_mouse.full_px = std::numeric_limits<float>::infinity();
    rejects(edited, "persistent_mouse.full_px");
}
} // namespace

int main() {
    cooldowns();
    controls();
    mouse_stick();
    text_templates();
    std::cout << "unit: playable validation and templates passed\n";
}
