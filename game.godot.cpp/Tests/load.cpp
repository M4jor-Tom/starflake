#include "Design/play.hpp"
#include "Design/spec.hpp"
#include "Domain/catalog.hpp"
#include "Domain/json.hpp"
#include "spec_checks.hpp"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

#ifdef NDEBUG
#error Loader checks require assertions
#endif

using nlohmann::json;
using namespace model;

template <class T> void check(const T &condition) { assert(condition); }

static_assert(!std::is_invocable_v<decltype(&Catalog::system), const Catalog &, ShipBlueprintId>);
static_assert(!std::is_invocable_v<decltype(&Catalog::material), const Catalog &, StarSystemId>);

int rejected = 0;
void bad_text(const std::string &text, std::initializer_list<std::string> parts) {
    try {
        (void)load_galaxy(text);
    } catch (const std::invalid_argument &error) {
        const std::string message = error.what();
        check(message.find("core.json") != std::string::npos);
        for (const auto &part : parts) {
            if (message.find(part) == std::string::npos) {
                std::cerr << "Missing diagnostic '" << part << "': " << message << '\n';
                std::abort();
            }
        }
        ++rejected;
        std::cout << message << '\n';
        return;
    }
    std::cerr << "Invalid fixture admitted: " << text << '\n';
    std::abort();
}
void bad(const json &doc, std::initializer_list<std::string> parts) { bad_text(doc.dump(), parts); }

template <class Read> void bad_reader(Read read, const json &value) {
    try {
        (void)read(value);
    } catch (const std::invalid_argument &e) {
        check(std::string(e.what()).find("probe") != std::string::npos);
        return;
    }
    std::abort();
}

void numeric_readers() {
    const auto integer = [](const json &value) {
        return json_read::integer(value, INT32_MIN, "probe");
    };
    check(integer(json(int64_t{INT32_MIN})) == INT32_MIN);
    check(integer(json(uint64_t{INT32_MAX})) == INT32_MAX);
    check(integer(json(uint64_t{0})) == 0);
    bad_reader(integer, json(int64_t{INT32_MIN} - 1));
    bad_reader(integer, json(uint64_t{INT32_MAX} + 1));
    bad_reader(integer, json(std::numeric_limits<uint64_t>::max()));
    for (const auto value :
         {std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
          std::numeric_limits<double>::quiet_NaN()}) {
        bad_reader([](const json &j) { return json_read::real(j, "probe"); }, json(value));
        bad_reader([](const json &j) { return json_read::number(j, "probe"); }, json(value));
    }
    check(json_read::number(json(std::numeric_limits<float>::max()), "probe") ==
          std::numeric_limits<float>::max());
    check(json_read::number(json(-std::numeric_limits<float>::max()), "probe") ==
          -std::numeric_limits<float>::max());
    bad_reader([](const json &j) { return json_read::number(j, "probe"); }, json(-1e39));
}
void precision(const json &doc) {
    json edited;
    auto precise = doc;
    precise["star_systems"][0]["asteroid_fields"][0]["count"] = 16777217;
    precise["star_systems"][0]["stellar_luminosity"] = 1811.125001;
    auto parsed = load_galaxy(precise.dump());
    check(parsed.galaxy.star_systems[0].asteroid_fields[0].count == 16777217);
    check(parsed.galaxy.star_systems[0].stellar_luminosity.value() == 1811.125001);
    precise["materials"][0]["reference_melting_point"] = 1e300;
    precise["star_systems"][0]["stellar_luminosity"] = 1e300;
    auto large = load_galaxy(precise.dump());
    check(large.galaxy.materials[0].reference_melting_point.value() == 1e300);
    check(large.galaxy.star_systems[0].stellar_luminosity.value() == 1e300);
}
void canonical_links(const json &doc, const Catalog &catalog) {
    json edited;
    // Positions survive copies, moves and vector reallocations; no cached pointers.
    auto copied = catalog;
    check(&copied.system(StarSystemId{"sol"}) == &copied.galaxy.star_systems[0]);
    check(&copied.material(SolidMaterialId{"iron"}) == &copied.galaxy.materials[0]);
    auto moved = std::move(copied);
    moved.galaxy.star_systems.reserve(100);
    moved.galaxy.materials.reserve(100);
    check(&moved.system(StarSystemId{"sol"}) == &moved.galaxy.star_systems[0]);
    check(&moved.material(SolidMaterialId{"iron"}) == &moved.galaxy.materials[0]);
    for (const auto *id : {"ghost", "scout"}) {
        auto edited = doc;
        edited["star_systems"][0]["jump_targets"][0] = id;
        bad(edited, {"star_systems[0].jump_targets[0]", id});
    }
    try {
        (void)catalog.system(StarSystemId{"ghost"});
        check(false);
    } catch (const std::invalid_argument &e) {
        check(std::string(e.what()).find("ghost") != std::string::npos);
    }
    try {
        (void)catalog.material(SolidMaterialId{"ghost"});
        check(false);
    } catch (const std::invalid_argument &e) {
        check(std::string(e.what()).find("ghost") != std::string::npos);
    }
    check(&catalog.ship(ShipBlueprintId{"scout"}) == &catalog.galaxy.ship_blueprints.at(0));
    check(&catalog.weapon(WeaponBlueprintId{"pulse_laser"}) ==
          &catalog.galaxy.weapon_blueprints.at(0));
    check(&catalog.raider(RaiderTypeId{"pirate"}) == &catalog.galaxy.raider_types.at(0));
    check(&catalog.asteroid(AsteroidTypeId{"ice_rock"}) == &catalog.galaxy.asteroid_types.at(0));
    const auto rejects_ghost = [&](auto lookup) {
        try {
            lookup();
            check(false);
        } catch (const std::invalid_argument &e) {
            check(std::string(e.what()).find("ghost") != std::string::npos);
        }
    };
    rejects_ghost([&] { (void)catalog.ship(ShipBlueprintId{"ghost"}); });
    rejects_ghost([&] { (void)catalog.weapon(WeaponBlueprintId{"ghost"}); });
    rejects_ghost([&] { (void)catalog.raider(RaiderTypeId{"ghost"}); });
    rejects_ghost([&] { (void)catalog.asteroid(AsteroidTypeId{"ghost"}); });
}
void malformed_catalog_rows(const json &doc) {
    const std::vector<std::string> catalogs = {"materials",       "weapon_blueprints",
                                               "ship_blueprints", "raider_types",
                                               "asteroid_types",  "star_systems"};
    for (const auto &key : catalogs) {
        auto edited = doc;
        edited[key].push_back(edited[key][0]);
        bad(edited, {key + "[" + std::to_string(doc[key].size()) + "].id",
                     doc[key][0]["id"].get<std::string>()});
        for (const auto &value : {json(nullptr), json(1), json("row"), json::array()}) {
            edited = doc;
            edited[key][0] = value;
            bad(edited, {key + "[0]"});
        }
        edited = doc;
        edited[key] = json::object();
        bad(edited, {key});
        for (const auto *field : {"id", "name"}) {
            edited = doc;
            edited[key][0].erase(field);
            bad(edited, {key + "[0]." + field});
            for (const auto &value : {json(nullptr), json(1), json(true)}) {
                edited = doc;
                edited[key][0][field] = value;
                bad(edited, {key + "[0]." + field});
            }
        }
        edited = doc;
        edited[key][0]["description"] = 2;
        bad(edited, {key + "[0].description"});
    }
}
void malformed_required_fields(const json &doc) {
    for (const auto &value : {json(nullptr), json::object(), json::array()}) {
        auto edited = doc;
        edited["star_systems"] = value;
        bad(edited, {"star_systems"});
    }
    auto edited = doc;
    edited.erase("star_systems");
    bad(edited, {"star_systems"});
    for (const auto *field : {"id", "name"}) {
        edited = doc;
        edited.erase(field);
        bad(edited, {field});
    }
}
void bad_links(const json &doc) {
    json edited;
    // Each content edge, including a system disconnected from the starting route.
    const std::vector<std::pair<std::string, std::string>> edges = {
        {"/ship_blueprints/0/structural_materials/0", "ship_blueprints[0].structural_materials[0]"},
        {"/asteroid_types/0/structural_materials/0", "asteroid_types[0].structural_materials[0]"},
        {"/ship_blueprints/0/weapons/0", "ship_blueprints[0].weapons[0]"},
        {"/raider_types/0/ship_blueprint", "raider_types[0].ship_blueprint"},
        {"/star_systems/0/asteroid_fields/0/asteroid_type",
         "star_systems[0].asteroid_fields[0].asteroid_type"},
        {"/star_systems/0/raider_packs/0/raider_type",
         "star_systems[0].raider_packs[0].raider_type"},
        {"/star_systems/4/jump_targets/0", "star_systems[4].jump_targets[0]"}};
    for (const auto &[pointer, path] : edges) {
        for (const auto *id : {"ghost", "sol"}) {
            edited = doc;
            if (pointer.find("/4/") != std::string::npos) {
                for (auto &system : edited["star_systems"])
                    system["jump_targets"] = json::array();
            }
            // sol is valid only for a jump; scout is a known wrong-kind ID there.
            const std::string bad_id =
                pointer.find("jump_targets") != std::string::npos && std::string(id) == "sol"
                    ? "scout"
                    : id;
            edited[json::json_pointer(pointer)] = bad_id;
            bad(edited, {path, bad_id});
        }
        edited = doc;
        edited[json::json_pointer(pointer)] = 1;
        bad(edited, {path});
    }
}
void required_fields(const json &doc) {
    json edited;
    const std::vector<std::pair<std::string, std::string>> required_fields = {
        {"/star_systems/0/star_class", "star_systems[0].star_class"},
        {"/raider_types/0/ship_blueprint", "raider_types[0].ship_blueprint"},
        {"/star_systems/0/asteroid_fields/0/asteroid_type", "asteroid_fields[0].asteroid_type"},
        {"/star_systems/0/raider_packs/0/raider_type", "raider_packs[0].raider_type"},
        {"/star_systems/0/asteroid_fields/0/center", "asteroid_fields[0].center"},
        {"/star_systems/0/raider_packs/0/center", "raider_packs[0].center"},
        {"/star_systems/0/asteroid_fields/0/count", "asteroid_fields[0].count"},
        {"/star_systems/0/raider_packs/0/count", "raider_packs[0].count"}};
    for (const auto &[pointer, path] : required_fields) {
        edited = doc;
        edited[json::json_pointer(pointer.substr(0, pointer.rfind('/')))].erase(
            pointer.substr(pointer.rfind('/') + 1));
        bad(edited, {path});
        edited = doc;
        edited[json::json_pointer(pointer)] = nullptr;
        bad(edited, {path});
    }
    for (const auto &value : {json("G"), json("unknown"), json(std::string("g\0trailing", 10)),
                              json(1), json(nullptr)}) {
        edited = doc;
        edited["star_systems"][0]["star_class"] = value;
        bad(edited, {"star_systems[0].star_class"});
    }
    for (const auto *value : {"o", "b", "a", "f", "g", "k", "m"}) {
        edited = doc;
        edited["star_systems"][0]["star_class"] = value;
        check(std::string(model::to_string(
                  load_galaxy(edited.dump()).galaxy.star_systems[0].star_class)) == value);
    }
}
void numeric_fields(const json &doc) {
    json edited;
    const std::vector<std::string> numbers = {"/weapon_blueprints/0/damage",
                                              "/weapon_blueprints/0/fire_rate",
                                              "/weapon_blueprints/0/projectile_speed",
                                              "/weapon_blueprints/0/max_range",
                                              "/ship_blueprints/0/structure_max_hp",
                                              "/ship_blueprints/0/max_speed",
                                              "/ship_blueprints/0/acceleration",
                                              "/ship_blueprints/0/turn_rate",
                                              "/ship_blueprints/0/fuel_capacity",
                                              "/ship_blueprints/0/scoop_radius",
                                              "/ship_blueprints/0/tractor_range",
                                              "/ship_blueprints/0/tractor_speed",
                                              "/raider_types/0/fuel_yield",
                                              "/raider_types/0/detection_range",
                                              "/raider_types/0/keep_distance",
                                              "/asteroid_types/0/radius",
                                              "/asteroid_types/0/fuel_yield",
                                              "/asteroid_types/0/max_integrity",
                                              "/star_systems/0/bounds_radius",
                                              "/star_systems/0/jump_fuel_cost",
                                              "/star_systems/0/asteroid_fields/0/radius",
                                              "/star_systems/0/raider_packs/0/radius"};
    for (const auto &pointer : numbers) {
        const auto key = pointer.substr(pointer.rfind('/') + 1);
        for (const auto &value : {json(nullptr), json("1"), json(true), json(1e39), json(-1)}) {
            edited = doc;
            edited[json::json_pointer(pointer)] = value;
            bad(edited, {key});
        }
        edited = doc;
        edited[json::json_pointer(pointer.substr(0, pointer.rfind('/')))].erase(key);
        bad(edited, {key});
    }
}
void region_bounds(const json &doc) {
    json edited;
    for (const auto *region : {"asteroid_fields", "raider_packs"}) {
        for (const auto &value :
             {json(-1), json(0), json(1.5), json(1.0), json("1"), json(true), json(nullptr),
              json(int64_t{2147483648}), json(std::numeric_limits<int64_t>::min()),
              json(std::numeric_limits<uint64_t>::max()), json(18446744073709551616.0)}) {
            edited = doc;
            edited["star_systems"][0][region][0]["count"] = value;
            bad(edited, {std::string(region) + "[0].count"});
        }
        for (const auto value : {int64_t{1}, int64_t{2147483647}}) {
            edited = doc;
            edited["star_systems"][0][region][0]["count"] = value;
            const auto checked = load_galaxy(edited.dump());
            check((std::string(region) == "asteroid_fields"
                       ? checked.galaxy.star_systems[0].asteroid_fields[0].count
                       : checked.galaxy.star_systems[0].raider_packs[0].count) == value);
        }
        for (const auto &value : {json(nullptr), json(1), json::array()}) {
            edited = doc;
            edited["star_systems"][0][region][0]["center"] = value;
            bad(edited, {std::string(region) + "[0].center"});
        }
        for (const auto *axis : {"x", "y", "z"}) {
            edited = doc;
            edited["star_systems"][0][region][0]["center"].erase(axis);
            bad(edited, {std::string("center.") + axis});
        }
    }
}
void optional_defaults(const json &doc, const std::vector<std::string> &catalogs) {
    json edited;
    // Optional catalogs and lists may be absent/null/empty, never synthesized.
    auto minimal = doc;
    for (const auto &key : catalogs)
        if (key != "star_systems")
            minimal.erase(key);
    auto &only = minimal["star_systems"][0];
    only.erase("jump_targets");
    only.erase("asteroid_fields");
    only.erase("raider_packs");
    minimal["star_systems"] = json::array({only});
    auto optional = load_galaxy(minimal.dump());
    check(optional.galaxy.materials.empty() && optional.galaxy.weapon_blueprints.empty());
    check(optional.galaxy.ship_blueprints.empty() && optional.galaxy.raider_types.empty() &&
          optional.galaxy.asteroid_types.empty());
    check(optional.galaxy.star_systems[0].jump_targets.empty());
    check(optional.galaxy.star_systems[0].asteroid_fields.empty() &&
          optional.galaxy.star_systems[0].raider_packs.empty());
    for (const auto &key : catalogs)
        if (key != "star_systems")
            minimal[key] = nullptr;
    minimal["star_systems"][0]["jump_targets"] = nullptr;
    minimal["star_systems"][0]["asteroid_fields"] = nullptr;
    minimal["star_systems"][0]["raider_packs"] = nullptr;
    check(load_galaxy(minimal.dump()).galaxy.ship_blueprints.empty());
    edited = doc;
    edited["ship_blueprints"][0].erase("weapons");
    edited["ship_blueprints"][0].erase("structural_materials");
    check(load_galaxy(edited.dump()).galaxy.ship_blueprints[0].weapons.empty());
}
void optional_malformed(const json &doc) {
    json edited;
    for (const auto *key : {"jump_targets", "asteroid_fields", "raider_packs"}) {
        edited = doc;
        edited["star_systems"][0][key] = json::object();
        bad(edited, {key});
        edited["star_systems"][0][key] = {nullptr};
        bad(edited, {std::string(key) + "[0]"});
    }
    for (const auto *collection : {"ship_blueprints", "asteroid_types"}) {
        const std::vector<std::string> slots =
            std::string(collection) == "ship_blueprints"
                ? std::vector<std::string>{"weapons", "structural_materials"}
                : std::vector<std::string>{"structural_materials"};
        for (const auto &slot : slots) {
            for (const auto &value : {json::object(), json(1), json("iron")}) {
                edited = doc;
                edited[collection][0][slot] = value;
                bad(edited, {std::string(collection) + "[0]." + slot});
            }
            for (const auto &value : {json(nullptr), json::object()}) {
                edited = doc;
                edited[collection][0][slot] = {value};
                bad(edited, {std::string(collection) + "[0]." + slot + "[0]"});
            }
            edited = doc;
            edited[collection][0][slot] = nullptr;
            (void)load_galaxy(edited.dump());
        }
    }
}
void missing_catalog_links(const json &doc) {
    json edited;
    // Missing target catalogs still reject links rather than manufacturing rows.
    edited = doc;
    edited.erase("materials");
    bad(edited, {"structural_materials[0]", "iron"});
    edited = doc;
    edited.erase("weapon_blueprints");
    bad(edited, {"weapons[0]", "pulse_laser"});
    edited = doc;
    edited.erase("ship_blueprints");
    bad(edited, {"ship_blueprint", "raider"});
    edited = doc;
    edited.erase("asteroid_types");
    bad(edited, {"asteroid_type", "ice_rock"});
    edited = doc;
    edited.erase("raider_types");
    bad(edited, {"raider_type", "pirate"});
}
void optional_numbers(const json &doc) {
    json edited;
    for (const auto *key : {"reference_melting_point", "stellar_luminosity"}) {
        const auto collection =
            std::string(key) == "stellar_luminosity" ? "star_systems" : "materials";
        for (const auto &value : {json("1"), json(true), json(0), json(-1)}) {
            edited = doc;
            edited[collection][0][key] = value;
            bad(edited, {key});
        }
        edited = doc;
        edited[collection][0][key] = nullptr;
        (void)load_galaxy(edited.dump());
    }
    edited = doc;
    edited["star_systems"][0]["asteroid_fields"][0]["center"]["x"] = -1.25;
    check(load_galaxy(edited.dump()).galaxy.star_systems[0].asteroid_fields[0].center.x == -1.25f);
    for (const auto *text : {"{", "null", "[]", "1", "{\"id\":1e309}"})
        bad_text(text, {});
}
void bad_play(const Catalog &catalog, const Documents &edited, std::string_view filename,
              std::initializer_list<std::string_view> details) {
    try {
        validate_play(load_spec(edited, catalog));
    } catch (const std::invalid_argument &error) {
        const std::string message = error.what();
        bool correct = message.find(std::string(filename) + ".json") != message.npos;
        for (const auto detail : details)
            correct = correct && message.find(detail) != message.npos;
        if (!correct) {
            std::cerr << "Wrong playable diagnostic (expected " << filename << "): " << message
                      << '\n';
            std::abort();
        }
        return;
    }
    check(false);
}
Documents edit_play_field(const Documents &files, std::string_view document,
                          std::string_view pointer, const json &value) {
    auto edited = files;
    auto root = json::parse(edited.at(std::string(document)));
    root[json::json_pointer(std::string(pointer))] = value;
    edited[std::string(document)] = root.dump();
    return edited;
}
void playable_numeric_contracts(const Documents &files, const Catalog &catalog) {
    using Case = std::tuple<std::string_view, std::string_view, double, std::string_view,
                            std::string_view, std::string_view>;
    const std::vector<Case> invalid = {
        {"controls", "/steering/neutral_vh", -1, "controls", "neutral_vh", "-1"},
        {"controls", "/steering/neutral_vh", -1e-50, "controls", "neutral_vh", "-1e-50"},
        {"controls", "/steering/full_vh", 0.0078125, "controls", "full_vh", "0.0078125"},
        {"controls", "/steering/full_vh", 0, "controls", "full_vh", "0"},
        {"tuning", "/flight/ship_hit_radius", -1, "tuning", "ship_hit_radius", "-1"},
        {"camera", "/fov_degrees", 200, "camera", "fov_degrees", "200"},
        {"camera", "/follow_rate", 0, "camera", "follow_rate", "0"},
        {"camera", "/look_rate", 0, "camera", "look_rate", "0"},
        {"camera", "/look_rate", -1, "camera", "look_rate", "-1"},
        {"camera", "/look_rate", 1e39, "camera", "look_rate", "finite float range"},
        {"camera", "/far_plane", 0, "camera", "far_plane", "0"},
        {"tuning", "/raider_ai/steering_gain", 0, "tuning", "steering_gain", "0"},
        {"tuning", "/flight/drag_fraction", 2, "tuning", "drag_fraction", "2"},
        {"tuning", "/flight/arrival_distance_fraction", 2, "tuning", "arrival_distance_fraction",
         "2"},
        {"tuning", "/flight/muzzle_clearance", -1, "tuning", "muzzle_clearance", "-1"},
        {"tuning", "/raider_ai/aim_cone", -1, "tuning", "aim_cone", "-1"},
        {"hud", "/message_duration_seconds", -1, "hud", "message_duration_seconds", "-1"}};
    for (const auto &[document, pointer, number, filename, field, shown] : invalid)
        bad_play(catalog, edit_play_field(files, document, pointer, number), filename,
                 {field, shown});
    for (const auto &[document, pointer] :
         {std::pair<std::string_view, std::string_view>{"tuning", "/flight/drag_fraction"},
          {"tuning", "/flight/arrival_distance_fraction"},
          {"tuning", "/flight/ship_hit_radius"},
          {"tuning", "/flight/muzzle_clearance"},
          {"tuning", "/raider_ai/aim_cone"},
          {"hud", "/message_duration_seconds"}})
        validate_play(load_spec(edit_play_field(files, document, pointer, 0), catalog));
    const auto zero_neutral =
        load_spec(edit_play_field(files, "controls", "/steering/neutral_vh", 0), catalog);
    validate_play(zero_neutral);
    check(zero_neutral.controls.steering.neutral_vh == 0);
    const auto shorter_full =
        load_spec(edit_play_field(files, "controls", "/steering/full_vh", 128.0 / 720), catalog);
    validate_play(shorter_full);
    check(shorter_full.controls.steering.full_vh == 128.f / 720);

    auto rounded = edit_play_field(files, "controls", "/steering/neutral_vh", 0.2);
    rounded = edit_play_field(rounded, "controls", "/steering/full_vh", 0.2000000001);
    bad_play(catalog, rounded, "controls", {"steering.full_vh"});
    for (const auto *pointer : {"/steering/neutral_vh", "/steering/full_vh",
                                "/actions/8/bindings/0/relative_vh_per_unit"})
        bad_play(catalog, edit_play_field(files, "controls", pointer, 1e39), "controls",
                 {"float range"});
    bad_play(catalog,
             edit_play_field(files, "controls", "/actions/8/bindings/0",
                             {{"device", "mouse"}, {"button", "left"}}),
             "controls", {"steer_aim", "relative_vh_per_unit"});
    bad_play(catalog,
             edit_play_field(files, "controls", "/actions/0/bindings/0",
                             {{"device", "mouse"}, {"relative_vh_per_unit", 0.001}}),
             "controls", {"thrust", "relative_vh_per_unit"});
    auto infinite_look = load_spec(files, catalog);
    infinite_look.camera.look_rate = std::numeric_limits<float>::infinity();
    try {
        validate_play(infinite_look);
        check(false);
    } catch (const std::invalid_argument &e) {
        const std::string_view what = e.what();
        check(what.find("camera.json: look_rate") == 0 && what.find(": inf") != what.npos);
    }
}
void playable_layouts(const Documents &files, const Catalog &catalog) {
    const auto controls = json::parse(files.at("controls"));
    for (std::size_t i = 0; i < controls["actions"].size(); ++i) {
        const auto id = controls["actions"][i].at("id").get<std::string>();
        for (const bool pad : {false, true}) {
            if (!pad && id.rfind("menu_", 0) == 0)
                continue;
            auto edited = files;
            auto incomplete = controls;
            auto &bindings = incomplete["actions"][i]["bindings"];
            bindings.erase(
                std::remove_if(bindings.begin(), bindings.end(),
                               [&](const auto &b) { return (b["device"] == "xbox") == pad; }),
                bindings.end());
            edited["controls"] = incomplete.dump();
            bad_play(catalog, edited, "controls", {id.rfind("menu_", 0) == 0 ? "bindings" : id});
        }
    }
    for (const double zone : {-0.1, 0.999999999, 1.0})
        bad_play(catalog, edit_play_field(files, "controls", "/strafe_dead_zone", zone), "controls",
                 {"strafe_dead_zone"});
    bad_play(catalog, edit_play_field(files, "controls", "/actions/12/bindings/1/left_stick", "up"),
             "controls", {"duplicate binding"});
    bad_play(catalog,
             edit_play_field(files, "controls", "/actions/12/bindings/1",
                             {{"device", "xbox"}, {"pad_button", "face_a"}}),
             "controls", {"strafe_left", "left_stick"});
    for (const auto *kind : {"hold", "point"})
        bad_play(catalog, edit_play_field(files, "controls", "/actions/9/kind", kind), "controls",
                 {"menu_up", "wrong kind"});
    bad_play(
        catalog,
        edit_play_field(files, "controls", "/actions/4/bindings/2",
                        {{"device", "xbox"}, {"trigger", {{"axis", "left"}, {"threshold", 0.05}}}}),
        "controls", {"fire", "forbids trigger"});
    bad_play(catalog,
             edit_play_field(files, "controls", "/actions/8/bindings/1",
                             {{"device", "xbox"}, {"pad_button", "left_bumper"}}),
             "controls", {"steer_aim", "requires stick"});
    bad_play(catalog,
             edit_play_field(files, "controls", "/actions/7/bindings/1/pad_button", "dpad_up"),
             "controls", {"duplicate binding"});
    bad_play(catalog,
             edit_play_field(files, "controls", "/actions/11/bindings/0/pad_button", "menu"),
             "controls", {"duplicate binding"});
}

void playable_contracts(const Documents &files, const Catalog &catalog) {
    validate_play(load_spec(files, catalog));
    auto edited = files;
    auto controls = json::parse(files.at("controls"));
    for (auto &row : controls["actions"])
        if (row.at("id") == "jump")
            row["kind"] = "hold";
    edited["controls"] = controls.dump();
    const auto permissive = load_spec(edited, catalog);
    const auto jump =
        std::find_if(permissive.controls.actions.begin(), permissive.controls.actions.end(),
                     [](const auto &row) { return row.id.value == "jump"; });
    check(jump != permissive.controls.actions.end() && jump->kind == ActionKind::HOLD);
    try {
        validate_play(load_spec(edited, catalog));
        check(false);
    } catch (const std::invalid_argument &e) {
        const std::string what = e.what();
        check(what.find("controls.json") != what.npos && what.find("jump") != what.npos &&
              what.find("hold") != what.npos);
    }
    bad_play(catalog, edit_play_field(files, "controls", "/steering/right", "pitch"), "controls",
             {"steering.right"});
    bad_play(catalog, edit_play_field(files, "controls", "/steering/up", "yaw"), "controls",
             {"steering.up"});
    bad_play(catalog, edit_play_field(files, "hud", "/readouts/0/text", "{warp}"), "hud",
             {"system", "warp"});
    bad_play(catalog, edit_play_field(files, "hud", "/readouts/0/text", "{binding:warp}"), "hud",
             {"system", "binding:warp"});
    bad_play(catalog, edit_play_field(files, "hud", "/readouts/0/id", "missing"), "hud",
             {"missing id 'system'"});
    auto hud = json::parse(files.at("hud"));
    hud["messages"].erase(0);
    edited = files;
    edited["hud"] = hud.dump();
    bad_play(catalog, edited, "hud", {"missing id 'welcome'"});
    bad_play(catalog, edit_play_field(files, "menus", "/menus/0/id", "other"), "menus",
             {"pause_menu"});
    bad_play(catalog, edit_play_field(files, "menus", "/menus/0/buttons/0/id", "other"), "menus",
             {"resume"});
    bad_play(catalog, edit_play_field(files, "menus", "/menus/0/buttons/1/id", "other"), "menus",
             {"quit"});
    playable_numeric_contracts(files, catalog);
    playable_layouts(files, catalog);
}
int main() {
    numeric_readers();
    std::ifstream input("content/Generated/core.json");
    check(input);
    json doc;
    input >> doc;
    auto shipped = load_galaxy(doc.dump());
    check(shipped.galaxy.materials.empty());
    check(shipped.galaxy.weapon_blueprints.size() == 3);
    check(shipped.galaxy.ship_blueprints.size() == 3);
    check(shipped.galaxy.raider_types.size() == 2);
    check(shipped.galaxy.asteroid_types.size() == 2);
    check(shipped.galaxy.star_systems.size() == 5);
    check(shipped.galaxy.ship_blueprints.at(0).scoop_radius.value == 30);

    doc["materials"] = {
        {{"id", "iron"}, {"name", "Iron"}, {"reference_melting_point", 1811.125001}}};
    doc["ship_blueprints"][0]["structural_materials"] = {"iron"};
    doc["asteroid_types"][0]["structural_materials"] = {"iron"};
    auto catalog = load_galaxy(doc.dump());
    const auto &sol = catalog.system(model::StarSystemId{"sol"});
    const auto &alpha = catalog.system(sol.jump_targets.at(0));
    check(alpha.id.value == "alpha_centauri");
    check(&catalog.system(alpha.jump_targets.at(0)) == &sol);
    const auto &g = catalog.galaxy;
    const auto &iron = catalog.material(g.ship_blueprints.at(0).structural_materials.at(0));
    check(&iron == &catalog.material(g.asteroid_types.at(0).structural_materials.at(0)));
    check(iron.reference_melting_point.value() == 1811.125001);
    check(&iron == &g.materials.at(0));
    check(g.star_systems.at(0).id.value == "sol");
    check(g.weapon_blueprints.at(0).id.value == "pulse_laser");
    check(g.ship_blueprints.at(0).id.value == "scout");
    check(g.raider_types.at(0).id.value == "pirate");
    check(g.asteroid_types.at(0).id.value == "ice_rock");

    Documents files;
    for (const auto *stem : {"controls", "tuning", "camera", "hud", "menus", "session"}) {
        std::ifstream file(std::string("spec/") + stem + ".json");
        check(file);
        files.emplace(stem, std::string(std::istreambuf_iterator<char>(file), {}));
    }
    const auto spec = load_spec(files, catalog);
    check(&catalog.system(spec.session.starting_system) == &sol);
    check(spec.session.starting_ship_blueprint.value == "scout");
    check(spec.controls.actions.size() ==
          nlohmann::json::parse(files.at("controls")).at("actions").size());
    check(spec.camera.far_plane.value == 60000.0f);
    check(!spec.hud.readouts.empty() && !spec.menus.menus.empty());
    check(spec.tuning.flight.ship_hit_radius.value > 0);
    spec_checks(files, catalog, rejected);
    playable_contracts(files, catalog);

    precision(doc);
    canonical_links(doc, catalog);
    malformed_catalog_rows(doc);
    malformed_required_fields(doc);
    bad_links(doc);
    required_fields(doc);
    numeric_fields(doc);
    region_bounds(doc);
    const std::vector<std::string> catalogs = {"materials",       "weapon_blueprints",
                                               "ship_blueprints", "raider_types",
                                               "asteroid_types",  "star_systems"};
    optional_defaults(doc, catalogs);
    optional_malformed(doc);
    missing_catalog_links(doc);
    optional_numbers(doc);
    std::cout << "load: canonical identity, all six catalogs, precision and bounds passed; "
              << rejected << " invalid fixtures rejected\n";
}
