#include "Game/input.hpp"
#include "Game/bindings.hpp"
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/input.hpp>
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
        if (action.kind != model::ActionKind::POINT && map->has_action(action_name(action)))
            throw std::invalid_argument("controls.json: input action '" + action.id.value +
                                        "' already exists");
    try {
        for (const auto &action : controls.actions) {
            if (action.kind == model::ActionKind::POINT)
                continue;
            map->add_action(action_name(action));
            for (const auto &binding : action.bindings)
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
        if (action.kind != model::ActionKind::POINT && map->has_action(action_name(action)))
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
        if (action.kind == model::ActionKind::PRESS &&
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
    fire_keys.clear();
    fire_buttons.clear();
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

bool FlightInput::event(const godot::Ref<godot::InputEvent> &event, sim::Session &s,
                        godot::Vector2 viewport, godot::Vector2 inset) {
    if (event.is_null() || s.quit)
        return false;
    const bool paused = s.paused;
    const godot::Ref<godot::InputEventMouseMotion> motion = event;
    if (motion.is_valid() && !paused) {
        if (!viewport.is_finite() || viewport.x <= 0 || viewport.y <= 0)
            return false;
        const auto *aim = action(s.spec().controls, "steer_aim");
        const auto gain = aim->bindings.front().relative_vh_per_unit.value();
        s.point(relative_sight(s.crosshair(), motion->get_screen_relative(), gain,
                               sight_limit(viewport, inset)));
        return true;
    }
    if (!paused)
        fire_input(event);
    if (!dispatch(event, s))
        return false;
    if (paused != s.paused)
        capture(!s.paused);
    return true;
}

void FlightInput::resize(sim::Session &s, godot::Vector2 viewport, godot::Vector2 inset) {
    if (viewport.is_finite() && viewport.x > 0 && viewport.y > 0)
        s.fit(sight_limit(viewport, inset));
}

sim::Intent FlightInput::sample(const model::ControlScheme &controls) const {
    auto input = held(controls);
    input.fire = input.fire && (!fire_keys.empty() || !fire_buttons.empty());
    return input;
}
} // namespace game
