#include "Game/boot.hpp"
#include "Game/input.hpp"
#include <algorithm>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <iterator>
#include <stdexcept>
#include <string>

namespace game {
namespace {
// The physics ticks at which fire is pressed, shoots, is released, the mouse button is pressed,
// shoots and is released, and the last tick of the run.
constexpr int fire_ticks[] = {6, 7, 37, 97, 98, 158};

void check(bool ok, const std::string &what) {
    if (!ok)
        throw std::runtime_error("boot check failed: " + what);
}

// A new event as the keyboard or mouse sends it for a binding of the spec.
godot::Ref<godot::InputEvent> physical(const model::Binding &binding, bool pressed) {
    if (binding.key) {
        godot::Ref<godot::InputEventKey> event;
        event.instantiate();
        event->set_physical_keycode(key(*binding.key));
        event->set_keycode(key(*binding.key)); // the US layout, which GUI keys match
        event->set_pressed(pressed);
        return event;
    }
    godot::Ref<godot::InputEventMouseButton> event;
    event.instantiate();
    event->set_button_index(godot::MOUSE_BUTTON_LEFT); // the only button the design names
    event->set_pressed(pressed);
    return event;
}

// Each bound key is the Godot key of the same name, so KeyW is W and ArrowUp is Up.
void names(const sim::Session &s) {
    for (const auto &action : s.spec().controls.actions)
        for (const auto &binding : action.bindings) {
            if (!binding.key)
                continue;
            std::string name = model::to_string(*binding.key);
            for (const std::string prefix : {"Key", "Arrow"})
                if (name.rfind(prefix, 0) == 0)
                    name.erase(0, prefix.size());
            const auto label = godot::OS::get_singleton()->get_keycode_string(key(*binding.key));
            check(label == godot::String(name.c_str()),
                  name + " is bound to Godot's " + label.utf8().get_data());
        }
}

// Presses or releases an action's key or mouse binding through Godot's input pipeline.
void send(const sim::Session &s, const char *action, bool mouse, bool pressed) {
    const auto device = mouse ? model::InputDevice::MOUSE : model::InputDevice::KEYBOARD;
    const model::Binding *binding = nullptr;
    for (const auto &row : s.spec().controls.actions)
        for (const auto &candidate : row.bindings)
            if (!binding && row.id.value == action && candidate.device == device)
                binding = &candidate;
    check(binding != nullptr,
          std::string(action) + " has a " + (mouse ? "mouse" : "key") + " binding");
    auto *input = godot::Input::get_singleton();
    input->parse_input_event(physical(*binding, pressed));
    input->flush_buffered_events(); // headless display servers never flush on their own
    check(input->is_action_pressed(action) == pressed,
          std::string(action) + (pressed ? " is pressed" : " is released"));
}

void shown(const View &view, View::Kind kind, const std::string &id, sim::V position,
           sim::Q rotation) {
    const auto found = view.entries().find({kind, id});
    check(found != view.entries().end(), id + " has a node");
    check(found->second.node->get_transform().is_equal_approx(
              godot::Transform3D(godot::Basis(rotation), position)),
          id + " is shown where it is");
}

void shown(const View &view, View::Kind kind, const std::string &id,
           const model::SpaceEntity &entity) {
    shown(view, kind, id, sim::vec(entity.position), sim::rotation(entity));
}

void bolts(const sim::Session &s, const View &view) {
    for (const auto &shot : s.shots) {
        const auto id = std::to_string(shot.id);
        const auto found = view.entries().find({View::Kind::shot, id});
        check(found != view.entries().end(), "shot " + id + " has a bolt");
        const auto *node = found->second.node;
        check(node->get_position().is_equal_approx(shot.position),
              "bolt " + id + " is shown where it is");
        const auto nose = node->get_basis().xform(sim::V(0, 0, -1));
        check(shot.velocity.is_zero_approx() || nose.dot(shot.velocity.normalized()) > 0.999f,
              "bolt " + id + " points along its flight");
    }
}

void scene(const sim::Session &s, const View &view, const godot::Node3D &root) {
    const auto *camera = view.camera();
    const auto &rig = s.camera_rig();
    check(root.get_viewport()->get_camera_3d() == camera, "the chase camera is the current camera");
    check(camera->get_fov() == rig.fov_degrees, "the camera FOV is camera.json's");
    check(camera->get_far() == rig.far_plane.value, "the camera far plane is camera.json's");
    check(camera->get_transform().is_equal_approx(
              godot::Transform3D(godot::Basis(s.camera.rotation), s.camera.position)),
          "the camera is where the session's camera is");
    const auto &state = s.system();
    const auto entities = 1 + state.asteroids.size() + state.raider_ships.size() +
                          state.fuel_pods.size() + s.shots.size();
    check(view.entries().size() == entities, "one node per entity");
    check(static_cast<std::size_t>(view.system()->get_child_count()) ==
              entities + 1 + view.flashes(),
          "only the star, the entities and the flashes are in the system");
    shown(view, View::Kind::pilot, s.pilot().id.value, s.pilot());
    for (const auto &rock : state.asteroids)
        shown(view, View::Kind::asteroid, rock.id.value, rock);
    for (const auto &raider : state.raider_ships)
        shown(view, View::Kind::raider, raider.id.value, raider);
    for (const auto &fuel : state.fuel_pods)
        shown(view, View::Kind::pod, fuel.id.value, fuel);
    bolts(s, view);
}
} // namespace

bool Boot::tick(const sim::Session &s, const View &view, const godot::Node3D &root) {
    check(++ticks_ <= std::end(fire_ticks)[-1], "the input run ends in time");
    if (ticks_ == 1)
        names(s);
    scene(s, view, root);
    for (const auto &shot : s.shots)
        if (shot.by_pilot)
            fired_.insert(shot.id);
    if (ticks_ <= 4)
        thrust(s, ticks_ - 1);
    if (ticks_ >= 4 && ticks_ <= 6)
        turn(s, ticks_ - 4);
    const auto phase = std::find(std::begin(fire_ticks), std::end(fire_ticks), ticks_);
    if (phase != std::end(fire_ticks))
        fire(s, static_cast<int>(phase - std::begin(fire_ticks)));
    return ticks_ == std::end(fire_ticks)[-1];
}

void Boot::thrust(const sim::Session &s, int phase) {
    const auto &ship = s.pilot();
    const auto velocity = sim::velocity(ship);
    const float speed = velocity.length();
    if (phase == 0) {
        check(speed == 0, "the pilot starts at rest");
        send(s, "thrust", false, true);
    } else if (phase == 1) {
        const auto nose = sim::rotation(ship).xform(sim::V(0, 0, -1));
        check(speed > 0 && velocity.normalized().dot(nose) > 0.999f,
              "thrust accelerates along the nose");
    } else if (phase == 2) {
        check(speed > speed_, "held thrust keeps accelerating");
        send(s, "thrust", false, false);
    } else {
        check(speed > 0 && speed < speed_, "released thrust drags the ship down");
        check(!sim::vec(ship.position).is_equal_approx(position_), "the ship coasts on");
    }
    speed_ = speed;
    position_ = sim::vec(ship.position);
}

void Boot::turn(const sim::Session &s, int phase) {
    const auto facing = sim::rotation(s.pilot());
    if (phase == 0) {
        send(s, "yaw_left", false, true);
        send(s, "pitch_up", false, true);
    } else if (phase == 1) {
        const auto delta = facing_.inverse() * facing;
        check(delta.x > 0 && delta.y > 0, "pitch up and yaw left turn the nose together");
        check(s.camera.rotation.is_equal_approx(facing), "the camera aims with the nose at once");
        send(s, "yaw_left", false, false);
        send(s, "pitch_up", false, false);
    } else {
        check(facing.is_equal_approx(facing_), "released turns stop");
    }
    facing_ = facing;
}

void Boot::fire(const sim::Session &s, int phase) {
    const auto shots = fired_.size();
    switch (phase) {
    case 0:
        send(s, "fire", false, true);
        break;
    case 1:
        check(shots == shots_ + 1, "the fire key shoots on the next tick");
        return;
    case 2:
        check(shots >= shots_ + 2, "held fire keeps shooting");
        send(s, "fire", false, false);
        break;
    case 3:
        check(shots == shots_, "released fire stops shooting");
        send(s, "fire", true, true);
        break;
    case 4:
        check(shots == shots_ + 1, "the mouse button shoots");
        send(s, "fire", true, false);
        break;
    default:
        check(shots == shots_, "the released mouse button stops shooting");
    }
    shots_ = shots;
}
} // namespace game
