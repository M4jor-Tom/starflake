#include "flight.hpp"
#include <algorithm>
#include <cmath>

namespace sim {
V vec(model::Vector3D value) { return {value.x, value.y, value.z}; }

model::Vector3D xyz(V value) { return {value.x, value.y, value.z}; }

Q rotation(const model::SpaceEntity &entity) {
    if (!entity.orientation)
        return {0, 0, 0, 1};
    const auto &q = *entity.orientation;
    return {q.x, q.y, q.z, q.w};
}

V velocity(const model::SpaceEntity &entity) {
    return entity.velocity ? vec(*entity.velocity) : V{};
}

float signed_axis(const std::vector<std::string_view> &held, std::string_view positive,
                  std::string_view negative) {
    const auto active = [&](std::string_view id) {
        return std::find(held.begin(), held.end(), id) != held.end();
    };
    return static_cast<float>(active(positive)) - static_cast<float>(active(negative));
}

Intent held_intent(const std::vector<std::string_view> &held) {
    return {{0, 0, signed_axis(held, "roll_left", "roll_right")},
            signed_axis(held, "thrust", "reverse"),
            std::find(held.begin(), held.end(), "fire") != held.end(),
            {signed_axis(held, "strafe_right", "strafe_left"),
             signed_axis(held, "strafe_up", "strafe_down")}};
}

void fly(model::Ship &ship, const model::ShipBlueprint &blueprint, Intent input,
         const model::FlightTuning &tuning, float dt) {
    const V turn = input.turn.limit_length(1);
    Q q = rotation(ship);
    if (turn.length_squared() > 0) {
        const Q delta{turn.normalized(), turn.length() * blueprint.turn_rate.value * dt};
        q = (q * delta).normalized();
    }

    V v = velocity(ship);
    const float dv = blueprint.acceleration.value * dt;
    const V thrust{input.strafe.x, input.strafe.y, -input.throttle};
    v = thrust == V{} ? v.move_toward(V{}, dv * tuning.drag_fraction)
                      : v + q.xform(thrust.limit_length(1)) * dv;
    v = v.limit_length(blueprint.max_speed.value);
    ship.orientation = model::Attitude{q.x, q.y, q.z, q.w};
    ship.velocity = xyz(v);
    ship.position = xyz(vec(ship.position) + v * dt);
}
} // namespace sim
