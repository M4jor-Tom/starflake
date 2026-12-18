// Session, jump and respawn steps, and the travel phrases other features share.
#include "Tests/steps.hpp"
#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace {
using nlohmann::json;
using M = const std::smatch &;

sim::V pos(const model::SpaceEntity &e) { return sim::vec(e.position); }

std::string current(const World &w) { return w.session->pilot().current_system.value; }

const json &routes(const World &w, const std::string &system) {
    return system_of(w, system).at("jump_targets");
}

// Fills the tank with the departure cost and jumps to the selected route.
void jump(World &w) {
    auto &s = w.game();
    const auto from = current(w);
    s.pilot().fuel.value = system_of(w, from).at("jump_fuel_cost");
    s.press("jump");
    require(current(w) != from, "the jump did not leave");
}

void at_arrival(const World &w, const std::string &system) {
    const auto &ship = w.session->pilot();
    require(ship.current_system.value == system, "in another star system");
    const float bounds = system_of(w, system).at("bounds_radius");
    const auto fraction = static_cast<float>(w.number("flight.arrival_distance_fraction"));
    const sim::V point{0, 0, bounds * fraction};
    require(near(pos(ship), point), "not at the arrival point");
    require(sim::velocity(ship).length() == 0, "not at rest");
    require(near(sim::rotation(ship).xform({0, 0, -1}), -point.normalized()),
            "not facing the star");
}

json single(const json &regions, double count) {
    auto region = regions.at(0);
    region["count"] = static_cast<std::int32_t>(count);
    return json::array({region});
}

template <class Rows> std::vector<std::string> ids(const Rows &rows) {
    std::vector<std::string> out;
    for (const auto &entry : rows)
        out.push_back(entry.id.value);
    return out;
}

void staged_fuel(World &w, double fuel) {
    w.stage([fuel](World &v) { v.game().pilot().fuel.value = static_cast<float>(fuel); });
}

void start(World &w, M) {
    require(!w.session, "the session already started");
    w.game();
    w.samples.clear();
    w.before.reset();
    w.mark = w.elapsed;
}

void spawned_asteroids(World &w, M m) {
    const auto &s = *w.session;
    const auto field = system_of(w, current(w)).at("asteroid_fields").at(0);
    const auto type = row(w.galaxy.at("asteroid_types"), field.at("asteroid_type"));
    require(s.system().asteroids.size() == num(m[1]), "asteroid count");
    for (const auto &rock : s.system().asteroids)
        require(rock.asteroid_type.value == type.at("id").get<std::string>() &&
                    rock.integrity.value == type.at("max_integrity").get<float>(),
                "asteroid type or integrity");
}

void spawned_raiders(World &w, M m) {
    const auto &s = *w.session;
    const auto pack = system_of(w, current(w)).at("raider_packs").at(0);
    const auto type = row(w.galaxy.at("raider_types"), pack.at("raider_type"));
    const float hp = blueprint_of(w, type.at("ship_blueprint")).at("structure_max_hp");
    require(s.system().raider_ships.size() == num(m[1]), "raider count");
    for (const auto &r : s.system().raider_ships)
        require(r.raider_type.value == type.at("id").get<std::string>() &&
                    r.structure.current_hp.value == hp && r.structure.max_hp.value == hp,
                "raider type or structure HP");
}

template <class Rows> void inside(const Rows &rows, const json &region) {
    const sim::V center{region.at("center").at("x"), region.at("center").at("y"),
                        region.at("center").at("z")};
    const float radius = region.at("radius");
    for (const auto &entry : rows)
        require((pos(entry) - center).length() <= radius * (1 + 1e-6f), "outside its region");
}

void in_regions(World &w, M) {
    const auto here = system_of(w, current(w));
    inside(w.session->system().asteroids, here.at("asteroid_fields").at(0));
    inside(w.session->system().raider_ships, here.at("raider_packs").at(0));
}

void arrival_axis(World &w, M m) {
    auto copy = w.game();
    const float bounds = system_of(w, current(w)).at("bounds_radius");
    const auto expected = sim::V{0, 0, bounds * static_cast<float>(w.number(m[1].str()))};
    require(near(pos(copy.pilot()), expected), "the session did not start at the arrival point");
    copy.pilot().position = {7, 8, 9};
    copy.arrive();
    require(near(pos(copy.pilot()), expected), "arrival is not on the +Z axis");
}

void broken(World &w, M m) {
    const double count = num(m[1]);
    home(w)["asteroid_fields"] = single(home(w).at("asteroid_fields"), num(m[2]));
    w.stage([count](World &v) {
        auto &rocks = v.game().system().asteroids;
        rocks.erase(rocks.begin(), rocks.begin() + static_cast<std::ptrdiff_t>(count));
    });
}

void stage_pods(World &w, double count) {
    w.stage([count](World &v) {
        auto &s = v.game();
        for (int i = 0; i < count; ++i) {
            model::FuelPod pod{};
            pod.id = model::FuelPodId{"pod-" + std::to_string(i)};
            pod.fuel_amount = model::Amount{9};
            pod.position = model::Vector3D{70.0f * static_cast<float>(i), 0, -900};
            s.system().fuel_pods.push_back(pod);
        }
    });
}

void floating(World &w, M m) { stage_pods(w, num(m[1])); }

void round_trip(World &w, M) {
    w.act();
    const auto from = current(w);
    jump(w);
    select_route(w.game(), from);
    jump(w);
    require(current(w) == from, "did not come back");
}

void same_asteroids(World &w, M m) {
    const auto &now = w.session->system().asteroids;
    const auto &then = w.before.value().system().asteroids;
    require(now.size() == num(m[1]) && now.size() == then.size(), "asteroid count changed");
    for (std::size_t i = 0; i < now.size(); ++i)
        require(now[i].id.value == then[i].id.value && pos(now[i]) == pos(then[i]) &&
                    now[i].integrity.value == then[i].integrity.value,
                "an asteroid changed");
}

void same_pod(World &w, M) {
    const auto &now = w.session->system().fuel_pods;
    const auto &then = w.before.value().system().fuel_pods;
    require(now.size() == 1 && then.size() == 1, "not the one fuel pod");
    require(now[0].id.value == then[0].id.value && pos(now[0]) == pos(then[0]) &&
                now[0].fuel_amount.value == then[0].fuel_amount.value,
            "the fuel pod changed");
}

void nothing_spawned(World &w, M) {
    const auto &now = w.session->system();
    const auto &then = w.before.value().system();
    require(ids(now.asteroids) == ids(then.asteroids) &&
                ids(now.raider_ships) == ids(then.raider_ships) &&
                ids(now.fuel_pods) == ids(then.fuel_pods),
            "something spawned again");
}

void moving_raider(World &w, M m) {
    const double lost = num(m[1]);
    w.stage([lost](World &v) {
        auto &r = v.game().system().raider_ships.at(0);
        r.structure.current_hp.value -= static_cast<float>(lost);
        r.velocity = model::Vector3D{40, -10, 30};
        const sim::Q attitude{sim::V{0.3f, 1, -0.4f}.normalized(), 1.1f};
        r.orientation = model::Attitude{attitude.x, attitude.y, attitude.z, attitude.w};
        v.subject = r.id.value;
        v.ticks(30, {});
    });
}

void raider_as_left(World &w, M) {
    const auto *now = raider(*w.session, w.subject);
    const auto *then = raider(w.before.value(), w.subject);
    require(now && then, "the raider ship is gone");
    require(now->structure.current_hp.value == then->structure.current_hp.value &&
                now->structure.current_hp.value < now->structure.max_hp.value,
            "structure HP changed");
    require(pos(*now) == pos(*then) && sim::velocity(*now) == sim::velocity(*then) &&
                sim::velocity(*now).length() > 0,
            "position or velocity changed");
    require(sim::rotation(*now) == sim::rotation(*then), "attitude changed");
}

void session_rules(Rules &r) {
    add(r, "", "Context",
        R"~(the "(session\.starting_ship_blueprint)" has maximum structure HP of (\d+))~",
        [](World &w, M m) {
            row(w.setup()["ship_blueprints"], w.slot(m[1].str()))["structure_max_hp"] = num(m[2]);
        });
    add(r, "", "Action", "a solo session starts", start);
    add(r, "", "Outcome",
        R"~(the pilot ship is built from the "(session\.starting_ship_blueprint)")~",
        [](World &w, M m) {
            require(w.session->pilot().ship_blueprint.value ==
                        w.slot(m[1].str()).get<std::string>(),
                    "blueprint");
        });
    add(r, "", "Outcome", R"~(the pilot ship is in the "(session\.starting_system)")~",
        [](World &w, M m) {
            require(current(w) == w.slot(m[1].str()).get<std::string>(), "starting system");
        });
    add(r, "", "Outcome", R"~(the pilot ship has (\d+) structure HP and (\d+) fuel)~",
        [](World &w, M m) {
            const auto &ship = w.session->pilot();
            require(ship.structure.current_hp.value == num(m[1]) &&
                        ship.structure.max_hp.value == num(m[1]) && ship.fuel.value == num(m[2]),
                    "starting structure HP or fuel");
        });
    add(r, "", "Context", R"~(a star system with a bounds radius of (\d+) metres)~",
        [](World &w, M m) { home(w)["bounds_radius"] = num(m[1]); });
    add(r, "", "Outcome",
        R"~(its arrival point is on its \+Z axis, at the "(flight\.arrival_distance_fraction)" of the bounds radius from the star)~",
        arrival_axis);
    add(r, "", "Context", "a star system that no ship has visited", [](World &w, M) {
        w.subject = home(w).at("jump_targets").at(0);
        require(w.subject != home(w).at("id").get<std::string>(), "the route leads home");
    });
    add(r, "", "Context", R"~(it has an asteroid field with a count of (\d+))~", [](World &w, M m) {
        auto &sys = row(w.setup()["star_systems"], w.subject);
        sys["asteroid_fields"] = single(sys.at("asteroid_fields"), num(m[1]));
    });
    add(r, "", "Context", R"~(it has a raider pack with a count of (\d+))~", [](World &w, M m) {
        auto &sys = row(w.setup()["star_systems"], w.subject);
        sys["raider_packs"] = single(sys.at("raider_packs"), num(m[1]));
    });
    add(r, "", "Action", "the pilot ship enters the star system", [](World &w, M) {
        w.act();
        require(current(w) != w.subject, "already there");
        select_route(w.game(), w.subject);
        jump(w);
    });
}

void revisit_rules(Rules &r) {
    add(r, "", "Outcome",
        R"~(the star system holds (\d+) asteroids of the field's asteroid type, each at its max integrity)~",
        spawned_asteroids);
    add(r, "", "Outcome",
        R"~(the star system holds (\d+) raider ships of the pack's raider type, each at the maximum structure HP of its ship blueprint)~",
        spawned_raiders);
    add(r, "", "Outcome",
        "each of them is within the radius of its region, measured from the region's center",
        in_regions);
    add(r, "", "Context",
        R"~(the pilot ship has broken (\d+) of the (\d+) asteroids of a star system)~", broken);
    add(r, "", "Context", R"~((\d+) fuel pods? (?:is|are) left floating there)~", floating);
    add(r, "", "Action", "the pilot ship jumps away and comes back", round_trip);
    add(r, "", "Outcome", R"~(the star system holds the same (\d+) asteroids, where they were)~",
        same_asteroids);
    add(r, "", "Outcome", "the same fuel pod, where it was", same_pod);
    add(r, "", "Outcome", "nothing has spawned again", nothing_spawned);
    add(r, "", "Context", R"~(a raider ship that has lost (\d+) structure HP and is moving)~",
        moving_raider);
    add(r, "", "Outcome",
        "the raider ship has the same structure HP, position, velocity and attitude as when the "
        "pilot ship left",
        raider_as_left);
}

// Presses next_target until the named star system is selected.
void select_named(World &w, M m) {
    auto &s = w.game();
    const auto count = s.catalog().system(s.pilot().current_system).jump_targets.size();
    for (std::size_t i = 0; i < count && s.catalog().system(*s.target()).name != m[1].str(); ++i)
        s.press("next_target");
    require(s.target() && s.catalog().system(*s.target()).name == m[1].str(), "no such target");
}

void named_routes(World &w, M m) {
    auto &here = home(w);
    const auto targets = here.at("jump_targets");
    require(targets.size() >= 2, "too few routes to rename");
    row(w.setup()["star_systems"], targets[0])["name"] = m[1].str();
    row(w.setup()["star_systems"], targets[1])["name"] = m[2].str();
    here["jump_targets"] = json::array({targets[0], targets[1]});
}

void nothing_happens(World &w, M m) {
    const auto &now = *w.session;
    const auto &then = w.before.value();
    require(now.selected == then.selected &&
                now.target().value_or(model::StarSystemId{}).value ==
                    then.target().value_or(model::StarSystemId{}).value &&
                current(w) == then.pilot().current_system.value &&
                now.pilot().fuel.value == then.pilot().fuel.value &&
                pos(now.pilot()) == pos(then.pilot()) && now.shots.size() == then.shots.size(),
            "something happened");
    if (m[1].matched)
        require(now.message_id == then.message_id && now.message_text == then.message_text &&
                    now.message_left == then.message_left,
                "a message flashed");
}

void same_system(World &w, M m) {
    const auto &now = w.session->pilot();
    const auto &then = w.before.value().pilot();
    require(now.current_system.value == then.current_system.value, "left the star system");
    if (m[1].matched)
        require(pos(now) == pos(then) && sim::velocity(now) == sim::velocity(then) &&
                    sim::rotation(now) == sim::rotation(then),
                "moved from where it was");
}

void jump_rules(Rules &r) {
    add(r, "", "Context",
        R"~(a pilot ship in a star system whose jump targets are, in order, (\w+) and (\w+))~",
        named_routes);
    add(r, "", "Context", R"~((\w+) is the selected jump target)~", select_named);
    add(r, "", "Outcome", R"~((\w+) is the selected jump target)~", [](World &w, M m) {
        const auto &s = *w.session;
        require(s.target() && s.catalog().system(*s.target()).name == m[1].str(), "selection");
    });
    add(r, "", "Context",
        "a pilot ship whose selected jump target is not the first jump target of its star system",
        [](World &w, M) {
            w.game().press("next_target");
            require(w.game().target()->value != routes(w, current(w)).at(0).get<std::string>(),
                    "first selected");
        });
    add(r, "", "Action", "the ship arrives in another star system", [](World &w, M) {
        w.act();
        jump(w);
    });
    add(r, "", "Outcome", "the first jump target of that star system is the selected jump target",
        [](World &w, M) {
            require(w.session->target()->value == routes(w, current(w)).at(0).get<std::string>(),
                    "selection kept");
        });
    add(r, "", "Context",
        R"~(a pilot ship holding (\d+) fuel in a star system whose jump fuel cost is (\d+))~",
        [](World &w, M m) {
            home(w)["jump_fuel_cost"] = num(m[2]);
            staged_fuel(w, num(m[1]));
        });
    add(r, "", "Context", "a neighbouring star system is the selected jump target",
        [](World &w, M) { w.stage([](World &v) { v.game().press("next_target"); }); });
    add(r, "", "Context", R"~(the selected jump target has a jump fuel cost of (\d+))~",
        [](World &w, M m) {
            const std::string first = home(w).at("jump_targets").at(0);
            row(w.setup()["star_systems"], first)["jump_fuel_cost"] = num(m[1]);
        });
    add(r, "", "Outcome", "the ship is in the target star system", [](World &w, M) {
        require(current(w) == w.before.value().target()->value, "not in the target star system");
    });
    add(r, "", "Outcome", "the ship is at rest at the target's arrival point, facing the star",
        [](World &w, M) { at_arrival(w, w.before.value().target()->value); });
    add(r, "", "Outcome", "the ship is in the same star system(, where it was)?", same_system);
    add(r, "", "Context", "a pilot ship in a star system that has no jump targets",
        [](World &w, M) { home(w)["jump_targets"] = json::array(); });
    add(r, "", "Outcome", "nothing happens( and the HUD flashes no message)?", nothing_happens);
    add(r, "", "Context",
        "a pilot ship whose selected jump target is the second jump target of its star system",
        [](World &w, M) {
            w.game().press("next_target");
            require(w.game().target()->value == routes(w, current(w)).at(1).get<std::string>(),
                    "second selected");
        });
    add(r, "", "Outcome", "the second jump target is still the selected jump target",
        [](World &w, M) {
            require(w.session->target()->value == routes(w, current(w)).at(1).get<std::string>(),
                    "selection lost");
        });
}

void populated(World &w, M m) {
    auto &here = home(w);
    here["asteroid_fields"] = single(here.at("asteroid_fields"), num(m[1]));
    here["raider_packs"] = single(here.at("raider_packs"), num(m[2]));
    w.stage([](World &v) { // damaged and moving, so that keeping them is observable
        auto &raiders = v.game().system().raider_ships;
        for (std::size_t i = 0; i < raiders.size(); ++i) {
            raiders[i].structure.current_hp.value -= 5;
            raiders[i].velocity = model::Vector3D{40.0f + 5.0f * static_cast<float>(i), 0, 30};
        }
    });
    stage_pods(w, num(m[3]));
}

void destroyed(World &w, M) {
    w.act();
    kill_pilot(w);
}

void same_world(World &w, M m) {
    const auto &now = w.session->system();
    const auto &then = w.control.value().system();
    require(now.asteroids.size() == num(m[1]) && now.raider_ships.size() == num(m[2]) &&
                now.fuel_pods.size() == num(m[3]),
            "the star system holds other counts");
    require(ids(now.asteroids) == ids(then.asteroids) &&
                ids(now.raider_ships) == ids(then.raider_ships) &&
                ids(now.fuel_pods) == ids(then.fuel_pods),
            "the star system holds other entities");
}

void raiders_kept(World &w, M) {
    const auto &now = w.session->system().raider_ships;
    require(!now.empty(), "no raider ships");
    for (const auto &r : now) {
        const auto *other = raider(w.control.value(), r.id.value);
        require(other != nullptr, "raider ship missing from the control");
        require(r.structure.current_hp.value == other->structure.current_hp.value &&
                    pos(r) == pos(*other) && sim::velocity(r) == sim::velocity(*other) &&
                    sim::velocity(r).length() > 0,
                "a raider ship changed");
    }
}

void respawn_rules(Rules &r) {
    add(r, "", "Context",
        R"~(a pilot ship holding (\d+) fuel whose ship blueprint has maximum structure HP of (\d+))~",
        [](World &w, M m) {
            blueprint(w)["structure_max_hp"] = num(m[2]);
            staged_fuel(w, num(m[1]));
        });
    add(r, "respawn.feature", "Action", "a hit takes its structure HP to 0", destroyed);
    add(r, "", "Action", "the pilot ship is destroyed there", destroyed);
    add(r, "", "Action", "the (?:pilot )?ship is destroyed and comes back at the arrival point",
        destroyed);
    add(r, "", "Outcome", R"~(the ship has (\d+) structure HP)~", [](World &w, M m) {
        require(w.session->pilot().structure.current_hp.value == num(m[1]), "structure HP");
    });
    add(r, "", "Outcome",
        "(?:the pilot ship|the ship) is at rest at the arrival point of that star system, facing "
        "the star",
        [](World &w, M) { at_arrival(w, current(w)); });
    add(r, "", "Context",
        R"~(a star system holding (\d+) asteroids, (\d+) raider ships and (\d+) fuel pods?)~",
        populated);
    add(r, "", "Outcome",
        R"~(the star system holds the same (\d+) asteroids, (\d+) raider ships and (\d+) fuel pods?)~",
        same_world);
    add(r, "", "Outcome", "each raider ship keeps its structure HP, its position and its velocity",
        raiders_kept);
}

void shared_rules(Rules &r) {
    add(r, "", "Context", R"~(the ship holds (\d+) fuel)~",
        [](World &w, M m) { staged_fuel(w, num(m[1])); });
    add(r, "", "Action", R"~(the ship holds (\d+) fuel)~", [](World &w, M m) {
        w.act();
        w.game().pilot().fuel.value = static_cast<float>(num(m[1]));
        w.ticks(1, {});
    });
    add(r, "", "Outcome", R"~(the ship holds (\d+) fuel)~", [](World &w, M m) {
        require(w.session->pilot().fuel.value == num(m[1]), "fuel mismatch");
    });
    add(r, "", "Action", R"~(the player presses "(\w+)")~", [](World &w, M m) {
        require(row(w.doc("controls").at("actions"), m[1].str()).at("kind") == "press",
                "not a press action");
        w.act();
        w.game().press(m[1].str());
    });
    add(r, "", "Action", "the pilot ship jumps to another star system", [](World &w, M) {
        w.act();
        jump(w);
    });
}
} // namespace

void select_route(sim::Session &s, const std::string &id) {
    const auto count = s.catalog().system(s.pilot().current_system).jump_targets.size();
    for (std::size_t i = 0; i < count && s.target()->value != id; ++i)
        s.press("next_target");
    require(s.target() && s.target()->value == id, "route not selectable");
}

void kill_pilot(World &w) {
    auto &s = w.game();
    auto &ship = s.pilot();
    ship.position = sim::xyz(pos(ship) + sim::V{400, -300, 200});
    ship.velocity = model::Vector3D{-30, 0, 0};
    const sim::Q attitude{sim::V{0, 1, 0}, 1.2f};
    ship.orientation = model::Attitude{attitude.x, attitude.y, attitude.z, attitude.w};
    w.ticks(30, {}); // flying away from the arrival point, with the camera trailing
    const auto &weapon = s.catalog().galaxy.weapon_blueprints.at(0);
    s.pilot().structure.current_hp = weapon.damage; // so that the next hit is lethal
    w.control = s;
    w.control.value().step(World::dt, {});
    const float gap = s.spec().tuning.flight.ship_hit_radius.value + 1;
    const auto at = pos(s.pilot()) - sim::V{gap, 0, 0};
    s.shots.push_back(
        {++s.next_shot, weapon.id, false, at, at, sim::V{weapon.projectile_speed.value, 0, 0}});
    w.shot = s.next_shot;
    w.ticks(1, {});
    require(projectile(s, w.shot) == nullptr, "the shot missed the pilot ship");
}

void travel_steps(Rules &rules) {
    session_rules(rules);
    revisit_rules(rules);
    jump_rules(rules);
    respawn_rules(rules);
    shared_rules(rules);
}
