#include "Game/bindings.hpp"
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

std::string keys(const model::ControlAction &action, const KeyLabels &labels) {
    std::string out;
    for (const auto &binding : action.bindings) {
        if (!out.empty())
            out += " or ";
        out += label(binding, labels);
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

sim::Labels binding_labels(const model::ControlScheme &controls, const KeyLabels &layout) {
    sim::Labels out;
    for (const auto &action : controls.actions)
        out.emplace(action.id.value, keys(action, layout));
    return out;
}
} // namespace game
