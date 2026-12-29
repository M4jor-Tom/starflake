#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

void camera_checks();
void motion_checks();
void bounds_and_pause_checks();
void combat_checks();
void encounter_checks();
void trip_check();
void display_checks();
void binding_checks();

namespace {
using nlohmann::json;

bool near(float a, float b) { return std::abs(a - b) < 0.001f; }

void travel() {
    auto session = fixture::start();
    const auto home = session.pilot().current_system;
    const auto id = session.system().asteroids.at(0).id;
    session.system().asteroids.at(0).integrity = model::Amount{7};
    session.pilot().fuel = model::Amount{150};
    session.press("jump");
    require(session.pilot().current_system.value == "alpha_centauri", "first route");
    require(session.pilot().fuel.value == 90, "departure price");
    session.press("jump");
    require(session.pilot().current_system.value == home.value, "return");
    require(session.system().asteroids.at(0).id.value == id.value, "same rock");
    require(session.system().asteroids.at(0).integrity.value == 7, "damage preserved");
}

void insufficient_fuel() {
    auto session = fixture::start();
    const auto before_system = session.pilot().current_system;
    session.pilot().fuel = model::Amount{59};
    session.pilot().position = {2, 3, 4};
    session.pilot().velocity = model::Vector3D{5, 6, 7};
    session.pilot().orientation = model::Attitude{1, 2, 3, 4};
    const auto displaced = session.pilot();
    session.press("jump");
    require(session.pilot().current_system.value == before_system.value, "failed jump system");
    require(session.pilot().fuel.value == 59, "failed jump fuel");
    require(session.pilot().position.x == displaced.position.x &&
                session.pilot().position.y == displaced.position.y &&
                session.pilot().position.z == displaced.position.z,
            "failed jump position");
    require(session.pilot().velocity && displaced.velocity &&
                session.pilot().velocity->x == displaced.velocity->x &&
                session.pilot().velocity->y == displaced.velocity->y &&
                session.pilot().velocity->z == displaced.velocity->z &&
                session.pilot().orientation && displaced.orientation &&
                session.pilot().orientation->x == displaced.orientation->x &&
                session.pilot().orientation->y == displaced.orientation->y &&
                session.pilot().orientation->z == displaced.orientation->z &&
                session.pilot().orientation->w == displaced.orientation->w,
            "failed jump attitude and velocity");
    require(session.pilot().structure.current_hp.value == displaced.structure.current_hp.value,
            "failed jump health");
    require(session.message_id == "jump_refused", "failed jump message");
}

void start_state() {
    auto session = fixture::start();
    const auto &ship = session.pilot();
    const auto &blueprint = session.catalog().ship(ship.ship_blueprint);
    require(ship.id.value == "ship-1" && ship.pilot.value == "pilot-1", "typed IDs");
    require(ship.current_system.value == "sol", "starting system");
    require(ship.structure.max_hp.value == blueprint.structure_max_hp.value &&
                ship.structure.current_hp.value == blueprint.structure_max_hp.value,
            "repaired start");
    require(ship.fuel.value == 0, "empty starting tank");
    require(near(ship.position.x, 0) && near(ship.position.y, 0) && near(ship.position.z, 500),
            "arrival position");
    require(ship.velocity && near(ship.velocity->x, 0) && near(ship.velocity->y, 0) &&
                near(ship.velocity->z, 0),
            "arrival velocity");
    require(ship.orientation && near(ship.orientation->w, 1), "identity orientation");
    require(session.system().asteroids.size() == 10 && session.system().raider_ships.size() == 2,
            "first visit population");
    const auto &definition = session.catalog().system(ship.current_system);
    std::size_t asteroid_index = 0;
    for (const auto &field : definition.asteroid_fields) {
        const auto &type = session.catalog().asteroid(field.asteroid_type);
        for (std::int32_t i = 0; i < field.count; ++i) {
            const auto &asteroid = session.system().asteroids.at(asteroid_index++);
            const auto &position = asteroid.position;
            const auto dx = position.x - field.center.x;
            const auto dy = position.y - field.center.y;
            const auto dz = position.z - field.center.z;
            require(asteroid.asteroid_type.value == type.id.value &&
                        asteroid.integrity.value == type.max_integrity.value,
                    "asteroid type and max integrity");
            require(dx * dx + dy * dy + dz * dz <= field.radius.value * field.radius.value + 0.01f,
                    "asteroid region bounds");
        }
    }
    std::size_t raider_index = 0;
    for (const auto &pack : definition.raider_packs) {
        const auto &type = session.catalog().raider(pack.raider_type);
        const auto &raider_blueprint = session.catalog().ship(type.ship_blueprint);
        for (std::int32_t i = 0; i < pack.count; ++i) {
            const auto &raider = session.system().raider_ships.at(raider_index++);
            const auto &position = raider.position;
            const auto dx = position.x - pack.center.x;
            const auto dy = position.y - pack.center.y;
            const auto dz = position.z - pack.center.z;
            require(raider.raider_type.value == type.id.value &&
                        raider.structure.current_hp.value ==
                            raider_blueprint.structure_max_hp.value &&
                        raider.structure.max_hp.value == raider_blueprint.structure_max_hp.value,
                    "raider type and maximum structure");
            require(dx * dx + dy * dy + dz * dz <= pack.radius.value * pack.radius.value + 0.01f,
                    "raider region bounds");
        }
    }
    require(session.message_id == "welcome" && session.message_left > 0, "welcome message");
}

void configured_start_and_ship() {
    auto documents = fixture::docs();
    auto session_doc = json::parse(documents.at("session"));
    session_doc["starting_system"] = "alpha_centauri";
    session_doc["starting_ship_blueprint"] = "gunship";
    documents["session"] = session_doc.dump();
    auto session = fixture::start(fixture::core(), documents);
    require(session.pilot().current_system.value == "alpha_centauri", "configured start system");
    require(session.pilot().ship_blueprint.value == "gunship", "configured ship blueprint");
    require(session.system().asteroids.size() == 11 && session.system().raider_ships.size() == 4,
            "configured start system population");
}

void region_population() {
    auto galaxy = fixture::core();
    auto fields = galaxy["star_systems"][0]["asteroid_fields"];
    galaxy["star_systems"][0]["asteroid_fields"].push_back(fields[0]);
    auto session = fixture::start(galaxy, fixture::docs());
    require(session.system().asteroids.size() == 20, "duplicate-type fields spawn independently");
    for (std::size_t i = 0; i < session.system().asteroids.size(); ++i)
        require(session.system().asteroids[i].id.value == "sol-asteroid-" + std::to_string(i),
                "stable running asteroid IDs");

    galaxy = fixture::core();
    galaxy["star_systems"][0]["asteroid_fields"][0]["radius"] = 0;
    session = fixture::start(galaxy, fixture::docs());
    for (std::size_t i = 0; i < 10; ++i) {
        const auto &position = session.system().asteroids[i].position;
        require(near(position.x, 600) && near(position.y, 0) && near(position.z, -900),
                "zero-radius field center");
    }
}

// Both current systems hold as many asteroids and raiders, at the same places. A failure
// reads `what`, then which of the two differs.
void require_same_layout(const sim::Session &first, const sim::Session &second,
                         const std::string &what) {
    const auto at = [](const auto &a, const auto &b) {
        return sim::vec(a.position) == sim::vec(b.position);
    };
    const auto &a = first.system();
    const auto &b = second.system();
    require(std::equal(a.asteroids.begin(), a.asteroids.end(), b.asteroids.begin(),
                       b.asteroids.end(), at),
            (what + ": asteroids differ").c_str());
    require(std::equal(a.raider_ships.begin(), a.raider_ships.end(), b.raider_ships.begin(),
                       b.raider_ships.end(), at),
            (what + ": raiders differ").c_str());
}

void same_seed() {
    auto galaxy = fixture::core();
    auto documents = fixture::docs();
    auto first = fixture::start(galaxy, documents, 77);
    auto second = fixture::start(galaxy, documents, 77);
    require_same_layout(first, second, "same seed");
}

// A revisit reuses the system it left and draws nothing from the session's random stream, so
// Barnard's Star, first reached after Alpha Centauri, lays out the same with or without a detour.
void revisits_reuse_state() {
    auto direct = fixture::start();
    auto detour = fixture::start();
    direct.pilot().fuel = detour.pilot().fuel = model::Amount{10000};
    for (const char *action : {"jump", "jump", "next_target", "jump"})
        direct.press(action);
    for (const char *action : {"jump", "jump", "jump", "jump", "next_target", "jump"})
        detour.press(action);
    require(direct.system().star_system.value == "barnards_star" &&
                detour.system().star_system.value == "barnards_star",
            "a system first reached after another one gets its own state");
    require_same_layout(direct, detour, "a detour before a first visit");
}

void empty_regions_and_routes() {
    auto galaxy = fixture::core();
    galaxy["star_systems"][0]["asteroid_fields"] = json::array();
    galaxy["star_systems"][0]["raider_packs"] = json::array();
    galaxy["star_systems"][0]["jump_targets"] = json::array();
    auto session = fixture::start(galaxy, fixture::docs());
    const auto ship = session.pilot();
    require(session.system().asteroids.empty() && session.system().raider_ships.empty(),
            "empty regions");
    require(!session.target(), "empty route target");
    session.press("next_target");
    session.press("jump");
    require(session.pilot().current_system.value == ship.current_system.value &&
                session.pilot().fuel.value == ship.fuel.value,
            "empty route commands do nothing");
}

void target_wrap_and_exact_cost() {
    auto session = fixture::start();
    const auto initial = session.target();
    require(initial && initial->value == "alpha_centauri", "first target");
    session.press("next_target");
    require(session.target() && session.target()->value == "barnards_star", "next target");
    session.press("next_target");
    require(session.target() && session.target()->value == initial->value,
            "target selection wraps");
    session.pilot().fuel = model::Amount{60};
    const auto target = session.target();
    session.press("jump");
    require(session.pilot().current_system.value == target->value, "exact-cost jump");
    require(session.pilot().fuel.value == 0, "exact-cost debit");
    require(session.selected == 0, "jump resets target selection");
    require(session.message_id == "jumped", "successful jump message");
}

void arrival_resets_pose_only() {
    auto session = fixture::start();
    auto &ship = session.pilot();
    ship.position = {2, 3, 4};
    ship.velocity = model::Vector3D{5, 6, 7};
    ship.orientation = model::Attitude{1, 2, 3, 4};
    ship.fuel = model::Amount{19};
    ship.structure.current_hp = model::Amount{11};
    session.arrive();
    require(near(ship.position.x, 0) && near(ship.position.y, 0) && near(ship.position.z, 500),
            "arrival position reset");
    require(ship.velocity && near(ship.velocity->x, 0) && near(ship.velocity->y, 0) &&
                near(ship.velocity->z, 0),
            "arrival velocity reset");
    require(ship.orientation && near(ship.orientation->x, 0) && near(ship.orientation->y, 0) &&
                near(ship.orientation->z, 0) && near(ship.orientation->w, 1),
            "arrival orientation reset");
    require(ship.fuel.value == 19 && ship.structure.current_hp.value == 11,
            "arrival preserves ship state");
}

void unknown_ids() {
    auto session = fixture::start();
    try {
        session.press("unknown");
        require(false, "unknown action rejected");
    } catch (const std::invalid_argument &) {
    }
    try {
        session.choose("unknown");
        require(false, "unknown menu choice rejected");
    } catch (const std::invalid_argument &) {
    }
}

void pause_and_menu() {
    auto session = fixture::start();
    session.press("pause");
    session.press("next_target");
    require(session.paused && session.selected == 0, "paused input");
    session.choose("resume");
    session.press("next_target");
    require(!session.paused && session.selected == 1, "selection resumes");
    session.choose("quit");
    require(!session.quit, "menu choices ignored while closed");
    session.press("pause");
    session.choose("quit");
    require(session.quit, "quit selected from open menu");
}

void hosting_mode_validation() {
    auto documents = fixture::docs();
    auto session_doc = json::parse(documents.at("session"));
    session_doc["hosting_mode"] = "player_hosted";
    documents["session"] = session_doc.dump();
    auto catalog = load_galaxy(fixture::core().dump());
    auto spec = load_spec(documents, catalog);
    require(spec.session.hosting_mode == model::HostingMode::PLAYER_HOSTED,
            "known hosting enum loads");
    try {
        sim::Session session{std::move(catalog), std::move(spec), 1};
        (void)session;
        require(false, "unsupported hosting mode rejected");
    } catch (const std::invalid_argument &error) {
        const std::string message = error.what();
        require(message.find("session.json") != std::string::npos &&
                    message.find("hosting_mode") != std::string::npos &&
                    message.find("player_hosted") != std::string::npos,
                "hosting diagnostic");
    }
}

void revisit_after_vector_growth() {
    auto galaxy = fixture::core();
    auto &systems = galaxy["star_systems"];
    auto home = systems[0];
    json routes = json::array();
    constexpr int visits = 18;
    for (int i = 0; i < visits; ++i) {
        auto neighbor = systems[1];
        const auto id = "growth-" + std::to_string(i);
        neighbor["id"] = id;
        neighbor["name"] = id;
        neighbor["jump_targets"] = json::array({"sol"});
        systems.push_back(std::move(neighbor));
        routes.push_back(id);
    }
    home["jump_targets"] = routes;
    systems[0] = std::move(home);
    auto session = fixture::start(galaxy, fixture::docs());
    const auto first_id = session.system().asteroids.front().id.value;
    session.system().asteroids.front().integrity = model::Amount{7};
    session.pilot().fuel = model::Amount{10000};
    for (int i = 0; i < visits; ++i) {
        for (int next = 0; next < i; ++next)
            session.press("next_target");
        session.press("jump");
        require(session.pilot().current_system.value == "growth-" + std::to_string(i),
                "growth destination");
        session.press("jump");
        require(session.pilot().current_system.value == "sol", "growth return");
    }
    require(session.system().asteroids.front().id.value == first_id, "revisit stable ID");
    require(session.system().asteroids.front().integrity.value == 7, "revisit preserved damage");
}

void run(const char *name, void (*test)()) {
    test();
    std::cout << "edges: " << name << " passed\n";
}
} // namespace

int main() {
    try {
        run("encounter_checks", encounter_checks);
        run("combat_checks", combat_checks);
        run("trip_check", trip_check);
        run("display_checks", display_checks);
        run("binding_checks", binding_checks);
        run("camera_checks", camera_checks);
        run("motion_checks", motion_checks);
        run("bounds_and_pause_checks", bounds_and_pause_checks);
        run("travel", travel);
        run("insufficient_fuel", insufficient_fuel);
        run("start_state", start_state);
        run("configured_start_and_ship", configured_start_and_ship);
        run("region_population", region_population);
        run("same_seed", same_seed);
        run("revisits_reuse_state", revisits_reuse_state);
        run("empty_regions_and_routes", empty_regions_and_routes);
        run("target_wrap_and_exact_cost", target_wrap_and_exact_cost);
        run("arrival_resets_pose_only", arrival_resets_pose_only);
        run("unknown_ids", unknown_ids);
        run("pause_and_menu", pause_and_menu);
        run("hosting_mode_validation", hosting_mode_validation);
        run("revisit_after_vector_growth", revisit_after_vector_growth);
    } catch (const std::exception &error) {
        std::cerr << "edges: " << error.what() << '\n';
        return 1;
    }
}
