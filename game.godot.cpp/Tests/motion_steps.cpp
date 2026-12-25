// Flight, system bounds and camera steps, and the held actions other features share.
#include "Tests/steps.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using nlohmann::json;

// The named hold actions, after checking the controls document declares each as one.
std::vector<std::string_view> holdable(const World &w, const std::vector<std::string> &actions) {
    const auto controls = w.doc("controls").at("actions");
    std::vector<std::string_view> held;
    for (const auto &id : actions) {
        require(row(controls, id).at("kind") == "hold", "not a hold action");
        held.emplace_back(id);
    }
    return held;
}

void hold(World &w, const std::vector<std::string> &actions, double seconds) {
    const auto held = holdable(w, actions);
    w.act();
    w.ticks(static_cast<int>(std::lround(seconds / World::dt)), sim::held_intent(held));
}

void hold_only(World &w, M m) { hold(w, {m[1].str()}, m[2].matched ? num(m[2]) : 1.0); }

void hold_none(World &w, M m) {
    holdable(w, {m[1].str(), m[2].str()});
    hold(w, {}, 1.0);
}

void turn_only(World &w, M m) {
    holdable(w, {m[1].str(), m[2].str()});
    w.act();
    w.game().point({-120.f / 720, -120.f / 720});
    w.ticks(15, {});
}

float speed_now(const World &w) { return sim::velocity(w.session->pilot()).length(); }

// Every tick of the last action took the drag step off the speed, down to rest.
void dragged(const World &w, std::string_view fraction) {
    const float acceleration =
        blueprint_of(w, w.session->pilot().ship_blueprint.value).at("acceleration");
    const double rate = acceleration * w.number(fraction);
    require(!w.samples.empty(), "no ticks ran");
    double previous = sim::velocity(w.before.value().pilot()).length();
    for (const auto &sample : w.samples) {
        const double speed = sim::velocity(sample.pilot).length();
        require(std::abs(speed - std::max(0.0, previous - rate * World::dt)) < 1e-3,
                "speed did not drop by the drag");
        previous = speed;
    }
    require(previous < sim::velocity(w.before.value().pilot()).length(), "did not slow down");
}

void stays_at_rest(World &w, M) {
    const auto first = std::find_if(w.samples.begin(), w.samples.end(), [](const auto &sample) {
        return sim::velocity(sample.pilot).length() == 0;
    });
    require(first != w.samples.end(), "never came to rest");
    for (auto it = first; it != w.samples.end(); ++it)
        require(sim::velocity(it->pilot).length() == 0, "moved again after coming to rest");
}

void along_nose(World &w, M m) {
    const auto v = sim::velocity(w.session->pilot());
    const auto nose = sim::nose(w.session->pilot());
    const float sign = m[2].str() == "of" ? 1.0f : -1.0f;
    require(std::abs(v.length() - num(m[1])) < 1e-3, "speed");
    require(near(v.normalized(), nose * sign, 1e-4f), "direction");
}

void strafed(World &w, M m) {
    const std::map<std::string, sim::V> directions{
        {"left", {-1, 0, 0}}, {"right", {1, 0, 0}}, {"up", {0, 1, 0}}, {"down", {0, -1, 0}}};
    const auto facing = sim::rotation(w.before.value().pilot());
    const auto expected = facing.xform(directions.at(m[1].str())) * static_cast<float>(num(m[2]));
    const auto &ship = w.session->pilot();
    require(sim::rotation(ship).is_equal_approx(facing), "strafe turned the ship");
    require(near(sim::velocity(ship), expected, 1e-3f), "ship-relative strafe velocity");
}

void capped(World &w, M m) {
    for (const auto &sample : w.samples)
        require(sim::velocity(sample.pilot).length() <= num(m[1]) + 1e-3, "exceeded max speed");
    require(std::abs(speed_now(w) - num(m[1])) < 1e-3, "speed");
}

void rate_turn(World &w, double rate, sim::V probe, sim::V toward) {
    const double seconds = static_cast<double>(w.samples.size()) * World::dt;
    require(!w.samples.empty(), "no ticks ran");
    turned(sim::rotation(w.before.value().pilot()), sim::rotation(w.session->pilot()), probe,
           toward, rate * seconds);
}

void kept_direction(World &w, M) {
    const auto start = sim::velocity(w.before.value().pilot()).normalized();
    for (const auto &sample : w.samples)
        require(near(sim::velocity(sample.pilot).normalized(), start, 1e-4f), "velocity turned");
    require(!near(sim::nose(w.session->pilot()), sim::nose(w.before.value().pilot())),
            "the ship did not turn");
    dragged(w, "flight.drag_fraction");
}

void flight_rules(Rules &r) {
    add(r, "", "Context",
        R"~(a pilot ship at rest whose ship blueprint has an acceleration of (\d+) metres per second squared)~",
        [](World &w, M m) {
            blueprint(w)["acceleration"] = num(m[1]);
            fly_tilted(w, 0, {});
        });
    add(r, "", "Context", R"~(a pilot ship moving at (\d+) metres per second( along its nose)?)~",
        [](World &w, M m) {
            fly_tilted(w, num(m[1]),
                       m[2].matched ? sim::V{0, 0, -1} : sim::V{1, 0, -1}.normalized());
        });
    add(r, "", "Context",
        R"~(a pilot ship moving at its ship blueprint max speed of (\d+) metres per second)~",
        [](World &w, M m) {
            blueprint(w)["max_speed"] = num(m[1]);
            fly_tilted(w, num(m[1]), {0, 0, -1});
        });
    add(r, "", "Context",
        R"~(a pilot ship whose ship blueprint has a turn rate of (\d+(?:\.\d+)?) radians per second)~",
        [](World &w, M m) {
            blueprint(w)["turn_rate"] = num(m[1]);
            fly_tilted(w, 0, {});
        });
    add(r, "", "Action", R"~(the player holds "(\w+)"(?: for (\d+(?:\.\d+)?) seconds?)?)~",
        hold_only);
    add(r, "", "Action", R"~(the player holds neither "(\w+)" nor "(\w+)")~", hold_none);
    add(r, "", "Action", R"~(the player holds "(\w+)" and "(\w+)" together)~",
        [](World &w, M m) { hold(w, {m[1].str(), m[2].str()}, 1.0); });
    add(r, "", "Action", R"~(the player turns the ship without holding "(\w+)" or "(\w+)")~",
        turn_only);
    add(r, "", "Outcome",
        R"~(the ship moves at (\d+) metres per second in the direction (of|opposite to) its nose)~",
        along_nose);
    add(r, "strafing.feature", "Outcome",
        R"~(the ship moves (left|right|up|down) at (\d+) metres per second without turning)~",
        strafed);
    add(r, "", "Outcome", R"~(the ship moves at (\d+) metres per second)~", capped);
    add(r, "", "Outcome",
        R"~(the ship slows down at the "(flight\.drag_fraction)" of its ship blueprint acceleration)~",
        [](World &w, M m) { dragged(w, m[1].str()); });
    add(r, "", "Outcome", "the ship stays at rest once its speed reaches 0", stays_at_rest);
    add(r, "", "Outcome",
        R"~(the nose (rises|drops) at (\d+(?:\.\d+)?) radians per second relative to the ship itself)~",
        [](World &w, M m) {
            rate_turn(w, num(m[2]), {0, 0, -1}, {0, m[1].str() == "rises" ? 1.0f : -1.0f, 0});
        });
    add(r, "", "Outcome",
        R"~(the nose swings to the ship's (left|right) at (\d+(?:\.\d+)?) radians per second)~",
        [](World &w, M m) {
            rate_turn(w, num(m[2]), {0, 0, -1}, {m[1].str() == "left" ? -1.0f : 1.0f, 0, 0});
        });
    add(r, "", "Outcome",
        R"~(the ship's (left|right) side dips at (\d+(?:\.\d+)?) radians per second)~",
        [](World &w, M m) {
            rate_turn(w, num(m[2]), {m[1].str() == "left" ? -1.0f : 1.0f, 0, 0}, {0, -1, 0});
        });
    add(r, "", "Outcome", "the ship keeps moving in its former direction while drag slows it",
        kept_direction);
}

void cursor_rules(Rules &r) {
    add(r, "", "Action",
        R"(the player places the crosshair at (fine aim|half steering|full steering|twice full radius) to the right)",
        [](World &w, M m) {
            w.act();
            w.game().point({sight_radius(w, m[1].str()), 0});
        });
    add(r, "", "Action", R"(the crosshair stays there for (\d+(?:\.\d+)?) seconds?)",
        [](World &w, M m) {
            w.act();
            w.ticks(static_cast<int>(std::lround(num(m[1]) / World::dt)), {});
        });
    add(r, "", "Action", "the player centres the crosshair", [](World &w, M) {
        w.act();
        w.game().point({});
    });
    add(r, "", "Outcome", R"(the ship holds its heading for (\d+(?:\.\d+)?) seconds?)",
        [](World &w, M m) {
            const auto count = static_cast<int>(std::lround(num(m[1]) / World::dt));
            require(count > 0, "empty observation");
            const auto before = sim::rotation(w.game().pilot());
            for (int i = 0; i < count; ++i) {
                w.ticks(1, {});
                const auto now = sim::rotation(w.game().pilot());
                require(now.is_equal_approx(before), "turn after centre");
            }
        });
    add(r, "flight.feature", "Action",
        R"(the player moves the crosshair to full steering (up|down|left|right))",
        [](World &w, M m) {
            w.act();
            const auto d = m[1].str();
            const godot::Vector2 axis{
                static_cast<float>(d == "right") - static_cast<float>(d == "left"),
                static_cast<float>(d == "down") - static_cast<float>(d == "up")};
            const auto full = static_cast<float>(w.number("controls.steering.full_vh"));
            w.game().point(axis * full);
            w.ticks(60, {});
        });
}

// Just inside the bounds, heading out and along them; `control` flies the same ship unbounded.
void beyond_bounds(World &w, M m) {
    w.act();
    auto &s = w.game();
    const sim::V out{0.6f, 0, 0.8f};
    auto &ship = s.pilot();
    ship.position = sim::xyz(out * static_cast<float>(num(m[1]) - 1));
    ship.velocity = sim::xyz(out * 120 + sim::V{0, 40, 0});
    w.control = s;
    auto &free = w.control.value().pilot();
    sim::fly(free, s.catalog().ship(free.ship_blueprint), {}, s.spec().tuning.flight,
             static_cast<float>(World::dt));
    w.ticks(1, {});
}

void held_at(World &w, M m) {
    const auto at = pos(w.session->pilot());
    const auto free = pos(w.control.value().pilot());
    require(free.length() > num(m[1]), "the ship would not have left the bounds");
    require(std::abs(at.length() - num(m[1])) < 1e-2, "not held at the bounds");
    require(near(at.normalized(), free.normalized(), 1e-5f), "moved off its radial");
}

void slid(World &w, M) {
    const auto radial = pos(w.session->pilot()).normalized();
    const auto free = sim::velocity(w.control.value().pilot());
    const auto v = sim::velocity(w.session->pilot());
    require(near(v, free - radial * free.dot(radial)), "velocity is not the tangential part");
    require(v.length() > 1, "no velocity left along the bounds");
}

void raider_at_bounds(World &w, M m) {
    home(w)["bounds_radius"] = num(m[1]);
    const auto radius = static_cast<float>(num(m[1]));
    w.stage([radius](World &v) {
        auto &raiders = v.game().system().raider_ships;
        raiders.resize(1);
        const sim::V out{0.6f, 0, 0.8f};
        raiders[0].position = sim::xyz(out * (radius - 1));
        raiders[0].velocity = sim::xyz(out * 100);
        v.subject = raiders[0].id.value;
    });
}

// `control` flies the raider by its own decision with nothing holding it.
void raider_leaves(World &w, M) {
    w.act();
    auto &s = w.game();
    w.control = s;
    auto &free = w.control.value().system().raider_ships.at(0);
    const auto &type = s.catalog().raider(free.raider_type);
    const auto input = sim::decide(free, s.pilot(), s.catalog(), s.spec().tuning.raider_ai);
    sim::fly(free, s.catalog().ship(type.ship_blueprint), input, s.spec().tuning.flight,
             static_cast<float>(World::dt));
    w.ticks(1, {});
}

void raider_unbounded(World &w, M) {
    const auto *now = raider(*w.session, w.subject);
    const auto &free = w.control.value().system().raider_ships.at(0);
    const float bounds = system_of(w, w.session->pilot().current_system.value).at("bounds_radius");
    require(now != nullptr, "the raider ship is gone");
    require(pos(*now).length() > bounds, "the raider ship did not leave the bounds");
    require(pos(*now) == pos(free) && sim::velocity(*now) == sim::velocity(free),
            "the raider ship was held");
    require(sim::velocity(*now).dot(pos(*now)) > 0, "the outward velocity was removed");
}

void bounds_rules(Rules &r) {
    add(r, "", "Context", R"~(a pilot ship in a star system with a bounds radius of (\d+) metres)~",
        [](World &w, M m) { home(w)["bounds_radius"] = num(m[1]); });
    add(r, "", "Action", R"~(the ship would move farther than (\d+) metres from the star)~",
        beyond_bounds);
    add(r, "", "Outcome", R"~(the ship is held at (\d+) metres from the star)~", held_at);
    add(r, "", "Outcome", "the ship keeps only the part of its velocity that runs along the bounds",
        slid);
    add(r, "", "Context",
        R"~(a raider ship in a star system with a bounds radius of (\d+) metres)~",
        raider_at_bounds);
    add(r, "", "Action", R"~(the raider ship moves farther than (\d+) metres from the star)~",
        raider_leaves);
    add(r, "", "Outcome", "the raider ship keeps its position and its velocity", raider_unbounded);
}

sim::V offset(const World &w, const std::string &path) {
    const auto value = w.slot(path);
    return {value.at("x"), value.at("y"), value.at("z")};
}

sim::V goal(const model::PilotShip &ship, sim::V offset) {
    return pos(ship) + sim::rotation(ship).xform(offset);
}

void at_offset(World &w, M m) {
    const auto &s = *w.session;
    require(near(s.camera.position, goal(s.pilot(), offset(w, m[1].str())), 1e-2f),
            "the camera is not at its offset");
}

void snapped(World &w, M m) {
    at_offset(w, m);
    require(w.samples.empty(), "time passed");
    if (w.before)
        require(!near(w.before.value().camera.position, w.session->camera.position, 1),
                "the camera was already there");
}

void closes_gap(World &w, M m) {
    const auto shift = offset(w, m[1].str());
    const double keep = std::exp(-w.number(m[2].str()) * World::dt);
    float widest = 0;
    require(!w.samples.empty(), "no ticks ran");
    for (const auto &sample : w.samples) {
        const auto target = goal(sample.pilot, shift);
        const auto gap = target - sample.camera_before.position;
        require(near(sample.camera.position, target - gap * static_cast<float>(keep), 2e-3f),
                "the camera did not close the gap at the follow rate");
        widest = std::max(widest, gap.length());
    }
    require(widest > 1, "there was no gap to close");
}

void looks_along(const sim::Camera &camera, const model::PilotShip &ship) {
    const auto ship_rotation = sim::rotation(ship);
    require(near(camera.rotation.xform({0, 0, -1}), ship_rotation.xform({0, 0, -1}), 1e-5f) &&
                near(camera.rotation.xform({0, 1, 0}), ship_rotation.xform({0, 1, 0}), 1e-5f),
            "the camera does not look along the nose with the ship's up");
}

void camera_rules(Rules &r) {
    add(r, "camera.feature", "Context", "a pilot ship at rest with the crosshair centred",
        [](World &w, M) {
            fly_tilted(w, 0, {});
            w.stage([](World &v) { v.ticks(300, {}); });
        });
    add(r, "", "Outcome", R"~(the camera is at the "(camera\.offset)" in the ship's own frame)~",
        at_offset);
    add(r, "", "Outcome", R"~(the camera is at once at its "(camera\.offset)" position)~", snapped);
    add(r, "camera.feature", "Outcome",
        "the camera looks along the nose with the ship's up as its up",
        [](World &w, M) { looks_along(w.game().camera, w.game().pilot()); });
    add(r, "", "Outcome", R"~(the field of view is the "(camera\.fov_degrees)")~",
        [](World &w, M m) {
            require(w.session->spec().camera.fov_degrees == w.number(m[1].str()), "field of view");
        });
    add(r, "", "Outcome", R"~(nothing farther than the "(camera\.far_plane)" is drawn)~",
        [](World &w, M m) {
            require(w.session->spec().camera.far_plane.value == w.number(m[1].str()), "far plane");
        });
    add(r, "", "Action", "the ship moves or turns", [](World &w, M) {
        w.act();
        w.game().point({-120.f / 720, -120.f / 720});
        w.ticks(30, sim::held_intent({"thrust"}));
        w.game().point({});
        w.ticks(30, sim::held_intent({"reverse", "roll_right"}));
    });
    add(r, "", "Outcome",
        R"~(the camera closes the gap to its "(camera\.offset)" position at the "(camera\.follow_rate)")~",
        closes_gap);
    add(r, "camera.feature", "Outcome",
        R"(the (ship|camera) has turned right by (\d+\.\d+) radians)", [](World &w, M m) {
            const auto &s = w.game();
            const auto q = m[1].str() == "ship" ? sim::rotation(s.pilot()) : s.camera.rotation;
            turned({0, 0, 0, 1}, q, {0, 0, -1}, {1, 0, 0}, num(m[2]));
        });
    add(r, "camera.feature", "Outcome", "the requested aim is right of the camera centre line",
        [](World &w, M) {
            const auto &s = w.game();
            require(s.camera.rotation.inverse().xform(s.aim_direction()).x > 0, "centre-line aim");
        });
    add(r, "camera.feature", "Outcome", "the lead decreases without turning the ship",
        [](World &w, M) {
            const auto &s = w.game();
            const sim::V forward{0, 0, -1};
            const auto nose = sim::nose(s.pilot());
            const auto before = s.camera.rotation.xform(forward).angle_to(nose);
            w.ticks(6, {});
            const auto after = s.camera.rotation.xform(forward).angle_to(nose);
            require(near(sim::nose(s.pilot()), nose), "turn after centre");
            require(after > 0 && after < before, "lead did not decrease");
        });
}
} // namespace

float sight_radius(const World &w, std::string_view level) {
    const float neutral = static_cast<float>(w.number("controls.steering.neutral_vh"));
    const float full = static_cast<float>(w.number("controls.steering.full_vh"));
    if (level == "fine aim")
        return neutral * 0.75f;
    if (level == "half steering")
        return (neutral + full) / 2;
    if (level == "full steering")
        return full;
    if (level == "twice full radius")
        return full * 2;
    throw std::invalid_argument("unknown sight level");
}

sim::Q tilted() { return {sim::V{0.3f, 1, -0.4f}.normalized(), 1.1f}; }

void face(model::SpaceEntity &entity, sim::Q attitude) {
    entity.orientation = model::Attitude{attitude.x, attitude.y, attitude.z, attitude.w};
}

void fly_tilted(World &w, double speed, sim::V local) {
    w.stage([speed, local](World &v) {
        auto &ship = v.game().pilot();
        ship.position = sim::xyz(pos(ship) + sim::V{400, -300, 200});
        face(ship, tilted());
        ship.velocity = sim::xyz(tilted().xform(local) * static_cast<float>(speed));
    });
}

void motion_steps(Rules &rules) {
    flight_rules(rules);
    cursor_rules(rules);
    bounds_rules(rules);
    camera_rules(rules);
}
