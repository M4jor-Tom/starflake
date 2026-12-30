#include "play.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>

namespace {
using namespace model;

void reject(bool condition, const std::string &file, const std::string &detail) {
    if (!condition)
        throw std::invalid_argument(file + ".json: " + detail);
}

std::string value(float number) {
    std::ostringstream result;
    result << std::setprecision(std::numeric_limits<float>::max_digits10) << number;
    return result.str();
}

void validate_template(std::string_view text, std::string_view file, std::string_view id,
                       const ControlScheme &controls) {
    try {
        (void)render_text(text, [&](std::string_view token) {
            HudField field{};
            const std::string name(token);
            if (name.find('\0') == std::string::npos && from_string(name.c_str(), field))
                return std::string{};
            constexpr std::string_view binding = "binding:";
            if (token.substr(0, binding.size()) == binding && token.size() > binding.size() &&
                action(controls, token.substr(binding.size())))
                return std::string{};
            throw std::invalid_argument("unknown placeholder '" + name + "'");
        });
    } catch (const std::invalid_argument &error) {
        throw std::invalid_argument(std::string(file) + ".json: " + std::string(id) + ": " +
                                    error.what());
    }
}

std::string pad_source(const ControlAction &row, const Binding &b, const std::string &id) {
    const bool strafe = row.id.value.rfind("strafe_", 0) == 0;
    reject(strafe == bool(b.left_stick), "controls", id + " invalid left_stick binding");
    if (b.left_stick)
        return std::string("xbox:left_stick:") + to_string(*b.left_stick);
    if (row.kind == ActionKind::POINT) {
        reject(bool(b.stick), "controls", id + " requires stick motion");
        const auto &stick = *b.stick;
        reject(stick.axes == AimStickAxes::RIGHT && std::isfinite(stick.dead_zone) &&
                   std::isfinite(stick.full_at) && stick.dead_zone >= 0 &&
                   stick.dead_zone < stick.full_at && stick.full_at < 1,
               "controls", id + " invalid stick calibration");
        return "xbox:stick:right";
    }
    if (b.trigger) {
        reject(row.id.value == "thrust" || row.id.value == "reverse", "controls",
               id + " forbids trigger");
        reject(std::isfinite(b.trigger->threshold) && b.trigger->threshold >= 0 &&
                   b.trigger->threshold < 1,
               "controls", id + " invalid trigger threshold");
        return std::string("xbox:trigger:") + to_string(b.trigger->axis);
    }
    reject(bool(b.pad_button), "controls", id + " requires pad_button");
    return std::string("xbox:button:") + to_string(*b.pad_button);
}

std::string binding_source(const ControlAction &row, const Binding &b) {
    const auto id = "action '" + row.id.value + "'";
    const bool point = row.kind == ActionKind::POINT;
    const auto gain = b.relative_vh_per_unit;
    const int payloads = int(bool(b.key)) + int(bool(b.button)) + int(bool(gain)) +
                         int(bool(b.pad_button)) + int(bool(b.stick)) + int(bool(b.trigger)) +
                         int(bool(b.left_stick));
    reject(payloads == 1, "controls", id + " requires one binding payload");
    if (point && b.device != InputDevice::XBOX)
        reject(b.device == InputDevice::MOUSE && gain && std::isfinite(*gain) && *gain > 0,
               "controls", id + " requires relative_vh_per_unit motion");
    if (!point)
        reject(!gain && !b.stick, "controls", id + " forbids relative_vh_per_unit or stick motion");
    switch (b.device) {
    case InputDevice::KEYBOARD:
        reject(bool(b.key), "controls", id + " requires key");
        return std::string("key:") + to_string(*b.key);
    case InputDevice::MOUSE:
        reject(bool(b.button) || bool(gain), "controls", id + " requires mouse payload");
        return b.button ? std::string("mouse:") + to_string(*b.button) : "mouse:motion";
    case InputDevice::XBOX:
        return pad_source(row, b, id);
    }
    throw std::invalid_argument("controls.json: " + id + " unknown device");
}

void validate_layout(const ControlAction &row, std::set<std::string> &sources) {
    const auto &id = row.id.value;
    reject(!row.bindings.empty(), "controls", "action '" + id + "' has no bindings");
    const bool menu = id.rfind("menu_", 0) == 0;
    bool desktop = false, pad = false;
    for (const auto &binding : row.bindings) {
        const auto source = binding_source(row, binding);
        reject(sources.insert((menu ? "menu:" : "flight:") + source).second, "controls",
               "duplicate binding for action '" + id + "'");
        if (id == "pause")
            reject(sources.insert("menu:" + source).second, "controls",
                   "duplicate binding for action '" + id + "'");
        if (binding.device == InputDevice::XBOX)
            pad = true;
        else
            desktop = true;
    }
    reject(pad && (menu || desktop), "controls", "incomplete layout for action '" + id + "'");
}

template <std::size_t N, class Rows>
void required_ids(const Rows &rows, const std::array<std::string_view, N> &ids,
                  std::string_view file) {
    for (const auto id : ids)
        reject(std::any_of(rows.begin(), rows.end(),
                           [&](const auto &row) { return row.id.value == id; }),
               std::string(file), "missing id '" + std::string(id) + "'");
}
} // namespace

const model::ControlAction *action(const model::ControlScheme &controls, std::string_view id) {
    const auto found = std::find_if(controls.actions.begin(), controls.actions.end(),
                                    [&](const auto &row) { return row.id.value == id; });
    return found == controls.actions.end() ? nullptr : &*found;
}

void validate_controls(const model::ControlScheme &controls) {
    constexpr std::array<std::string_view, 9> hold = {"thrust",       "reverse",   "roll_left",
                                                      "roll_right",   "fire",      "strafe_left",
                                                      "strafe_right", "strafe_up", "strafe_down"};
    constexpr std::array<std::string_view, 6> press = {"next_target", "jump",      "pause",
                                                       "menu_up",     "menu_down", "menu_confirm"};
    reject(controls.strafe_dead_zone >= 0 && controls.strafe_dead_zone < 1, "controls",
           "invalid strafe_dead_zone");
    const auto &stick = controls.steering;
    reject(stick.right == FlightAxis::YAW, "controls", "steering.right must be yaw");
    reject(stick.up == FlightAxis::PITCH, "controls", "steering.up must be pitch");
    reject(std::isfinite(stick.neutral_vh) && stick.neutral_vh >= 0, "controls",
           "steering.neutral_vh invalid: " + value(stick.neutral_vh));
    reject(std::isfinite(stick.full_vh) && stick.full_vh > stick.neutral_vh, "controls",
           "steering.full_vh invalid: " + value(stick.full_vh));
    std::set<std::string> seen, sources;
    for (const auto &row : controls.actions) {
        const auto id = row.id.value;
        reject(seen.insert(id).second, "controls", "duplicate action '" + id + "'");
        const auto held = std::find(hold.begin(), hold.end(), id);
        const auto pressed = std::find(press.begin(), press.end(), id);
        reject(held != hold.end() || pressed != press.end() || id == "steer_aim", "controls",
               "unexpected action '" + id + "'");
        const auto expected = id == "steer_aim"    ? ActionKind::POINT
                              : held != hold.end() ? ActionKind::HOLD
                                                   : ActionKind::PRESS;
        reject(row.kind == expected, "controls",
               "action '" + id + "' has wrong kind '" + to_string(row.kind) + "'");
        validate_layout(row, sources);
    }
    reject(seen.count("steer_aim") != 0, "controls", "missing action 'steer_aim'");
    for (const auto id : hold)
        reject(seen.count(std::string(id)) != 0, "controls",
               "missing action '" + std::string(id) + "'");
    for (const auto id : press)
        reject(seen.count(std::string(id)) != 0, "controls",
               "missing action '" + std::string(id) + "'");
}

void validate_play(const Spec &spec) {
    constexpr std::array<std::string_view, 10> readouts = {
        "system",          "structure_hp",     "fuel",
        "fuel_tank_full",  "jump_route_ready", "jump_route_fuel_short",
        "jump_route_none", "counts",           "crosshair",
        "controls_help"};
    constexpr std::array<std::string_view, 4> messages = {"welcome", "jumped", "jump_refused",
                                                          "ship_destroyed"};
    validate_controls(spec.controls);
    reject(spec.session.max_players >= 1, "session",
           "max_players must be at least 1: " + std::to_string(spec.session.max_players));
    reject(std::isfinite(spec.camera.look_rate) && spec.camera.look_rate > 0, "camera",
           "look_rate must be positive and finite: " + value(spec.camera.look_rate));
    reject(spec.camera.follow_rate > 0, "camera",
           "follow_rate must be positive: " + value(spec.camera.follow_rate));
    reject(spec.camera.fov_degrees > 0 && spec.camera.fov_degrees < 180, "camera",
           "fov_degrees must be between 0 and 180: " + value(spec.camera.fov_degrees));
    reject(spec.camera.far_plane.value > 0, "camera",
           "far_plane must be positive: " + value(spec.camera.far_plane.value));
    reject(spec.tuning.flight.drag_fraction >= 0 && spec.tuning.flight.drag_fraction <= 1, "tuning",
           "flight.drag_fraction outside [0,1]: " + value(spec.tuning.flight.drag_fraction));
    reject(spec.tuning.flight.arrival_distance_fraction >= 0 &&
               spec.tuning.flight.arrival_distance_fraction <= 1,
           "tuning",
           "flight.arrival_distance_fraction outside [0,1]: " +
               value(spec.tuning.flight.arrival_distance_fraction));
    reject(spec.tuning.raider_ai.steering_gain > 0, "tuning",
           "raider_ai.steering_gain must be positive: " +
               value(spec.tuning.raider_ai.steering_gain));
    reject(spec.tuning.flight.ship_hit_radius.value >= 0, "tuning",
           "flight.ship_hit_radius must be non-negative: " +
               value(spec.tuning.flight.ship_hit_radius.value));
    reject(spec.tuning.flight.muzzle_clearance.value >= 0, "tuning",
           "flight.muzzle_clearance must be non-negative: " +
               value(spec.tuning.flight.muzzle_clearance.value));
    reject(spec.tuning.raider_ai.aim_cone >= 0, "tuning",
           "raider_ai.aim_cone must be non-negative: " + value(spec.tuning.raider_ai.aim_cone));
    reject(spec.hud.message_duration_seconds >= 0, "hud",
           "message_duration_seconds must be non-negative: " +
               value(spec.hud.message_duration_seconds));
    // Bounds the display strings a number can grow to; floats carry no more decimals than this.
    reject(spec.hud.number_decimals <= std::numeric_limits<float>::max_digits10, "hud",
           "number_decimals must be at most " +
               std::to_string(std::numeric_limits<float>::max_digits10) + ": " +
               std::to_string(spec.hud.number_decimals));
    required_ids(spec.hud.readouts, readouts, "hud");
    required_ids(spec.hud.messages, messages, "hud");
    const auto menu = std::find_if(spec.menus.menus.begin(), spec.menus.menus.end(),
                                   [](const auto &row) { return row.id.value == "pause_menu"; });
    reject(menu != spec.menus.menus.end(), "menus", "missing menu 'pause_menu'");
    for (const auto id : {"resume", "quit"})
        reject(std::any_of(menu->buttons.begin(), menu->buttons.end(),
                           [&](const auto &button) { return button.id.value == id; }),
               "menus", "pause_menu missing button '" + std::string(id) + "'");
    for (const auto &readout : spec.hud.readouts)
        validate_template(readout.text, "hud", readout.id.value, spec.controls);
    for (const auto &message : spec.hud.messages)
        validate_template(message.text, "hud", message.id.value, spec.controls);
}

std::string render_text(std::string_view text,
                        const std::function<std::string(std::string_view)> &resolve) {
    std::string result;
    std::size_t literal = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '}')
            throw std::invalid_argument("unbalanced '}'");
        if (text[i] != '{')
            continue;
        result.append(text.substr(literal, i - literal));
        const auto end = text.find('}', i + 1);
        if (end == text.npos)
            throw std::invalid_argument("unbalanced '{'");
        const auto token = text.substr(i + 1, end - i - 1);
        if (token.empty())
            throw std::invalid_argument("empty placeholder");
        if (token.find('{') != token.npos)
            throw std::invalid_argument("nested placeholder");
        result += resolve(token);
        i = end;
        literal = end + 1;
    }
    result.append(text.substr(literal));
    return result;
}
