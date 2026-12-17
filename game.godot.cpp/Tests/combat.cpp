#include "Sim/combat.hpp"
#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {
using nlohmann::json;
constexpr double tick = 1.0 / 60;

// A session whose current system holds nothing but the pilot ship, moved to the star.
sim::Session empty(const json &galaxy = fixture::core()) {
    auto s = fixture::start(galaxy, fixture::docs());
    s.system().asteroids.clear();
    s.system().raider_ships.clear();
    s.pilot().position = {};
    return s;
}

std::string add_rock(sim::Session &s, sim::V at, const char *type = "ice_rock") {
    model::Asteroid rock{};
    rock.id = model::AsteroidId{"rock-" + std::to_string(s.system().asteroids.size())};
    rock.asteroid_type = model::AsteroidTypeId{type};
    rock.integrity = s.catalog().asteroid(rock.asteroid_type).max_integrity;
    rock.position = sim::xyz(at);
    s.system().asteroids.push_back(rock);
    return rock.id.value;
}

const model::Asteroid *rock(const sim::Session &s, const std::string &id) {
    const auto &rocks = s.system().asteroids;
    const auto found = std::find_if(rocks.begin(), rocks.end(),
                                    [&](const auto &row) { return row.id.value == id; });
    return found == rocks.end() ? nullptr : &*found;
}

bool damaged(const sim::Session &s, const std::string &id) {
    const auto *found = rock(s, id);
    return found == nullptr ||
           found->integrity.value < s.catalog().asteroid(found->asteroid_type).max_integrity.value;
}

std::uint64_t shoot(sim::Session &s, sim::V from, sim::V velocity, bool by_pilot = true,
                    const char *weapon = "pulse_laser") {
    s.shots.push_back(
        {++s.next_shot, model::WeaponBlueprintId{weapon}, by_pilot, from, from, velocity});
    return s.next_shot;
}

bool near(sim::V a, sim::V b) { return (a - b).length() < 0.001f; }

json with_weapon(const char *key, float value) {
    auto galaxy = fixture::core();
    galaxy["weapon_blueprints"][0][key] = value;
    return galaxy;
}

void firing() {
    auto s = fixture::start();
    const auto &bp = s.catalog().ship(s.pilot().ship_blueprint);
    const auto intent = sim::held_intent({"fire"});
    require(intent.fire, "held fire maps through flight intent");
    s.fire(s.pilot(), bp, s.pilot().id.value, true, intent.fire, tick);
    require(s.shots.size() == bp.weapons.size(), "first shot from each mount");
    const auto count = s.shots.size();
    s.fire(s.pilot(), bp, s.pilot().id.value, true, sim::held_intent({}).fire, tick);
    require(s.shots.size() == count, "release adds no shot");
    auto second = s.pilot();
    s.fire(second, bp, "other-ship", false, true, tick);
    require(s.shots.size() == count + bp.weapons.size(), "ship cooldowns independent");
}

void muzzle() {
    auto s = empty();
    s.pilot().velocity = model::Vector3D{1, 2, 3};
    s.pilot().orientation = model::Attitude{0, std::sqrt(0.5f), 0, std::sqrt(0.5f)};
    s.pilot().position = {10, 0, 0};
    s.step(tick, {{}, 1, true});
    require(s.shots.size() == 1, "one mount fires through step");
    const auto &shot = s.shots.front();
    require(near(shot.origin, {10 - 14, 0, 0}), "muzzle at old nose times hit radius + clearance");
    require(near(shot.velocity, {1 - 900, 2, 3}), "old velocity plus nose times speed");
    require(near(shot.position, shot.origin + shot.velocity * static_cast<float>(tick)),
            "shot advanced once in the firing tick");
}

void same_weapon_mounts() {
    auto galaxy = fixture::core();
    galaxy["ship_blueprints"][0]["weapons"] = json::array({"pulse_laser", "pulse_laser"});
    auto s = empty(galaxy);
    s.step(tick, {{}, 0, true});
    require(s.next_shot == 2, "both mounts fire on the first tick");
    std::size_t fired = 2;
    for (int i = 1; i < 120; ++i) {
        const auto before = s.next_shot;
        s.step(tick, {{}, 0, true});
        fired += s.next_shot - before;
    }
    require(fired == 20, "two mounts of one weapon each keep 5 shots/s");
}

void cooldown_survives_jump() {
    auto s = fixture::start();
    s.pilot().fuel = model::Amount{150};
    s.step(tick, {{}, 0, true});
    require(!s.shots.empty(), "fired before jump");
    s.pilot().fuel = model::Amount{0};
    s.press("jump");
    require(!s.shots.empty(), "refused jump keeps shots");
    s.pilot().fuel = model::Amount{60};
    s.press("jump");
    require(s.shots.empty() && s.impacts.empty(), "jump clears shots and impacts");
    const auto before = s.next_shot;
    s.step(tick, {{}, 0, true});
    require(s.next_shot == before, "cooldown kept across jump");
}

void raider_cooldown_pruned() {
    auto s = empty();
    model::RaiderShip raider{};
    raider.id = model::RaiderShipId{"raider-x"};
    raider.raider_type = model::RaiderTypeId{"pirate"};
    raider.structure = {model::Amount{10}, model::Amount{40}};
    raider.position = {0, 0, -400};
    s.system().raider_ships.push_back(raider);
    const auto &gun = s.catalog().ship(model::ShipBlueprintId{"raider"});
    s.fire(raider, gun, raider.id.value, false, true, tick);
    s.shots.clear();
    shoot(s, {0, 0, -380}, {0, 0, -900});
    s.step(tick, {});
    require(s.system().raider_ships.empty(), "lethal hit removes raider");
    require(s.system().fuel_pods.size() == 1 && s.system().fuel_pods[0].fuel_amount.value == 15,
            "raider drops its type's yield");
    require(near(sim::vec(s.system().fuel_pods[0].position), {0, 0, -400}), "pod at raider");
    s.shots.clear();
    s.fire(raider, gun, raider.id.value, false, true, tick);
    require(s.shots.size() == 1, "destroyed raider cooldown pruned");
}

void endpoint() {
    for (const bool at_range : {true, false}) {
        auto galaxy = with_weapon("max_range", at_range ? 5.0f : std::nextafter(5.0f, 0.0f));
        for (auto &type : galaxy["asteroid_types"])
            type["radius"] = 1;
        auto s = empty(galaxy);
        const auto id = add_rock(s, {4, 4, 0});
        shoot(s, {}, {6, 8, 0});
        s.step(1, {});
        require(s.shots.empty(), "hit or beyond range");
        require(damaged(s, id) == at_range, "endpoint");
    }
}

void nearer_surface(float near_x, const char *near_type, float far_x, bool reverse) {
    auto galaxy = fixture::core();
    galaxy["asteroid_types"][0]["radius"] = 23;
    galaxy["asteroid_types"][1]["radius"] = 50;
    auto s = empty(galaxy);
    std::string near_id, far_id;
    if (reverse) {
        far_id = add_rock(s, {far_x, 0, 0});
        near_id = add_rock(s, {near_x, 0, 0}, near_type);
    } else {
        near_id = add_rock(s, {near_x, 0, 0}, near_type);
        far_id = add_rock(s, {far_x, 0, 0});
    }
    shoot(s, {}, {1000, 0, 0});
    s.step(1, {});
    require(damaged(s, near_id) && !damaged(s, far_id), "only the first surface is hit");
    require(s.impacts.size() == 1 && s.shots.empty(), "one impact, shot spent");
}

void surfaces() {
    for (const bool reverse : {false, true}) {
        nearer_surface(150, "ice_rock", 300, reverse);
        // The comet's center is farther, but its surface (260) is nearer than the ice rock's (277).
        nearer_surface(310, "comet_core", 300, reverse);
    }
}

void inside_miss_and_tangent() {
    auto s = empty();
    const auto inside = add_rock(s, {100, 0, 0});
    shoot(s, {95, 0, 0}, {900, 0, 0});
    s.step(tick, {});
    require(damaged(s, inside) && near(s.impacts.at(0), {95, 0, 0}), "start inside hits at start");

    auto miss = empty();
    const auto aside = add_rock(miss, {100, 100, 0});
    shoot(miss, {}, {900, 0, 0});
    miss.step(1, {});
    require(!damaged(miss, aside) && near(miss.shots.at(0).position, {900, 0, 0}),
            "miss advances the full step");

    auto galaxy = fixture::core();
    galaxy["asteroid_types"][0]["radius"] = 1;
    auto touch = empty(galaxy);
    const auto tangent = add_rock(touch, {5, 1, 0});
    shoot(touch, {}, {10, 0, 0});
    touch.step(1, {});
    require(damaged(touch, tangent) && near(touch.impacts.at(0), {5, 0, 0}), "tangent hits");
}

void fast_and_stationary() {
    auto s = empty();
    const auto crossed = add_rock(s, {0, 0, -1000});
    shoot(s, {}, {0, 0, -100000});
    s.step(tick, {});
    require(damaged(s, crossed) && s.shots.empty(), "crossing a whole rock in one step hits");

    auto still = empty();
    const auto under = add_rock(still, {200, 0, 0});
    shoot(still, {300, 0, 0}, {});
    shoot(still, {200, 0, 0}, {});
    still.step(1, {});
    require(damaged(still, under), "a stationary shot inside a rock hits it");
    require(still.shots.size() == 1 && near(still.shots[0].position, {300, 0, 0}),
            "a stationary shot outside stays put without NaN");
}

void range_expiry() {
    auto s = empty(with_weapon("max_range", 10));
    shoot(s, {}, {5, 0, 0});
    s.step(1, {});
    s.step(1, {});
    require(s.shots.size() == 1, "kept at exactly max range");
    s.step(1, {});
    require(s.shots.empty() && s.impacts.empty(), "retired beyond range without a spark");
}

void dying_rock() {
    auto s = empty(with_weapon("damage", 40));
    const auto id = add_rock(s, {400, 0, 0});
    shoot(s, {370, 0, 0}, {900, 0, 0});
    const auto second = shoot(s, {370, 0, 0}, {900, 0, 0});
    s.step(tick, {});
    require(rock(s, id) == nullptr, "lethal hit removes rock");
    require(s.system().fuel_pods.size() == 1 && s.impacts.size() == 1, "one pod, one impact");
    const auto &pod = s.system().fuel_pods[0];
    require(pod.fuel_amount.value == 10 && near(sim::vec(pod.position), {400, 0, 0}),
            "pod holds the type's yield at the rock");
    require(s.shots.size() == 1 && s.shots[0].id == second, "second shot flies on");
    s.step(tick, {});
    require(s.impacts.empty(), "impacts last one tick");
}

void pilot_death() {
    auto galaxy = fixture::core();
    galaxy["weapon_blueprints"][1]["damage"] = 100;
    auto s = empty(galaxy);
    s.pilot().position = {500, 0, 0};
    s.pilot().fuel = model::Amount{77};
    s.selected = 1;
    const auto rock_id = add_rock(s, {0, 0, -100});
    shoot(s, {500, 0, -50}, {0, 0, 6000}, false, "pirate_blaster");
    const auto second = shoot(s, {500, 0, -50}, {0, 0, 6000}, false, "pirate_blaster");
    shoot(s, {0, 0, -50}, {0, 0, -6000});
    const auto system = s.pilot().current_system.value;
    s.camera.position += sim::V{300, 0, 0};
    s.step(tick, {});
    require(s.pilot().structure.current_hp.value == 100, "respawn repairs");
    require(s.message_id == "ship_destroyed", "respawn flashes");
    require(near(sim::vec(s.pilot().position), {0, 0, 500}), "respawn at arrival point");
    require(s.shots.size() == 1 && s.shots[0].id == second, "one respawn, second shot flies on");
    require(damaged(s, rock_id), "pilot shot in same step still resolves");
    require(s.pilot().fuel.value == 77 && s.selected == 1 &&
                s.pilot().current_system.value == system,
            "fuel, selection and system kept");
    const auto target = sim::vec(s.pilot().position) +
                        sim::rotation(s.pilot()).xform(sim::vec(s.camera_rig().offset));
    require((s.camera.position - target).length() > 1, "camera trails instead of snapping");
}

void sweep_checks() {
    endpoint();
    surfaces();
    inside_miss_and_tangent();
    fast_and_stationary();
    range_expiry();
    dying_rock();
    pilot_death();
}

void add_pod(sim::Session &s, const char *id, sim::V at, float fuel) {
    model::FuelPod pod{};
    pod.id = model::FuelPodId{id};
    pod.position = sim::xyz(at);
    pod.fuel_amount = model::Amount{fuel};
    s.system().fuel_pods.push_back(pod);
}

sim::V pod_at(const sim::Session &s, std::size_t i) {
    return sim::vec(s.system().fuel_pods.at(i).position);
}

void shipped_scout() {
    auto s = fixture::start();
    model::FuelPod pod{};
    pod.id = model::FuelPodId{"probe"};
    pod.position = s.pilot().position;
    pod.fuel_amount = model::Amount{25};
    s.pilot().fuel = model::Amount{140};
    s.system().fuel_pods.push_back(pod);
    s.step(1.0 / 60, {});
    require(s.pilot().fuel.value == 150 && s.system().fuel_pods.empty(), "scoop");
}

void thresholds() {
    auto s = empty();
    const float pull = 220 * static_cast<float>(tick);
    add_pod(s, "scoop-in", {std::nextafter(30.0f, 0.0f), 0, 0}, 1);
    add_pod(s, "scoop-edge", {0, 30, 0}, 1);
    add_pod(s, "tractor-in", {0, 0, std::nextafter(250.0f, 0.0f)}, 1);
    add_pod(s, "tractor-edge", {-250, 0, 0}, 1);
    s.step(tick, {});
    require(s.pilot().fuel.value == 1 && s.system().fuel_pods.size() == 3, "strict scoop radius");
    require(near(pod_at(s, 0), {0, 30 - pull, 0}), "scoop edge is pulled, not collected");
    require(near(pod_at(s, 1), {0, 0, std::nextafter(250.0f, 0.0f) - pull}), "tractor pulls");
    require(near(pod_at(s, 2), {-250, 0, 0}), "strict tractor range");

    auto fast = empty();
    add_pod(fast, "close", {31, 0, 0}, 1);
    fast.step(1, {});
    require(near(pod_at(fast, 0), {}), "tractor never overshoots the ship");
    fast.step(tick, {});
    require(fast.system().fuel_pods.empty(), "collected on the next tick");
}

void zero_scoop_and_full() {
    auto galaxy = fixture::core();
    galaxy["ship_blueprints"][0]["scoop_radius"] = 0;
    auto zero = empty(galaxy);
    add_pod(zero, "on-ship", {}, 9);
    zero.step(tick, {});
    require(zero.system().fuel_pods.size() == 1 && near(pod_at(zero, 0), {}),
            "zero distance with zero scoop pulls without NaN");

    auto s = empty();
    s.pilot().fuel = model::Amount{140};
    add_pod(s, "first", {}, 25);
    add_pod(s, "second", {100, 0, 0}, 25);
    s.step(tick, {});
    require(s.pilot().fuel.value == 150, "saturates at capacity, excess lost");
    require(s.system().fuel_pods.size() == 1 && near(pod_at(s, 0), {100, 0, 0}),
            "once full, the next pod is left alone");
}

void scoop_after_resolve() {
    auto s = empty(with_weapon("damage", 40));
    add_rock(s, {25, 0, 0});
    shoot(s, {0, 0, 0}, {900, 0, 0});
    s.step(tick, {});
    require(s.pilot().fuel.value == 10 && s.system().fuel_pods.empty(),
            "a pod dropped this tick is scooped this tick");
}
} // namespace

void combat_checks() {
    firing();
    muzzle();
    same_weapon_mounts();
    cooldown_survives_jump();
    raider_cooldown_pruned();
    sweep_checks();
    shipped_scout();
    thresholds();
    zero_scoop_and_full();
    scoop_after_resolve();
}
