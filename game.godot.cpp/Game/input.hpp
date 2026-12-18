#pragma once
#include "Sim/session.hpp"
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/ref.hpp>

namespace game {
// The Godot key on the physical position a spec key names.
godot::Key key(model::PhysicalKey key);
// Adds one InputMap action per spec action with an event per binding, and returns how the
// player's keyboard layout prints each key. Throws without touching InputMap if an action exists.
sim::Labels bind_inputs(const model::ControlScheme &controls);
// Removes the actions bind_inputs added; InputMap outlives the scene.
void unbind_inputs(const model::ControlScheme &controls);
// The hold actions down now, as the session's pilot input.
sim::Intent held(const model::ControlScheme &controls);
// Presses each press action the event presses; releases and echoes press nothing. Returns
// whether it pressed any.
bool dispatch(const godot::Ref<godot::InputEvent> &event, sim::Session &session);
} // namespace game
