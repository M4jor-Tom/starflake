#include "Design/play.hpp"
#include "Tests/require.hpp"
#include <array>
#include <iostream>
#include <string>
#include <vector>

using namespace model;

namespace {
const std::array<std::string_view, 9> holds = {"thrust",    "reverse",    "yaw_left",
                                               "yaw_right", "pitch_up",   "pitch_down",
                                               "roll_left", "roll_right", "fire"};
const std::array<std::string_view, 3> presses = {"next_target", "jump", "pause"};

ControlScheme scheme() {
    ControlScheme result{};
    auto add = [&](std::string_view id, ActionKind kind, PhysicalKey key) {
        ControlAction action{};
        action.id.value = id;
        action.kind = kind;
        action.bindings.push_back(Binding{InputDevice::KEYBOARD, key, std::nullopt});
        if (id == "fire")
            action.bindings.push_back(Binding{InputDevice::MOUSE, std::nullopt, MouseButton::LEFT});
        result.actions.push_back(std::move(action));
    };
    constexpr std::array<PhysicalKey, 12> keys = {
        PhysicalKey::KEY_W,    PhysicalKey::KEY_S,      PhysicalKey::KEY_A, PhysicalKey::KEY_D,
        PhysicalKey::ARROW_UP, PhysicalKey::ARROW_DOWN, PhysicalKey::KEY_Q, PhysicalKey::KEY_E,
        PhysicalKey::SPACE,    PhysicalKey::TAB,        PhysicalKey::KEY_J, PhysicalKey::ESCAPE};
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
} // namespace

int main() {
    controls();
    text_templates();
    std::cout << "unit: playable validation and templates passed\n";
}
