#include "Design/play.hpp"
#include "Sim/combat.hpp"
#include "Tests/require.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace model;

namespace {
const std::array<std::string_view, 5> holds = {"thrust", "reverse", "roll_left", "roll_right",
                                               "fire"};
const std::array<std::string_view, 6> presses = {"next_target", "jump",      "pause",
                                                 "menu_up",     "menu_down", "menu_confirm"};

ControlScheme base_scheme() {
    ControlScheme result{};
    result.steering.right = FlightAxis::YAW;
    result.steering.up = FlightAxis::PITCH;
    result.steering.neutral_vh = 1.f / 90;
    result.steering.full_vh = 2.f / 9;
    constexpr std::array<PhysicalKey, 7> keys = {
        PhysicalKey::KEY_W, PhysicalKey::KEY_S, PhysicalKey::KEY_Q, PhysicalKey::KEY_E,
        PhysicalKey::TAB,   PhysicalKey::KEY_J, PhysicalKey::ESCAPE};
    std::size_t index = 0;
    auto add = [&](std::string_view id, ActionKind kind) {
        ControlAction action{};
        action.id.value = id;
        action.kind = kind;
        Binding binding{};
        if (id == "fire") {
            binding.device = InputDevice::MOUSE;
            binding.button = MouseButton::LEFT;
        } else {
            binding.device = InputDevice::KEYBOARD;
            binding.key = keys.at(index++);
        }
        action.bindings.push_back(binding);
        result.actions.push_back(std::move(action));
    };
    for (const auto id : holds)
        add(id, ActionKind::HOLD);
    for (std::size_t i = 0; i < 3; ++i)
        add(presses[i], ActionKind::PRESS);
    ControlAction aim{};
    aim.id.value = "steer_aim";
    aim.kind = ActionKind::POINT;
    Binding motion{};
    motion.device = InputDevice::MOUSE;
    motion.relative_vh_per_unit = 1.f / 720;
    aim.bindings.push_back(motion);
    result.actions.push_back(aim);
    for (std::size_t i = 3; i < presses.size(); ++i) {
        ControlAction menu{};
        menu.id.value = presses[i];
        menu.kind = ActionKind::PRESS;
        result.actions.push_back(menu);
    }
    // The trigger and stick rows have no button.
    using B = PadButton;
    const std::array<B, 12> buttons = {B{},
                                       B{},
                                       B::LEFT_BUMPER,
                                       B::RIGHT_BUMPER,
                                       B::LEFT_STICK_CLICK,
                                       B::DPAD_RIGHT,
                                       B::DPAD_UP,
                                       B::MENU,
                                       B{},
                                       B::DPAD_UP,
                                       B::DPAD_DOWN,
                                       B::FACE_A};
    for (std::size_t i = 0; i < result.actions.size(); ++i) {
        Binding b{};
        b.device = InputDevice::XBOX;
        if (i < 2) {
            b.trigger = Trigger{};
            b.trigger->axis = i == 0 ? TriggerAxis::RIGHT : TriggerAxis::LEFT;
            b.trigger->threshold = 0.05f;
        } else if (i == 8) {
            b.stick = AimStick{};
            b.stick->axes = AimStickAxes::RIGHT;
            b.stick->dead_zone = 0.15f;
            b.stick->full_at = 0.75f;
        } else
            b.pad_button = buttons[i];
        result.actions[i].bindings.push_back(b);
    }
    return result;
}

ControlScheme scheme() {
    auto result = base_scheme();
    result.strafe_dead_zone = 0.15f;
    using D = StrafeStickDirection;
    for (const auto &[direction, key] : {std::pair{D::LEFT, PhysicalKey::KEY_A},
                                         {D::RIGHT, PhysicalKey::KEY_D},
                                         {D::UP, PhysicalKey::SPACE},
                                         {D::DOWN, PhysicalKey::CTRL}}) {
        ControlAction row{};
        row.id.value = std::string("strafe_") + to_string(direction);
        row.kind = ActionKind::HOLD;
        Binding keyboard{}, pad{};
        keyboard.device = InputDevice::KEYBOARD;
        keyboard.key = key;
        pad.device = InputDevice::XBOX;
        pad.left_stick = direction;
        row.bindings = {keyboard, pad};
        result.actions.push_back(row);
    }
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
    for (const auto *id : {"pause", "steer_aim"}) {
        auto edited = valid;
        edited.actions.erase(std::remove_if(edited.actions.begin(), edited.actions.end(),
                                            [&](const auto &row) { return row.id.value == id; }),
                             edited.actions.end());
        rejects(edited, id);
    }
    for (std::size_t i = 0; i < valid.actions.size(); ++i) {
        auto edited = valid;
        edited.actions[i].bindings.pop_back();
        rejects(edited, edited.actions[i].id.value);
        edited = valid;
        edited.actions[i].kind =
            edited.actions[i].id.value == "steer_aim" ? ActionKind::HOLD : ActionKind::POINT;
        rejects(edited, "wrong kind");
    }
    auto edited = valid;
    edited.actions[0].bindings.erase(edited.actions[0].bindings.begin());
    rejects(edited, "incomplete layout");
    edited = valid;
    edited.actions[1].bindings[0] = edited.actions[0].bindings[0];
    rejects(edited, "duplicate binding");
    edited = valid;
    edited.actions[1].bindings.back() = edited.actions[0].bindings.back();
    rejects(edited, "duplicate binding");
    edited = valid;
    edited.actions[5].bindings.back() = edited.actions[0].bindings.back();
    rejects(edited, "forbids trigger");
    edited = valid;
    edited.actions[11].bindings.back().pad_button = PadButton::MENU;
    rejects(edited, "duplicate binding");
    edited = valid;
    edited.actions[0].bindings.back() = edited.actions.back().bindings.back();
    rejects(edited, "left_stick");
    edited = valid;
    edited.strafe_dead_zone = 1;
    rejects(edited, "strafe_dead_zone");
    edited = valid;
    edited.actions[0].kind = ActionKind::PRESS;
    rejects(edited, "thrust");
    edited = valid;
    edited.actions[0].bindings.clear();
    rejects(edited, "thrust");
    edited = valid;
    for (auto &row : edited.actions)
        if (row.id.value == "steer_aim")
            row.bindings = action(valid, "thrust")->bindings;
    rejects(edited, "steer_aim");
    edited = valid;
    edited.actions.front().bindings = action(valid, "steer_aim")->bindings;
    rejects(edited, "thrust");
    edited = valid;
    for (auto &row : edited.actions)
        if (row.id.value == "steer_aim")
            row.bindings.front().relative_vh_per_unit = 0;
    rejects(edited, "steer_aim");
}
void controller_calibration() {
    auto edited = scheme();
    auto &trigger = edited.actions.at(0).bindings.back().trigger.value();
    trigger.threshold = 1;
    rejects(edited, "trigger threshold");

    auto &stick = edited.actions.at(8).bindings.back().stick.value();
    trigger.threshold = 0;
    edited.strafe_dead_zone = 0;
    stick.dead_zone = 0;
    validate_controls(edited);

    stick.dead_zone = stick.full_at;
    rejects(edited, "stick calibration");
    stick.full_at = 1;
    rejects(edited, "stick calibration");
}
void steering() {
    auto edited = scheme();
    edited.steering.neutral_vh = 0;
    validate_controls(edited);
    edited = scheme();
    edited.steering.full_vh = 128.f / 720;
    validate_controls(edited);
    edited = scheme();
    edited.steering.neutral_vh = std::numeric_limits<float>::quiet_NaN();
    rejects(edited, "steering.neutral_vh");
    edited = scheme();
    edited.steering.full_vh = std::numeric_limits<float>::infinity();
    rejects(edited, "steering.full_vh");
}
} // namespace

int main() {
    cooldowns();
    controls();
    controller_calibration();
    steering();
    text_templates();
    std::cout << "unit: playable validation and templates passed\n";
}
