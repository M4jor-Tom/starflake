#pragma once
#include "Sim/hud.hpp"
#include <godot_cpp/variant/vector2.hpp>
#include <map>
#include <string>

namespace game {
// What each physical key prints on the active layout; missing letters use US names.
using KeyLabels = std::map<model::PhysicalKey, std::string>;
std::string us_name(model::PhysicalKey key);
godot::Vector2 sight_limit(godot::Vector2 viewport, godot::Vector2 inset);
godot::Vector2 relative_sight(godot::Vector2 from, godot::Vector2 delta, float gain,
                              godot::Vector2 limit);
godot::Vector2 stick_sight(godot::Vector2 raw, const model::AimStick &binding, float full_vh,
                           godot::Vector2 limit);
float trigger_strength(float raw, float threshold);
// Resolve every action's alternatives in binding order, without engine state.
sim::Labels binding_labels(const model::ControlScheme &controls, const KeyLabels &layout);
sim::Labels pad_labels(const model::ControlScheme &controls);
} // namespace game
