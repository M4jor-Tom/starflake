#include "Sim/session.hpp"
#include <algorithm>

namespace sim {
Intent decide(const model::RaiderShip &raider, const model::PilotShip &pilot,
              const Catalog &catalog, const model::RaiderAiTuning &tuning) {
    const auto &type = catalog.raider(raider.raider_type);
    const V to_pilot = vec(pilot.position) - vec(raider.position);
    const float distance = to_pilot.length();
    if (distance >= type.detection_range.value)
        return {};

    const Q attitude = rotation(raider);
    const V local = attitude.inverse().xform(to_pilot.normalized()); // zero when coincident
    const float gain = tuning.steering_gain;
    const V turn = local.z > 0 ? V{0, local.x >= 0 ? -1.0f : 1.0f, 0}
                               : V{std::clamp(local.y * gain, -1.0f, 1.0f),
                                   std::clamp(-local.x * gain, -1.0f, 1.0f), 0};
    float longest = 0;
    for (const auto &weapon : catalog.ship(type.ship_blueprint).weapons)
        longest = std::max(longest, catalog.weapon(weapon).max_range.value);
    const bool aimed = attitude.xform(V{0, 0, -1}).angle_to(to_pilot) < tuning.aim_cone;
    return {turn, distance > type.keep_distance.value ? 1.0f : 0.0f, distance < longest && aimed};
}

// Each raider fires from where it starts the tick, then flies; raiders ignore system bounds.
void Session::update_raiders(double dt) {
    for (auto &raider : system().raider_ships) {
        const auto &blueprint = catalog_.ship(catalog_.raider(raider.raider_type).ship_blueprint);
        const auto intent = decide(raider, pilot(), catalog_, spec_.tuning.raider_ai);
        fire(raider, blueprint, raider.id.value, false, intent.fire, dt);
        fly(raider, blueprint, intent, spec_.tuning.flight, static_cast<float>(dt));
    }
}
} // namespace sim
