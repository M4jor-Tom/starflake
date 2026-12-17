#pragma once
#include "model.hpp"
#include <map>
#include <string_view>

template <class Id> struct Less {
    bool operator()(const Id &a, const Id &b) const { return a.value < b.value; }
};
template <class Id> using Index = std::map<Id, std::size_t, Less<Id>>;

struct Catalog {
    model::Galaxy galaxy;
    const model::StarSystem &system(const model::StarSystemId &id) const;
    const model::SolidMaterial &material(const model::SolidMaterialId &id) const;
    const model::ShipBlueprint &ship(const model::ShipBlueprintId &id) const;
    const model::WeaponBlueprint &weapon(const model::WeaponBlueprintId &id) const;
    const model::RaiderType &raider(const model::RaiderTypeId &id) const;
    const model::AsteroidType &asteroid(const model::AsteroidTypeId &id) const;

  private:
    Index<model::StarSystemId> systems;
    Index<model::SolidMaterialId> materials;
    Index<model::WeaponBlueprintId> weapons;
    Index<model::ShipBlueprintId> ships;
    Index<model::RaiderTypeId> raiders;
    Index<model::AsteroidTypeId> asteroids;
    void validate_links() const;
    friend Catalog load_galaxy(std::string_view text);
};

Catalog load_galaxy(std::string_view text);
