#include "Game/input.hpp"
#include "Game/bindings.hpp"
#include "Game/overlay.hpp"
#include <algorithm>
#include <cmath>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_joypad_motion.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/os.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace game {
namespace {
bool desktop_action(const model::ControlAction &action) {
    return action.kind != model::ActionKind::POINT && action.id.value.rfind("menu_", 0) != 0;
}

godot::JoyButton pad_source(model::PadButton source) {
    switch (source) {
    case model::PadButton::LEFT_BUMPER:
        return godot::JOY_BUTTON_LEFT_SHOULDER;
    case model::PadButton::RIGHT_BUMPER:
        return godot::JOY_BUTTON_RIGHT_SHOULDER;
    // Godot 4.7.2 joypad_sdl.cpp preserves SDL indices. SDL_gamepad.h names
    // index 17 LEFT_PADDLE1 and 16 RIGHT_PADDLE1 (primary paddles, not face buttons).
    case model::PadButton::LEFT_PADDLE:
        return godot::JOY_BUTTON_PADDLE2;
    case model::PadButton::RIGHT_PADDLE:
        return godot::JOY_BUTTON_PADDLE1;
    case model::PadButton::DPAD_RIGHT:
        return godot::JOY_BUTTON_DPAD_RIGHT;
    case model::PadButton::DPAD_UP:
        return godot::JOY_BUTTON_DPAD_UP;
    case model::PadButton::DPAD_DOWN:
        return godot::JOY_BUTTON_DPAD_DOWN;
    case model::PadButton::MENU:
        return godot::JOY_BUTTON_START;
    }
    throw std::invalid_argument("controls.json: unknown pad button");
}

godot::JoyAxis trigger_axis(model::TriggerAxis axis) {
    return axis == model::TriggerAxis::LEFT ? godot::JOY_AXIS_TRIGGER_LEFT
                                            : godot::JOY_AXIS_TRIGGER_RIGHT;
}

float axis_value(const std::map<godot::JoyAxis, float> &axes, godot::JoyAxis axis) {
    const auto found = axes.find(axis);
    return found == axes.end() ? 0.f : found->second;
}

const model::AimStick &aim_stick(const model::ControlScheme &controls) {
    const auto &bindings = action(controls, "steer_aim")->bindings;
    return *std::find_if(bindings.begin(), bindings.end(), [](const auto &b) {
                return bool(b.stick);
            })->stick;
}

std::optional<float> axis_threshold(const model::ControlScheme &controls, godot::JoyAxis axis) {
    for (const auto &row : controls.actions)
        for (const auto &binding : row.bindings) {
            if (binding.stick &&
                (axis == godot::JOY_AXIS_RIGHT_X || axis == godot::JOY_AXIS_RIGHT_Y))
                return binding.stick->dead_zone;
            if (binding.trigger && axis == trigger_axis(binding.trigger->axis))
                return binding.trigger->threshold;
        }
    return std::nullopt;
}

const model::ControlAction *button_action(const model::ControlScheme &controls,
                                          godot::JoyButton source, bool menu = false) {
    for (const auto &row : controls.actions) {
        if ((row.id.value.rfind("menu_", 0) == 0) != menu && row.id.value != "pause")
            continue;
        const auto bound =
            std::any_of(row.bindings.begin(), row.bindings.end(), [&](const auto &b) {
                return b.pad_button && source == pad_source(*b.pad_button);
            });
        if (bound)
            return &row;
    }
    return nullptr;
}

godot::StringName action_name(const model::ControlAction &action) {
    return {action.id.value.c_str()};
}

godot::Ref<godot::InputEvent> configured(const model::Binding &binding) {
    if (binding.key) {
        godot::Ref<godot::InputEventKey> event;
        event.instantiate();
        event->set_physical_keycode(key(*binding.key));
        return event;
    }
    if (binding.button) {
        godot::Ref<godot::InputEventMouseButton> event;
        event.instantiate();
        switch (*binding.button) {
        case model::MouseButton::LEFT:
            event->set_button_index(godot::MOUSE_BUTTON_LEFT);
            return event;
        }
    }
    throw std::invalid_argument("controls.json: a binding without a Godot key or button");
}

// The headless display server knows no layout; resolve the same fallback at this boundary.
sim::Labels labels(const model::ControlScheme &controls) {
    KeyLabels out;
    auto *display = godot::DisplayServer::get_singleton();
    if (display->get_name() == "headless")
        return binding_labels(controls, out);
    for (const auto &action : controls.actions)
        for (const auto &binding : action.bindings)
            if (binding.key) {
                const auto label = display->keyboard_get_label_from_physical(key(*binding.key));
                out[*binding.key] =
                    godot::OS::get_singleton()->get_keycode_string(label).utf8().get_data();
            }
    return binding_labels(controls, out);
}
} // namespace

godot::Key key(model::PhysicalKey physical) {
    using P = model::PhysicalKey;
    switch (physical) {
    case P::KEY_W:
        return godot::KEY_W;
    case P::KEY_S:
        return godot::KEY_S;
    case P::KEY_Q:
        return godot::KEY_Q;
    case P::KEY_E:
        return godot::KEY_E;
    case P::KEY_J:
        return godot::KEY_J;
    case P::SPACE:
        return godot::KEY_SPACE;
    case P::TAB:
        return godot::KEY_TAB;
    case P::ESCAPE:
        return godot::KEY_ESCAPE;
    }
    throw std::invalid_argument(std::string("controls.json: no Godot key for '") +
                                model::to_string(physical) + "'");
}

sim::Labels bind_inputs(const model::ControlScheme &controls) {
    auto *map = godot::InputMap::get_singleton();
    for (const auto &action : controls.actions)
        if (desktop_action(action) && map->has_action(action_name(action)))
            throw std::invalid_argument("controls.json: input action '" + action.id.value +
                                        "' already exists");
    try {
        for (const auto &action : controls.actions) {
            if (!desktop_action(action))
                continue;
            map->add_action(action_name(action));
            for (const auto &binding : action.bindings)
                if (binding.device != model::InputDevice::XBOX)
                    map->action_add_event(action_name(action), configured(binding));
        }
        return labels(controls);
    } catch (...) {
        unbind_inputs(controls);
        throw;
    }
}

void unbind_inputs(const model::ControlScheme &controls) {
    auto *map = godot::InputMap::get_singleton();
    for (const auto &action : controls.actions)
        if (desktop_action(action) && map->has_action(action_name(action)))
            map->erase_action(action_name(action));
}

sim::Intent held(const model::ControlScheme &controls) {
    auto *input = godot::Input::get_singleton();
    std::vector<std::string_view> down;
    for (const auto &action : controls.actions)
        if (action.kind == model::ActionKind::HOLD && input->is_action_pressed(action_name(action)))
            down.push_back(action.id.value);
    return sim::held_intent(down);
}

bool dispatch(const godot::Ref<godot::InputEvent> &event, sim::Session &session) {
    if (event.is_null())
        return false;
    bool pressed = false;
    for (const auto &action : session.spec().controls.actions)
        if (desktop_action(action) && action.kind == model::ActionKind::PRESS &&
            event->is_action_pressed(action_name(action))) {
            session.press(action.id.value);
            pressed = true;
        }
    return pressed;
}

void FlightInput::capture(bool flight) {
    auto *input = godot::Input::get_singleton();
    if (flight && !saved_accumulation) {
        saved_accumulation = input->is_using_accumulated_input();
        input->set_use_accumulated_input(false); // clamp each motion before the next arrives
    } else if (!flight && saved_accumulation) {
        input->set_use_accumulated_input(*saved_accumulation);
        saved_accumulation.reset();
    }
    input->set_mouse_mode(flight ? godot::Input::MOUSE_MODE_CAPTURED
                                 : godot::Input::MOUSE_MODE_VISIBLE);
    menu_confirm.reset();
    fire_keys.clear();
    fire_buttons.clear();
    for (auto &[device, pad] : pads) {
        pad.flight_buttons.clear();
        pad.aim_blocked = pad.stick_active;
    }
    aim_pad.reset();
}

void FlightInput::fire_input(const godot::Ref<godot::InputEvent> &event) {
    const bool pressed = event->is_action_pressed("fire");
    if (!pressed && !event->is_action_released("fire"))
        return;
    const godot::Ref<godot::InputEventKey> key = event;
    if (key.is_valid()) {
        if (pressed)
            fire_keys.insert(key->get_physical_keycode());
        else
            fire_keys.erase(key->get_physical_keycode());
    } else if (const godot::Ref<godot::InputEventMouseButton> button = event; button.is_valid()) {
        if (pressed)
            fire_buttons.insert(button->get_button_index());
        else
            fire_buttons.erase(button->get_button_index());
    }
}

void FlightInput::select(std::optional<int> device, sim::Session &s) {
    const bool changed = bool(device) != bool(prompt_pad);
    prompt_pad = device;
    if (changed)
        s.set_labels(device ? pad_labels(s.spec().controls) : labels(s.spec().controls));
}

void FlightInput::stick_point(sim::Session &s, godot::Vector2 viewport, godot::Vector2 inset) {
    if (!aim_pad || !viewport.is_finite() || viewport.x <= 0 || viewport.y <= 0)
        return;
    const auto &axes = pads.at(*aim_pad).axes;
    const godot::Vector2 raw{axis_value(axes, godot::JOY_AXIS_RIGHT_X),
                             axis_value(axes, godot::JOY_AXIS_RIGHT_Y)};
    s.point(stick_sight(raw, aim_stick(s.spec().controls), s.spec().controls.steering.full_vh,
                        sight_limit(viewport, inset)));
}

bool FlightInput::pad_motion(const godot::Ref<godot::InputEvent> &event, sim::Session &s,
                             godot::Vector2 viewport, godot::Vector2 inset) {
    const godot::Ref<godot::InputEventJoypadMotion> motion = event;
    const auto axis = motion->get_axis();
    const auto value = motion->get_axis_value();
    if (!std::isfinite(value))
        return false;
    const auto threshold = axis_threshold(s.spec().controls, axis);
    if (!threshold)
        return false;
    const bool stick = axis == godot::JOY_AXIS_RIGHT_X || axis == godot::JOY_AXIS_RIGHT_Y;
    auto &pad = pads[event->get_device()];
    if (axis_value(pad.axes, axis) == value)
        return false;
    pad.axes[axis] = value;
    const godot::Vector2 raw{axis_value(pad.axes, godot::JOY_AXIS_RIGHT_X),
                             axis_value(pad.axes, godot::JOY_AXIS_RIGHT_Y)};
    const bool deliberate =
        stick ? std::hypot(double(raw.x), double(raw.y)) > *threshold : value > *threshold;
    if (stick)
        pad.stick_active = deliberate;
    if (s.paused)
        return false;
    if (stick && pad.aim_blocked) {
        pad.aim_blocked = deliberate; // neutral rearms without stealing a later mouse sight
        return false;
    }
    if (deliberate)
        select(event->get_device(), s);
    if (stick && (deliberate || aim_pad == event->get_device())) {
        aim_pad = event->get_device();
        stick_point(s, viewport, inset);
        if (!deliberate)
            aim_pad.reset(); // the owner's neutral return centres exactly once
        return true;
    }
    return deliberate;
}

bool FlightInput::pad_button(const godot::Ref<godot::InputEvent> &event, sim::Session &s) {
    const godot::Ref<godot::InputEventJoypadButton> button = event;
    const auto source = button->get_button_index();
    auto &pad = pads[event->get_device()];
    if (!button->is_pressed()) {
        pad.buttons.erase(source);
        pad.flight_buttons.erase(source);
        return false;
    }
    if (!pad.buttons.insert(source).second)
        return false;
    const auto *row = button_action(s.spec().controls, source);
    if (!row)
        return false;
    if (s.paused && row->id.value != "pause")
        return false;
    select(event->get_device(), s);
    if (row->kind == model::ActionKind::HOLD)
        pad.flight_buttons.insert(source);
    if (row->kind == model::ActionKind::PRESS)
        s.press(row->id.value);
    return true;
}

bool FlightInput::menu_event(const godot::Ref<godot::InputEvent> &event, sim::Session &s,
                             Overlay &overlay) {
    if (event.is_null() || !s.paused || s.quit)
        return false;
    if (const godot::Ref<godot::InputEventJoypadMotion> motion = event; motion.is_valid()) {
        pad_motion(event, s, {}, {}); // observe without pointing, including held aim at Resume
        return true;
    }
    const godot::Ref<godot::InputEventJoypadButton> button = event;
    if (button.is_null())
        return false;
    const auto source = button->get_button_index();
    auto &pad = pads[event->get_device()];
    const auto press = std::make_pair(event->get_device(), source);
    if (!button->is_pressed()) {
        pad.buttons.erase(source);
        pad.flight_buttons.erase(source);
        if (menu_confirm == press) {
            menu_confirm.reset(); // the existing signal handler may close the menu synchronously
            overlay.confirm_focus();
        }
        return true;
    }
    if (!pad.buttons.insert(source).second)
        return true;
    const auto *row = button_action(s.spec().controls, source, true);
    if (!row)
        return true;
    select(event->get_device(), s);
    if (row->id.value == "pause")
        s.press("pause");
    else if (row->id.value == "menu_confirm")
        menu_confirm = press;
    else {
        menu_confirm.reset();
        overlay.move_focus(row->id.value == "menu_down" ? 1 : -1);
    }
    return true; // never deliver this event to flight, even if a callback resumed
}

void FlightInput::disconnected(int device, sim::Session &s) {
    pads.erase(device);
    if (menu_confirm && menu_confirm->first == device)
        menu_confirm.reset();
    if (aim_pad == device) {
        aim_pad.reset();
        s.point({});
    }
    if (prompt_pad == device)
        select(std::nullopt, s);
}

bool FlightInput::mouse_motion(const godot::Ref<godot::InputEvent> &event, sim::Session &s,
                               godot::Vector2 viewport, godot::Vector2 inset) {
    const godot::Ref<godot::InputEventMouseMotion> motion = event;
    if (!viewport.is_finite() || viewport.x <= 0 || viewport.y <= 0)
        return false;
    const auto *aim = action(s.spec().controls, "steer_aim");
    const auto delta = motion->get_screen_relative();
    if (!delta.is_finite() || delta == godot::Vector2{})
        return false;
    const auto binding = std::find_if(aim->bindings.begin(), aim->bindings.end(),
                                      [](const auto &b) { return bool(b.relative_vh_per_unit); });
    const auto gain = *binding->relative_vh_per_unit;
    aim_pad.reset();
    select(std::nullopt, s);
    s.point(relative_sight(s.crosshair(), motion->get_screen_relative(), gain,
                           sight_limit(viewport, inset)));
    return true;
}

bool FlightInput::event(const godot::Ref<godot::InputEvent> &event, sim::Session &s,
                        godot::Vector2 viewport, godot::Vector2 inset) {
    if (event.is_null() || s.quit)
        return false;
    if (const godot::Ref<godot::InputEventJoypadMotion> pad = event; pad.is_valid())
        return pad_motion(event, s, viewport, inset);
    if (const godot::Ref<godot::InputEventJoypadButton> pad = event; pad.is_valid())
        return pad_button(event, s);
    const bool paused = s.paused;
    const godot::Ref<godot::InputEventMouseMotion> motion = event;
    if (motion.is_valid() && !paused)
        return mouse_motion(event, s, viewport, inset);
    bool selected = false;
    for (const auto &row : s.spec().controls.actions)
        if (desktop_action(row) && event->is_action_pressed(action_name(row))) {
            select(std::nullopt, s);
            selected = true;
        }
    if (!paused)
        fire_input(event);
    if (!dispatch(event, s))
        return selected;
    return true;
}

void FlightInput::resize(sim::Session &s, godot::Vector2 viewport, godot::Vector2 inset) {
    if (viewport.is_finite() && viewport.x > 0 && viewport.y > 0) {
        if (aim_pad && !s.paused)
            stick_point(s, viewport, inset);
        else
            s.fit(sight_limit(viewport, inset));
    }
}

float FlightInput::pad_strength(const model::ControlAction &row) const {
    float strength = 0;
    for (const auto &binding : row.bindings)
        for (const auto &[device, pad] : pads) {
            if (binding.trigger)
                strength = std::max(
                    strength,
                    trigger_strength(axis_value(pad.axes, trigger_axis(binding.trigger->axis)),
                                     binding.trigger->threshold));
            if (binding.pad_button && pad.flight_buttons.count(pad_source(*binding.pad_button)))
                strength = 1;
        }
    return strength;
}

sim::Intent FlightInput::sample(const model::ControlScheme &controls) const {
    auto input = held(controls);
    const float left = pad_strength(*action(controls, "thrust"));
    const float right = pad_strength(*action(controls, "reverse"));
    const float roll_left = pad_strength(*action(controls, "roll_left"));
    const float roll_right = pad_strength(*action(controls, "roll_right"));
    input.throttle = std::clamp(input.throttle + left - right, -1.f, 1.f);
    input.turn.z = std::clamp(input.turn.z + roll_left - roll_right, -1.f, 1.f);
    const bool desktop_fire = input.fire && (!fire_keys.empty() || !fire_buttons.empty());
    input.fire = desktop_fire || pad_strength(*action(controls, "fire")) > 0;
    return input;
}
} // namespace game
