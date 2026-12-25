#pragma once
#include "Sim/session.hpp"
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace game {
class Overlay;
// The Godot key on the physical position a spec key names.
godot::Key key(model::PhysicalKey key);
// Registers desktop flight actions and returns their resolved prompts. Throws without
// touching InputMap if an action exists.
sim::Labels bind_inputs(const model::ControlScheme &controls);
// Removes the actions bind_inputs added; InputMap outlives the scene.
void unbind_inputs(const model::ControlScheme &controls);
// Presses each desktop press action the event presses; releases and echoes press nothing. Returns
// whether it pressed any.
bool dispatch(const godot::Ref<godot::InputEvent> &event, sim::Session &session);

// Device-sensitive flight and paused-menu state at the scene input boundaries.
class FlightInput {
  public:
    void capture(bool flight);
    bool event(const godot::Ref<godot::InputEvent> &event, sim::Session &session,
               godot::Vector2 viewport, godot::Vector2 inset);
    bool menu_event(const godot::Ref<godot::InputEvent> &event, sim::Session &session,
                    Overlay &overlay);
    void disconnected(int device, sim::Session &session);
    void resize(sim::Session &session, godot::Vector2 viewport, godot::Vector2 inset);
    sim::Intent sample(const model::ControlScheme &controls) const;

  private:
    std::optional<bool> saved_accumulation;
    std::set<std::string> armed_strafes;
    std::set<godot::Key> fire_keys;
    std::set<godot::MouseButton> fire_buttons;
    struct PadState {
        std::map<godot::JoyAxis, float> axes;
        std::set<godot::JoyButton> buttons, flight_buttons;
        godot::Vector2 strafe{};
        bool strafe_blocked = false;
        bool stick_active = false, aim_blocked = false;
    };
    std::map<int, PadState> pads;
    std::optional<int> aim_pad, prompt_pad;
    std::optional<std::pair<int, godot::JoyButton>> menu_confirm;
    void select(std::optional<int> device, sim::Session &session);
    bool mouse_motion(const godot::Ref<godot::InputEvent> &event, sim::Session &session,
                      godot::Vector2 viewport, godot::Vector2 inset);
    bool pad_motion(const godot::Ref<godot::InputEvent> &event, sim::Session &session,
                    godot::Vector2 viewport, godot::Vector2 inset);
    bool pad_button(const godot::Ref<godot::InputEvent> &event, sim::Session &session);
    void stick_point(sim::Session &session, godot::Vector2 viewport, godot::Vector2 inset);
    bool strafe_motion(int device, sim::Session &session, float threshold);
    sim::Intent held(const model::ControlScheme &controls) const;
    float pad_strength(const model::ControlAction &action) const;
    void fire_input(const godot::Ref<godot::InputEvent> &event);
};
} // namespace game
