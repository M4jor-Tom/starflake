#pragma once
#include "Sim/hud.hpp"
#include <map>
#include <string>

namespace game {
// What each physical key prints on the active layout; missing letters use US names.
using KeyLabels = std::map<model::PhysicalKey, std::string>;
std::string us_name(model::PhysicalKey key);
// Resolve every action's alternatives in binding order, without engine state.
sim::Labels binding_labels(const model::ControlScheme &controls, const KeyLabels &layout);
} // namespace game
