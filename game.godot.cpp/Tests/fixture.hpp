#pragma once
#include "Design/spec.hpp"
#include "Domain/catalog.hpp"
#include "Sim/session.hpp"
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace fixture {
using nlohmann::json;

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
