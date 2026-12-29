#pragma once
#include "Sim/session.hpp"
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <optional>
#include <set>

namespace game {
// The Godot key on the physical position a spec key names.
godot::Key key(model::PhysicalKey key);
// Adds one InputMap action per spec action and returns resolved action prompts. Throws without
// touching InputMap if an action exists.
sim::Labels bind_inputs(const model::ControlScheme &controls);
// Removes the actions bind_inputs added; InputMap outlives the scene.
void unbind_inputs(const model::ControlScheme &controls);
// The hold actions down now, as the session's pilot input.
sim::Intent held(const model::ControlScheme &controls);
// Presses each press action the event presses; releases and echoes press nothing. Returns
// whether it pressed any.
bool dispatch(const godot::Ref<godot::InputEvent> &event, sim::Session &session);

// Device-sensitive flight state, fed only by the scene's unhandled-input boundary.
class FlightInput {
  public:
    void capture(bool flight);
    bool event(const godot::Ref<godot::InputEvent> &event, sim::Session &session,
               godot::Vector2 viewport, godot::Vector2 inset);
    void resize(sim::Session &session, godot::Vector2 viewport, godot::Vector2 inset);
    sim::Intent sample(const model::ControlScheme &controls) const;

  private:
    std::optional<bool> saved_accumulation;
    std::set<godot::Key> fire_keys;
    std::set<godot::MouseButton> fire_buttons;
    void fire_input(const godot::Ref<godot::InputEvent> &event);
};
} // namespace game
