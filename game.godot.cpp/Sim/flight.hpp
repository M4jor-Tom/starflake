#pragma once
#include "Generated/model.hpp"
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <string_view>
#include <vector>

namespace sim {
using V = godot::Vector3;
using Q = godot::Quaternion;

V vec(model::Vector3D value);
model::Vector3D xyz(V value);
Q rotation(const model::SpaceEntity &entity);
// The way an entity faces: its forward axis, -Z.
inline V nose(const model::SpaceEntity &e) { return rotation(e).xform(V{0, 0, -1}); }
V velocity(const model::SpaceEntity &entity);
float signed_axis(const std::vector<std::string_view> &held, std::string_view positive,
                  std::string_view negative);
struct Intent {
    V turn{};
    float throttle{};
    bool fire{};
    godot::Vector2 strafe{}; // ship-local right and up
};
Intent held_intent(const std::vector<std::string_view> &held);
void fly(model::Ship &ship, const model::ShipBlueprint &blueprint, Intent input,
         const model::FlightTuning &tuning, float dt);
} // namespace sim
