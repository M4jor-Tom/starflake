#include "Sim/hud.hpp"
#include "Sim/session.hpp"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace sim {
namespace {
std::string number(float value, std::int32_t decimals) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(decimals) << value;
    return out.str();
}

std::string upper(std::string text) {
    for (auto &c : text)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}

std::string label(const model::Binding &binding, const Labels &labels) {
    if (binding.button)
        return "click";
    if (!binding.key)
        throw std::invalid_argument("controls.json: binding without key or button");
    switch (*binding.key) {
    case model::PhysicalKey::ARROW_UP:
        return "↑";
    case model::PhysicalKey::ARROW_DOWN:
        return "↓";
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
    return std::string(model::to_string(*binding.key)).substr(3); // "KeyW" prints W on US layouts
}

std::string value(const Session &s, model::HudField field,
                  const std::optional<model::StarSystemId> &target) {
    const auto &ship = s.pilot();
    const auto &here = s.catalog().system(ship.current_system);
    const auto &state = s.system();
    const auto decimals = s.spec().hud.number_decimals;
    using F = model::HudField;
    switch (field) {
    case F::SYSTEM_NAME:
        return here.name;
    case F::STAR_CLASS:
        return upper(model::to_string(here.star_class));
    case F::STRUCTURE_HP:
        return number(ship.structure.current_hp.value, decimals);
    case F::STRUCTURE_MAX_HP:
        return number(ship.structure.max_hp.value, decimals);
    case F::FUEL:
        return number(ship.fuel.value, decimals);
    case F::FUEL_CAPACITY:
        return number(s.catalog().ship(ship.ship_blueprint).fuel_capacity.value, decimals);
    case F::TARGET_NAME:
        return target ? s.catalog().system(*target).name : "";
    case F::FUEL_MISSING:
        return number(std::max(0.0f, here.jump_fuel_cost.value - ship.fuel.value), decimals);
    case F::JUMP_FUEL_COST:
        return number(here.jump_fuel_cost.value, decimals);
    case F::ASTEROID_COUNT:
        return std::to_string(state.asteroids.size());
    case F::RAIDER_COUNT:
        return std::to_string(state.raider_ships.size());
    case F::FUEL_POD_COUNT:
        return std::to_string(state.fuel_pods.size());
    }
    throw std::logic_error("unknown HUD field");
}

// Exactly one wording of the fuel line and of the jump route line is shown.
bool shown(const Session &s, std::string_view id) {
    const auto &ship = s.pilot();
    const bool full = ship.fuel.value >= s.catalog().ship(ship.ship_blueprint).fuel_capacity.value;
    const bool ready =
        ship.fuel.value >= s.catalog().system(ship.current_system).jump_fuel_cost.value;
    const bool route = s.target().has_value();
    if (id == "fuel")
        return !full;
    if (id == "fuel_tank_full")
        return full;
    if (id == "jump_route_ready")
        return route && ready;
    if (id == "jump_route_fuel_short")
        return route && !ready;
    if (id == "jump_route_none")
        return !route;
    return true;
}
} // namespace

std::string keys(const model::ControlAction &action, const Labels &labels) {
    std::string out;
    for (const auto &binding : action.bindings) {
        if (!out.empty())
            out += " or ";
        out += label(binding, labels);
    }
    return out;
}

std::string render(const Session &s, std::string_view text,
                   const std::optional<model::StarSystemId> &target) {
    return render_text(text, [&](std::string_view token) {
        constexpr std::string_view key = "key:";
        if (token.substr(0, key.size()) == key) {
            const auto &actions = s.spec().controls.actions;
            const auto action = std::find_if(actions.begin(), actions.end(), [&](const auto &row) {
                return row.id.value == token.substr(key.size());
            });
            if (action != actions.end())
                return keys(*action, s.labels());
        }
        model::HudField field{};
        if (model::from_string(std::string(token).c_str(), field))
            return value(s, field, target);
        throw std::invalid_argument("hud.json: unknown placeholder '" + std::string(token) + "'");
    });
}

std::vector<Readout> readouts(const Session &s) {
    std::vector<Readout> out;
    const auto target = s.target();
    for (const auto &row : s.spec().hud.readouts)
        if (shown(s, row.id.value))
            out.push_back({row.id, row.anchor, render(s, row.text, target)});
    return out;
}
} // namespace sim
