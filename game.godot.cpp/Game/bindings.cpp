#include "Game/bindings.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace game {
namespace {
std::string label(const model::Binding &binding, const KeyLabels &labels) {
    if (binding.relative_vh_per_unit)
        return "Mouse";
    if (binding.button)
        return "click";
    if (!binding.key)
        throw std::invalid_argument("controls.json: binding without key or button");
    switch (*binding.key) {
    case model::PhysicalKey::CTRL:
        return "Ctrl";
    case model::PhysicalKey::SPACE:
        return "Space";
    case model::PhysicalKey::TAB:
        return "Tab";
    case model::PhysicalKey::ESCAPE:
        return "Esc";
    default:
        break;
    }
    const auto found = labels.find(*binding.key);
    if (found != labels.end())
        return found->second;
    return us_name(*binding.key);
}

std::string pad_label(const model::Binding &binding) {
    if (binding.stick)
        return "Right stick";
    if (binding.left_stick)
        return std::string("LS ") + model::to_string(*binding.left_stick);
    if (binding.trigger)
        return binding.trigger->axis == model::TriggerAxis::LEFT ? "LT" : "RT";
    switch (*binding.pad_button) {
    case model::PadButton::LEFT_BUMPER:
        return "LB";
    case model::PadButton::RIGHT_BUMPER:
        return "RB";
    case model::PadButton::LEFT_STICK_CLICK:
        return "LS click";
    case model::PadButton::RIGHT_STICK_CLICK:
        return "RS click";
    case model::PadButton::FACE_A:
        return "A";
    case model::PadButton::DPAD_RIGHT:
        return "D-pad right";
    case model::PadButton::DPAD_UP:
        return "D-pad up";
    case model::PadButton::DPAD_DOWN:
        return "D-pad down";
    case model::PadButton::MENU:
        return "Menu";
    }
    throw std::invalid_argument("controls.json: unknown pad button");
}

std::string keys(const model::ControlAction &action, const KeyLabels &labels, bool pad) {
    std::string out;
    for (const auto &binding : action.bindings) {
        if ((binding.device == model::InputDevice::XBOX) != pad)
            continue;
        if (!out.empty())
            out += " or ";
        out += pad ? pad_label(binding) : label(binding, labels);
    }
    return out;
}

} // namespace

std::string us_name(model::PhysicalKey key) {
    std::string name = model::to_string(key);
    return name.rfind("Key", 0) == 0 ? name.substr(3) : name;
}

godot::Vector2 sight_limit(godot::Vector2 viewport, godot::Vector2 inset) {
    if (!viewport.is_finite() || !inset.is_finite() || viewport.x <= 0 || viewport.y <= 0 ||
        inset.x < 0 || inset.y < 0)
        return {};
    const auto room = viewport * 0.5f - inset;
    if (room.x <= 0 || room.y <= 0)
        return {};
    return room / viewport.y;
}

godot::Vector2 relative_sight(godot::Vector2 from, godot::Vector2 delta, float gain,
                              godot::Vector2 limit) {
    if (!from.is_finite() || !delta.is_finite() || !std::isfinite(gain) || gain <= 0 ||
        !limit.is_finite() || limit.x < 0 || limit.y < 0)
        return from;
    const auto offset = from + delta * gain;
    return offset.is_finite() ? offset.clamp(-limit, limit) : from;
}

godot::Vector2 stick_sight(godot::Vector2 raw, const model::AimStick &binding, float full_vh,
                           godot::Vector2 limit) {
    const float d = binding.dead_zone, b = binding.full_at;
    if (!raw.is_finite() || !limit.is_finite() || limit.x <= 0 || limit.y <= 0 ||
        !std::isfinite(full_vh) || full_vh <= 0 || !std::isfinite(d) || !std::isfinite(b) ||
        d < 0 || d >= b || b >= 1)
        return {};
    const double length = std::hypot(double(raw.x), double(raw.y));
    if (length <= d || length == 0)
        return {};
    const godot::Vector2 dir{float(raw.x / length), float(raw.y / length)};
    const float r = std::min(length, 1.0);
    const float edge = 1.f / std::max(std::abs(dir.x) / limit.x, std::abs(dir.y) / limit.y);
    const float full = std::min(full_vh, edge);
    const float radius =
        r <= b ? full * (r - d) / (b - d) : full + (edge - full) * (r - b) / (1.f - b);
    return dir * radius;
}
float trigger_strength(float raw, float threshold) {
    if (!std::isfinite(raw) || !std::isfinite(threshold) || threshold < 0 || threshold >= 1)
        return 0;
    return std::clamp((raw - threshold) / (1.f - threshold), 0.f, 1.f);
}

sim::Labels binding_labels(const model::ControlScheme &controls, const KeyLabels &layout) {
    sim::Labels out;
    for (const auto &action : controls.actions)
        if (const auto text = keys(action, layout, false); !text.empty())
            out.emplace(action.id.value, text);
    return out;
}
sim::Labels pad_labels(const model::ControlScheme &controls) {
    sim::Labels out;
    for (const auto &action : controls.actions)
        if (const auto text = keys(action, {}, true); !text.empty())
            out.emplace(action.id.value, text);
    return out;
}
} // namespace game
