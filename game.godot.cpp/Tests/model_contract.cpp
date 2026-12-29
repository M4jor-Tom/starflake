#include "model.hpp"
#include <type_traits>
using namespace model;
template <class A, class B> constexpr bool same = std::is_same_v<A, B>;
using Materials = std::vector<SolidMaterialId>;
using Weapons = std::vector<WeaponBlueprintId>;
static_assert(same<decltype(StarSystem::jump_targets), std::vector<StarSystemId>>);
static_assert(same<decltype(RaiderType::ship_blueprint), ShipBlueprintId>);
static_assert(same<decltype(AsteroidType::structural_materials), Materials>);
static_assert(same<decltype(ShipBlueprint::structural_materials), Materials>);
static_assert(same<decltype(ShipBlueprint::weapons), Weapons>);
static_assert(same<decltype(AsteroidField::asteroid_type), AsteroidTypeId>);
static_assert(same<decltype(RaiderPack::raider_type), RaiderTypeId>);
static_assert(same<decltype(Asteroid::asteroid_type), AsteroidTypeId>);
static_assert(same<decltype(PilotShip::ship_blueprint), ShipBlueprintId>);
static_assert(same<decltype(PilotShip::pilot), PilotId>);
static_assert(same<decltype(RaiderShip::raider_type), RaiderTypeId>);
static_assert(same<decltype(StarSystemState::star_system), StarSystemId>);
static_assert(std::is_same_v<decltype(StarSystem::stellar_luminosity), std::optional<double>>);
static_assert(
    std::is_same_v<decltype(SolidMaterial::reference_melting_point), std::optional<double>>);
static_assert(std::is_same_v<decltype(StarSystem::bounds_radius), Distance>);
static_assert(std::is_same_v<decltype(ShipBlueprint::max_speed), Speed>);
static_assert(std::is_same_v<decltype(PilotShip::fuel), Amount>);
static_assert(std::is_same_v<decltype(GalaxyState::galaxy), GalaxyId>);
static_assert(std::is_same_v<decltype(GalaxyState::pilot_ships), std::vector<PilotShip>>);
static_assert(std::is_same_v<decltype(PilotShip::current_system), StarSystemId>);
static_assert(!std::is_assignable_v<StarSystemId &, ShipBlueprintId>);
static_assert(!std::is_assignable_v<Distance &, Speed>);
#ifdef COMBINED
static_assert(std::is_same_v<decltype(SessionRules::starting_system), StarSystemId>);
static_assert(std::is_same_v<decltype(SessionRules::starting_ship_blueprint), ShipBlueprintId>);
static_assert(std::is_same_v<decltype(CameraRig::offset), Vector3D>);
static_assert(same<decltype(ControlScheme::steering), Steering>);
static_assert(same<decltype(ControlScheme::strafe_dead_zone), float>);
static_assert(same<decltype(Binding::left_stick), std::optional<StrafeStickDirection>>);
static_assert(same<decltype(Binding::relative_vh_per_unit), std::optional<float>>);
static_assert(same<decltype(Binding::pad_button), std::optional<PadButton>>);
static_assert(same<decltype(Binding::stick), std::optional<AimStick>>);
static_assert(same<decltype(Binding::trigger), std::optional<Trigger>>);
static_assert(same<decltype(AimStick::axes), AimStickAxes>);
static_assert(same<decltype(AimStick::dead_zone), float>);
static_assert(same<decltype(AimStick::full_at), float>);
static_assert(same<decltype(Trigger::axis), TriggerAxis>);
static_assert(same<decltype(Trigger::threshold), float>);
#endif
void assign(StarSystem &system) {
    system.id = StarSystemId{"sol"};
    system.bounds_radius = Distance{42.0f};
}
