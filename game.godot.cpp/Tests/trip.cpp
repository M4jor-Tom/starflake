#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// A test-only pilot that earns a Sol -> Alpha Centauri -> Sol round trip in the shipped world,
// using only step() and press() after construction.
namespace {
constexpr float dt = 1.0f / 60;
constexpr int budget = 36000;

struct Goal {
    std::string id;
    sim::V at;
    float radius{}; // zero for a pod
};

// Far enough from every raider that neither the goal nor a pilot near it is detected.
bool safe(const sim::Session &s, sim::V at) {
    return std::none_of(
        s.system().raider_ships.begin(), s.system().raider_ships.end(), [&](const auto &r) {
            const float detection = s.catalog().raider(r.raider_type).detection_range.value;
            return (sim::vec(r.position) - at).length() < detection + 150;
        });
}

// The closest safe rock or loose pod, ties broken by stable ID.
std::optional<Goal> choose(const sim::Session &s) {
    const auto me = sim::vec(s.pilot().position);
    std::optional<Goal> best;
    float best_distance = std::numeric_limits<float>::infinity();
    const auto consider = [&](const std::string &id, sim::V at, float radius) {
        const float d = (at - me).length();
        if (!safe(s, at) || d > best_distance || (d == best_distance && id > best->id))
            return;
        best = Goal{id, at, radius};
        best_distance = d;
    };
    for (const auto &pod : s.system().fuel_pods)
        consider(pod.id.value, sim::vec(pod.position), 0);
    for (const auto &rock : s.system().asteroids)
        consider(rock.id.value, sim::vec(rock.position),
                 s.catalog().asteroid(rock.asteroid_type).radius.value);
    return best;
}

// Turns at most one tick toward the goal, thrusts when lined up, coasts early enough for drag
// to stop it short of the goal, and fires at a rock that is in range and in line.
sim::Intent toward(const sim::Session &s, const Goal &goal) {
    const auto &ship = s.pilot();
    const auto &bp = s.catalog().ship(ship.ship_blueprint);
    const sim::V offset = goal.at - sim::vec(ship.position);
    const float distance = offset.length();
    if (distance == 0)
        return {};
    const sim::V local = sim::rotation(ship).inverse().xform(offset / distance);
    const float turn = bp.turn_rate.value * dt;
    const float yaw = std::clamp(std::atan2(-local.x, -local.z) / turn, -1.0f, 1.0f);
    const float pitch = std::clamp(std::asin(std::clamp(local.y, -1.0f, 1.0f)) / turn, -1.0f, 1.0f);
    const float off_nose = std::acos(std::clamp(-local.z, -1.0f, 1.0f));
    const float speed = sim::velocity(ship).length();
    const float drag = bp.acceleration.value * s.spec().tuning.flight.drag_fraction;
    const float stop_at = goal.radius > 0 ? 700.0f : 100.0f;
    const bool lined_up = off_nose < 0.05f;
    const float throttle =
        lined_up && distance - stop_at > speed * speed / (2 * drag) + speed * dt ? 1.0f : 0.0f;
    const float range = s.catalog().weapon(bp.weapons.front()).max_range.value;
    const bool fire = goal.radius > 0 && distance < range - goal.radius &&
                      off_nose < 0.5f * goal.radius / distance;
    return {{pitch, yaw, 0}, throttle, fire};
}

struct Trip {
    sim::Session s = fixture::start();
    std::vector<std::string> route{s.pilot().current_system.value};
    std::vector<float> debits;
    std::size_t sol_rocks_at_departure{};
    std::ostringstream log;
    bool destroyed{}, collected{};

    [[noreturn]] void fail(int tick, const std::string &why, const std::optional<Goal> &goal) {
        const auto at = sim::vec(s.pilot().position);
        log << "tick " << tick << ": " << why << " in " << s.pilot().current_system.value
            << ", fuel " << s.pilot().fuel.value << ", goal " << (goal ? goal->id : "none")
            << ", at " << at.x << ' ' << at.y << ' ' << at.z << ", speed "
            << sim::velocity(s.pilot()).length();
        throw std::runtime_error(log.str());
    }

    // Sol is farmed out (or the tank filled) before leaving; elsewhere, leave once the fare is in.
    bool ready(const std::optional<Goal> &goal) {
        const auto &ship = s.pilot();
        const float fare = s.catalog().system(ship.current_system).jump_fuel_cost.value;
        const float capacity = s.catalog().ship(ship.ship_blueprint).fuel_capacity.value;
        if (ship.fuel.value < fare)
            return false;
        return route.size() > 1 || !goal || ship.fuel.value >= capacity;
    }

    void jump(int tick) {
        const float before = s.pilot().fuel.value;
        if (route.size() == 1)
            sol_rocks_at_departure = s.system().asteroids.size();
        s.press("jump");
        debits.push_back(before - s.pilot().fuel.value);
        route.push_back(s.pilot().current_system.value);
        log << "tick " << tick << ": jumped to " << route.back() << " with " << s.pilot().fuel.value
            << " fuel\n";
        if (!s.shots.empty())
            fail(tick, "shots carried through a jump", std::nullopt);
    }

    void fly(int tick, const std::optional<Goal> &goal) {
        if (!goal)
            fail(tick, "stranded", goal);
        const auto rocks = s.system().asteroids.size();
        const float fuel = s.pilot().fuel.value;
        s.step(dt, toward(s, *goal));
        destroyed = destroyed || s.system().asteroids.size() < rocks;
        collected = collected || s.pilot().fuel.value > fuel;
    }

    void run() {
        for (int tick = 0; route.size() < 3; ++tick) {
            const auto goal = choose(s);
            if (tick == budget)
                fail(tick, "out of ticks", goal);
            if (ready(goal))
                jump(tick);
            else
                fly(tick, goal);
        }
    }
};
} // namespace

void trip_check() {
    Trip trip;
    trip.run();
    const auto &s = trip.s;
    require(trip.route == std::vector<std::string>{"sol", "alpha_centauri", "sol"},
            "Sol -> Alpha Centauri -> Sol");
    require(trip.debits == std::vector<float>{60, 90}, "departure debits of 60 and 90");
    require(s.next_shot > 0 && trip.destroyed && trip.collected, "real shots, kills and pickups");
    require(trip.sol_rocks_at_departure < 10 &&
                s.system().asteroids.size() == trip.sol_rocks_at_departure,
            "Sol stays depleted");
}
