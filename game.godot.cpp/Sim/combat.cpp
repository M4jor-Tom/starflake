#include "Sim/session.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace sim {
namespace {
double dot(V a, V b) {
    return static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y +
           static_cast<double>(a.z) * b.z;
}
double length(V value) { return std::sqrt(dot(value, value)); }
double entry(V from, V step, V center, float radius) {
    const V v = center - from;
    const double gap = dot(v, v) - static_cast<double>(radius) * radius;
    if (gap <= 0)
        return 0;
    const double proj = dot(v, step);
    const double disc = proj * proj - dot(step, step) * gap;
    if (proj <= 0 || disc < 0)
        return std::numeric_limits<double>::infinity();
    return gap / (proj + std::sqrt(disc));
}
} // namespace

void Session::fire(const model::Ship &ship, const model::ShipBlueprint &blueprint,
                   const std::string &id, bool by_pilot, bool held, double dt) {
    const V nose = rotation(ship).xform(V{0, 0, -1});
    for (std::size_t i = 0; i < blueprint.weapons.size(); ++i) {
        const auto &weapon = catalog_.weapon(blueprint.weapons[i]);
        auto &left = cooldowns_[{id, i}];
        if (!ready(left, weapon.fire_rate.value, held, dt))
            continue;
        const V muzzle = vec(ship.position) + nose * (spec_.tuning.flight.ship_hit_radius.value +
                                                      spec_.tuning.flight.muzzle_clearance.value);
        shots.push_back({++next_shot, weapon.id, by_pilot, muzzle, muzzle,
                         velocity(ship) + nose * weapon.projectile_speed.value});
    }
}

Session::Hit Session::first_hit(const Shot &shot, V step, double limit) const {
    Hit best{Target::none, 0, std::numeric_limits<double>::infinity()};
    const auto consider = [&](model::Vector3D center, float radius, Target target, std::size_t i) {
        const double fraction = entry(shot.position, step, vec(center), radius);
        if (fraction <= limit && fraction < best.fraction)
            best = {target, i, fraction};
    };
    const float ship_radius = spec_.tuning.flight.ship_hit_radius.value;
    if (!shot.by_pilot) {
        consider(pilot().position, ship_radius, Target::pilot, 0);
        return best;
    }
    const auto &rocks = system().asteroids;
    for (std::size_t i = 0; i < rocks.size(); ++i)
        consider(rocks[i].position, catalog_.asteroid(rocks[i].asteroid_type).radius.value,
                 Target::asteroid, i);
    const auto &raiders = system().raider_ships;
    for (std::size_t i = 0; i < raiders.size(); ++i)
        consider(raiders[i].position, ship_radius, Target::raider, i);
    return best;
}

void Session::drop(model::Vector3D at, model::Amount yield, std::uint64_t shot) {
    model::FuelPod pod{};
    pod.id = model::FuelPodId{pilot().current_system.value + "-fuelpod-" + std::to_string(shot)};
    pod.position = at;
    pod.fuel_amount = yield;
    system().fuel_pods.push_back(std::move(pod));
}

void Session::strike(const Hit &hit, model::Amount damage, std::uint64_t shot) {
    const auto at = static_cast<std::ptrdiff_t>(hit.index);
    if (hit.target == Target::asteroid) {
        auto &rocks = system().asteroids;
        auto &rock = rocks[hit.index];
        sim::damage(rock.integrity, damage);
        if (rock.integrity.value > 0)
            return;
        drop(rock.position, catalog_.asteroid(rock.asteroid_type).fuel_yield, shot);
        rocks.erase(rocks.begin() + at);
    } else if (hit.target == Target::raider) {
        auto &raiders = system().raider_ships;
        auto &raider = raiders[hit.index];
        sim::damage(raider.structure.current_hp, damage);
        if (raider.structure.current_hp.value > 0)
            return;
        drop(raider.position, catalog_.raider(raider.raider_type).fuel_yield, shot);
        const auto &id = raider.id.value;
        cooldowns_.erase(cooldowns_.lower_bound({id, 0}),
                         cooldowns_.upper_bound({id, std::numeric_limits<std::size_t>::max()}));
        raiders.erase(raiders.begin() + at);
    } else {
        auto &ship = pilot();
        sim::damage(ship.structure.current_hp, damage);
        if (ship.structure.current_hp.value > 0)
            return;
        ship.structure.current_hp = ship.structure.max_hp;
        arrive();
        flash("ship_destroyed", target());
    }
}

// Sweeps each shot along this tick's step, capped at its remaining range; survivors compact once.
void Session::resolve(double dt) {
    std::vector<Shot> survivors;
    survivors.reserve(shots.size());
    for (auto shot : shots) {
        const auto &weapon = catalog_.weapon(shot.weapon);
        const V step = shot.velocity * static_cast<float>(dt);
        const double range = weapon.max_range.value;
        const double remaining = std::max(0.0, range - length(shot.position - shot.origin));
        const double step_length = length(step);
        const double limit = step_length == 0 ? 0 : std::min(1.0, remaining / step_length);
        const auto hit = first_hit(shot, step, limit);
        if (hit.target != Target::none) {
            impacts.push_back(shot.position + step * static_cast<float>(hit.fraction));
            strike(hit, weapon.damage, shot.id);
            continue;
        }
        shot.position += step;
        if (length(shot.position - shot.origin) <= range)
            survivors.push_back(std::move(shot));
    }
    shots = std::move(survivors);
}

void Session::scoop(float dt) {
    auto &ship = pilot();
    const auto &blueprint = catalog_.ship(ship.ship_blueprint);
    for (std::size_t i = 0; i < system().fuel_pods.size();) {
        if (ship.fuel.value >= blueprint.fuel_capacity.value)
            break;
        auto &pod = system().fuel_pods[i];
        const V at = vec(ship.position);
        const V position = vec(pod.position);
        const float distance = (position - at).length();
        if (distance < blueprint.scoop_radius.value) {
            ship.fuel.value =
                std::min(blueprint.fuel_capacity.value, ship.fuel.value + pod.fuel_amount.value);
            system().fuel_pods.erase(system().fuel_pods.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            if (distance < blueprint.tractor_range.value)
                pod.position = xyz(position.move_toward(at, blueprint.tractor_speed.value * dt));
            ++i;
        }
    }
}
} // namespace sim
