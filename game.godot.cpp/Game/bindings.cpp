#include "Game/bindings.hpp"
#include <stdexcept>

namespace game {
namespace {
std::string label(const model::Binding &binding, const KeyLabels &labels) {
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

sim::Labels binding_labels(const model::ControlScheme &controls, const KeyLabels &layout) {
    sim::Labels out;
    for (const auto &action : controls.actions)
        out.emplace(action.id.value, keys(action, layout));
    return out;
}
} // namespace game
