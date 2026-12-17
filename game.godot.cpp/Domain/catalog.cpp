#include "catalog.hpp"
#include "json.hpp"

namespace {
using namespace json_read;
using namespace model;

void named(const Json &j, NamedThing &row, const std::string &path) {
    object(j, path);
    row.name = text(j, "name", path);
    const auto description = j.find("description");
    if (description != j.end() && !description->is_null())
        row.description = string(*description, field(path, "description"));
}
std::optional<double> positive_double(const Json &j, const std::string &key,
                                      const std::string &path) {
    const auto found = j.find(key);
    if (found == j.end() || found->is_null())
        return std::nullopt;
    const auto slot = field(path, key);
    const auto value = real(*found, slot);
    if (value <= 0)
        throw std::invalid_argument(slot + ": expected positive double");
    return value;
}
template <class Quantity>
Quantity quantity(const Json &j, const std::string &key, const std::string &path) {
    const auto slot = field(path, key);
    const auto &value = required(j, key, path);
    if (real(value, slot) < 0)
        throw std::invalid_argument(slot + ": expected non-negative number");
    return Quantity{number(value, slot)};
}
void region(const Json &j, Region &row, const std::string &path) {
    object(j, path);
    row.radius = quantity<Distance>(j, "radius", path);
    row.center = vector(required(j, "center", path), field(path, "center"));
    row.count = integer(required(j, "count", path), 1, field(path, "count"));
}
void read_field(const Json &value, AsteroidField &row, const std::string &path) {
    region(value, row, path);
    row.asteroid_type = AsteroidTypeId{text(value, "asteroid_type", path)};
}
void read_pack(const Json &value, RaiderPack &row, const std::string &path) {
    region(value, row, path);
    row.raider_type = RaiderTypeId{text(value, "raider_type", path)};
}
template <class T, class Build>
std::vector<T> rows(const Json &j, const std::string &key, const std::string &path, Build build,
                    bool optional = true) {
    const auto &list = array(j, key, path, optional);
    std::vector<T> result;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto slot = item(field(path, key), i);
        object(list[i], slot);
        T row{};
        build(list[i], row, slot);
        result.push_back(std::move(row));
    }
    return result;
}
template <class T, class Id, class Build>
void catalog_rows(const Json &j, const std::string &key, std::vector<T> &output, Index<Id> &index,
                  Build build, bool optional = true) {
    output = rows<T>(
        j, key, "",
        [&](const Json &value, T &row, const std::string &path) {
            named(value, row, path);
            row.id = Id{text(value, "id", path)};
            if (!index.emplace(row.id, index.size()).second)
                throw std::invalid_argument(field(path, "id") + ": duplicate id '" + row.id.value +
                                            "'");
            build(value, row, path);
        },
        optional);
}
template <class Id, class T>
const T &find(const Index<Id> &index, const std::vector<T> &values, const Id &id,
              const std::string &path) {
    const auto found = index.find(id);
    if (found == index.end())
        throw std::invalid_argument(path + ": unknown id '" + id.value + "'");
    return values.at(found->second);
}
template <class Id, class T>
void links(const Index<Id> &index, const std::vector<T> &values, const std::vector<Id> &ids,
           const std::string &path) {
    for (std::size_t i = 0; i < ids.size(); ++i)
        (void)find(index, values, ids[i], item(path, i));
}
void read_ship(const Json &j, ShipBlueprint &row, const std::string &path) {
    row.structural_materials = references<SolidMaterialId>(j, "structural_materials", path);
    row.structure_max_hp = quantity<Amount>(j, "structure_max_hp", path);
    row.max_speed = quantity<Speed>(j, "max_speed", path);
    row.acceleration = quantity<Amount>(j, "acceleration", path);
    row.turn_rate = quantity<Amount>(j, "turn_rate", path);
    row.fuel_capacity = quantity<Amount>(j, "fuel_capacity", path);
    row.scoop_radius = quantity<Distance>(j, "scoop_radius", path);
    row.tractor_range = quantity<Distance>(j, "tractor_range", path);
    row.tractor_speed = quantity<Speed>(j, "tractor_speed", path);
    row.weapons = references<WeaponBlueprintId>(j, "weapons", path);
}
void read_system(const Json &j, StarSystem &row, const std::string &path) {
    row.stellar_luminosity = positive_double(j, "stellar_luminosity", path);
    row.star_class =
        enumeration<SpectralClass>(required(j, "star_class", path), field(path, "star_class"));
    row.bounds_radius = quantity<Distance>(j, "bounds_radius", path);
    row.jump_fuel_cost = quantity<Amount>(j, "jump_fuel_cost", path);
    row.jump_targets = references<StarSystemId>(j, "jump_targets", path);
    row.asteroid_fields = rows<AsteroidField>(j, "asteroid_fields", path, read_field);
    row.raider_packs = rows<RaiderPack>(j, "raider_packs", path, read_pack);
}
} // namespace

const model::StarSystem &Catalog::system(const model::StarSystemId &id) const {
    return find(systems, galaxy.star_systems, id, "unknown system");
}
const model::SolidMaterial &Catalog::material(const model::SolidMaterialId &id) const {
    return find(materials, galaxy.materials, id, "unknown material");
}
const model::ShipBlueprint &Catalog::ship(const model::ShipBlueprintId &id) const {
    return find(ships, galaxy.ship_blueprints, id, "unknown ship blueprint");
}
const model::WeaponBlueprint &Catalog::weapon(const model::WeaponBlueprintId &id) const {
    return find(weapons, galaxy.weapon_blueprints, id, "unknown weapon blueprint");
}
const model::RaiderType &Catalog::raider(const model::RaiderTypeId &id) const {
    return find(raiders, galaxy.raider_types, id, "unknown raider type");
}
const model::AsteroidType &Catalog::asteroid(const model::AsteroidTypeId &id) const {
    return find(asteroids, galaxy.asteroid_types, id, "unknown asteroid type");
}

void Catalog::validate_links() const {
    const auto &g = galaxy;
    for (std::size_t i = 0; i < g.ship_blueprints.size(); ++i) {
        const auto path = item("ship_blueprints", i);
        links(materials, g.materials, g.ship_blueprints[i].structural_materials,
              field(path, "structural_materials"));
        links(weapons, g.weapon_blueprints, g.ship_blueprints[i].weapons, field(path, "weapons"));
    }
    for (std::size_t i = 0; i < g.asteroid_types.size(); ++i)
        links(materials, g.materials, g.asteroid_types[i].structural_materials,
              field(item("asteroid_types", i), "structural_materials"));
    for (std::size_t i = 0; i < g.raider_types.size(); ++i)
        (void)find(ships, g.ship_blueprints, g.raider_types[i].ship_blueprint,
                   field(item("raider_types", i), "ship_blueprint"));
    for (std::size_t i = 0; i < g.star_systems.size(); ++i) {
        const auto path = item("star_systems", i);
        const auto &system = g.star_systems[i];
        links(systems, g.star_systems, system.jump_targets, field(path, "jump_targets"));
        for (std::size_t r = 0; r < system.asteroid_fields.size(); ++r)
            (void)find(asteroids, g.asteroid_types, system.asteroid_fields[r].asteroid_type,
                       field(item(field(path, "asteroid_fields"), r), "asteroid_type"));
        for (std::size_t r = 0; r < system.raider_packs.size(); ++r)
            (void)find(raiders, g.raider_types, system.raider_packs[r].raider_type,
                       field(item(field(path, "raider_packs"), r), "raider_type"));
    }
}

Catalog load_galaxy(std::string_view text) {
    try {
        const auto root = Json::parse(text);
        object(root, "galaxy");
        Catalog result{};
        auto &g = result.galaxy;
        named(root, g, "");
        g.id = GalaxyId{json_read::text(root, "id", "")};
        catalog_rows(root, "materials", g.materials, result.materials,
                     [](const Json &j, SolidMaterial &row, const std::string &path) {
                         row.reference_melting_point =
                             positive_double(j, "reference_melting_point", path);
                     });
        catalog_rows(root, "weapon_blueprints", g.weapon_blueprints, result.weapons,
                     [](const Json &j, WeaponBlueprint &row, const std::string &path) {
                         row.damage = quantity<Amount>(j, "damage", path);
                         row.fire_rate = quantity<Amount>(j, "fire_rate", path);
                         row.projectile_speed = quantity<Speed>(j, "projectile_speed", path);
                         row.max_range = quantity<Distance>(j, "max_range", path);
                     });
        catalog_rows(root, "ship_blueprints", g.ship_blueprints, result.ships, read_ship);
        catalog_rows(root, "raider_types", g.raider_types, result.raiders,
                     [](const Json &j, RaiderType &row, const std::string &path) {
                         row.ship_blueprint =
                             ShipBlueprintId{json_read::text(j, "ship_blueprint", path)};
                         row.fuel_yield = quantity<Amount>(j, "fuel_yield", path);
                         row.detection_range = quantity<Distance>(j, "detection_range", path);
                         row.keep_distance = quantity<Distance>(j, "keep_distance", path);
                     });
        catalog_rows(root, "asteroid_types", g.asteroid_types, result.asteroids,
                     [](const Json &j, AsteroidType &row, const std::string &path) {
                         row.structural_materials =
                             references<SolidMaterialId>(j, "structural_materials", path);
                         row.radius = quantity<Distance>(j, "radius", path);
                         row.fuel_yield = quantity<Amount>(j, "fuel_yield", path);
                         row.max_integrity = quantity<Amount>(j, "max_integrity", path);
                     });
        catalog_rows(root, "star_systems", g.star_systems, result.systems, read_system, false);
        result.validate_links();
        return result;
    } catch (const Json::exception &e) {
        throw std::invalid_argument(std::string("core.json: ") + e.what());
    } catch (const std::invalid_argument &e) {
        throw std::invalid_argument(std::string("core.json: ") + e.what());
    }
}
