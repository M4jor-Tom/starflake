#include "session.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace sim {
namespace {
model::Vector3D scatter(const model::Region &region, std::mt19937 &rng) {
    std::uniform_real_distribution<float> sample(-1.0f, 1.0f);
    float x{}, y{}, z{};
    do {
        x = sample(rng);
        y = sample(rng);
        z = sample(rng);
    } while (x * x + y * y + z * z > 1.0f);
    return {region.center.x + x * region.radius.value, region.center.y + y * region.radius.value,
            region.center.z + z * region.radius.value};
}

std::string entity_id(const model::StarSystemId &system, std::string_view kind, std::size_t index) {
    return system.value + "-" + std::string(kind) + "-" + std::to_string(index);
}
} // namespace

Session::Session(Catalog catalog, Spec spec, std::uint32_t seed, Labels labels)
    : catalog_(std::move(catalog)), spec_(std::move(spec)), rng_(seed), labels_(std::move(labels)) {
    if (spec_.session.hosting_mode != model::HostingMode::SOLO)
        throw std::invalid_argument("session.json: hosting_mode " +
                                    std::string(model::to_string(spec_.session.hosting_mode)) +
                                    " is not supported, only solo");
    validate_play(spec_);

    const auto &blueprint = catalog_.ship(spec_.session.starting_ship_blueprint);
    model::Pilot player{};
    player.id = model::PilotId{"pilot-1"};
    player.name = "Pilot";
    state_.pilots.push_back(std::move(player));

    model::PilotShip ship{};
    ship.id = model::PilotShipId{"ship-1"};
    ship.pilot = state_.pilots.front().id;
    ship.ship_blueprint = blueprint.id;
    ship.current_system = spec_.session.starting_system;
    ship.structure = {blueprint.structure_max_hp, blueprint.structure_max_hp};
    ship.fuel = model::Amount{0};
    state_.pilot_ships.push_back(std::move(ship));
    state_.id = model::GalaxyStateId{"solo"};
    state_.galaxy = catalog_.galaxy.id;
    visit(spec_.session.starting_system);
    arrive();
    flash("welcome", target());
    follow(0, true);
}

model::PilotShip &Session::pilot() { return state_.pilot_ships.at(0); }
const model::PilotShip &Session::pilot() const { return state_.pilot_ships.at(0); }

model::StarSystemState &Session::system() {
    return const_cast<model::StarSystemState &>(std::as_const(*this).system());
}

const model::StarSystemState &Session::system() const {
    const auto &id = pilot().current_system;
    return *std::find_if(state_.system_states.begin(), state_.system_states.end(),
                         [&](const auto &row) { return row.star_system.value == id.value; });
}

std::optional<model::StarSystemId> Session::target() const {
    const auto &routes = catalog_.system(pilot().current_system).jump_targets;
    if (routes.empty())
        return std::nullopt;
    return routes.at(selected % routes.size());
}

const Catalog &Session::catalog() const { return catalog_; }

const Spec &Session::spec() const { return spec_; }

const Labels &Session::labels() const { return labels_; }

void Session::set_labels(Labels labels) { labels_ = std::move(labels); }

void Session::point(godot::Vector2 delta, godot::Vector2 viewport, godot::Vector2 inset) {
    if (quit || (paused && delta != godot::Vector2{}) || viewport.x <= 0 || viewport.y <= 0 ||
        !delta.is_finite())
        return;
    height_ = viewport.y;
    const auto limit = (viewport * 0.5f - inset).max(godot::Vector2{});
    cursor_ = (cursor_ + delta).clamp(-limit, limit);
}

godot::Vector2 Session::crosshair() const { return cursor_; }

V Session::local_ray() const {
    const auto radians = godot::Math::deg_to_rad(spec_.camera.fov_degrees);
    const float scale = 2 * std::tan(radians * 0.5f) / height_;
    return V{cursor_.x * scale, -cursor_.y * scale, -1}.normalized();
}

V Session::aim_direction() const { return camera.rotation.xform(local_ray()); }

V Session::steering() const {
    const auto &stick = spec_.controls.persistent_mouse;
    const float radius = cursor_.length();
    if (radius <= stick.neutral_px)
        return {};
    const float amount =
        std::min(1.0f, (radius - stick.neutral_px) / (stick.full_px - stick.neutral_px));
    return V{-cursor_.y, -cursor_.x, 0} * (amount / radius);
}

void Session::resume() {
    paused = false;
    cursor_ = {};
    lead_ = Q{0, 0, 0, 1};
    camera.rotation = rotation(pilot());
}

void Session::follow(double dt, bool snap) {
    const auto ship = rotation(pilot());
    if (snap) {
        lead_ = Q{0, 0, 0, 1};
    } else {
        const Q target_lead{V{0, 0, -1}, local_ray()};
        const float weight = static_cast<float>(-std::expm1(-spec_.camera.look_rate * dt));
        lead_ = lead_.slerp(target_lead, weight).normalized();
    }
    camera.rotation = (ship * lead_).normalized();
    const V target = vec(pilot().position) + ship.xform(vec(spec_.camera.offset));
    if (snap) {
        camera.position = target;
        return;
    }
    camera.position = camera.position.lerp(target, -std::expm1(-spec_.camera.follow_rate * dt));
}

void Session::press(std::string_view action) {
    if (!::action(spec_.controls, action))
        throw std::invalid_argument("controls.json: unknown action '" + std::string(action) + "'");
    if (paused && action != "pause")
        return;
    if (action == "pause") {
        if (paused)
            resume();
        else
            paused = true;
    } else if (action == "next_target") {
        const auto &routes = catalog_.system(pilot().current_system).jump_targets;
        if (!routes.empty())
            selected = (selected + 1) % routes.size();
    } else if (action == "jump") {
        const auto destination = target();
        if (!destination)
            return;
        const auto &departure = catalog_.system(pilot().current_system);
        if (pilot().fuel.value < departure.jump_fuel_cost.value) {
            flash("jump_refused", target());
            return;
        }
        pilot().fuel.value -= departure.jump_fuel_cost.value;
        pilot().current_system = *destination;
        selected = 0;
        shots.clear();
        impacts.clear();
        visit(*destination);
        arrive();
        follow(0, true);
        flash("jumped", destination);
    }
}

void Session::choose(std::string_view button) {
    const bool known =
        std::any_of(spec_.menus.menus.begin(), spec_.menus.menus.end(), [&](const auto &menu) {
            return std::any_of(menu.buttons.begin(), menu.buttons.end(),
                               [&](const auto &row) { return row.id.value == button; });
        });
    if (!known)
        throw std::invalid_argument("menus.json: unknown button '" + std::string(button) + "'");
    if (!paused)
        return;
    if (button == "resume")
        resume();
    else if (button == "quit")
        quit = true;
}

void Session::step(double dt, Intent input) {
    if (!std::isfinite(dt) || dt < 0 || dt > std::numeric_limits<float>::max())
        throw std::invalid_argument("step dt must be finite and nonnegative");
    if (paused || quit || dt == 0)
        return;
    message_left = std::max(0.0, message_left - dt);
    if (message_left <= dt * 1e-6) { // repeated 1/60 steps leave roundoff at the deadline
        message_left = 0;
        message_id.clear();
        message_text.clear();
    }

    const float step_dt = static_cast<float>(dt);
    auto &ship = pilot();
    const auto &blueprint = catalog_.ship(ship.ship_blueprint);
    impacts.clear();
    fire(ship, blueprint, ship.id.value, true, input.fire, dt);
    input.turn += steering();
    fly(ship, blueprint, input, spec_.tuning.flight, step_dt);

    const float radius = vec(ship.position).length();
    const float bounds = catalog_.system(ship.current_system).bounds_radius.value;
    if (radius > bounds && radius > 0) {
        const V radial = vec(ship.position) / radius;
        ship.position = xyz(radial * bounds);
        const V current = velocity(ship);
        const float outward = current.dot(radial);
        if (outward > 0)
            ship.velocity = xyz(current - radial * outward);
    }
    update_raiders(dt);
    resolve(dt);
    scoop(step_dt);
    follow(dt, false);
}

void Session::arrive() {
    auto &ship = pilot();
    const auto &definition = catalog_.system(ship.current_system);
    ship.position = {
        0, 0, definition.bounds_radius.value * spec_.tuning.flight.arrival_distance_fraction};
    ship.velocity = model::Vector3D{};
    ship.orientation = model::Attitude{0, 0, 0, 1};
}

void Session::visit(const model::StarSystemId &id) {
    if (std::any_of(state_.system_states.begin(), state_.system_states.end(),
                    [&](const auto &row) { return row.star_system.value == id.value; }))
        return;

    const auto &definition = catalog_.system(id);
    model::StarSystemState visited{};
    visited.star_system = id;
    for (const auto &field : definition.asteroid_fields) {
        const auto &type = catalog_.asteroid(field.asteroid_type);
        for (std::int32_t i = 0; i < field.count; ++i) {
            model::Asteroid asteroid{};
            asteroid.id = model::AsteroidId{entity_id(id, "asteroid", visited.asteroids.size())};
            asteroid.asteroid_type = type.id;
            asteroid.integrity = type.max_integrity;
            asteroid.position = scatter(field, rng_);
            visited.asteroids.push_back(std::move(asteroid));
        }
    }
    for (const auto &pack : definition.raider_packs) {
        const auto &type = catalog_.raider(pack.raider_type);
        const auto &ship = catalog_.ship(type.ship_blueprint);
        for (std::int32_t i = 0; i < pack.count; ++i) {
            model::RaiderShip raider{};
            raider.id = model::RaiderShipId{entity_id(id, "raider", visited.raider_ships.size())};
            raider.raider_type = type.id;
            raider.structure = {ship.structure_max_hp, ship.structure_max_hp};
            raider.position = scatter(pack, rng_);
            visited.raider_ships.push_back(std::move(raider));
        }
    }
    state_.system_states.push_back(std::move(visited));
}

void Session::flash(std::string_view id, const std::optional<model::StarSystemId> &target) {
    const auto &messages = spec_.hud.messages;
    const auto found = std::find_if(messages.begin(), messages.end(),
                                    [&](const auto &row) { return row.id.value == id; });
    message_id = id;
    message_text = render(*this, found->text, target);
    message_left = spec_.hud.message_duration_seconds;
}
} // namespace sim
