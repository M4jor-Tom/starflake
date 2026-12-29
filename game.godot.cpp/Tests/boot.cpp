#include "Tests/boot.hpp"
#include "Game/bindings.hpp"
#include "Game/input.hpp"
#include <algorithm>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <iterator>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace game {
namespace boot_check {
// Exercise overlapping test keys, then the shipped mouse binding.
constexpr int fire_ticks[] = {6, 7, 37, 51, 97, 98, 158};
// The first ticks of Tab and J, of the pause with a shot in flight, and of the menu's resume and
// quit, and the tick on which the quit button must have quit.
enum FirePhase {
    press_primary,
    first_shot,
    overlap,
    release_second,
    press_alternative,
    alternative_shot,
    released
};
enum MenuPhase {
    open_menu = 0,
    accept_resume,
    move_sight,
    reopen_menu,
    press_resume,
    release_resume,
    aim_before_pause = 23,
    hold_fire_in_menu,
    resume_held,
    release_held,
    fresh_fire,
    verify_fresh_fire,
    focus_quit = 32,
    confirm_quit
};

constexpr int travel_tick = 160, pause_tick = 163, menu_tick = 170,
              last_tick = menu_tick + confirm_quit;

void check(bool ok, const std::string &what) {
    if (!ok)
        throw std::runtime_error("boot check failed: " + what);
}

void deliver(const godot::Ref<godot::InputEvent> &event) {
    auto *input = godot::Input::get_singleton();
    input->parse_input_event(event);
    input->flush_buffered_events(); // headless display servers never flush on their own
}

godot::Ref<godot::InputEventMouseMotion> mouse_motion(godot::Vector2 delta) {
    godot::Ref<godot::InputEventMouseMotion> event;
    event.instantiate();
    event->set_relative(delta * 2); // screen-relative motion must ignore content scaling
    event->set_screen_relative(delta);
    return event;
}

void move_mouse(godot::Vector2 delta) { deliver(mouse_motion(delta)); }

void reverse_at_edge(const sim::Session &s) {
    move_mouse({10000, 0});
    const auto edge = s.crosshair();
    const auto gain =
        action(s.spec().controls, "steer_aim")->bindings.front().relative_vh_per_unit.value();
    check(edge.x > 20 * gain && edge.x < 10000 * gain, "the sight reached the right edge");
    auto *input = godot::Input::get_singleton();
    input->parse_input_event(mouse_motion({20, 0}));
    input->parse_input_event(mouse_motion({-20, 0}));
    input->flush_buffered_events();
    check(s.crosshair().is_equal_approx(edge - godot::Vector2(20 * gain, 0)),
          "queued reversal moves in from the edge");
    move_mouse(-s.crosshair() / gain);
}

void resize_sight(const sim::Session &source) {
    auto probe = source;
    probe.point({0.2f, -0.3f});
    const auto offset = probe.crosshair();
    const auto ray = probe.aim_direction();
    FlightInput input;
    for (const godot::Vector2 viewport : {godot::Vector2{0, 720},
                                          {1280, 0},
                                          {-1, 720},
                                          {std::numeric_limits<float>::infinity(), 720},
                                          {1280, std::numeric_limits<float>::quiet_NaN()}}) {
        input.resize(probe, viewport, {});
        input.event(mouse_motion({20, 0}), probe, viewport, {});
        check(probe.crosshair() == offset && probe.aim_direction() == ray,
              "transient invalid viewport preserves the sight and ray");
    }
    probe.paused = true;
    input.resize(probe, {800, 600}, {10, 12});
    check(probe.crosshair() == offset, "paused resize preserves a fitting sight");
    input.resize(probe, {20, 24}, {10, 12});
    check(probe.crosshair() == godot::Vector2{}, "no room centres the paused sight");
}

godot::Ref<godot::InputEventKey> keyboard(godot::Key code, bool pressed, bool echo = false) {
    godot::Ref<godot::InputEventKey> event;
    event.instantiate();
    event->set_physical_keycode(code);
    event->set_keycode(code); // the US layout, which GUI keys match
    event->set_pressed(pressed);
    event->set_echo(echo);
    return event;
}

// No keyboard Fire by default. Keep the two-key overlap probe local to this test.
void bind_fire_keys(bool enable) {
    auto *map = godot::InputMap::get_singleton();
    for (const auto code : {godot::KEY_F, godot::KEY_G}) {
        const auto binding = keyboard(code, false);
        binding->set_keycode(godot::KEY_NONE);
        if (enable)
            map->action_add_event("fire", binding);
        else
            map->action_erase_event("fire", binding);
    }
}

// A new event as the keyboard or mouse sends it for a binding of the spec.
godot::Ref<godot::InputEvent> physical(const model::Binding &binding, bool pressed, bool echo) {
    if (binding.key)
        return keyboard(key(*binding.key), pressed, echo);
    godot::Ref<godot::InputEventMouseButton> event;
    event.instantiate();
    event->set_button_index(godot::MOUSE_BUTTON_LEFT); // the only button the design names
    event->set_pressed(pressed);
    return event;
}

// Each bound key is the Godot key of the same name, so KeyW is W.
void names(const sim::Session &s) {
    for (const auto &action : s.spec().controls.actions)
        for (const auto &binding : action.bindings) {
            if (!binding.key)
                continue;
            std::string name = model::to_string(*binding.key);
            if (name.rfind("Key", 0) == 0)
                name.erase(0, 3);
            const auto label = godot::OS::get_singleton()->get_keycode_string(key(*binding.key));
            check(label == godot::String(name.c_str()),
                  name + " is bound to Godot's " + label.utf8().get_data());
        }
}

// Presses or releases an action's key or mouse binding through Godot's input pipeline.
void send(const sim::Session &s, const char *action, bool mouse, bool pressed, bool echo = false) {
    const auto device = mouse ? model::InputDevice::MOUSE : model::InputDevice::KEYBOARD;
    const model::Binding *binding = nullptr;
    for (const auto &row : s.spec().controls.actions)
        for (const auto &candidate : row.bindings)
            if (!binding && row.id.value == action && candidate.device == device)
                binding = &candidate;
    check(binding != nullptr,
          std::string(action) + " has a " + (mouse ? "mouse" : "key") + " binding");
    deliver(physical(*binding, pressed, echo));
    check(godot::Input::get_singleton()->is_action_pressed(action) == pressed,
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
    const auto &rig = s.spec().camera;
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

// Each anchor shows its readouts in authored order, and the message line the session's message.
void hud(const sim::Session &s, const Overlay &overlay) {
    std::map<model::HudAnchor, std::string> texts;
    for (const auto &readout : sim::readouts(s))
        texts[readout.anchor] += (texts[readout.anchor].empty() ? "" : "\n") + readout.text;
    for (const auto &[anchor, label] : overlay.readouts())
        check(label->get_text() == godot::String::utf8(texts[anchor].c_str()),
              std::string("the HUD shows the ") + model::to_string(anchor) + " readouts");
    check(overlay.message()->get_text() == godot::String::utf8(s.message_text.c_str()),
          "the HUD shows the session's message");
    const auto *controls = overlay.readouts().at(model::HudAnchor::BOTTOM_CENTER);
    check(overlay.sight().get_parent() == controls->get_parent() &&
              overlay.sight().get_index() > controls->get_index(),
          "sight draws over the controls");
}

bool headless() { return godot::DisplayServer::get_singleton()->get_name() == "headless"; }

void capture(const sim::Session &s) {
    if (headless())
        return;
    const auto mode =
        s.paused ? godot::Input::MOUSE_MODE_VISIBLE : godot::Input::MOUSE_MODE_CAPTURED;
    check(godot::Input::get_singleton()->get_mouse_mode() == mode, "capture only in flight");
}

void sight_ray(const sim::Session &s, const View &view, const Overlay &overlay,
               const godot::Node3D &root) {
    const auto pixel = overlay.sight().get_global_rect().get_center();
    const auto center = root.get_viewport()->get_visible_rect().get_center();
    const auto limit = (root.get_viewport()->get_visible_rect().size * 0.5f - overlay.sight_inset())
                           .max(godot::Vector2{});
    const auto offset = s.crosshair().abs() * root.get_viewport()->get_visible_rect().size.y;
    check(offset.x <= limit.x + 1 && offset.y <= limit.y + 1,
          "the sight outline stays inside the viewport");
    check(pixel.distance_to(center +
                            s.crosshair() * root.get_viewport()->get_visible_rect().size.y) <= 1,
          "HUD follows cursor");
    check(view.camera()->project_ray_normal(pixel).distance_to(s.aim_direction()) < 0.004f,
          "camera ray goes through sight");
}

const model::StarSystem &departure(const sim::Session &s) {
    return s.catalog().system(s.pilot().current_system);
}

const godot::Button &button(const Overlay &overlay, const char *id) {
    for (const auto &[name, node] : overlay.buttons())
        if (name == id)
            return *node;
    throw std::runtime_error(std::string("boot check failed: the pause menu has a ") + id +
                             " button");
}

const godot::Control *focus(const godot::Node &root) {
    return root.get_viewport()->gui_get_focus_owner();
}

void escape(const sim::Session &s) {
    send(s, "pause", false, true);
    send(s, "pause", false, false);
}

// Escape opens the menu at once, with the first button focused.
void open(const sim::Session &s, const Overlay &overlay, const godot::Node &root) {
    escape(s);
    check(s.paused && overlay.menu()->is_visible(), "Escape opens the pause menu");
    check(focus(root) == overlay.buttons().front().second, "the first button has the focus");
    capture(s);
}

void closed(const sim::Session &s, const Overlay &overlay, const godot::Node &root,
            const char *how) {
    check(!s.paused && !overlay.menu()->is_visible(), std::string(how) + " resumes");
    check(focus(root) == nullptr, std::string(how) + " drops the menu's focus");
    capture(s);
}

// The left mouse button at the button's centre as laid out now.
void click(const godot::Button &target, bool pressed) {
    const auto center = target.get_global_rect().get_center();
    godot::Ref<godot::InputEventMouseButton> event;
    event.instantiate();
    event->set_position(center);
    event->set_global_position(center);
    event->set_button_index(godot::MOUSE_BUTTON_LEFT);
    event->set_pressed(pressed);
    deliver(event);
}

Frozen freeze(const sim::Session &s, const View &view) {
    Frozen out;
    const auto &ship = s.pilot();
    out.ship = godot::Transform3D(godot::Basis(sim::rotation(ship)), sim::vec(ship.position));
    out.velocity = sim::velocity(ship);
    out.camera = view.camera()->get_transform();
    for (const auto &shot : s.shots)
        out.shots.emplace_back(shot.id, shot.position);
    const auto spinning = std::find_if(view.entries().begin(), view.entries().end(), [](auto &row) {
        return row.second.spinner.node && !row.second.spinner.spin.is_zero_approx();
    });
    check(spinning != view.entries().end(), "something in view turns");
    out.spin = spinning->second.spinner.node->get_transform();
    out.message_left = s.message_left;
    out.selected = s.selected;
    return out;
}
void first_tick(const sim::Session &s, const godot::Node3D &root) {
    names(s);
    resize_sight(s);
    if (headless()) // the default 64 px window clamps the turn probe before it can recenter
        root.get_window()->set_size({1280, 720});
}
} // namespace boot_check
using namespace boot_check;

bool Frozen::operator==(const Frozen &other) const {
    return ship == other.ship && camera == other.camera && spin == other.spin &&
           velocity == other.velocity && shots == other.shots &&
           message_left == other.message_left && selected == other.selected;
}

bool Boot::tick(const sim::Session &s, const View &view, const Overlay &overlay,
                const godot::Node3D &root, const FlightInput &input) {
    check(++ticks_ <= last_tick, "the input run ends in time");
    scene(s, view, root);
    hud(s, overlay);
    capture(s);
    sight_ray(s, view, overlay, root);
    if (ticks_ == 1)
        first_tick(s, root);
    for (const auto &shot : s.shots)
        if (shot.by_pilot)
            fired_.insert(shot.id);
    if (godot::OS::get_singleton()->get_cmdline_user_args().has("--boot-pad"))
        return pad_menu(s, view, overlay, input);
    pad_flight(s, overlay, input, ticks_);
    pad_resize(s, overlay, root);
    if (ticks_ <= 4)
        thrust(s, ticks_ - 1);
    if (ticks_ >= 4 && ticks_ <= 6) {
        turn(s, ticks_ - 4);
        sight_ray(s, view, overlay, root); // the new aim and sight agree before the next tick
    }
    const auto phase = std::find(std::begin(fire_ticks), std::end(fire_ticks), ticks_);
    if (phase != std::end(fire_ticks))
        fire(s, static_cast<int>(phase - std::begin(fire_ticks)));
    if (ticks_ >= travel_tick && ticks_ < pause_tick)
        travel(s, ticks_ - travel_tick);
    if (ticks_ >= pause_tick && ticks_ < menu_tick)
        pause(s, view, overlay, ticks_ - pause_tick);
    return ticks_ >= menu_tick && menu(s, overlay, ticks_ - menu_tick);
}

void Boot::thrust(const sim::Session &s, int phase) {
    const auto &ship = s.pilot();
    const auto velocity = sim::velocity(ship);
    const float speed = velocity.length();
    if (phase == 0) {
        check(speed == 0, "the pilot starts at rest");
        send(s, "thrust", false, true);
    } else if (phase == 1) {
        const auto nose = sim::nose(ship);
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
        const auto aim = s.aim_direction();
        const auto position = sim::vec(s.pilot().position);
        const auto camera = s.camera;
        move_mouse({84, -84});
        check(!s.aim_direction().is_equal_approx(aim), "mouse motion moves aim before a tick");
        const auto gain =
            action(s.spec().controls, "steer_aim")->bindings.front().relative_vh_per_unit.value();
        check(s.crosshair().is_equal_approx(godot::Vector2(84, -84) * gain),
              "mouse travel uses the loaded viewport-height gain");
        check(sim::rotation(s.pilot()) == facing && sim::vec(s.pilot().position) == position,
              "aim moves before the ship");
        check(s.camera.rotation == camera.rotation && s.camera.position == camera.position,
              "aim moves before the camera");
    } else if (phase == 1) {
        const auto delta = facing_.inverse() * facing;
        check(delta.x > 0 && delta.y < 0, "pitch up and yaw right turn the nose together");
        const auto ahead = facing.inverse().xform(s.camera.rotation.xform({0, 0, -1}));
        check(ahead.x > 0 && ahead.y > 0, "view leads right and up");
        move_mouse({-84, 84});
    } else {
        check(facing.is_equal_approx(facing_), "centring stops the turn");
        reverse_at_edge(s);
    }
    facing_ = facing;
}

void Boot::fire(const sim::Session &s, int phase) {
    const auto shots = fired_.size();
    switch (phase) {
    case press_primary:
        deliver(keyboard(godot::KEY_SPACE, true));
        check(!godot::Input::get_singleton()->is_action_pressed("fire"), "Space cannot fire");
        deliver(keyboard(godot::KEY_SPACE, false));
        bind_fire_keys(true);
        deliver(keyboard(godot::KEY_F, true));
        break;
    case first_shot:
        check(shots == shots_ + 1, "the fire key shoots on the next tick");
        return;
    case overlap:
        check(shots >= shots_ + 2, "held fire keeps shooting");
        deliver(keyboard(godot::KEY_G, true));
        deliver(keyboard(godot::KEY_F, false));
        check(godot::Input::get_singleton()->is_action_pressed("fire"), "second key holds fire");
        break;
    case release_second:
        check(shots > shots_, "releasing one fire key leaves the other firing");
        deliver(keyboard(godot::KEY_G, false));
        check(!godot::Input::get_singleton()->is_action_pressed("fire"), "fire is released");
        bind_fire_keys(false);
        break;
    case press_alternative:
        check(shots == shots_, "released fire stops shooting");
        send(s, "fire", true, true);
        break;
    case alternative_shot:
        check(shots == shots_ + 1, "the mouse button shoots");
        send(s, "fire", true, false);
        break;
    case released:
        check(shots == shots_, "the released mouse button stops shooting");
    }
    shots_ = shots;
}

// Tab selects the next route once however long it is held; J with the empty tank is refused.
void Boot::travel(const sim::Session &s, int phase) {
    const auto routes = departure(s).jump_targets.size();
    if (phase == 0) {
        selected_ = s.selected;
        send(s, "next_target", false, true);
        const auto next = routes == 0 ? selected_ : (selected_ + 1) % routes;
        check(s.selected == next, "Tab selects the next route");
        send(s, "next_target", false, true, true);
        check(s.selected == next, "a repeated Tab is ignored");
        selected_ = next;
    } else if (phase == 1) {
        check(s.selected == selected_, "a held Tab selects only once");
        send(s, "next_target", false, false);
        const auto target = s.target();
        const auto readouts = sim::readouts(s);
        const auto shown = [&](const char *id, const std::string &text) {
            return std::any_of(readouts.begin(), readouts.end(), [&](const sim::Readout &row) {
                return row.id.value == id && row.text.find(text) != std::string::npos;
            });
        };
        check(target ? shown("jump_route_fuel_short", s.catalog().system(*target).name)
                     : shown("jump_route_none", ""),
              "the HUD names the selected route");
    } else {
        const auto system = s.pilot().current_system.value;
        const auto fuel = s.pilot().fuel.value;
        const auto message = s.message_id;
        check(routes == 0 || fuel < departure(s).jump_fuel_cost.value, "the tank cannot pay");
        send(s, "jump", false, true);
        send(s, "jump", false, false);
        check(s.pilot().current_system.value == system && s.pilot().fuel.value == fuel,
              "J without the fuel stays put");
        check(s.message_id == (routes == 0 ? message : "jump_refused"), "J is refused");
    }
}

// Escape with a shot in flight freezes the rules, the scene and the timers whatever is held or
// pressed, until Escape resumes them.
void Boot::pause(const sim::Session &s, const View &view, const Overlay &overlay, int phase) {
    const auto &root = *overlay.menu();
    if (phase == 0) {
        send(s, "fire", true, true);
    } else if (phase == 2) {
        check(std::any_of(s.shots.begin(), s.shots.end(), [](auto &shot) { return shot.by_pilot; }),
              "a pilot shot is in flight");
        open(s, overlay, root);
        frozen_ = freeze(s, view);
        check(frozen_.message_left > 0, "a message is timed");
    } else if (phase >= 3 && phase <= 5) {
        check(freeze(s, view) == frozen_, "nothing moves while paused");
        if (phase == 3) {
            send(s, "thrust", false, true);
            send(s, "jump", false, true);
            send(s, "jump", false, false);
        } else if (phase == 5) {
            send(s, "thrust", false, false);
            send(s, "fire", true, false);
            escape(s);
            closed(s, overlay, root, "Escape");
        }
    } else if (phase == 6) {
        const auto now = freeze(s, view);
        check(now.message_left < frozen_.message_left && !(now.spin == frozen_.spin),
              "time and animation run again after the resume");
    }
}

namespace {
// Wait for the weapon to be ready before carrying a menu press into flight.
void menu_fire(const sim::Session &s, const Overlay &overlay, int phase, std::size_t fired,
               std::size_t &shots) {
    const auto &root = *overlay.menu();
    switch (phase) {
    case aim_before_pause:
        move_mouse({0, -84});
        break;
    case hold_fire_in_menu: {
        check(fired == shots, "resume click did not shoot");
        const auto cursor = s.crosshair();
        check(cursor != godot::Vector2{}, "the sight is off-centre before Escape");
        open(s, overlay, root);
        move_mouse({84, 0});
        check(s.crosshair() == cursor, "menu motion leaves the sight frozen");
        send(s, "fire", true, true); // the event's origin is outside the menu buttons
        deliver(keyboard(godot::KEY_SPACE, true));
        break;
    }
    case resume_held:
        escape(s);
        closed(s, overlay, root, "Escape with click down");
        check(s.crosshair() == godot::Vector2{}, "menu motion discarded");
        deliver(keyboard(godot::KEY_SPACE, true, true)); // a held menu key may repeat in flight
        break;
    case release_held:
        check(fired == shots, "menu press fired after resume");
        deliver(keyboard(godot::KEY_SPACE, false));
        send(s, "fire", true, false);
        break;
    case fresh_fire:
        send(s, "fire", true, true);
        break;
    case verify_fresh_fire:
        check(fired == shots + 1, "fresh click fires");
        send(s, "fire", true, false);
        shots = fired;
        break;
    default:
        break;
    }
}
} // namespace

// The focused button takes the accept key, then a click at its centre resumes; the accept key quits
// once Tab has moved the focus to quit. None of these presses reaches the game.
bool Boot::menu(const sim::Session &s, const Overlay &overlay, int phase) {
    const auto &root = *overlay.menu();
    const auto &resume = button(overlay, "resume");
    const auto &quit = button(overlay, "quit");
    const auto chosen = [&](std::vector<std::string> ids, const char *how) {
        check(chosen_ == ids, std::string(how) + " reaches the button's handler");
    };
    switch (phase) {
    case open_menu:
        open(s, overlay, root);
        deliver(keyboard(godot::KEY_SPACE, true));
        check(s.paused, "the accept key acts on its release");
        break;
    case accept_resume:
        deliver(keyboard(godot::KEY_SPACE, false));
        chosen({"resume"}, "the accept key");
        closed(s, overlay, root, "the accept key");
        shots_ = fired_.size();
        break;
    case move_sight:
        move_mouse({0, -84});
        break;
    case reopen_menu:
        check(fired_.size() == shots_, "resuming does not fire");
        check(s.crosshair() != godot::Vector2{}, "the sight is off-centre before the menu click");
        open(s, overlay, root);
        break;
    case press_resume:
        check(resume.get_global_rect().has_area(), "the resume button is laid out");
        click(resume, true);
        check(s.paused, "the click acts on its release");
        break;
    case release_resume:
        click(resume, false);
        chosen({"resume", "resume"}, "the click");
        closed(s, overlay, root, "the click");
        check(s.crosshair() == godot::Vector2{}, "the Resume button centres the sight");
        shots_ = fired_.size();
        break;
    case focus_quit:
        check(fired_.size() == shots_, "released fire stops shooting");
        open(s, overlay, root);
        for (std::size_t i = 0; i < overlay.buttons().size() && focus(root) != &quit; ++i) {
            send(s, "next_target", false, true);
            send(s, "next_target", false, false);
        }
        check(focus(root) == &quit && s.selected == selected_, "Tab moves the menu's focus");
        break;
    case confirm_quit:
        check(s.paused && focus(root) == &quit, "the focus stays where Tab moved it");
        deliver(keyboard(godot::KEY_ENTER, true));
        deliver(keyboard(godot::KEY_ENTER, false));
        chosen({"resume", "resume", "quit"}, "the accept key on quit");
        check(s.quit, "the quit button quits");
        return true;
    default:
        menu_fire(s, overlay, phase, fired_.size(), shots_);
        break;
    }
    return false;
}
} // namespace game
