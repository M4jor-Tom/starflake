// Combat, destruction, fuel scoop and raider AI steps.
#include "Sim/combat.hpp"
#include "Tests/steps.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace {
using nlohmann::json;
using M = const std::smatch &;

const sim::V target_at{0, 0, -1500}; // beyond every raider's detection of the arrival point
const sim::V raider_home{0, 0, 1000};
const char *const bystander = "raider-bystander";

sim::V pos(const model::SpaceEntity &e) { return sim::vec(e.position); }

// Only what a scenario adds is in the starting star system.
void empty(World &w) {
    home(w)["asteroid_fields"] = json::array();
    home(w)["raider_packs"] = json::array();
}

std::string new_weapon(World &w, std::size_t base, const char *key, double value) {
    auto &list = w.setup()["weapon_blueprints"];
    auto weapon = list.at(base);
    weapon["id"] = "fixture-weapon-" + std::to_string(list.size());
    weapon[key] = value;
    list.push_back(weapon);
    return weapon["id"];
}

template <class Rows> auto &entry(Rows &rows, const std::string &id) {
    const auto found =
        std::find_if(rows.begin(), rows.end(), [&](const auto &row) { return row.id.value == id; });
    require(found != rows.end(), "no such entity");
    return *found;
}

sim::V center(const sim::Session &s, const std::string &id) {
    if (id == "pilot")
        return pos(s.pilot());
    if (const auto *rock = asteroid(s, id))
        return pos(*rock);
    const auto *ship = raider(s, id);
    require(ship != nullptr, "the target is gone");
    return pos(*ship);
}

std::vector<Launch> launched(const World &w, const std::string &weapon, bool by_pilot) {
    std::vector<Launch> out;
    for (const auto &launch : w.launches)
        if (launch.tick > w.mark && launch.shot.weapon.value == weapon &&
            launch.shot.by_pilot == by_pilot)
            out.push_back(launch);
    return out;
}

// The weapon launched at the action's first tick, then every `interval` ticks while held.
void cadence(const World &w, const std::string &weapon, bool by_pilot, int interval) {
    const auto shots = launched(w, weapon, by_pilot);
    const auto window = static_cast<int>(w.samples.size());
    require(interval > 0 && !shots.empty() && shots.front().tick == w.mark + 1,
            "the weapon did not fire at once");
    for (std::size_t i = 1; i < shots.size(); ++i)
        require(shots[i].tick - shots[i - 1].tick == interval, "the weapon fired off its rate");
    require(static_cast<int>(shots.size()) == 1 + (window - 1) / interval,
            "the weapon skipped a shot");
}

int ticks_in(double seconds) { return static_cast<int>(std::lround(seconds / World::dt)); }

const json &pilot_weapons(const World &w) {
    return blueprint_of(w, w.session->pilot().ship_blueprint.value).at("weapons");
}

void start_holding(World &w, M m) {
    require(row(w.doc("controls").at("actions"), m[1].str()).at("kind") == "hold",
            "not a hold action");
    w.act();
    w.ticks(ticks_in(2), sim::held_intent({m[1].str()}));
}

void once_each(World &w, M) {
    const auto &weapons = pilot_weapons(w);
    std::size_t first = 0;
    for (const auto &launch : w.launches)
        first += static_cast<std::size_t>(launch.tick == w.mark + 1);
    require(first == weapons.size(), "not one projectile per weapon");
    for (const auto &weapon : weapons) {
        const auto shots = launched(w, weapon, true);
        require(!shots.empty() && shots.front().tick == w.mark + 1, "a weapon did not fire");
    }
}

void again_every(World &w, M m) {
    require(row(w.doc("controls").at("actions"), m[3].str()).at("kind") == "hold",
            "not a hold action");
    const auto &weapon = pilot_weapons(w).at(m[1].str() == "first" ? 0 : 1);
    cadence(w, weapon, true, ticks_in(num(m[2])));
}

void fires_weapon(World &w, M) {
    w.act();
    w.ticks(1, sim::held_intent({"fire"}));
    require(w.launches.size() == 1 && w.launches.back().tick == w.elapsed, "not one projectile");
    w.shot = w.launches.back().shot.id;
}

const Launch &launch_of(const World &w) {
    for (const auto &launch : w.launches)
        if (launch.shot.id == w.shot)
            return launch;
    throw std::runtime_error("no such launch");
}

void muzzle(World &w, M m) {
    const auto &ship = w.before.value().pilot();
    const auto nose = sim::rotation(ship).xform({0, 0, -1});
    const auto ahead = static_cast<float>(w.number(m[1].str()) + w.number(m[2].str()));
    require(near(launch_of(w).shot.origin, pos(ship) + nose * ahead), "the muzzle is elsewhere");
}

void straight(World &w, M m) {
    const auto &shot = launch_of(w).shot;
    const auto nose = sim::rotation(w.before.value().pilot()).xform({0, 0, -1});
    require(std::abs(shot.velocity.length() - num(m[1])) < 1e-2, "projectile speed");
    require(near(shot.velocity.normalized(), nose, 1e-5f), "projectile direction");
    const auto *now = projectile(*w.session, w.shot);
    const auto flown = static_cast<float>((w.elapsed - launch_of(w).tick + 1) * World::dt);
    require(now && near(now->position, now->origin + shot.velocity * flown, 1e-2f),
            "the projectile did not fly straight");
}

void stage_shot(World &w, std::string weapon, bool by_pilot, sim::V offset) {
    w.stage([weapon, by_pilot, offset](World &v) {
        auto &s = v.game();
        const auto at = center(s, by_pilot ? v.subject : "pilot") + offset;
        const auto speed = s.catalog().weapon(model::WeaponBlueprintId{weapon}).projectile_speed;
        s.shots.push_back({++s.next_shot, model::WeaponBlueprintId{weapon}, by_pilot, at, at,
                           sim::V{speed.value, 0, 0}});
        v.shot = s.next_shot;
    });
}

void ranged_shot(World &w, M m) {
    empty(w);
    const auto weapon = new_weapon(w, 0, "max_range", num(m[1]));
    w.stage([weapon](World &v) {
        auto &s = v.game();
        const auto speed = s.catalog().weapon(model::WeaponBlueprintId{weapon}).projectile_speed;
        s.shots.push_back({++s.next_shot,
                           model::WeaponBlueprintId{weapon},
                           true,
                           {},
                           {},
                           sim::V{speed.value, 0, 0}});
        v.shot = s.next_shot;
    });
}

void beyond_range(World &w, M m) {
    w.act();
    auto &s = w.game();
    const auto speed = projectile(s, w.shot)->velocity.length();
    for (int k = 0; speed * k * World::dt <= num(m[1]); ++k) {
        // At exactly the max range, rounding may already put it beyond.
        require(speed * k * World::dt == num(m[1]) || projectile(s, w.shot) != nullptr,
                "the projectile vanished within its range");
        w.ticks(1, {});
    }
}

// Runs ticks until the projectile's path this tick comes within `radius` of the target.
void pass_within(World &w, const std::string &target, double radius) {
    auto &s = w.game();
    for (int i = 0; i < 600; ++i) {
        const auto *p = projectile(s, w.shot);
        require(p != nullptr, "the projectile vanished before reaching its target");
        const auto step = p->velocity * static_cast<float>(World::dt);
        const auto c = center(s, target);
        const float t = std::clamp((c - p->position).dot(step) / step.length_squared(), 0.0f, 1.0f);
        const bool within = (p->position + step * t - c).length() <= radius;
        w.ticks(1, {});
        if (within)
            return;
    }
    throw std::runtime_error("the path never came within reach");
}

void within_rock(World &w, M) {
    w.act();
    const auto &rock = *asteroid(*w.session, w.subject);
    pass_within(w, w.subject, w.session->catalog().asteroid(rock.asteroid_type).radius.value);
}

void within_ship(World &w, M m) {
    w.act();
    pass_within(w, m[2].str() == "pilot ship" ? "pilot" : w.subject, w.number(m[1].str()));
}

model::RaiderShip make_raider(const sim::Session &s, const std::string &id, sim::V at) {
    const auto &type = s.catalog().galaxy.raider_types.at(0);
    const auto hp = s.catalog().ship(type.ship_blueprint).structure_max_hp;
    model::RaiderShip r{};
    r.id = model::RaiderShipId{id};
    r.raider_type = type.id;
    r.structure = {hp, hp};
    r.position = sim::xyz(at);
    r.velocity = model::Vector3D{};
    face(r, {0, 0, 0, 1});
    return r;
}

model::Asteroid make_rock(const sim::Session &s, const std::string &id, sim::V at) {
    model::Asteroid rock{};
    rock.id = model::AsteroidId{id};
    rock.asteroid_type = s.catalog().galaxy.asteroid_types.at(0).id;
    rock.integrity = s.catalog().asteroid(rock.asteroid_type).max_integrity;
    rock.position = sim::xyz(at);
    return rock;
}

void stage_rock(World &w, double integrity) {
    w.stage([integrity](World &v) {
        auto &s = v.game();
        auto rock = make_rock(s, "rock-fixture", target_at);
        if (integrity >= 0)
            rock.integrity.value = static_cast<float>(integrity);
        s.system().asteroids.push_back(rock);
        v.subject = rock.id.value;
    });
}

void stage_raider(World &w, sim::V at, sim::Q attitude, double hp) {
    w.stage([at, attitude, hp](World &v) {
        auto &s = v.game();
        auto r = make_raider(s, "raider-fixture", at);
        face(r, attitude);
        if (hp >= 0)
            r.structure.current_hp.value = static_cast<float>(hp);
        s.system().raider_ships.push_back(r);
        v.subject = r.id.value;
        v.raider_start = r;
    });
}

// A raider shot from just beyond detection, flying straight at the pilot ship.
void raider_shot(World &w, M m) {
    empty(w);
    const auto weapon = new_weapon(w, 0, "damage", num(m[1]));
    const double reach =
        w.galaxy.at("raider_types").at(0).at("detection_range").get<double>() + 200;
    require(reach < row(w.galaxy.at("weapon_blueprints"), weapon).at("max_range").get<double>(),
            "the shot cannot reach the pilot ship");
    stage_shot(w, weapon, false, {-static_cast<float>(reach), 0, 0});
}

// A raider ship, then an asteroid, both on the shot's path to the pilot ship.
void through_bystanders(World &w, M) {
    w.act();
    auto &s = w.game();
    const auto *p = projectile(s, w.shot);
    const auto start = p->position;
    const auto ahead = (pos(s.pilot()) - start) * 0.5f;
    s.system().raider_ships.push_back(make_raider(s, bystander, start + sim::V{100, 0, 0}));
    s.system().asteroids.push_back(make_rock(s, "rock-bystander", start + ahead));
    w.subject = "rock-bystander";
    const auto radius = s.catalog().asteroid(s.system().asteroids.back().asteroid_type).radius;
    for (int i = 0; i < 600 && projectile(s, w.shot) &&
                    projectile(s, w.shot)->position.x <= start.x + ahead.x + radius.value;
         ++i)
        w.ticks(1, {});
}

void undamaged(World &w, M) {
    const auto &s = *w.session;
    const auto *rock = asteroid(s, w.subject);
    const auto *ship = raider(s, bystander);
    require(rock && rock->integrity.value ==
                        s.catalog().asteroid(rock->asteroid_type).max_integrity.value,
            "the asteroid was damaged");
    require(ship && ship->structure.current_hp.value == ship->structure.max_hp.value,
            "the raider ship was damaged");
    const auto *p = projectile(s, w.shot);
    require(p && p->position.x > pos(*rock).x, "the projectile did not fly on");
}

void rock_integrity(World &w, M m) {
    if (const auto *rock = asteroid(*w.session, w.subject)) {
        require(rock->integrity.value == num(m[1]), "integrity");
        return;
    }
    const auto *then = asteroid(w.before.value(), w.subject);
    const auto *shot = projectile(w.before.value(), w.shot);
    require(then && shot, "nothing was hit");
    auto integrity = then->integrity;
    sim::damage(integrity, w.session->catalog().weapon(shot->weapon).damage);
    require(integrity.value == 0 && num(m[1]) == 0, "integrity");
}

void just_fired(World &w, M) {
    w.ticks(1, sim::held_intent({"fire"}));
    require(w.launches.size() == 1, "the weapon did not fire");
}

void fire_again(World &w, M m) {
    require(row(w.doc("controls").at("actions"), m[1].str()).at("kind") == "hold",
            "not a hold action");
    const int since = w.elapsed - w.launches.back().tick;
    w.act();
    w.ticks(ticks_in(num(m[2])) - 1 - since, {});
    w.ticks(ticks_in(1), sim::held_intent({m[1].str()}));
}

void next_after(World &w, M m) {
    const auto &weapon = pilot_weapons(w).at(0).get<std::string>();
    const auto shots = launched(w, weapon, true);
    const auto previous = std::find_if(w.launches.rbegin(), w.launches.rend(),
                                       [&](const auto &l) { return l.tick <= w.mark; });
    require(!shots.empty() && previous != w.launches.rend(), "no next projectile");
    require(shots.front().tick - previous->tick == ticks_in(num(m[1])), "fired too soon or late");
}

void in_flight(World &w, M) {
    w.ticks(1, sim::held_intent({"fire"}));
    require(!w.session->shots.empty(), "nothing in flight");
}

bool any_of(const std::vector<sim::Shot> &shots, const std::vector<sim::Shot> &old) {
    return std::any_of(shots.begin(), shots.end(), [&](const auto &shot) {
        return std::any_of(old.begin(), old.end(), [&](const auto &o) { return o.id == shot.id; });
    });
}

// Observed on a copy, so that the scenario's own session stays where the action left it.
void gone_for_good(World &w, M) {
    const auto &old = w.before.value().shots;
    require(!old.empty(), "nothing was in flight");
    require(!any_of(w.session->shots, old), "projectiles followed the jump");
    auto copy = *w.session;
    const auto from = w.before.value().pilot().current_system.value;
    copy.pilot().fuel.value = system_of(w, copy.pilot().current_system.value).at("jump_fuel_cost");
    select_route(copy, from);
    copy.press("jump");
    require(copy.pilot().current_system.value == from, "did not come back");
    require(copy.shots.empty(), "projectiles came back");
}

void combat_targets(Rules &r) {
    add(r, "", "Context", R"~(an asteroid with (\d+) integrity)~", [](World &w, M m) {
        empty(w);
        stage_rock(w, num(m[1]));
    });
    add(r, "", "Context",
        R"~(a projectile fired by the pilot ship from a weapon with a damage of (\d+))~",
        [](World &w, M m) {
            stage_shot(w, new_weapon(w, 0, "damage", num(m[1])), true, {-310, 0, 0});
        });
    add(r, "", "Action",
        "the path of the projectile passes within the radius of the asteroid's type", within_rock);
    add(r, "", "Action",
        R"~(the path of the projectile passes within the "(flight\.ship_hit_radius)" of the (raider ship|pilot ship))~",
        within_ship);
    add(r, "", "Outcome", R"~(the asteroid has (\d+) integrity)~", rock_integrity);
    add(r, "", "Context", R"~(a raider ship with (\d+) structure HP)~", [](World &w, M m) {
        empty(w);
        stage_raider(w, target_at, {0, 0, 0, 1}, num(m[1]));
    });
    add(r, "", "Outcome", R"~(the raider ship has (\d+) structure HP)~", [](World &w, M m) {
        const auto *ship = raider(*w.session, w.subject);
        require(ship && ship->structure.current_hp.value == num(m[1]), "structure HP");
    });
    add(r, "", "Action", R"~(it is hit by a projectile from a weapon with a damage of (\d+))~",
        [](World &w, M m) {
            stage_shot(w, new_weapon(w, 0, "damage", num(m[1])), true, {-310, 0, 0});
            within_rock(w, m);
        });
    add(r, "", "Context",
        R"~(a projectile fired by a raider ship from a weapon with a damage of (\d+))~",
        raider_shot);
    add(r, "", "Action",
        "the path of the projectile passes through an asteroid or another raider ship",
        through_bystanders);
    add(r, "", "Outcome", "the asteroid or raider ship is not damaged and the projectile flies on",
        undamaged);
    add(r, "", "Outcome", R"~(the pilot ship loses (\d+) structure HP)~", [](World &w, M m) {
        const auto lost = w.before.value().pilot().structure.current_hp.value -
                          w.session->pilot().structure.current_hp.value;
        require(lost == num(m[1]), "structure HP lost");
    });
    add(r, "", "Context", "the weapon has just fired", just_fired);
    add(r, "", "Action",
        R"~(the player releases "(\w+)" and holds it again (\d+(?:\.\d+)?) seconds later)~",
        fire_again);
    add(r, "", "Outcome",
        R"~(the weapon fires its next projectile (\d+(?:\.\d+)?) seconds after the previous one)~",
        next_after);
    add(r, "", "Context", "projectiles are in flight in a star system", in_flight);
    add(r, "", "Outcome", "those projectiles are gone, also when the pilot ship comes back",
        gone_for_good);
}

// The next hit from the first weapon is lethal, and one real projectile delivers it.
void lethal(World &w, M) {
    w.act();
    auto &s = w.game();
    const auto &weapon = s.catalog().galaxy.weapon_blueprints.at(0);
    double radius = s.spec().tuning.flight.ship_hit_radius.value;
    if (asteroid(s, w.subject)) {
        auto &rock = entry(s.system().asteroids, w.subject);
        rock.integrity = weapon.damage;
        radius = s.catalog().asteroid(rock.asteroid_type).radius.value;
    } else {
        entry(s.system().raider_ships, w.subject).structure.current_hp = weapon.damage;
    }
    stage_shot(w, weapon.id.value, true, {-310, 0, 0});
    w.before = s;
    pass_within(w, w.subject, radius);
}

const model::SpaceEntity *victim(const sim::Session &s, const std::string &kind,
                                 const std::string &id) {
    if (kind == "asteroid")
        return asteroid(s, id);
    return raider(s, id);
}

void removed(World &w, M m) {
    require(victim(w.before.value(), m[1].str(), w.subject) != nullptr, "it was never there");
    require(victim(*w.session, m[1].str(), w.subject) == nullptr, "it is still there");
}

void pod_left(World &w, M m) {
    const auto *then = victim(w.before.value(), m[2].str(), w.subject);
    require(then && sim::velocity(*then).length() == 0, "the victim was not at rest");
    std::vector<model::FuelPod> added;
    for (const auto &p : w.session->system().fuel_pods)
        if (!pod(w.before.value(), p.id.value))
            added.push_back(p);
    require(added.size() == 1, "not one fuel pod");
    require(added[0].fuel_amount.value == num(m[1]), "fuel amount");
    require(near(pos(added[0]), pos(*then)), "the fuel pod is elsewhere");
}

void destruction_rules(Rules &r) {
    add(r, "", "Context", R"~(an asteroid whose type has a fuel yield of (\d+))~",
        [](World &w, M m) {
            empty(w);
            w.setup()["asteroid_types"].at(0)["fuel_yield"] = num(m[1]);
            stage_rock(w, -1);
        });
    add(r, "", "Context", R"~(a raider ship whose type has a fuel yield of (\d+))~",
        [](World &w, M m) {
            empty(w);
            w.setup()["raider_types"].at(0)["fuel_yield"] = num(m[1]);
            stage_raider(w, target_at, {0, 0, 0, 1}, -1);
        });
    add(r, "", "Action", "a hit takes its integrity to 0", lethal);
    add(r, "destruction.feature", "Action", "a hit takes its structure HP to 0", lethal);
    add(r, "", "Outcome", "the (asteroid|raider ship) is removed from the star system", removed);
    add(r, "", "Outcome",
        R"~(a fuel pod with a fuel amount of (\d+) floats where the (asteroid|raider ship) was)~",
        pod_left);
}

// The pod is placed along +X from the pilot ship, whose position is exact, so distances are too.
void place_pod(World &w, const std::string &id, double amount, double distance) {
    auto &s = w.game();
    model::FuelPod p{};
    p.id = model::FuelPodId{id};
    p.fuel_amount = model::Amount{static_cast<float>(amount)};
    p.position = sim::xyz(pos(s.pilot()) + sim::V{static_cast<float>(distance), 0, 0});
    auto &pods = s.system().fuel_pods;
    const auto old =
        std::find_if(pods.begin(), pods.end(), [&](const auto &row) { return row.id.value == id; });
    if (old != pods.end())
        *old = p;
    else
        pods.push_back(p);
    w.subject = id;
    w.act();
    w.ticks(1, {});
}

void pulled(const World &w, double speed) {
    const auto *then = pod(w.before.value(), w.subject);
    const auto *now = pod(*w.session, w.subject);
    require(then && now, "the fuel pod is gone");
    const auto toward = (pos(w.before.value().pilot()) - pos(*then)).normalized();
    const auto moved = pos(*now) - pos(*then);
    require(std::abs(moved.length() - speed * World::dt) < 1e-3,
            "the fuel pod moved at another speed");
    require(near(moved.normalized(), toward, 1e-5f), "the fuel pod did not move toward the ship");
}

void still(World &w, M) {
    const auto *then = pod(w.before.value(), w.subject);
    const auto *now = pod(*w.session, w.subject);
    require(then && now && pos(*then) == pos(*now), "the fuel pod moved");
}

void scoop_rules(Rules &r) {
    add(r, "", "Context",
        R"~(a pilot ship whose ship blueprint has a scoop radius of (\d+) metres)~",
        [](World &w, M m) { blueprint(w)["scoop_radius"] = num(m[1]); });
    add(r, "", "Context",
        R"~(a tractor range of (\d+) metres and a tractor speed of (\d+) metres per second)~",
        [](World &w, M m) {
            blueprint(w)["tractor_range"] = num(m[1]);
            blueprint(w)["tractor_speed"] = num(m[2]);
        });
    add(r, "", "Context", R"~(a fuel capacity of (\d+))~",
        [](World &w, M m) { blueprint(w)["fuel_capacity"] = num(m[1]); });
    add(r, "", "Action",
        R"~(a fuel pod(?: with a fuel amount of (\d+))? is (\d+) metres from the ship)~",
        [](World &w, M m) { place_pod(w, "pod-scoop", m[1].matched ? num(m[1]) : 5, num(m[2])); });
    add(r, "", "Action", R"~(the fuel pod is exactly (\d+) metres from the ship)~",
        [](World &w, M m) {
            place_pod(w, w.subject, pod(w.game(), w.subject)->fuel_amount.value, num(m[1]));
        });
    add(r, "", "Outcome",
        R"~(the fuel pod moves straight toward the ship at (\d+) metres per second)~",
        [](World &w, M m) { pulled(w, num(m[1])); });
    add(r, "", "Outcome", "the fuel pod still moves toward the ship and is not collected yet",
        [](World &w, M) {
            const auto &ship = blueprint_of(w, w.session->pilot().ship_blueprint.value);
            pulled(w, ship.at("tractor_speed").get<double>());
            require(w.session->pilot().fuel.value == w.before.value().pilot().fuel.value,
                    "collected");
        });
    add(r, "", "Outcome", "the fuel pod (?:still )?does not move", still);
    add(r, "", "Outcome", "the fuel pod is removed from the star system", [](World &w, M) {
        require(pod(w.before.value(), w.subject) && !pod(*w.session, w.subject),
                "the fuel pod is there");
    });
    add(r, "", "Outcome", "the fuel pod stays in the star system", [](World &w, M) {
        require(pod(*w.session, w.subject) != nullptr, "the fuel pod is gone");
    });
}

json &raider_type(World &w) { return w.setup()["raider_types"].at(0); }

const json &raider_blueprint(const World &w) {
    return blueprint_of(w, w.galaxy.at("raider_types").at(0).at("ship_blueprint"));
}

// Restores the staged raider, puts the pilot ship at `distance` along the raider's local
// direction, and lets one decision play out over `ticks`.
void place_pilot(World &w, sim::V local, double distance, int ticks) {
    auto &s = w.game();
    auto &r = entry(s.system().raider_ships, w.subject);
    r = w.raider_start;
    s.pilot().position =
        sim::xyz(pos(r) + sim::rotation(r).xform(local) * static_cast<float>(distance));
    s.pilot().velocity = model::Vector3D{};
    w.act();
    w.intent = sim::decide(r, s.pilot(), s.catalog(), s.spec().tuning.raider_ai);
    w.ticks(ticks, {});
}

const model::RaiderShip &now_raider(const World &w) { return *raider(*w.session, w.subject); }
const model::RaiderShip &then_raider(const World &w) {
    return *raider(w.before.value(), w.subject);
}

void does_not(const World &w, const std::string &what) {
    if (what == "turn")
        require(w.intent.turn == sim::V{} &&
                    sim::rotation(now_raider(w)) == sim::rotation(then_raider(w)),
                "the raider ship turned");
    if (what == "thrust")
        require(w.intent.throttle == 0 &&
                    sim::velocity(now_raider(w)) == sim::velocity(then_raider(w)),
                "the raider ship thrust");
    if (what == "fire")
        require(!w.intent.fire &&
                    w.launches.end() == std::find_if(w.launches.begin(), w.launches.end(),
                                                     [&](const auto &l) {
                                                         return l.tick > w.mark && !l.shot.by_pilot;
                                                     }),
                "the raider ship fired");
}

double off_nose(const model::RaiderShip &r, const model::PilotShip &p) {
    return sim::rotation(r).xform({0, 0, -1}).angle_to(pos(p) - pos(r));
}

void thrusts(World &w, M) {
    const float acceleration = raider_blueprint(w).at("acceleration");
    const auto nose = sim::rotation(now_raider(w)).xform({0, 0, -1});
    require(w.intent.throttle == 1, "throttle");
    require(near(sim::velocity(now_raider(w)), nose * acceleration * static_cast<float>(World::dt),
                 1e-4f),
            "the raider ship did not accelerate along its nose");
}

sim::Intent decision(const World &w) {
    const auto &s = *w.session;
    return sim::decide(now_raider(w), s.pilot(), s.catalog(), s.spec().tuning.raider_ai);
}

sim::V raw_steering(const World &w, double gain) {
    const auto &r = now_raider(w);
    const auto local =
        sim::rotation(r).inverse().xform((pos(w.session->pilot()) - pos(r)).normalized());
    return {local.y * static_cast<float>(gain), -local.x * static_cast<float>(gain), 0};
}

void steers(World &w, M m) {
    const auto turn = decision(w).turn;
    const auto raw = raw_steering(w, w.number(m[1].str()));
    require(std::abs(turn.x - std::clamp(raw.x, -1.0f, 1.0f)) < 1e-5f &&
                std::abs(turn.y - std::clamp(raw.y, -1.0f, 1.0f)) < 1e-5f,
            "steering is not the offsets times the gain");
    require(std::min(std::abs(raw.x), std::abs(raw.y)) > 0 &&
                std::min(std::abs(raw.x), std::abs(raw.y)) < 1,
            "no uncapped input to compare");
}

void capped_turn(World &w, M) {
    const auto turn = decision(w).turn;
    const auto raw = raw_steering(w, w.number("raider_ai.steering_gain"));
    require(std::abs(turn.x) <= 1 && std::abs(turn.y) <= 1, "an input exceeds a full turn");
    require(std::abs(raw.y) > 1 && turn.y == std::copysign(1.0f, raw.y),
            "the input was not capped");
}

// Observed on a copy advanced one tick, so that the scenario's own session stays as staged.
void never_rolls(World &w, M) {
    require(decision(w).turn.z == 0, "roll input");
    auto copy = *w.session;
    const auto from = sim::rotation(now_raider(w));
    copy.step(World::dt, {});
    const auto delta = from.inverse() * sim::rotation(*raider(copy, w.subject));
    require(std::abs(delta.z) < 1e-7f && std::abs(delta.w) < 1, "the raider ship rolled");
}

void yaws(World &w, M m) {
    const bool right = m[1].str() == "right";
    require(w.intent.turn == sim::V{0, right ? -1.0f : 1.0f, 0}, "yaw input");
    const double rate = raider_blueprint(w).at("turn_rate").get<double>();
    turned(sim::rotation(then_raider(w)), sim::rotation(now_raider(w)), {0, 0, -1},
           {right ? 1.0f : -1.0f, 0, 0}, rate * World::dt * static_cast<double>(w.samples.size()));
}

void fires_all(World &w, M) {
    require(w.intent.fire, "fire input");
    for (const auto &weapon : raider_blueprint(w).at("weapons")) {
        const double rate = row(w.galaxy.at("weapon_blueprints"), weapon).at("fire_rate");
        cadence(w, weapon, false, ticks_in(1 / rate));
    }
}

double longest(const World &w) {
    double out = 0;
    for (const auto &weapon : raider_blueprint(w).at("weapons"))
        out = std::max(out,
                       row(w.galaxy.at("weapon_blueprints"), weapon).at("max_range").get<double>());
    return out;
}

void detected(World &w, M m) {
    empty(w);
    raider_type(w)["detection_range"] = 4000; // beyond every placement below
    const auto where = m[1].str();
    stage_raider(w, raider_home, where == " ahead of it" ? tilted() : sim::Q{0, 0, 0, 1}, -1);
    if (where == " ahead of it")
        w.stage([](World &v) {
            auto &s = v.game();
            const auto local = sim::V{0.5f, 0.1f, -1}.normalized() * 500;
            s.pilot().position = sim::xyz(raider_home + tilted().xform(local));
        });
}

void raider_aim_rules(Rules &r) {
    add(r, "", "Context",
        "a raider ship that has detected the pilot ship( ahead of it| behind it)?", detected);
    add(r, "", "Outcome",
        R"~(its pitch and yaw inputs are the sideways offsets of the pilot ship's direction multiplied by the "(raider_ai\.steering_gain)")~",
        steers);
    add(r, "", "Outcome", "each input is capped at a full turn input", capped_turn);
    add(r, "", "Outcome", "the raider ship never rolls", never_rolls);
    add(r, "", "Action", "the pilot ship is on its (right|left)", [](World &w, M m) {
        place_pilot(w, sim::V{m[1].str() == "right" ? 0.3f : -0.3f, 0, 1}.normalized(), 500, 1);
    });
    add(r, "", "Action", "the pilot ship is straight behind it",
        [](World &w, M) { place_pilot(w, {0, 0, 1}, 500, 1); });
    add(r, "", "Outcome",
        "the raider ship yaws (right|left) at the turn rate of its ship blueprint, without "
        "pitching",
        yaws);
    add(r, "", "Context",
        R"~(the longest max range among the weapons of its ship blueprint is (\d+) metres)~",
        [](World &w, M m) {
            auto &ship = row(w.setup()["ship_blueprints"], raider_type(w).at("ship_blueprint"));
            ship["weapons"] = json::array({new_weapon(w, 0, "max_range", num(m[1])),
                                           new_weapon(w, 1, "max_range", num(m[1]) * 0.6)});
        });
    add(r, "", "Action",
        R"~(the pilot ship is closer than (\d+) metres and the angle between the raider's nose and the pilot ship's direction is less than the "(raider_ai\.aim_cone)")~",
        [](World &w, M m) {
            const double a = w.number(m[2].str()) / 2;
            place_pilot(w, {static_cast<float>(std::sin(a)), 0, static_cast<float>(-std::cos(a))},
                        num(m[1]) * 0.9, ticks_in(1));
        });
    add(r, "", "Outcome",
        "the raider ship fires every weapon of its ship blueprint, each at its own fire rate",
        fires_all);
    add(r, "", "Action", R"~(the pilot ship is (\d+) metres away or farther)~",
        [](World &w, M m) { place_pilot(w, {0, 0, -1}, num(m[1]), 1); });
    // Just past the cone: at exactly the cone the rounded angle may land on either side.
    add(r, "", "Action",
        R"~(the angle between the raider's nose and the pilot ship's direction is the "(raider_ai\.aim_cone)" or more)~",
        [](World &w, M m) {
            const double a = w.number(m[1].str()) + 1e-3;
            place_pilot(w, {static_cast<float>(std::sin(a)), 0, static_cast<float>(-std::cos(a))},
                        longest(w) / 2, 1);
        });
}

void raider_rules(Rules &r) {
    add(r, "", "Context",
        R"~(a raider ship whose type has a detection range of (\d+) metres(?: and a keep distance of (\d+) metres)?)~",
        [](World &w, M m) {
            empty(w);
            raider_type(w)["detection_range"] = num(m[1]);
            if (m[2].matched)
                raider_type(w)["keep_distance"] = num(m[2]);
            stage_raider(w, raider_home, {0, 0, 0, 1}, -1);
        });
    add(r, "", "Action", R"~(the pilot ship is farther than (\d+) metres from it)~",
        [](World &w, M m) { place_pilot(w, {0, 0, -1}, num(m[1]) + 100, 1); });
    add(r, "", "Action", R"~(the pilot ship is exactly (\d+) metres from it)~",
        [](World &w, M m) { place_pilot(w, {0, 0, -1}, num(m[1]), 1); });
    add(r, "", "Action",
        R"~(the pilot ship is closer than (\d+) metres to it and farther than (\d+) metres)~",
        [](World &w, M m) {
            place_pilot(w, sim::V{0.3f, 0.2f, -1}.normalized(), (num(m[1]) + num(m[2])) / 2, 1);
        });
    add(r, "", "Action", R"~(the pilot ship is closer to it than (\d+) metres)~",
        [](World &w, M m) {
            place_pilot(w, sim::V{0.3f, 0.2f, -1}.normalized(), num(m[1]) / 2, 1);
        });
    add(r, "", "Outcome", "the raider ship (?:still )?does not (turn|thrust|fire)",
        [](World &w, M m) { does_not(w, m[1].str()); });
    add(r, "", "Outcome", "the raider ship still does not turn, thrust or fire", [](World &w, M) {
        for (const auto *what : {"turn", "thrust", "fire"})
            does_not(w, what);
    });
    add(r, "", "Outcome", "the raider ship turns its nose toward the pilot ship", [](World &w, M) {
        require(w.intent.turn != sim::V{} && off_nose(now_raider(w), w.session->pilot()) <
                                                 off_nose(then_raider(w), w.before.value().pilot()),
                "the raider ship did not turn toward the pilot ship");
    });
    add(r, "", "Outcome", "the raider ship thrusts at full throttle", thrusts);
    raider_aim_rules(r);
}

void combat_rules(Rules &r) {
    add(r, "", "Context",
        R"~(a pilot ship whose ship blueprint has a weapon with a fire rate of (\d+(?:\.\d+)?) shots per second)~",
        [](World &w, M m) {
            empty(w);
            blueprint(w)["weapons"] = json::array({new_weapon(w, 0, "fire_rate", num(m[1]))});
        });
    add(r, "", "Context",
        R"~(another weapon with a fire rate of (\d+(?:\.\d+)?) shots per second)~",
        [](World &w, M m) {
            blueprint(w)["weapons"].push_back(new_weapon(w, 0, "fire_rate", num(m[1])));
        });
    add(r, "", "Action", R"~(the player starts holding "(\w+)")~", start_holding);
    add(r, "", "Outcome", "each weapon fires one projectile at once", once_each);
    add(r, "", "Outcome",
        R"~(the (first|second) weapon fires again every (\d+(?:\.\d+)?) seconds while "(\w+)" is held)~",
        again_every);
    add(r, "", "Context", R"~(a ship moving at (\d+) metres per second along its nose)~",
        [](World &w, M m) {
            empty(w);
            fly_tilted(w, num(m[1]), {0, 0, -1});
        });
    add(r, "", "Context", R"~(a weapon with a projectile speed of (\d+) metres per second)~",
        [](World &w, M m) {
            blueprint(w)["weapons"] =
                json::array({new_weapon(w, 0, "projectile_speed", num(m[1]))});
        });
    add(r, "", "Action", "the ship fires the weapon", fires_weapon);
    add(r, "", "Outcome",
        R"~(the projectile starts on the line of the ship's nose, ahead of the ship by the "(flight\.ship_hit_radius)" plus the "(flight\.muzzle_clearance)")~",
        muzzle);
    add(r, "", "Outcome",
        R"~(the projectile flies straight at (\d+) metres per second in the direction of the nose)~",
        straight);
    add(r, "", "Context", R"~(a projectile of a weapon with a max range of (\d+) metres)~",
        ranged_shot);
    add(r, "", "Action", R"~(the projectile is farther than (\d+) metres from where it started)~",
        beyond_range);
    add(r, "", "Outcome", "the projectile disappears", [](World &w, M) {
        require(projectile(w.before.value(), w.shot) && !projectile(*w.session, w.shot),
                "the projectile is still there");
    });
    combat_targets(r);
}
} // namespace

void combat_steps(Rules &rules) {
    combat_rules(rules);
    destruction_rules(rules);
    scoop_rules(rules);
    raider_rules(rules);
}
