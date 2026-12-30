#include "Game/bindings.hpp"
#include "Game/input.hpp"
#include "Tests/boot.hpp"
#include <cmath>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_joypad_motion.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <limits>
namespace game {
namespace boot_check {
constexpr int pad_device = 41, other_pad = 42;
enum PadMenuPhase {
    aim_for_menu = 1,
    open_pad_menu,
    resume_with_a,
    reject_held_input,
    rearm_pad = 70,
    resume_with_menu,
    unplug_in_menu,
    pad_quit
};

void pad_axis(godot::JoyAxis axis, float value, int device = pad_device) {
    godot::Ref<godot::InputEventJoypadMotion> event;
    event.instantiate();
    event->set_device(device);
    event->set_axis(axis);
    event->set_axis_value(value);
    deliver(event);
}

void pad_button(godot::JoyButton button, bool pressed, int device = pad_device) {
    godot::Ref<godot::InputEventJoypadButton> event;
    event.instantiate();
    event->set_device(device);
    event->set_button_index(button);
    event->set_pressed(pressed);
    deliver(event);
}

void pad_tap(godot::JoyButton source) {
    pad_button(source, true);
    pad_button(source, false);
}

void prompt(const Overlay &overlay, bool pad) {
    const auto text = overlay.readouts().at(model::HudAnchor::BOTTOM_CENTER)->get_text();
    check(text.contains(pad ? "LS left/LS right LS up/LS down strafe" : "A/D Space/Ctrl strafe") &&
              text.contains(pad ? "LS click or RS click fire" : "click fire") &&
              text.contains(pad ? "RT/LT thrust" : "W/S thrust") &&
              text.contains(pad ? "LB/RB roll" : "Q/E roll") &&
              text.contains(pad ? "Right stick steer/aim" : "Mouse steer/aim") &&
              text.contains(pad ? "D-pad up jump" : "J jump"),
          "displayed prompt text independently matches the active group");
}

void pad_aim(const sim::Session &s, const Overlay &overlay, const FlightInput &input) {
    prompt(overlay, false);
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0.1f);
    prompt(overlay, false);
    check(s.crosshair() == godot::Vector2{}, "drift does not take mouse aim");
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0.75f);
    check(s.crosshair().is_equal_approx({2.f / 9, 0}), "physical stick reaches full steering");
    prompt(overlay, true);
    auto spin = s;
    spin.pilot().position = {};
    spin.pilot().velocity = {};
    const auto heading = sim::rotation(spin.pilot());
    spin.step(0.1, input.sample(s.spec().controls));
    check(!sim::rotation(spin.pilot()).is_equal_approx(heading) &&
              sim::vec(spin.pilot().position) == sim::V{} &&
              sim::velocity(spin.pilot()) == sim::V{},
          "right stick spins in place without translation");
    pad_axis(godot::JOY_AXIS_RIGHT_Y, -0.5f);
    check(s.crosshair().x > 0 && s.crosshair().y < 0, "changed axes form one signed vector");
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0);
    pad_axis(godot::JOY_AXIS_RIGHT_Y, 0);
    check(s.crosshair() == godot::Vector2{}, "owning stick release centres");
    move_mouse({40, 0});
    const auto mouse = s.crosshair();
    prompt(overlay, false);
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0.1f);
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0);
    pad_axis(godot::JOY_AXIS_RIGHT_Y, 0, other_pad);
    pad_axis(godot::JOY_AXIS_LEFT_X, 0.15f);
    check(input.sample(s.spec().controls).strafe == godot::Vector2{}, "left stick drift ignored");
    pad_axis(godot::JOY_AXIS_LEFT_X, 0);
    pad_axis(godot::JOY_AXIS_RIGHT_X, std::numeric_limits<float>::quiet_NaN());
    check(s.crosshair() == mouse, "idle, unknown and nonfinite pad axes preserve mouse aim");
    prompt(overlay, false);
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0.45f);
    const auto pad = s.crosshair();
    move_mouse({0, 0});
    prompt(overlay, true);
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0, other_pad);
    check(s.crosshair() == pad, "another pad neutral cannot erase the owning sight");
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0);
    move_mouse({1, 0});
    move_mouse(-s.crosshair() * 720);
}

void strafing(const sim::Session &s, const Overlay &overlay, const FlightInput &input) {
    const auto sample = [&] { return input.sample(s.spec().controls); };
    for (const auto &[id, direction] : {std::pair{"strafe_left", godot::Vector2{-1, 0}},
                                        {"strafe_right", {1, 0}},
                                        {"strafe_up", {0, 1}},
                                        {"strafe_down", {0, -1}}}) {
        send(s, id, false, true, false);
        check(sample().strafe == direction && !sample().fire, "keyboard strafe without Fire");
        send(s, id, false, false, false);
        check(sample().strafe == godot::Vector2{}, "released strafe key");
    }
    move_mouse({40, 0});
    const auto mouse = s.crosshair();
    pad_axis(godot::JOY_AXIS_LEFT_X, -0.575f);
    prompt(overlay, true);
    check(sample().strafe.is_equal_approx({-0.5f, 0}), "half left after radial dead zone");
    pad_axis(godot::JOY_AXIS_LEFT_X, 0.12f);
    pad_axis(godot::JOY_AXIS_LEFT_Y, -0.12f);
    const auto diagonal = sample();
    check(diagonal.strafe.x > 0 && diagonal.strafe.y == diagonal.strafe.x && !diagonal.fire &&
              diagonal.turn == sim::V{} && diagonal.throttle == 0 && s.crosshair() == mouse,
          "radial diagonal strafe keeps mouse sight and doesn't turn, thrust or fire");
    pad_axis(godot::JOY_AXIS_LEFT_X, 0);
    pad_axis(godot::JOY_AXIS_LEFT_Y, 1);
    check(sample().strafe == godot::Vector2(0, -1), "physical down strafes down");
    send(s, "strafe_up", false, true, false);
    check(sample().strafe == godot::Vector2{}, "opposite key and stick cancel");
    pad_axis(godot::JOY_AXIS_LEFT_Y, 0);
    check(sample().strafe.y == 1, "centred stick preserves key");
    send(s, "strafe_up", false, false, false);
    move_mouse(-s.crosshair() * 720);
    pad_axis(godot::JOY_AXIS_LEFT_X, 1);
    pad_button(godot::JOY_BUTTON_LEFT_STICK, true);
    check(sample().strafe.x == 1 && sample().fire, "stick movement and click are independent");
    pad_button(godot::JOY_BUTTON_LEFT_STICK, false);
    auto moving = s;
    moving.pilot().velocity.reset();
    moving.step(0.1, sample());
    check(sim::velocity(moving.pilot())
              .normalized()
              .is_equal_approx(sim::rotation(s.pilot()).xform({1, 0, 0})),
          "stick moves the ship right");
    pad_axis(godot::JOY_AXIS_LEFT_X, 0);
}

void pad_holds(const sim::Session &s, const Overlay &overlay, const FlightInput &input) {
    const auto sample = [&] { return input.sample(s.spec().controls); };
    pad_button(godot::JOY_BUTTON_LEFT_STICK, true);
    prompt(overlay, true);
    check(sample().fire, "left stick click fires through live adapter");
    pad_button(godot::JOY_BUTTON_RIGHT_STICK, true);
    pad_button(godot::JOY_BUTTON_LEFT_STICK, false);
    check(sample().fire, "right stick click survives left release");
    pad_button(godot::JOY_BUTTON_RIGHT_STICK, true, other_pad);
    pad_button(godot::JOY_BUTTON_RIGHT_STICK, false);
    check(sample().fire, "another device fire survives release");
    pad_button(godot::JOY_BUTTON_RIGHT_STICK, false, other_pad);
    check(!sample().fire, "all stick clicks released");
    pad_button(godot::JOY_BUTTON_LEFT_SHOULDER, true);
    check(sample().turn.z == 1, "LB rolls left");
    check(!sample().fire, "LB does not fire");
    pad_button(godot::JOY_BUTTON_RIGHT_SHOULDER, true);
    check(sample().turn.z == 0, "opposing bumpers cancel");
    pad_button(godot::JOY_BUTTON_LEFT_SHOULDER, false);
    check(sample().turn.z == -1, "RB rolls right");
    check(!sample().fire, "RB does not fire");
    pad_button(godot::JOY_BUTTON_RIGHT_SHOULDER, false);
    pad_axis(godot::JOY_AXIS_TRIGGER_RIGHT, 0.525f);
    check(std::abs(sample().throttle - 0.5f) < 1e-5f, "right trigger rescaled midpoint");
    pad_axis(godot::JOY_AXIS_TRIGGER_RIGHT, 1);
    check(sample().throttle == 1, "right trigger full thrust");
    pad_axis(godot::JOY_AXIS_TRIGGER_RIGHT, 0.525f);
    pad_axis(godot::JOY_AXIS_TRIGGER_LEFT, 0.525f);
    check(sample().throttle == 0, "equal triggers cancel");
    pad_axis(godot::JOY_AXIS_TRIGGER_RIGHT, 0);
    pad_axis(godot::JOY_AXIS_TRIGGER_LEFT, 1);
    check(sample().throttle == -1, "left trigger full reverse");
    auto moving = s;
    moving.point({});
    moving.pilot().orientation.reset();
    moving.pilot().velocity = sim::xyz({0, 0, -20});
    const auto nose = sim::nose(moving.pilot());
    check(sim::velocity(moving.pilot()).dot(nose) == 20, "reverse starts moving forward");
    bool reached_zero = false;
    for (int i = 0; i < 120; ++i) {
        moving.step(1.0 / 60, sample());
        reached_zero = reached_zero || std::abs(sim::velocity(moving.pilot()).dot(nose)) < 1e-5f;
    }
    check(reached_zero && sim::velocity(moving.pilot()).dot(nose) < 0,
          "held reverse slows a straight moving ship through zero into reverse");
    auto swapped = s.spec().controls;
    for (auto &row : swapped.actions)
        for (auto &binding : row.bindings)
            if (binding.trigger)
                binding.trigger->axis = binding.trigger->axis == model::TriggerAxis::LEFT
                                            ? model::TriggerAxis::RIGHT
                                            : model::TriggerAxis::LEFT;
    check(input.sample(swapped).throttle == 1, "authored trigger source, not hardcoded side");
    pad_axis(godot::JOY_AXIS_TRIGGER_LEFT, 0);
    prompt(overlay, true);
    move_mouse({1, 0});
    move_mouse(-s.crosshair() * 720);
    pad_axis(godot::JOY_AXIS_TRIGGER_RIGHT, 0.02f);
    pad_axis(godot::JOY_AXIS_TRIGGER_RIGHT, 0);
    prompt(overlay, false);
    check(sample().turn.z == 0 && sample().throttle == 0, "resting pad leaves no throttle");
}

void pad_sources(const sim::Session &s, const Overlay &overlay, const FlightInput &input) {
    const auto sample = [&] { return input.sample(s.spec().controls); };
    send(s, "thrust", false, true, false);
    pad_axis(godot::JOY_AXIS_TRIGGER_LEFT, 0.525f);
    check(std::abs(sample().throttle - 0.5f) < 1e-5f, "keyboard and analogue throttle combine");
    pad_axis(godot::JOY_AXIS_TRIGGER_LEFT, 1);
    check(sample().throttle == 0, "full reverse cancels keyboard thrust");
    pad_axis(godot::JOY_AXIS_TRIGGER_LEFT, 0);
    check(sample().throttle == 1, "resting controller never clears W");
    send(s, "thrust", false, false, false);
    send(s, "fire", true, true, false);
    pad_button(godot::JOY_BUTTON_LEFT_STICK, true);
    send(s, "fire", true, false, false);
    check(sample().fire, "pad survives desktop Fire release");
    prompt(overlay, true);
    send(s, "fire", true, true, false);
    pad_button(godot::JOY_BUTTON_LEFT_STICK, false);
    check(sample().fire, "desktop survives pad Fire release");
    prompt(overlay, false);
    send(s, "fire", true, false, false);
    const auto selected = s.selected;
    const auto routes = s.catalog().system(s.pilot().current_system).jump_targets.size();
    pad_button(godot::JOY_BUTTON_DPAD_RIGHT, true);
    const auto next = routes == 0 ? selected : (selected + 1) % routes;
    check(s.selected == next, "authored pad press dispatches once");
    pad_button(godot::JOY_BUTTON_DPAD_RIGHT, true);
    pad_button(godot::JOY_BUTTON_DPAD_RIGHT, false);
    check(s.selected == next, "pad repeats and release do not dispatch");
    pad_button(godot::JOY_BUTTON_A, true);
    check(s.selected == next && !s.paused && !sample().fire && sample().turn.z == 0,
          "A has no flight action");
    pad_button(godot::JOY_BUTTON_A, false);
    move_mouse({1, 0});
    move_mouse(-s.crosshair() * 720);
}

void pad_disconnect(const sim::Session &s, const Overlay &overlay, const FlightInput &input) {
    const auto sample = [&] { return input.sample(s.spec().controls); };
    auto *engine_input = godot::Input::get_singleton();
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0.75f);
    const auto sight = s.crosshair();
    pad_axis(godot::JOY_AXIS_TRIGGER_RIGHT, 0.525f, other_pad);
    pad_axis(godot::JOY_AXIS_LEFT_X, 1, other_pad);
    check(sample().strafe.x == 1 && s.crosshair() == sight, "strafing does not steal pad aim");
    engine_input->emit_signal("joy_connection_changed", other_pad, false);
    check(s.crosshair() == sight && sample().throttle == 0 && sample().strafe == godot::Vector2{},
          "prompt owner disconnect releases its trigger but preserves another pad aim");
    prompt(overlay, false);
    move_mouse({1, 0});
    const auto mouse = s.crosshair();
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0.75f); // unchanged raw value cannot retake aim
    check(s.crosshair() == mouse, "unchanged polled stick cannot steal mouse aim");
    prompt(overlay, false);
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0.8f);
    pad_button(godot::JOY_BUTTON_LEFT_STICK, true);
    pad_button(godot::JOY_BUTTON_RIGHT_STICK, true, other_pad);
    pad_axis(godot::JOY_AXIS_TRIGGER_LEFT, 1, other_pad);
    engine_input->emit_signal("joy_connection_changed", pad_device, false);
    check(s.crosshair() == godot::Vector2{} && sample().fire && sample().throttle == -1,
          "aim owner removal centres and preserves other device held sources");
    prompt(overlay, true);
    engine_input->emit_signal("joy_connection_changed", other_pad, false);
    check(!sample().fire && sample().throttle == 0, "hot unplug clears all removed sources");
    prompt(overlay, false);
    move_mouse({20, 0});
    const auto retained = s.crosshair();
    engine_input->emit_signal("joy_connection_changed", pad_device, true);
    engine_input->emit_signal("joy_connection_changed", 123, false);
    check(s.crosshair() == retained, "connection and unrelated removal preserve mouse aim");
    prompt(overlay, false);
    pad_axis(godot::JOY_AXIS_RIGHT_X, 0.8f);
    check(s.crosshair() != retained, "reused device ID starts with fresh axis cache");
    engine_input->emit_signal("joy_connection_changed", pad_device, false);
}

void pad_flight(const sim::Session &s, const Overlay &overlay, const FlightInput &input, int tick) {
    if (tick != 4)
        return;
    pad_aim(s, overlay, input);
    strafing(s, overlay, input);
    pad_holds(s, overlay, input);
    pad_sources(s, overlay, input);
    pad_disconnect(s, overlay, input);
}

} // namespace boot_check
using namespace boot_check;
void Boot::pad_resize(const sim::Session &s, const Overlay &overlay, const godot::Node3D &root) {
    switch (ticks_) {
    case 8:
        pad_viewport_ = root.get_viewport()->get_visible_rect().size;
        pad_axis(godot::JOY_AXIS_RIGHT_X, 0.875f);
        root.get_window()->set_size(pad_viewport_ * 0.75f);
        break;
    case 9: {
        const auto viewport = root.get_viewport()->get_visible_rect().size;
        check(viewport != pad_viewport_, "native viewport really resized");
        const float edge = (viewport.x * 0.5f - overlay.sight_inset().x) / viewport.y;
        // 87.5% physical travel lies halfway between full steering and the visible edge.
        const godot::Vector2 expected{(2.f / 9 + edge) * 0.5f, 0};
        check(s.crosshair().is_equal_approx(expected), "owning pad recomputes edge on resize");
        prompt(overlay, true);
        pad_axis(godot::JOY_AXIS_RIGHT_X, 0);
        root.get_window()->set_size(pad_viewport_);
        move_mouse({1, 0});
        move_mouse(-s.crosshair() * 720);
        break;
    }
    default:
        break;
    }
}

void Boot::pad_resume(const sim::Session &s, const View &view, const Overlay &overlay,
                      const FlightInput &input) {
    const auto sample = [&] { return input.sample(s.spec().controls); };
    const auto &root = *overlay.menu();
    switch (ticks_) {
    case aim_for_menu:
        pad_axis(godot::JOY_AXIS_RIGHT_X, 0.75f);
        pad_button(godot::JOY_BUTTON_RIGHT_STICK, true);
        pad_button(godot::JOY_BUTTON_LEFT_SHOULDER, true);
        check(sample().fire && sample().turn.z == 1 && s.crosshair().x > 0,
              "right stick click fires while aiming and rolling");
        break;
    case open_pad_menu:
        pad_tap(godot::JOY_BUTTON_START);
        check(s.paused && focus(root) == &button(overlay, "resume"),
              "Menu opens with Resume focus");
        frozen_ = freeze(s, view);
        pad_sight_ = s.crosshair();
        selected_ = s.selected;
        shots_ = fired_.size();
        break;
    case resume_with_a: {
        check(freeze(s, view) == frozen_, "pad menu freezes scene and timers");
        const auto message = s.message_id;
        pad_button(godot::JOY_BUTTON_DPAD_DOWN, true);
        pad_button(godot::JOY_BUTTON_DPAD_DOWN, true);
        check(focus(root) == &button(overlay, "quit"), "D-pad down traverses once to Quit");
        pad_button(godot::JOY_BUTTON_DPAD_DOWN, false);
        pad_button(godot::JOY_BUTTON_DPAD_UP, true);
        pad_button(godot::JOY_BUTTON_DPAD_UP, true);
        check(focus(root) == &button(overlay, "resume") && s.message_id == message &&
                  s.selected == selected_,
              "D-pad up focuses Resume without jump or route change");
        pad_axis(godot::JOY_AXIS_RIGHT_X, 0.9f);
        pad_axis(godot::JOY_AXIS_LEFT_Y, -1);
        send(s, "strafe_left", false, true, false);
        check(s.crosshair() == pad_sight_, "paused stick preserves sight");
        pad_tap(godot::JOY_BUTTON_RIGHT_SHOULDER);
        check(s.paused && chosen_.empty(), "RB cannot confirm");
        pad_button(godot::JOY_BUTTON_A, true);
        check(s.paused, "A confirm waits for release");
        pad_button(godot::JOY_BUTTON_A, false, other_pad);
        check(s.paused, "another device release cannot confirm");
        pad_button(godot::JOY_BUTTON_A, false);
        check(chosen_ == std::vector<std::string>{"resume"}, "A release calls Resume handler once");
        closed(s, overlay, root, "A");
        pad_button(godot::JOY_BUTTON_DPAD_UP, false);
        pad_button(godot::JOY_BUTTON_A, false);
        check(s.selected == selected_ && s.message_id == message && chosen_.size() == 1,
              "menu releases neither jump, change route nor confirm twice");
        check(s.crosshair() == godot::Vector2{} &&
                  s.camera.rotation.is_equal_approx(sim::rotation(s.pilot())),
              "Resume centres sight and clears camera lead");
        break;
    }
    case reject_held_input:
        pad_axis(godot::JOY_AXIS_RIGHT_X, 0.8f);
        pad_button(godot::JOY_BUTTON_RIGHT_STICK, true);
        pad_button(godot::JOY_BUTTON_LEFT_SHOULDER, true);
        pad_axis(godot::JOY_AXIS_LEFT_Y, -0.9f);
        send(s, "strafe_left", false, true, true);
        check(s.crosshair() == godot::Vector2{} && !sample().fire && sample().turn.z == 0 &&
                  sample().strafe == godot::Vector2{},
              "held aim, Fire, roll and strafe cannot leak after Resume");
        send(s, "strafe_left", false, false, false);
        pad_axis(godot::JOY_AXIS_LEFT_Y, 0);
        pad_axis(godot::JOY_AXIS_LEFT_Y, -1);
        check(sample().strafe.y == 1, "left stick rearms independently of aim");
        pad_axis(godot::JOY_AXIS_LEFT_Y, 0);
        break;
    default:
        break;
    }
}

bool Boot::pad_menu(const sim::Session &s, const View &view, const Overlay &overlay,
                    const FlightInput &input) {
    pad_resume(s, view, overlay, input);
    const auto sample = [&] { return input.sample(s.spec().controls); };
    const auto &root = *overlay.menu();
    switch (ticks_) {
    case rearm_pad:
        check(fired_.size() == shots_ && s.crosshair() == godot::Vector2{},
              "held Fire stays silent beyond cooldown and aim stays centred");
        pad_axis(godot::JOY_AXIS_RIGHT_X, 0);
        pad_axis(godot::JOY_AXIS_RIGHT_X, 0.75f);
        check(s.crosshair().is_equal_approx({2.f / 9, 0}), "neutral then fresh aim rearms");
        pad_button(godot::JOY_BUTTON_LEFT_SHOULDER, false);
        pad_button(godot::JOY_BUTTON_RIGHT_STICK, false);
        pad_button(godot::JOY_BUTTON_RIGHT_STICK, true);
        break;
    case resume_with_menu:
        check(fired_.size() == shots_ + 1, "fresh stick click fires");
        pad_button(godot::JOY_BUTTON_RIGHT_STICK, false);
        pad_tap(godot::JOY_BUTTON_START);
        check(s.paused && focus(root) == &button(overlay, "resume"), "Menu reopens at Resume");
        pad_button(godot::JOY_BUTTON_A, true);
        pad_tap(godot::JOY_BUTTON_START);
        closed(s, overlay, root, "Menu");
        check(s.crosshair() == godot::Vector2{}, "Menu resume centres held aim");
        pad_tap(godot::JOY_BUTTON_START);
        pad_button(godot::JOY_BUTTON_A, false);
        check(s.paused && chosen_.size() == 1, "exit cancels pending A confirmation");
        break;
    case unplug_in_menu:
        pad_button(godot::JOY_BUTTON_A, true);
        godot::Input::get_singleton()->emit_signal("joy_connection_changed", pad_device, false);
        pad_button(godot::JOY_BUTTON_A, false);
        check(s.paused && chosen_.size() == 1 && !sample().fire,
              "disconnect cancels confirmation and held sources");
        pad_tap(godot::JOY_BUTTON_START);
        move_mouse({20, 0});
        pad_sight_ = s.crosshair();
        godot::Input::get_singleton()->emit_signal("joy_connection_changed", pad_device, false);
        check(s.crosshair() == pad_sight_, "later unplug preserves subsequent mouse sight");
        pad_tap(godot::JOY_BUTTON_START);
        pad_tap(godot::JOY_BUTTON_DPAD_DOWN);
        check(focus(root) == &button(overlay, "quit"), "pad alone focuses Quit");
        pad_button(godot::JOY_BUTTON_A, true);
        break;
    case pad_quit:
        check(s.paused && !s.quit, "Quit waits for A release");
        pad_button(godot::JOY_BUTTON_A, false);
        check(s.quit && chosen_ == std::vector<std::string>{"resume", "quit"},
              "pad Quit uses existing handler");
        return true;
    default:
        break;
    }
    return false;
}
} // namespace game
