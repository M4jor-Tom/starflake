#pragma once
#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
#include <cstdint>
#include <functional>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <vector>

// A projectile as it was in the tick that launched it.
struct Launch {
    sim::Shot shot;
    int tick{};
};

// One tick of the last action: the camera before it and the pilot ship and camera after it.
struct Sample {
    sim::Camera camera_before, camera;
    model::PilotShip pilot;
};

// The state of one scenario: a fresh galaxy and documents that Context steps shape, the session
// started from them on first use, and what earlier steps observed.
struct World {
    static constexpr double dt = 1.0 / 60;

    nlohmann::json galaxy = fixture::core();
    Documents docs = fixture::docs();
    sim::Labels labels;
    std::optional<sim::Session> session;
    std::optional<sim::Session> before;  // the session as the last action found it
    std::optional<sim::Session> control; // a comparison world advanced alongside, if any
    std::vector<std::function<void(World &)>> staged;
    std::vector<Launch> launches;
    std::vector<Sample> samples;      // one per tick of the last action
    int elapsed{};                    // ticks run so far
    int mark{};                       // ticks run when the last action began
    std::string subject;              // ID of the entity the scenario follows
    std::uint64_t shot{};             // ID of the projectile the scenario follows
    sim::Intent intent;               // a raider's decision before the last tick
    model::RaiderShip raider_start{}; // a staged raider, restored before each placement

    // The session, started from the galaxy and documents on first use, then staged edits applied.
    sim::Session &game();
    // Steps the session `count` fixed ticks with the same input, recording samples and launches.
    void ticks(int count, sim::Intent input);
    // Begins an action: remembers the session as it is and clears the per-action samples.
    void act();
    // Applies an edit to the started session, or defers it until the session starts.
    void stage(std::function<void(World &)> edit);
    // The galaxy, which can change only before the session starts.
    nlohmann::json &setup();
    // A documents entry as JSON, read independently of the session.
    nlohmann::json doc(const std::string &name) const;
    // A design slot such as "camera.offset" or "session.starting_system", read from its document.
    nlohmann::json slot(std::string_view path) const;
    double number(std::string_view path) const;
};

struct Rule {
    std::string uri, role;
    std::regex phrase;
    void (*run)(World &, const std::smatch &);
};
using Rules = std::vector<Rule>;
using M = const std::smatch &;

// Binds a full-text phrase to a role, in every feature or, with a URI, in that feature only.
void add(Rules &rules, const char *uri, const char *role, const char *phrase,
         void (*run)(World &, const std::smatch &));

void travel_steps(Rules &rules);
void motion_steps(Rules &rules);
float sight_radius(const World &w, std::string_view level);
void combat_steps(Rules &rules);
void display_steps(Rules &rules);

// A captured decimal number; the phrase pattern decides its shape.
double num(const std::ssub_match &match);
// The row of a galaxy or document list with that "id".
nlohmann::json &row(nlohmann::json &rows, const std::string &id);
const nlohmann::json &row(const nlohmann::json &rows, const std::string &id);
// The starting ship blueprint and star system rows of the galaxy, before the session starts.
nlohmann::json &blueprint(World &w);
nlohmann::json &home(World &w);
// Rows of the galaxy as the session uses them.
const nlohmann::json &blueprint_of(const World &w, const std::string &id);
const nlohmann::json &system_of(const World &w, const std::string &id);
// The entity of the current star system with that ID, or null once it is gone.
const model::RaiderShip *raider(const sim::Session &s, const std::string &id);
const model::Asteroid *asteroid(const sim::Session &s, const std::string &id);
const model::FuelPod *pod(const sim::Session &s, const std::string &id);
const sim::Shot *projectile(const sim::Session &s, std::uint64_t id);
using fixture::near;
inline sim::V pos(const model::SpaceEntity &e) { return sim::vec(e.position); }
// An attitude turned about every axis, so that local and global axes differ.
sim::Q tilted();
void face(model::SpaceEntity &entity, sim::Q attitude);
// Away from the arrival point and tilted, at `speed` along the local direction.
void fly_tilted(World &w, double speed, sim::V local);
// Presses next_target until the route to that star system is selected.
void select_route(sim::Session &s, const std::string &id);
// The pilot ship flies away from the arrival point, then one real raider shot destroys it;
// `control` advances the same ticks without that shot.
void kill_pilot(World &w);
// The ship's pose turned from `from` to `to` by `angle` about the local axis carrying `probe`
// toward `toward`.
void turned(sim::Q from, sim::Q to, sim::V probe, sim::V toward, double angle);
