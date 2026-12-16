using Godot;
using Starflake.Design;
using Starflake.Domain;
using Starflake.Sim;
using Starflake.Tests.Steps;

namespace Starflake.Tests;

/// <summary>Edge cases of the simulation that no scenario states.</summary>
public class SimulationEdgeTests
{
    const float Dt = 1f / 60;

    // Galaxies.Minimal names its ship blueprint "hulk" and its star system "sol".
    static (Galaxy, Spec) Minimal()
    {
        var galaxy = GalaxyLoader.Parse(Galaxies.Minimal);
        var session = Specs.Edited("session", s => s["starting_ship_blueprint"] = "hulk");
        return (galaxy, Specs.LoadWith("session", session, galaxy));
    }

    // The shipped galaxy with one spec file replaced.
    static (Galaxy, Spec) Shipped(string file, string text)
    {
        var galaxy = GalaxyLoader.Parse(File.ReadAllText(Paths.Content));
        return (galaxy, Specs.LoadWith(file, text, galaxy));
    }

    static Simulation Start(Galaxy galaxy, Spec spec) => Simulation.Start(galaxy, spec, new Random(1), new FakeKeyLabels());

    [Fact]
    public void Start_refuses_a_hosting_mode_other_than_solo()
    {
        var (galaxy, spec) = Shipped("session", Specs.Edited("session", s => s["hosting_mode"] = "player_hosted"));
        var e = Assert.Throws<InvalidDataException>(() => Start(galaxy, spec));
        Assert.Contains("hosting_mode", e.Message);
    }

    [Fact]
    public void Start_fails_when_the_spec_lacks_an_action_the_game_uses()
    {
        var controls = Specs.Edited("controls", c =>
        {
            var actions = c["actions"]!.AsArray();
            actions.Remove(actions.First(a => a!["id"]!.GetValue<string>() == Actions.Jump));
        });
        var (galaxy, spec) = Shipped("controls", controls);
        var e = Assert.Throws<InvalidDataException>(() => Start(galaxy, spec));
        Assert.Contains("jump", e.Message);
    }

    [Fact]
    public void Start_refuses_a_session_that_allows_fewer_players_than_it_has_pilots()
    {
        var galaxy = GalaxyLoader.Parse(File.ReadAllText(Paths.Content));
        var spec = Specs.Load(galaxy);
        spec.Session.MaxPlayers = 0;
        var e = Assert.Throws<InvalidDataException>(() => Start(galaxy, spec));
        Assert.Contains("session.json", e.Message);
        Assert.Contains("max_players", e.Message);
    }

    // No spec file can name an aim the design lacks, so the rig is built here with one.
    [Fact]
    public void Start_refuses_a_camera_aim_the_camera_does_not_handle()
    {
        var galaxy = GalaxyLoader.Parse(File.ReadAllText(Paths.Content));
        var spec = Specs.Load(galaxy);
        var rig = spec.Camera;
        var unknown = (CameraAim)Enum.GetValues<CameraAim>().Length;
        var withUnknownAim = spec with
        {
            Camera = new CameraRig
            {
                Offset = rig.Offset, FovDegrees = rig.FovDegrees, FarPlane = rig.FarPlane, FollowRate = rig.FollowRate, Aim = unknown,
            },
        };
        var e = Assert.Throws<InvalidDataException>(() => Start(galaxy, withUnknownAim));
        Assert.Contains("camera.json", e.Message);
        Assert.Contains(unknown.ToString(), e.Message);
    }

    [Theory]
    [InlineData("readouts", "fuel_tank_full")]
    [InlineData("messages", "jumped")]
    public void Start_fails_when_the_hud_spec_lacks_an_id_the_game_names(string list, string id)
    {
        var hud = Specs.Edited("hud", h =>
        {
            var items = h[list]!.AsArray();
            items.Remove(items.First(i => i!["id"]!.GetValue<string>() == id));
        });
        var (galaxy, spec) = Shipped("hud", hud);
        var e = Assert.Throws<InvalidDataException>(() => Start(galaxy, spec));
        Assert.Contains("hud.json", e.Message);
        Assert.Contains($"'{id}'", e.Message);
    }

    [Theory]
    [InlineData("readouts", "{warp_factor}")]
    [InlineData("readouts", "{key:warp}")]
    [InlineData("messages", "{warp_factor}")]
    public void Start_fails_on_a_hud_text_with_a_placeholder_that_names_nothing(string list, string placeholder)
    {
        var (galaxy, spec) = Shipped("hud", Specs.Edited("hud", h => h[list]![0]!["text"] = placeholder));
        var e = Assert.Throws<InvalidDataException>(() => Start(galaxy, spec));
        Assert.Contains("hud.json", e.Message);
        Assert.Contains(placeholder, e.Message);
    }

    [Theory]
    [InlineData(null)]
    [InlineData("resume")]
    [InlineData("quit")]
    public void Start_fails_when_the_menus_spec_lacks_an_id_the_game_names(string? buttonId)
    {
        const string menuId = "pause_menu";
        var menus = Specs.Edited("menus", m =>
        {
            var items = m["menus"]!.AsArray();
            var menu = items.First(i => i!["id"]!.GetValue<string>() == menuId)!;
            if (buttonId == null)
                menu["id"] = "other";
            else
                menu["buttons"]!.AsArray().Remove(menu["buttons"]!.AsArray().First(b => b!["id"]!.GetValue<string>() == buttonId));
        });
        var (galaxy, spec) = Shipped("menus", menus);
        var e = Assert.Throws<InvalidDataException>(() => Start(galaxy, spec));
        Assert.Contains("menus.json", e.Message);
        Assert.Contains($"'{buttonId ?? menuId}'", e.Message);
    }

    // Flashed during a step, after that step's countdown: the full duration, as a message flashed through Press gets.
    [Fact]
    public void A_message_flashed_during_a_step_is_shown_for_the_full_duration()
    {
        var world = new World();
        world.HitToZero(world.Sim.Ship);
        Assert.Equal("ship_destroyed", world.Sim.MessageId);
        Assert.Equal(world.Spec.Hud.MessageDurationSeconds, world.Sim.MessageTimeLeft);
    }

    [Fact]
    public void A_system_without_regions_or_jump_targets_simulates()
    {
        var (galaxy, spec) = Minimal();
        var sim = Start(galaxy, spec);
        for (var i = 0; i < 60; i++)
            sim.Step(Dt, PilotInput.None);
        Assert.Null(sim.JumpTarget);
    }

    [Fact]
    public void A_ship_blueprint_without_weapons_simulates_while_fire_is_held()
    {
        var (galaxy, spec) = Minimal();
        var sim = Start(galaxy, spec);
        var fire = new PilotInput(new HashSet<string> { Actions.Fire });
        for (var i = 0; i < 60; i++)
            sim.Step(Dt, fire);
        Assert.Empty(sim.Projectiles);
    }

    [Fact]
    public void Press_and_Choose_refuse_an_unknown_id_alike()
    {
        var (galaxy, spec) = Minimal();
        var sim = Start(galaxy, spec);
        Assert.Throws<ArgumentException>(() => sim.Press("warp"));
        Assert.Throws<ArgumentException>(() => sim.Choose("warp"));
    }

    [Theory]
    [InlineData(0, 0, 100, true)]
    [InlineData(0, 5.1f, 100, false)]
    [InlineData(0, 0, 3, true)] // starts and ends inside
    [InlineData(4, 0, 100, true)]
    [InlineData(3, 4.1f, 100, false)]
    public void A_swept_segment_hits_a_sphere_of_radius_5_at_the_origin(float x, float y, float startZ, bool hits) =>
        Assert.Equal(hits, Projectile.SegmentHitsSphere(new Vector3(x, y, startZ), new Vector3(x, y, -startZ), Vector3.Zero, 5));

    // A world with one asteroid of radius 20 in the starting system.
    static (World World, Asteroid Asteroid) OneAsteroid()
    {
        var world = new World();
        world.Galaxy.AsteroidField(world.Galaxy.StartingSystem, 1).AsteroidType.Radius = new(20);
        return (world, world.Sim.System.Asteroids![0]);
    }

    [Fact]
    public void A_projectile_crossing_a_whole_asteroid_in_one_step_still_hits()
    {
        var (world, asteroid) = OneAsteroid();
        var weapon = world.Galaxy.Weapon();
        weapon.ProjectileSpeed = new(100000);
        var integrity = asteroid.Integrity;
        world.FireAt(asteroid, weapon, byPilot: true);
        world.Sim.Step(Dt, PilotInput.None);
        Assert.Equal(integrity.Value - weapon.Damage.Value, asteroid.Integrity.Value);
        Assert.Empty(world.Sim.Projectiles);
    }

    [Theory]
    [InlineData(100, false)]
    [InlineData(290, true)] // first contact is exactly at range
    [InlineData(300, true)] // the center is still out of range
    public void Only_the_in_range_part_of_a_step_can_hit(float range, bool hits)
    {
        var (world, asteroid) = OneAsteroid();
        var weapon = world.Galaxy.Weapon();
        (weapon.MaxRange, weapon.ProjectileSpeed) = (new Distance(range), new Speed(20000));
        var integrity = asteroid.Integrity;
        world.FireAt(asteroid, weapon, byPilot: true);
        world.Sim.Step(Dt, PilotInput.None);
        Assert.Equal(hits ? integrity.Value - weapon.Damage.Value : integrity.Value, asteroid.Integrity.Value);
        Assert.Empty(world.Sim.Projectiles);
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public void Diagonal_sweep_includes_exactly_the_range_endpoint(bool atRange)
    {
        var (world, asteroid) = OneAsteroid();
        asteroid.Position = Vector3D.From(new Vector3(4, 4, 0));
        asteroid.AsteroidType.Radius = new(1);
        var weapon = world.Galaxy.Weapon();
        weapon.MaxRange = new(atRange ? 5 : MathF.BitDecrement(5));
        world.Sim.Spawn(new Projectile
        {
            Weapon = weapon, ByPilot = true, Origin = Vector3.Zero, Position = Vector3.Zero, Velocity = new Vector3(6, 8, 0),
        });
        var integrity = asteroid.Integrity;
        world.Sim.Step(1, PilotInput.None);
        Assert.Equal(atRange ? integrity.Value - weapon.Damage.Value : integrity.Value, asteroid.Integrity.Value);
        Assert.Empty(world.Sim.Projectiles);
    }

    [Theory]
    [InlineData(false, 150, 23)]
    [InlineData(true, 150, 23)]
    [InlineData(false, -10, 50)] // the larger sphere's center is farther, but its surface is nearer
    public void A_sweep_hits_only_the_first_surface_in_either_list_order(bool reverse, float lead, float radius)
    {
        var world = new World();
        world.Galaxy.AsteroidField(world.Galaxy.StartingSystem, 1);
        world.Galaxy.AsteroidField(world.Galaxy.StartingSystem, 1).AsteroidType.Radius = new(radius);
        var rocks = world.Sim.System.Asteroids!;
        var (far, near) = (rocks[0], rocks[1]);
        near.Position = Vector3D.From(far.Position.ToGodot() + Vector3.Left * lead);
        if (reverse)
            rocks.Reverse();
        var weapon = world.Galaxy.Weapon();
        weapon.ProjectileSpeed = new(20000);
        world.FireAt(far, weapon, byPilot: true);
        world.Sim.Step(Dt, PilotInput.None);
        Assert.Equal(near.AsteroidType.MaxIntegrity.Value - weapon.Damage.Value, near.Integrity.Value);
        Assert.Equal(far.AsteroidType.MaxIntegrity, far.Integrity);
        Assert.Empty(world.Sim.Projectiles);
    }

    [Fact]
    public void Two_projectiles_breaking_one_asteroid_in_one_step_leave_one_fuel_pod()
    {
        var (world, asteroid) = OneAsteroid();
        var weapon = world.Galaxy.Weapon();
        weapon.Damage = asteroid.Integrity;
        world.FireAt(asteroid, weapon, byPilot: true);
        var second = world.FireAt(asteroid, weapon, byPilot: true);
        world.Run(1);
        Assert.Empty(world.Sim.System.Asteroids ?? []);
        Assert.Single(world.Sim.System.FuelPods ?? []);
        Assert.Contains(second, world.Sim.Projectiles); // nothing left to hit: it flies on
    }

    // Two raider shots on the pilot ship and a pilot shot on an asteroid, all landing in one step.
    [Fact]
    public void A_projectile_that_destroys_the_pilot_ship_does_not_disturb_the_rest_of_the_step()
    {
        var (world, asteroid) = OneAsteroid();
        var ship = world.Sim.Ship;
        ship.Position = new Vector3D { X = 500, Y = 0, Z = 0 }; // away from the arrival point it respawns at
        var lethal = world.Galaxy.Weapon();
        (lethal.Damage, lethal.ProjectileSpeed) = (ship.Structure.CurrentHp, new Speed(100000));
        var gun = world.Galaxy.Weapon();
        gun.ProjectileSpeed = new(100000);
        world.FireAt(ship, lethal, byPilot: false);
        var second = world.FireAt(ship, lethal, byPilot: false);
        world.FireAt(asteroid, gun, byPilot: true);
        var integrity = asteroid.Integrity;

        world.Sim.Step(Dt, PilotInput.None);

        Assert.Equal(ship.ShipBlueprint.StructureMaxHp, ship.Structure.CurrentHp);
        Assert.Equal("ship_destroyed", world.Sim.MessageId);
        Assert.Equal(Rules.ArrivalPoint(ship.CurrentSystem, world.Spec.Tuning).ToGodot(), ship.Position.ToGodot());
        Assert.Equal([second], world.Sim.Projectiles); // the respawned ship was gone from its path: one respawn
        Assert.Equal(integrity.Value - gun.Damage.Value, asteroid.Integrity.Value);
        var pose = Pose.Of(ship);
        Assert.True(float.IsFinite(pose.Position.LengthSquared() + pose.Velocity.LengthSquared() + pose.Attitude.LengthSquared()));
        Assert.True(float.IsFinite(second.Position.LengthSquared()));
    }

    [Fact]
    public void A_projectile_with_zero_velocity_does_not_produce_NaN()
    {
        var world = new World();
        world.Galaxy.Weapon(world.Galaxy.StartingShipBlueprint).ProjectileSpeed = new(0);
        world.Galaxy.RaiderPack(world.Galaxy.StartingSystem, 1);
        var raider = world.Sim.System.RaiderShips![0];
        world.Hold(Actions.Fire);
        world.Run(World.StepSeconds);
        var projectile = Assert.Single(world.Sim.Projectiles);
        raider.Position = Vector3D.From(projectile.Position); // a target exactly where it sits
        world.Run(1);
        Assert.All(world.Sim.Projectiles, p => Assert.True(float.IsFinite(p.Position.LengthSquared()), $"{p.Position}"));
        Assert.True(raider.Structure.CurrentHp.Value < raider.RaiderType.ShipBlueprint.StructureMaxHp.Value, "the projectile sitting on the raider did not hit it");
    }

    [Fact]
    public void A_fuel_pod_exactly_at_the_ship_is_collected_without_NaN()
    {
        var world = new World();
        var ship = world.Sim.Ship;
        var pod = new FuelPod { Id = new("pod"), FuelAmount = new(9), Position = Vector3D.From(ship.Position.ToGodot()) };
        (world.Sim.System.FuelPods ??= []).Add(pod);
        world.Sim.Step(Dt, PilotInput.None);
        Assert.Equal(pod.FuelAmount, ship.Fuel);
        Assert.DoesNotContain(pod, world.Sim.System.FuelPods);
        var pose = Pose.Of(ship);
        Assert.True(float.IsFinite(pose.Position.LengthSquared() + pose.Velocity.LengthSquared() + pose.Attitude.LengthSquared()));
    }

    [Fact]
    public void A_fuel_pod_exactly_at_the_ship_is_pulled_without_NaN_when_the_scoop_cannot_take_it()
    {
        var world = new World();
        var ship = world.Sim.Ship;
        world.Galaxy.StartingShipBlueprint.ScoopRadius = new(0); // distance 0 is not below it: the tractor branch, at zero distance
        var pod = new FuelPod { Id = new("pod"), FuelAmount = new(9), Position = Vector3D.From(ship.Position.ToGodot()) };
        (world.Sim.System.FuelPods ??= []).Add(pod);
        Assert.False(Rules.TankFull(ship));
        world.Sim.Step(Dt, PilotInput.None);
        Assert.Contains(pod, world.Sim.System.FuelPods);
        Assert.True(float.IsFinite(pod.Position.ToGodot().LengthSquared()));
    }

    [Fact]
    public void A_raider_exactly_at_the_pilot_ship_decides_without_NaN()
    {
        var world = new World();
        world.Galaxy.RaiderPack(world.Galaxy.StartingSystem, 1);
        var raider = world.Sim.System.RaiderShips![0];
        raider.Position = Vector3D.From(world.Sim.Ship.Position.ToGodot());
        var intent = RaiderAi.Decide(raider, world.Sim.Ship, world.Spec.Tuning.RaiderAi, 1000);
        Assert.True(float.IsFinite(intent.Turn.LengthSquared()));
        world.Sim.Step(Dt, PilotInput.None);
        var pose = Pose.Of(raider);
        Assert.True(float.IsFinite(pose.Position.LengthSquared() + pose.Velocity.LengthSquared() + pose.Attitude.LengthSquared()));
    }
}
