#pragma once
#include "Design/spec.hpp"
#include "Domain/catalog.hpp"
#include "Sim/session.hpp"
#include <cstdint>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>

namespace fixture {
using nlohmann::json;

// One fixed tick of the game loop.
constexpr double tick = 1.0 / 60;

inline bool near(sim::V a, sim::V b, float tolerance = 1e-3f) {
    return (a - b).length() < tolerance;
}

// Adds a fuel pod to the current star system.
inline void add_pod(sim::Session &s, const std::string &id, sim::V at, float fuel) {
    model::FuelPod pod{};
    pod.id = model::FuelPodId{id};
    pod.position = sim::xyz(at);
    pod.fuel_amount = model::Amount{fuel};
    s.system().fuel_pods.push_back(pod);
}

// Launches a projectile from `from` at `velocity` and returns its ID.
inline std::uint64_t shoot(sim::Session &s, sim::V from, sim::V velocity, bool by_pilot = true,
                           const std::string &weapon = "pulse_laser") {
    s.shots.push_back(
        {++s.next_shot, model::WeaponBlueprintId{weapon}, by_pilot, from, from, velocity});
    return s.next_shot;
}

inline json core() {
    std::ifstream input("content/Generated/core.json");
    if (!input)
        throw std::runtime_error("cannot read content/Generated/core.json");
    return json::parse(input);
}

inline Documents docs() {
    Documents result;
    for (const auto *name : {"controls", "tuning", "camera", "hud", "menus", "session"}) {
        std::ifstream input(std::string("spec/") + name + ".json");
        if (!input)
            throw std::runtime_error(std::string("cannot read spec/") + name + ".json");
        result.emplace(name, std::string(std::istreambuf_iterator<char>(input), {}));
    }
    return result;
}

inline sim::Session start(const json &galaxy, const Documents &documents, std::uint32_t seed = 1,
                          sim::Labels labels = {}) {
    auto catalog = load_galaxy(galaxy.dump());
    auto spec = load_spec(documents, catalog);
    return sim::Session{std::move(catalog), std::move(spec), seed, std::move(labels)};
}

inline sim::Session start() { return start(core(), docs()); }

// A session whose current system holds nothing but the pilot ship, moved to the star.
inline sim::Session empty(const json &galaxy = core()) {
    auto s = start(galaxy, docs());
    s.system().asteroids.clear();
    s.system().raider_ships.clear();
    s.pilot().position = {};
    return s;
}
} // namespace fixture
