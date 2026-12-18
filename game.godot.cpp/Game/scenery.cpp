#include "Game/view.hpp"
#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/multi_mesh_instance3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/prism_mesh.hpp>
#include <godot_cpp/classes/sphere_mesh.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/world_environment.hpp>

namespace game {
namespace {
using godot::Color;

Color raider_color() { return {1.0f, 0.35f, 0.2f}; }

godot::Ref<godot::Material> glow(Color color) {
    godot::Ref<godot::StandardMaterial3D> material;
    material.instantiate();
    material->set_shading_mode(godot::BaseMaterial3D::SHADING_MODE_UNSHADED);
    material->set_albedo(color);
    return material;
}

godot::Ref<godot::Material> lit(Color color) {
    godot::Ref<godot::StandardMaterial3D> material;
    material.instantiate();
    material->set_albedo(color);
    material->set_roughness(0.9f);
    return material;
}

godot::Ref<godot::Mesh> sphere(float radius, const godot::Ref<godot::Material> &material,
                               int segments = 64, int rings = 32) {
    godot::Ref<godot::SphereMesh> mesh;
    mesh.instantiate();
    mesh->set_radius(radius);
    mesh->set_height(2 * radius);
    mesh->set_radial_segments(segments);
    mesh->set_rings(rings);
    mesh->set_material(material);
    return mesh;
}

godot::Ref<godot::Mesh> box(sim::V size, const godot::Ref<godot::Material> &material) {
    godot::Ref<godot::BoxMesh> mesh;
    mesh.instantiate();
    mesh->set_size(size);
    mesh->set_material(material);
    return mesh;
}

sim::V direction(std::mt19937 &rng) {
    std::uniform_real_distribution<float> sample(-0.5f, 0.5f);
    const float x = sample(rng), y = sample(rng), z = sample(rng);
    return sim::V(x, y, z).normalized();
}

float star_radius(model::SpectralClass c) {
    using S = model::SpectralClass;
    return c == S::O || c == S::B ? 400.0f : c == S::M ? 120.0f : 220.0f;
}

Color star_color(model::SpectralClass c) {
    using S = model::SpectralClass;
    switch (c) {
    case S::O:
        return {0.6f, 0.7f, 1.0f};
    case S::B:
        return {0.7f, 0.8f, 1.0f};
    case S::A:
        return {0.9f, 0.92f, 1.0f};
    case S::F:
        return {1.0f, 1.0f, 0.9f};
    case S::G:
        return {1.0f, 0.93f, 0.7f};
    case S::K:
        return {1.0f, 0.75f, 0.45f};
    case S::M:
        break;
    }
    return {1.0f, 0.5f, 0.35f};
}

// A diamond drawn at constant screen size and through everything, so far raiders stay findable.
void raider_marker(godot::Node3D &parent) {
    auto *marker = add<godot::Label3D>(parent);
    marker->set_text(godot::String::utf8("◆"));
    marker->set_modulate(raider_color());
    marker->set_font_size(32);
    marker->set_outline_size(0);
    marker->set_pixel_size(0.0025f);
    marker->set_draw_flag(godot::Label3D::FLAG_FIXED_SIZE, true);
    marker->set_draw_flag(godot::Label3D::FLAG_DISABLE_DEPTH_TEST, true);
    marker->set_billboard_mode(godot::BaseMaterial3D::BILLBOARD_ENABLED);
}
} // namespace

Look look() {
    Look out;
    godot::Ref<godot::PrismMesh> prism;
    prism.instantiate();
    prism->set_size({8, 20, 4});
    out.ship = prism;
    out.pilot = lit({0.3f, 0.85f, 1.0f});
    out.raider = lit(raider_color());
    out.rock = sphere(1, lit({0.45f, 0.42f, 0.4f}), 8, 5);
    out.pod = box({6, 6, 6}, glow({0.3f, 1.0f, 0.5f}));
    out.pilot_bolt = box({0.6f, 0.6f, 10}, glow({1.0f, 0.9f, 0.3f}));
    out.raider_bolt = box({0.8f, 0.8f, 8}, glow({1.0f, 0.25f, 0.2f}));
    out.spark = sphere(4, glow({1.0f, 0.8f, 0.5f}));
    return out;
}

godot::MeshInstance3D *mesh(godot::Node &parent, const godot::Ref<godot::Mesh> &mesh) {
    auto *node = add<godot::MeshInstance3D>(parent);
    node->set_mesh(mesh);
    return node;
}

void space(godot::Node &parent) {
    godot::Ref<godot::Environment> environment;
    environment.instantiate();
    environment->set_background(godot::Environment::BG_COLOR);
    environment->set_bg_color({0.01f, 0.01f, 0.03f});
    environment->set_ambient_source(godot::Environment::AMBIENT_SOURCE_COLOR);
    environment->set_ambient_light_color({0.4f, 0.4f, 0.5f});
    environment->set_ambient_light_energy(0.5f);
    add<godot::WorldEnvironment>(parent)->set_environment(environment);
}

godot::Node3D *starfield(godot::Node &parent, std::mt19937 &rng) {
    constexpr int count = 800;
    godot::Ref<godot::MultiMesh> stars;
    stars.instantiate();
    stars->set_transform_format(godot::MultiMesh::TRANSFORM_3D);
    stars->set_mesh(sphere(20, glow({1, 1, 1}), 4, 2));
    stars->set_instance_count(count);
    for (int i = 0; i < count; ++i)
        stars->set_instance_transform(i, godot::Transform3D({}, direction(rng) * 25000));
    auto *node = add<godot::MultiMeshInstance3D>(parent);
    node->set_multimesh(stars);
    return node;
}

void star(godot::Node &parent, const model::StarSystem &system) {
    const auto color = star_color(system.star_class);
    auto *star = add<godot::Node3D>(parent);
    mesh(*star, sphere(star_radius(system.star_class), glow(color)));
    auto *light = add<godot::OmniLight3D>(*star);
    light->set_color(color);
    light->set_param(godot::Light3D::PARAM_ENERGY, 1.5f);
    light->set_param(godot::Light3D::PARAM_RANGE, system.bounds_radius.value * 3);
    light->set_param(godot::Light3D::PARAM_ATTENUATION, 0);
}

void ship(godot::Node3D &parent, const Look &look, bool pilot) {
    auto *body = mesh(parent, look.ship);
    body->set_material_override(pilot ? look.pilot : look.raider);
    body->set_rotation_degrees({-90, 0, 0}); // the prism apex along -Z, the ship's forward
    if (!pilot)
        raider_marker(parent);
}

Spinner asteroid(godot::Node3D &parent, const Look &look, float radius, std::mt19937 &rng) {
    std::uniform_real_distribution<float> unit(0, 1);
    const float x = 0.8f + 0.4f * unit(rng), y = 0.8f + 0.4f * unit(rng),
                z = 0.8f + 0.4f * unit(rng);
    auto *rock = mesh(parent, look.rock);
    rock->set_scale(sim::V(x, y, z) * radius);
    const auto axis = direction(rng);
    return {rock, axis * (0.1f + 0.3f * unit(rng))};
}

Spinner pod(godot::Node3D &parent, const Look &look) {
    return {mesh(parent, look.pod), sim::V(0, 2, 0)};
}
} // namespace game
