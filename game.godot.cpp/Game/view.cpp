#include "Game/view.hpp"
#include <algorithm>
#include <functional>
#include <godot_cpp/variant/basis.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <string>

namespace game {
namespace {
constexpr double flash_seconds = 0.12;

void pose(godot::Node3D &node, const model::SpaceEntity &entity) {
    node.set_transform(
        godot::Transform3D(godot::Basis(sim::rotation(entity)), sim::vec(entity.position)));
}

void pose(godot::Node3D &node, const sim::Shot &shot) {
    node.set_position(shot.position);
    if (!shot.velocity.is_zero_approx()) // a bolt at rest keeps the way it faces
        node.set_quaternion(sim::Q(sim::V(0, 0, -1), shot.velocity.normalized()));
}
} // namespace

void View::build(godot::Node3D &parent, const sim::Session &s) {
    root_ = &parent;
    look_ = look();
    space(parent);
    stars_ = starfield(parent, rng_);
    camera_ = add<godot::Camera3D>(parent);
    camera_->set_current(true);
    camera_->set_keep_aspect_mode(godot::Camera3D::KEEP_HEIGHT); // the authored FOV is vertical
    camera_->set_fov(s.spec().camera.fov_degrees);
    camera_->set_far(s.spec().camera.far_plane.value);
    refresh(s, 0);
}

void View::refresh(const sim::Session &s, double dt) {
    if (s.pilot().current_system.value != shown_)
        rebuild(s);
    ++frame_;
    auto [pilot, fresh] = touch(Kind::pilot, s.pilot().id.value);
    if (fresh)
        ship(*pilot.node, look_, true);
    pose(*pilot.node, s.pilot());
    place(s);
    sweep();
    animate(s, dt);
    camera_->set_transform(godot::Transform3D(godot::Basis(s.camera.rotation), s.camera.position));
    stars_->set_position(s.camera.position);
}

void View::place(const sim::Session &s) {
    const auto &state = s.system();
    for (const auto &rock : state.asteroids) {
        auto [entry, fresh] = touch(Kind::asteroid, rock.id.value);
        if (fresh) { // seeded by ID: the same shape and tumble on every visit
            std::mt19937 shape(static_cast<std::uint32_t>(std::hash<std::string>{}(rock.id.value)));
            const float radius = s.catalog().asteroid(rock.asteroid_type).radius.value;
            entry.spinner = asteroid(*entry.node, look_, radius, shape);
        }
        pose(*entry.node, rock);
    }
    for (const auto &raider : state.raider_ships) {
        auto [entry, fresh] = touch(Kind::raider, raider.id.value);
        if (fresh)
            ship(*entry.node, look_, false);
        pose(*entry.node, raider);
    }
    for (const auto &fuel : state.fuel_pods) {
        auto [entry, fresh] = touch(Kind::pod, fuel.id.value);
        if (fresh)
            entry.spinner = pod(*entry.node, look_);
        pose(*entry.node, fuel);
    }
    for (const auto &shot : s.shots) {
        auto [entry, fresh] = touch(Kind::shot, std::to_string(shot.id));
        if (fresh)
            mesh(*entry.node, shot.by_pilot ? look_.pilot_bolt : look_.raider_bolt);
        pose(*entry.node, shot);
    }
}

void View::rebuild(const sim::Session &s) {
    if (system_) {
        root_->remove_child(system_);
        system_->queue_free();
    }
    entries_.clear();
    flashes_.clear();
    system_ = add<godot::Node3D>(*root_);
    star(*system_, s.catalog().system(s.pilot().current_system));
    shown_ = s.pilot().current_system.value;
}

// The entry of an entity, marked as shown now, and whether it has just been added.
std::pair<View::Entry &, bool> View::touch(Kind kind, const std::string &id) {
    auto [found, added] = entries_.try_emplace(Key{kind, id});
    auto &entry = found->second;
    if (added)
        entry.node = add<godot::Node3D>(*system_);
    entry.seen = frame_;
    return {entry, added};
}

// Entities gone from the state lose their nodes at once; nothing keeps their addresses.
void View::sweep() {
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->second.seen == frame_) {
            ++it;
            continue;
        }
        drop(it->second.node);
        it = entries_.erase(it);
    }
}

void View::animate(const sim::Session &s, double dt) {
    if (dt <= 0)
        return; // paused: nothing turns, and no flash starts, ages or ends twice
    for (auto &[key, entry] : entries_) {
        const auto &spinner = entry.spinner;
        if (spinner.node && !spinner.spin.is_zero_approx())
            spinner.node->rotate(spinner.spin.normalized(), spinner.spin.length() * dt);
    }
    for (auto &flash : flashes_)
        flash.age += dt;
    const auto spent = std::partition(flashes_.begin(), flashes_.end(),
                                      [](const Flash &flash) { return flash.age < flash_seconds; });
    std::for_each(spent, flashes_.end(), [&](const Flash &flash) { drop(flash.node); });
    flashes_.erase(spent, flashes_.end());
    for (const auto &at : s.impacts) {
        auto *spark = mesh(*system_, look_.spark);
        spark->set_position(at);
        flashes_.push_back({spark, 0});
    }
}

void View::drop(godot::Node3D *node) {
    system_->remove_child(node);
    node->queue_free();
}
} // namespace game
