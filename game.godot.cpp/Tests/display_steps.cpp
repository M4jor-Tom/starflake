// HUD and pause steps.
#include "Sim/hud.hpp"
#include "Tests/steps.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace {
using nlohmann::json;

const sim::Readout *shown(const std::vector<sim::Readout> &rows, const std::string &id) {
    const auto found =
        std::find_if(rows.begin(), rows.end(), [&](const auto &row) { return row.id.value == id; });
    return found == rows.end() ? nullptr : &*found;
}

// A number as the HUD should print it, formatted independently of the HUD code.
std::string printed(const World &w, double value) {
    char text[64];
    std::snprintf(text, sizeof text, "%.*f", static_cast<int>(w.number("hud.number_decimals")),
                  value);
    return text;
}

bool has(const std::string &text, const std::string &part) {
    return text.find(part) != std::string::npos;
}

// The readout is filled in, and shows the session values its line is about.
void filled(const World &w, const sim::Readout &row) {
    const auto &s = *w.session;
    const auto &text = row.text;
    const auto &id = row.id.value;
    const auto &ship = s.pilot();
    require(!text.empty() && !has(text, "{") && !has(text, "}"), "an unfilled readout");
    const auto capacity = s.catalog().ship(ship.ship_blueprint).fuel_capacity.value;
    const bool ok =
        (id == "system" && has(text, s.catalog().system(ship.current_system).name)) ||
        (id == "structure_hp" && has(text, printed(w, ship.structure.current_hp.value)) &&
         has(text, printed(w, ship.structure.max_hp.value))) ||
        ((id == "fuel" || id == "fuel_tank_full") && has(text, printed(w, ship.fuel.value)) &&
         has(text, printed(w, capacity))) ||
        (id == "counts" && has(text, std::to_string(s.system().asteroids.size())) &&
         has(text, std::to_string(s.system().raider_ships.size()))) ||
        (id != "system" && id != "structure_hp" && id != "fuel" && id != "fuel_tank_full" &&
         id != "counts");
    require(ok, "a readout shows the wrong values");
}

// Shows `on` in authored order, filled in, and none of `off`.
void shows(const World &w, const std::vector<std::string> &on,
           const std::vector<std::string> &off) {
    const auto rows = sim::readouts(*w.session);
    std::vector<std::string> authored;
    const auto hud = w.doc("hud");
    for (const auto &entry : hud.at("readouts"))
        authored.push_back(entry.at("id"));
    auto next = authored.begin();
    for (const auto &row : rows) {
        next = std::find(next, authored.end(), row.id.value);
        require(next != authored.end(), "readouts out of authored order");
    }
    for (const auto &id : on) {
        const auto *row = shown(rows, id);
        require(row != nullptr, "a readout is missing");
        filled(w, *row);
    }
    for (const auto &id : off)
        require(shown(rows, id) == nullptr, "a readout is shown");
}

void shows_list(World &w, M m) {
    std::vector<std::string> ids;
    std::stringstream text(m[1].str());
    for (std::string part; std::getline(text, part, '"');)
        if (std::getline(text, part, '"'))
            ids.push_back(part);
    shows(w, ids, {});
}

// The digits after the decimal point of each number in the text.
std::vector<std::size_t> decimals_in(const std::string &text) {
    std::vector<std::size_t> out;
    const auto digit = [&](std::size_t i) {
        return i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]));
    };
    for (std::size_t i = 0; i < text.size();) {
        if (!digit(i)) {
            ++i;
            continue;
        }
        while (digit(i))
            ++i;
        const auto point = i;
        if (i < text.size() && text[i] == '.' && digit(i + 1))
            for (++i; digit(i);)
                ++i;
        out.push_back(i == point ? 0 : i - point - 1);
    }
    return out;
}

void rounded(World &w, M m) {
    const auto decimals = static_cast<std::size_t>(w.number(m[1].str()));
    const auto hp = w.session->pilot().structure.current_hp.value;
    require(hp != static_cast<float>(static_cast<int>(hp)), "no fractional value to round");
    for (const auto &row : sim::readouts(*w.session)) {
        filled(w, row);
        for (const auto count : decimals_in(row.text))
            require(count == decimals, "a number with other decimals");
    }
}

std::string template_of(const World &w, const std::string &message) {
    return row(w.doc("hud").at("messages"), message).at("text");
}

void flashes(World &w, M m) {
    const auto &s = *w.session;
    const auto text = template_of(w, m[1].str());
    require(s.message_id == m[1].str(), "another message");
    require(s.message_left == w.number("hud.message_duration_seconds"), "not a fresh message");
    require(!s.message_text.empty() && !has(s.message_text, "{") &&
                s.message_text.substr(0, text.find('{')) == text.substr(0, text.find('{')),
            "the message text is not the authored one");
}

void trigger(World &w, M m) {
    template_of(w, m[1].str());
    w.act();
    auto &s = w.game();
    const auto &here = system_of(w, s.pilot().current_system.value);
    if (m[1].str() == "ship_destroyed") {
        kill_pilot(w);
    } else {
        s.pilot().fuel.value = m[1].str() == "jumped" ? here.at("jump_fuel_cost").get<float>() : 0;
        s.press("jump");
    }
    require(s.message_id == m[1].str(), "cannot flash that message");
}

// Observed on a copy advanced through real ticks, so that the scenario's session stays put.
void lasts(World &w, M m) {
    const auto &s = *w.session;
    const auto count = static_cast<int>(std::lround(w.number(m[1].str()) / World::dt));
    require(!s.message_id.empty(), "no message");
    auto copy = s;
    for (int i = 1; i < count; ++i)
        copy.step(World::dt, {});
    require(copy.message_id == s.message_id && copy.message_text == s.message_text,
            "the message went early");
    copy.step(World::dt, {});
    require(copy.message_id.empty(), "the message stayed too long");
}

void gone_afterwards(World &w, M) {
    auto copy = *w.session;
    const auto count =
        static_cast<int>(std::lround(w.number("hud.message_duration_seconds") / World::dt));
    for (int i = 0; i < 2 * count; ++i) {
        copy.step(World::dt, {});
        if (i + 1 >= count)
            require(copy.message_id.empty() && copy.message_text.empty(), "a message is shown");
    }
}

void hud_rules(Rules &r) {
    add(r, "", "Context", "a running session", [](World &w, M) {
        w.labels["steer_aim"] = "Active-aim";
        auto &ship = w.game().pilot();
        ship.structure.current_hp.value = ship.structure.max_hp.value - 12.4f;
        ship.fuel.value = 12.4f;
    });
    add(r, "", "Outcome", R"~(the HUD shows ("\w+"(?:, "\w+")* and "\w+"))~", shows_list);
    add(r, "", "Outcome", R"~(every number is rounded to the "(hud\.number_decimals)")~", rounded);
    add(r, "", "Context", R"~(a pilot ship whose ship blueprint has a fuel capacity of (\d+))~",
        [](World &w, M m) { blueprint(w)["fuel_capacity"] = num(m[1]); });
    add(r, "", "Outcome", R"~(the HUD shows "(\w+)" and not "(\w+)")~",
        [](World &w, M m) { shows(w, {m[1].str()}, {m[2].str()}); });
    add(r, "", "Context", R"~(a pilot ship in a star system whose jump fuel cost is (\d+))~",
        [](World &w, M m) { home(w)["jump_fuel_cost"] = num(m[1]); });
    add(r, "", "Outcome", R"~(the HUD shows "(\w+)" and neither "(\w+)" nor "(\w+)")~",
        [](World &w, M m) { shows(w, {m[1].str()}, {m[2].str(), m[3].str()}); });
    add(r, "", "Outcome", R"~(the HUD flashes "(\w+)")~", flashes);
    add(r, "", "Action", R"~(the HUD flashes "(\w+)")~", trigger);
    add(r, "", "Outcome",
        R"~((?:the message|it) is shown for the "(hud\.message_duration_seconds)"(?: from that moment)?)~",
        lasts);
    add(r, "", "Outcome", "no message is shown afterwards", gone_afterwards);
    add(r, "", "Context", R"~(the HUD is showing "(\w+)")~", [](World &w, M m) {
        w.ticks(60, {});
        require(w.session->message_id == m[1].str(), "another message is showing");
    });
    add(r, "", "Outcome", R"~(only "(\w+)" is shown)~", [](World &w, M m) {
        const auto &s = *w.session;
        require(s.message_id == m[1].str() && s.message_text != w.before.value().message_text,
                "another message is shown");
    });
    add(r, "", "Context", "the active bindings have distinct labels", [](World &w, M) {
        require(!w.session, "labels must be supplied before starting");
        const auto controls = w.doc("controls");
        for (const auto &action : controls.at("actions")) {
            const auto id = action.at("id").get<std::string>();
            w.labels[id] = id == "jump" ? "First" : "Active-" + id;
        }
        w.stage([](World &w) {
            auto &s = w.game();
            s.pilot().fuel.value =
                s.catalog().system(s.pilot().current_system).jump_fuel_cost.value;
        });
    });
    add(r, "", "Context", "the active fire action has two alternative labels", [](World &w, M) {
        require(!w.session, "labels must be supplied before starting");
        w.labels["fire"] = "Second or Third";
    });
    add(r, "", "Outcome", R"~(the prompt for "(\w+)" uses its active binding)~", [](World &w, M m) {
        const auto id = m[1].str();
        const auto rows = sim::readouts(w.game());
        const auto *help = shown(rows, "controls_help");
        const auto *ready = shown(rows, "jump_route_ready");
        const auto &label = w.labels.at(id);
        require(help && has(help->text, label + " " + id) && ready &&
                    has(ready->text, "READY, press " + label),
                "active binding missing from help or ready prompt");
    });
    add(r, "", "Outcome", R"~(the prompt for "(\w+)" lists both active bindings)~",
        [](World &w, M m) {
            const auto rows = sim::readouts(w.game());
            const auto *help = shown(rows, "controls_help");
            require(help && has(help->text, "Second or Third " + m[1].str()),
                    "active alternatives missing from help");
        });
}

void crosshair_rules(Rules &r) {
    add(r, "", "Outcome", R"(the single crosshair is (\d+) pixels right of centre)",
        [](World &w, M m) {
            const auto rows = sim::readouts(w.game());
            require(std::count_if(rows.begin(), rows.end(),
                                  [](const auto &v) { return v.id.value == "crosshair"; }) == 1,
                    "one sight");
            require(w.game().crosshair() == godot::Vector2(static_cast<float>(num(m[1])) / 720, 0),
                    "sight offset");
        });
    add(r, "", "Outcome", "the crosshair is centred", [](World &w, M) {
        require(w.game().crosshair() == godot::Vector2{}, "resume retained motion");
    });
    add(r, "", "Outcome", "the requested aim is right of the still-forward camera and nose",
        [](World &w, M) {
            const auto &s = w.game();
            const sim::V forward{0, 0, -1};
            require(near(sim::nose(s.pilot()), forward) &&
                        near(s.camera.rotation.xform(forward), forward) && s.aim_direction().x > 0,
                    "aim independent of turn");
        });
    add(r, "", "Outcome", "the controls help names mouse steering and aim instead of turn keys",
        [](World &w, M) {
            const auto rows = sim::readouts(w.game());
            const auto *help = shown(rows, "controls_help");
            require(help && has(help->text, w.labels.at("steer_aim") + " steer/aim") &&
                        !has(help->text, "A/D") && !has(help->text, "↑"),
                    "incorrect turn help");
        });
}

const sim::Intent busy = sim::held_intent({"fire", "thrust"});

// The pilot ship flies and fires past a raider ship that turns to chase it, while a fuel pod
// drifts toward it and the welcome message counts down.
void in_motion(World &w) {
    auto &s = w.game();
    auto &ship = s.pilot();
    ship.velocity = model::Vector3D{0, 0, -30};
    auto &raider = s.system().raider_ships.at(0);
    raider.position = sim::xyz(pos(ship) + sim::V{300, 0, 0});
    w.ticks(10, busy);
    fixture::add_pod(s, "pod-pause", pos(s.pilot()) + sim::V{200, 0, 0}, 5);
    w.ticks(1, busy);
    require(!s.shots.empty() && !s.system().fuel_pods.empty() &&
                sim::velocity(s.system().raider_ships.at(0)).length() > 0 && s.message_left > 0,
            "the session is not in motion");
}

void button(const World &w, const std::string &id) {
    const auto menus = w.doc("menus");
    for (const auto &menu : menus.at("menus"))
        for (const auto &entry : menu.at("buttons"))
            if (entry.at("id") == id)
                return;
    throw std::runtime_error("no such button");
}

// Everything the player sees moving or counting, as a comparable list of numbers.
std::vector<float> motion(const sim::Session &s) {
    std::vector<float> out;
    const auto put = [&](sim::V v) { out.insert(out.end(), {v.x, v.y, v.z}); };
    put(pos(s.pilot()));
    put(sim::velocity(s.pilot()));
    for (const auto &r : s.system().raider_ships) {
        put(pos(r));
        put(sim::velocity(r));
    }
    for (const auto &shot : s.shots)
        put(shot.position);
    for (const auto &p : s.system().fuel_pods)
        put(pos(p));
    put(s.camera.position);
    out.push_back(static_cast<float>(s.message_left));
    return out;
}

// One more second of play on a copy changes nothing.
sim::Session frozen(const World &w) {
    auto copy = *w.session;
    for (int i = 0; i < 60; ++i)
        copy.step(World::dt, busy);
    return copy;
}

std::vector<float> health(const sim::Session &s) {
    std::vector<float> out{s.pilot().structure.current_hp.value};
    for (const auto &r : s.system().raider_ships)
        out.push_back(r.structure.current_hp.value);
    for (const auto &rock : s.system().asteroids)
        out.push_back(rock.integrity.value);
    return out;
}

// The resumed session and one never paused take the same next tick.
void carries_on(World &w) {
    require(!w.session->paused, "still paused");
    auto resumed = *w.session;
    auto never = w.control.value();
    resumed.step(World::dt, busy);
    never.step(World::dt, busy);
    require(motion(resumed) == motion(never) && resumed.next_shot == never.next_shot,
            "the session did not carry on from where it was");
    require(motion(resumed) != motion(*w.session), "nothing moved");
}

void pause_menu_rules(Rules &r) {
    add(r, "", "Context", R"~(the menu "(\w+)" is open)~", [](World &w, M m) {
        row(w.doc("menus").at("menus"), m[1].str());
        in_motion(w);
        w.control = w.game();
        w.game().press("pause");
        require(w.session->paused, "the menu did not open");
        w.ticks(30, busy);
    });
    add(r, "", "Action", R"~(the player chooses "(\w+)")~", [](World &w, M m) {
        button(w, m[1].str());
        w.act();
        w.game().choose(m[1].str());
    });
    add(r, "", "Outcome", R"~(the menu "(\w+)" closes)~", [](World &w, M m) {
        row(w.doc("menus").at("menus"), m[1].str());
        require(!w.session->paused, "the menu is still open");
    });
    add(r, "", "Outcome",
        "every ship, projectile and fuel pod carries on from where it was, at the velocity it had",
        [](World &w, M) { carries_on(w); });
    add(r, "", "Outcome", R"~(the session carries on as it does when the player chooses "(\w+)")~",
        [](World &w, M m) {
            button(w, m[1].str());
            carries_on(w);
        });
    add(r, "", "Context", "the pilot ship holds enough fuel to jump", [](World &w, M) {
        auto &s = w.game();
        s.pilot().fuel.value = system_of(w, s.pilot().current_system.value).at("jump_fuel_cost");
    });
    add(r, "", "Outcome", "no weapon fires", [](World &w, M) {
        require(w.session->next_shot == w.before.value().next_shot, "a weapon fired");
    });
    add(r, "", "Outcome", "the game closes", [](World &w, M) {
        auto copy = *w.session;
        copy.step(World::dt, busy);
        require(w.session->quit && motion(copy) == motion(*w.session), "the game is still running");
    });
}

void pause_rules(Rules &r) {
    add(r, "", "Context", "a running session with ships and projectiles in motion",
        [](World &w, M) { in_motion(w); });
    add(r, "", "Outcome", R"~(the menu "(\w+)" opens with its buttons in the order of the spec)~",
        [](World &w, M m) {
            std::vector<std::string> authored, loaded;
            const auto menu = row(w.doc("menus").at("menus"), m[1].str());
            for (const auto &entry : menu.at("buttons"))
                authored.push_back(entry.at("id"));
            for (const auto &menu : w.session->spec().menus.menus)
                if (menu.id.value == m[1].str())
                    for (const auto &entry : menu.buttons)
                        loaded.push_back(entry.id.value);
            require(w.session->paused && !authored.empty() && loaded == authored,
                    "the menu is not open with its authored buttons");
        });
    add(r, "", "Outcome", "no ship, projectile or fuel pod moves",
        [](World &w, M) { require(motion(frozen(w)) == motion(*w.session), "something moved"); });
    add(r, "", "Outcome", "no weapon fires and nothing takes damage", [](World &w, M) {
        const auto copy = frozen(w);
        require(copy.next_shot == w.session->next_shot && health(copy) == health(*w.session),
                "a weapon fired or something took damage");
    });
    add(r, "", "Outcome",
        R"~(a HUD message on screen stops counting down its "(hud\.message_duration_seconds)")~",
        [](World &w, M m) {
            const auto &s = *w.session;
            require(!s.message_id.empty() && s.message_left < w.number(m[1].str()),
                    "no message counting down");
            const auto copy = frozen(w);
            require(copy.message_left == s.message_left && copy.message_id == s.message_id,
                    "the message kept counting");
        });
    pause_menu_rules(r);
}
} // namespace

void display_steps(Rules &rules) {
    hud_rules(rules);
    crosshair_rules(rules);
    pause_rules(rules);
}
