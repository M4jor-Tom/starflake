// Executes compiled Gherkin pickles, read as JSON from stdin, against the real simulation.
#include "Tests/steps.hpp"
#include <cmath>
#include <cstring>
#include <exception>
#include <iostream>
#include <map>
#include <string>
#include <utility>

sim::Session &World::game() {
    if (!session) {
        session.emplace(fixture::start(galaxy, docs, 1, labels));
        auto edits = std::move(staged);
        staged.clear();
        for (auto &edit : edits)
            edit(*this);
    }
    return *session;
}

void World::ticks(int count, sim::Intent input) {
    auto &s = game();
    for (int i = 0; i < count; ++i) {
        const auto last = s.next_shot;
        const auto camera = s.camera;
        s.step(dt, input);
        ++elapsed;
        samples.push_back({camera, s.camera, s.pilot()});
        for (const auto &row : s.shots)
            if (row.id > last)
                launches.push_back({row, elapsed});
    }
}

void World::act() {
    before = game();
    samples.clear();
    mark = elapsed;
}

void World::stage(std::function<void(World &)> edit) {
    if (session)
        edit(*this);
    else
        staged.push_back(std::move(edit));
}

nlohmann::json &World::setup() {
    require(!session, "the galaxy changed after the session started");
    return galaxy;
}

nlohmann::json World::doc(const std::string &name) const {
    return nlohmann::json::parse(docs.at(name));
}

nlohmann::json World::slot(std::string_view path) const {
    const auto dot = path.find('.');
    require(dot != std::string_view::npos, "slot path without a document");
    auto node = doc(std::string(path.substr(0, dot)));
    for (auto begin = dot + 1; begin <= path.size();) {
        const auto end = std::min(path.find('.', begin), path.size());
        node = node.at(std::string(path.substr(begin, end - begin)));
        begin = end + 1;
    }
    return node;
}

double World::number(std::string_view path) const { return ::number(docs, path); }

void add(Rules &rules, const char *uri, const char *role, const char *phrase,
         void (*run)(World &, const std::smatch &)) {
    rules.push_back({uri, role, std::regex(phrase), run});
}

double num(const std::ssub_match &match) {
    const auto text = match.str();
    std::size_t used = 0;
    const double value = std::stod(text, &used);
    require(used == text.size() && std::isfinite(value), "malformed number");
    return value;
}

nlohmann::json &row(nlohmann::json &rows, const std::string &id) {
    for (auto &entry : rows)
        if (entry.at("id") == id)
            return entry;
    throw std::runtime_error("no row " + id);
}

const nlohmann::json &row(const nlohmann::json &rows, const std::string &id) {
    for (const auto &entry : rows)
        if (entry.at("id") == id)
            return entry;
    throw std::runtime_error("no row " + id);
}

nlohmann::json &blueprint(World &w) {
    return row(w.setup()["ship_blueprints"], w.slot("session.starting_ship_blueprint"));
}

nlohmann::json &home(World &w) {
    return row(w.setup()["star_systems"], w.slot("session.starting_system"));
}

const nlohmann::json &blueprint_of(const World &w, const std::string &id) {
    return row(w.galaxy.at("ship_blueprints"), id);
}

const nlohmann::json &system_of(const World &w, const std::string &id) {
    return row(w.galaxy.at("star_systems"), id);
}

namespace {
template <class Rows> auto find(const Rows &rows, const std::string &id) {
    for (const auto &entry : rows)
        if (entry.id.value == id)
            return &entry;
    return static_cast<decltype(&rows.front())>(nullptr);
}
} // namespace

const model::RaiderShip *raider(const sim::Session &s, const std::string &id) {
    return find(s.system().raider_ships, id);
}

const model::Asteroid *asteroid(const sim::Session &s, const std::string &id) {
    return find(s.system().asteroids, id);
}

const model::FuelPod *pod(const sim::Session &s, const std::string &id) {
    return find(s.system().fuel_pods, id);
}

const sim::Shot *projectile(const sim::Session &s, std::uint64_t id) {
    for (const auto &entry : s.shots)
        if (entry.id == id)
            return &entry;
    return nullptr;
}

bool near(sim::V a, sim::V b, float tolerance) { return (a - b).length() < tolerance; }

void turned(sim::Q from, sim::Q to, sim::V probe, sim::V toward, double angle) {
    const auto relative = from.inverse() * to;
    const auto expected =
        probe * static_cast<float>(std::cos(angle)) + toward * static_cast<float>(std::sin(angle));
    require(near(relative.xform(probe), expected), "turned by the wrong angle or direction");
    const auto axis = probe.cross(toward);
    require(near(relative.xform(axis), axis), "turned about the wrong axis");
}

namespace {
void execute(World &world, const Rules &rules, const std::string &uri, const std::string &role,
             const std::string &text) {
    const Rule *match = nullptr;
    std::smatch args;
    for (const auto &rule : rules) {
        if ((!rule.uri.empty() && rule.uri != uri) || rule.role != role)
            continue;
        std::smatch found;
        if (!std::regex_match(text, found, rule.phrase))
            continue;
        require(!match, "ambiguous step");
        match = &rule;
        args = found;
    }
    require(match != nullptr, "unbound step");
    if (role == "Outcome")
        world.game(); // outcomes observe a started session
    match->run(world, args);
}

// Self-test of the dispatcher: a second copy of the rule that binds the first step.
void duplicate_first(Rules &rules, const nlohmann::json &pickles) {
    const auto &first = pickles.at(0);
    const auto &step = first.at("steps").at(0);
    const std::string uri = first.at("uri"), role = step.at("type"), text = step.at("text");
    for (const auto &rule : rules)
        if ((rule.uri.empty() || rule.uri == uri) && rule.role == role &&
            std::regex_match(text, rule.phrase)) {
            rules.push_back(rule);
            return;
        }
    throw std::runtime_error("no rule binds the first step");
}

Rules bindings() {
    Rules rules;
    travel_steps(rules);
    motion_steps(rules);
    combat_steps(rules);
    display_steps(rules);
    return rules;
}

int run(const Rules &rules, const nlohmann::json &pickles) {
    std::map<std::string, int> roles{{"Context", 0}, {"Action", 0}, {"Outcome", 0}};
    int total = 0;
    for (const auto &pickle : pickles) {
        const std::string uri = pickle.at("uri"), name = pickle.at("name");
        const auto &steps = pickle.at("steps");
        World world;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const std::string role = steps[i].at("type"), text = steps[i].at("text");
            try {
                execute(world, rules, uri, role, text);
            } catch (const std::exception &error) {
                std::cerr << "scenarios: " << uri << ": " << name << ": step " << i + 1 << " ("
                          << role << ") \"" << text << "\": " << error.what() << '\n';
                return 1;
            }
            ++roles.at(role);
        }
        total += static_cast<int>(steps.size());
        std::cout << "passed " << uri << ": " << name << " (" << steps.size() << " steps)\n";
    }
    std::cout << "total: " << pickles.size() << " scenarios, " << total
              << " steps: " << roles["Context"] << " Context, " << roles["Action"] << " Action, "
              << roles["Outcome"] << " Outcome\n";
    return 0;
}
} // namespace

int main(int argc, char **argv) {
    try {
        const auto pickles = nlohmann::json::parse(std::cin);
        auto rules = bindings();
        if (argc == 2 && std::strcmp(argv[1], "--duplicate-first-rule") == 0)
            duplicate_first(rules, pickles);
        else if (argc != 1)
            throw std::invalid_argument("usage: scenarios [--duplicate-first-rule] < pickles.json");
        return run(rules, pickles);
    } catch (const std::exception &error) {
        std::cerr << "scenarios: " << error.what() << '\n';
        return 1;
    }
}
