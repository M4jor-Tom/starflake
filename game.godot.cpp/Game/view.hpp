#pragma once
#include "Sim/session.hpp"
#include <cstddef>
#include <cstdint>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/memory.hpp>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace game {
// A new node of type T, owned by the tree under parent.
template <class T> T *add(godot::Node &parent) {
    auto *node = memnew(T);
    parent.add_child(node);
    return node;
}

// The greybox look, built from primitive meshes (scenery.cpp).
struct Look {
    godot::Ref<godot::Mesh> ship, rock, pod, pilot_bolt, raider_bolt, spark;
    godot::Ref<godot::Material> pilot, raider;
};
// A mesh that turns on its own, about an axis scaled by radians per second.
struct Spinner {
    godot::Node3D *node{};
    sim::V spin{};
};
Look look();
godot::MeshInstance3D *mesh(godot::Node &parent, const godot::Ref<godot::Mesh> &mesh);
void space(godot::Node &parent);
// Distant stars; keep them centred on the camera so they never get closer.
godot::Node3D *starfield(godot::Node &parent, std::mt19937 &rng);
void star(godot::Node &parent, const model::StarSystem &system);
// A ship mesh whose prism apex points along the parent's forward, -Z.
void ship(godot::Node3D &parent, const Look &look, bool pilot);
Spinner asteroid(godot::Node3D &parent, const Look &look, float radius, std::mt19937 &rng);
Spinner pod(godot::Node3D &parent, const Look &look);

// The current star system as the camera shows it: one node per entity, keyed by kind and ID.
class View {
  public:
    enum class Kind { pilot, asteroid, raider, pod, shot };
    using Key = std::pair<Kind, std::string>;
    struct Entry {
        godot::Node3D *node{};
        Spinner spinner;
        std::uint64_t seen{};
    };

    void build(godot::Node3D &parent, const sim::Session &s);
    // Shows the state after a step that played dt seconds; zero while paused.
    void refresh(const sim::Session &s, double dt);

    const std::map<Key, Entry> &entries() const { return entries_; }
    const godot::Camera3D *camera() const { return camera_; }
    const godot::Node3D *system() const { return system_; }
    std::size_t flashes() const { return flashes_.size(); }

  private:
    struct Flash {
        godot::Node3D *node{};
        double age{};
    };
    Look look_;
    std::mt19937 rng_{std::random_device{}()}; // cosmetic only, never the session's
    godot::Node3D *root_{}, *system_{}, *stars_{};
    godot::Camera3D *camera_{};
    std::string shown_;
    std::uint64_t frame_{};
    std::map<Key, Entry> entries_;
    std::vector<Flash> flashes_;

    void rebuild(const sim::Session &s);
    void place(const sim::Session &s);
    std::pair<Entry &, bool> touch(Kind kind, const std::string &id);
    void sweep();
    void animate(const sim::Session &s, double dt);
    void drop(godot::Node3D *node);
};
} // namespace game
