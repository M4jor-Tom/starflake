#include "Sim/hud.hpp"
#include "Tests/fixture.hpp"
#include "Tests/require.hpp"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using fixture::tick;
using nlohmann::json;

// The shipped documents with hud.json edited.
template <class Edit> Documents with_hud(Edit edit) {
    auto files = fixture::docs();
    auto hud = json::parse(files.at("hud"));
    edit(hud);
    files["hud"] = hud.dump();
    return files;
}

json &message(json &hud, const char *id) {
    for (auto &m : hud["messages"])
        if (m.at("id") == id)
            return m;
    throw std::runtime_error("no message");
}

std::vector<std::string> ids(const std::vector<sim::Readout> &rows) {
    std::vector<std::string> out;
    for (const auto &row : rows)
        out.push_back(row.id.value);
    return out;
}

std::string text(const sim::Session &s, const char *id) {
    for (const auto &row : sim::readouts(s))
        if (row.id.value == id)
            return row.text;
    return "(hidden)";
}

void authored_message() {
    const auto files = with_hud([](json &hud) {
        hud["number_decimals"] = 2;
        message(hud, "welcome")["text"] = "{system_name} · {fuel}";
    });
    auto s = fixture::start(fixture::core(), files);
    require(s.message_id == "welcome" && s.message_text == "Sol · 0.00", "authored welcome");
}

void shipped_readouts() {
    auto s = fixture::start();
    require(ids(sim::readouts(s)) == std::vector<std::string>{"system", "structure_hp", "fuel",
                                                              "jump_route_fuel_short", "counts",
                                                              "crosshair", "controls_help"},
            "five permanent readouts plus one fuel and one route wording");
    require(text(s, "system") == "Sol  ·  class G star", "system line");
    require(text(s, "structure_hp") == "Structure HP  100 / 100", "structure line");
    require(text(s, "fuel") == "Fuel  0 / 150", "fuel line");
    require(text(s, "jump_route_fuel_short") == "Jump to Alpha Centauri: 60 more fuel needed",
            "fuel short line");
    require(text(s, "counts") == "Asteroids 10  ·  Raiders 2  ·  Fuel pods 0", "counts line");
    require(text(s, "controls_help") ==
                "W/S thrust  ·  A/D yaw  ·  ↑/↓ pitch  ·  Q/E roll  ·  Space or click fire  ·  "
                "Tab next jump target  ·  J jump  ·  Esc pause",
            "US fallback key names");
    s.pilot().fuel = model::Amount{60};
    require(text(s, "jump_route_ready") == "Jump to Alpha Centauri: READY, press J", "ready line");
    require(text(s, "jump_route_fuel_short") == "(hidden)", "one route wording");
    s.press("next_target");
    require(text(s, "jump_route_ready") == "Jump to Barnard's Star: READY, press J",
            "route follows the selection");
    s.pilot().fuel = model::Amount{150};
    require(text(s, "fuel_tank_full") == "Fuel  150 / 150  (full)" && text(s, "fuel") == "(hidden)",
            "full tank wording");
}

void no_route_and_order() {
    auto galaxy = fixture::core();
    galaxy["star_systems"][0]["jump_targets"] = json::array();
    auto lone = fixture::start(galaxy, fixture::docs());
    require(text(lone, "jump_route_none") == "No jump route" &&
                text(lone, "jump_route_ready") == "(hidden)",
            "no route wording");

    const auto files = with_hud([](json &hud) {
        auto &rows = hud["readouts"];
        std::reverse(rows.begin(), rows.end());
    });
    auto s = fixture::start(fixture::core(), files);
    require(ids(sim::readouts(s)) == std::vector<std::string>{"controls_help", "crosshair",
                                                              "counts", "jump_route_fuel_short",
                                                              "fuel", "structure_hp", "system"},
            "readouts keep the authored order");
}

void numbers() {
    const auto files = with_hud([](json &hud) {
        hud["number_decimals"] = 2;
        for (auto &row : hud["readouts"])
            if (row.at("id") == "jump_route_ready")
                row["text"] = "missing {fuel_missing} of {jump_fuel_cost}";
    });
    auto s = fixture::start(fixture::core(), files);
    s.pilot().structure.current_hp = model::Amount{37.25f};
    s.pilot().fuel = model::Amount{70.296f};
    require(text(s, "structure_hp") == "Structure HP  37.25 / 100.00", "fractional HP");
    require(text(s, "fuel") == "Fuel  70.30 / 150.00", "fractional fuel");
    require(text(s, "jump_route_ready") == "missing 0.00 of 60.00", "missing fuel never negative");
    require(text(s, "counts") == "Asteroids 10  ·  Raiders 2  ·  Fuel pods 0", "counts integral");
    auto rounded = fixture::start();
    rounded.pilot().structure.current_hp = model::Amount{37.25f};
    require(text(rounded, "structure_hp") == "Structure HP  37 / 100", "rounded to zero decimals");
}

void key_names() {
    auto files = fixture::docs();
    auto controls = json::parse(files.at("controls"));
    for (auto &action : controls["actions"])
        if (action.at("id") == "jump")
            action["bindings"] = json::array({{{"device", "keyboard"}, {"key", "KeyQ"}}});
    files["controls"] = controls.dump();
    const sim::Labels azerty{{model::PhysicalKey::KEY_Q, "A"}, {model::PhysicalKey::KEY_W, "Z"}};
    auto s = fixture::start(fixture::core(), files, 1, azerty);
    s.pilot().fuel = model::Amount{60};
    require(text(s, "jump_route_ready") == "Jump to Alpha Centauri: READY, press A",
            "remapped key printed by the layout");
    require(text(s, "controls_help").rfind("Z/S thrust", 0) == 0, "layout letters, US fallback");
    for (const auto &action : s.spec().controls.actions)
        if (action.id.value == "fire")
            require(sim::keys(action, {}) == "Space or click", "Space or click");
}

void message_timing() {
    auto s = fixture::start();
    for (int i = 0; i < 239; ++i)
        s.step(tick, {});
    require(s.message_id == "welcome", "last visible tick");
    s.press("pause");
    for (int i = 0; i < 600; ++i)
        s.step(tick, {});
    s.press("pause");
    require(s.message_id == "welcome", "paused ticks do not age the message");
    s.step(tick, {});
    require(s.message_id.empty() && s.message_text.empty(), "first expired tick");

    s.step(tick, {});
    s.press("jump");
    require(s.message_text == "Jumping out of Sol costs 60 fuel.", "refusal text");
    for (int i = 0; i < 100; ++i)
        s.step(tick, {});
    s.pilot().fuel = model::Amount{60};
    s.press("jump");
    s.press("next_target");
    require(s.message_id == "jumped" && s.message_text == "Jumped to Alpha Centauri." &&
                s.message_left == s.spec().hud.message_duration_seconds,
            "replacement restarts with the reached system frozen");
}

void precision_guard() {
    for (const int decimals : {-1, 10, 1000000}) {
        std::string what;
        try {
            (void)fixture::start(fixture::core(),
                                 with_hud([&](json &hud) { hud["number_decimals"] = decimals; }));
        } catch (const std::invalid_argument &error) {
            what = error.what();
        }
        require(what.rfind("hud.json: number_decimals", 0) == 0, "unbounded precision rejected");
    }
}

void death_flash() {
    auto galaxy = fixture::core();
    galaxy["weapon_blueprints"][1]["damage"] = 100;
    auto s = fixture::empty(galaxy);
    s.step(tick, {});
    fixture::shoot(s, {0, 0, -50}, {0, 0, 6000}, false, "pirate_blaster");
    s.step(tick, {});
    require(s.message_id == "ship_destroyed" &&
                s.message_text == "Ship destroyed. Repaired at the arrival point, fuel kept." &&
                s.message_left == s.spec().hud.message_duration_seconds,
            "death partway through a tick flashes for the full duration");
}

// Only the "key:" prefix names a control action: a placeholder that merely sorts before it is
// unknown, even when its tail is an action.
void key_prefix_only() {
    const auto s = fixture::start();
    try {
        (void)sim::render(s, "{kex:fire}", std::nullopt);
    } catch (const std::invalid_argument &) {
        return;
    }
    require(false, "lookalike key placeholder rejected");
}
} // namespace

void display_checks() {
    authored_message();
    shipped_readouts();
    no_route_and_order();
    numbers();
    key_names();
    message_timing();
    death_flash();
    precision_guard();
    key_prefix_only();
}
