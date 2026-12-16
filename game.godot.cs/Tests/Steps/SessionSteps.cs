using Godot;
using Reqnroll;
using Starflake.Domain;
using Starflake.Sim;

namespace Starflake.Tests.Steps;

[Binding]
public sealed class SessionSteps(World world)
{
    StarSystem? _system;
    AsteroidField? _field;
    RaiderPack? _pack;
    List<(Asteroid Asteroid, Vector3 Position)> _asteroidsLeft = [];
    List<(FuelPod Pod, Vector3 Position)> _podsLeft = [];
    RaiderShip? _raider;
    (Amount StructureHp, Pose Pose)? _raiderWhenLeft;

    StarSystem System => _system ?? throw new InvalidOperationException("no star system given");

    // The session ids a scenario quotes, resolved in this world's spec.
    object SessionThing(string path) => path switch
    {
        "session.starting_ship_blueprint" => world.Spec.Session.StartingShipBlueprint,
        "session.starting_system" => world.Spec.Session.StartingSystem,
        _ => throw new ArgumentException($"no session id at '{path}'"),
    };

    [Given(@"the ""session\.starting_ship_blueprint"" has maximum structure HP of ([\d.]+)")]
    public void GivenTheStartingShipBlueprintHasAStructureMaxHpOf(float structureHp) => world.Spec.Session.StartingShipBlueprint.StructureMaxHp = new(structureHp);

    [Then(@"the pilot ship is built from the ""([a-z_.]+)""")]
    public void ThenThePilotShipIsBuiltFromThe(string path) => Assert.Same(SessionThing(path), world.Sim.Ship.ShipBlueprint);

    [Then(@"the pilot ship is in the ""([a-z_.]+)""")]
    public void ThenThePilotShipIsInThe(string path) => Assert.Same(SessionThing(path), world.Sim.Ship.CurrentSystem);

    [Then(@"the pilot ship has ([\d.]+) structure HP and ([\d.]+) fuel")]
    public void ThenThePilotShipHasStructureHpAndFuel(float structureHp, float fuel)
    {
        Assert.Equal(structureHp, world.Sim.Ship.Structure.CurrentHp.Value);
        Assert.Equal(fuel, world.Sim.Ship.Fuel.Value);
    }

    [Given(@"a star system with a bounds radius of ([\d.]+) metres")]
    public void GivenAStarSystemWithABoundsRadiusOf(float radius) => _system = world.Galaxy.System("arrival", radius);

    [Then(@"its arrival point is on its \+Z axis, at the ""([a-z_.]+)"" of the bounds radius from the star")]
    public void ThenItsArrivalPointIsOnItsZAxisAtTheFractionOfTheBoundsRadius(string path)
    {
        var point = Rules.ArrivalPoint(System, world.Spec.Tuning);
        Assert.Equal(0, point.X);
        Assert.Equal(0, point.Y);
        Assert.Equal(world.Spec.Number(path) * System.BoundsRadius.Value, point.Z, World.Tolerance);
    }

    // Starting the session is how the pilot ship first enters the starting system.
    [Given("a star system that no ship has visited")]
    public void GivenAStarSystemThatNoShipHasVisited() => _system = world.Galaxy.StartingSystem;

    [Given(@"it has an asteroid field with a count of (\d+)")]
    public void GivenItHasAnAsteroidFieldWithACountOf(int count) => _field = world.Galaxy.AsteroidField(System, count);

    [Given(@"it has a raider pack with a count of (\d+)")]
    public void GivenItHasARaiderPackWithACountOf(int count) => _pack = world.Galaxy.RaiderPack(System, count);

    [When("the pilot ship enters the star system")]
    public void WhenThePilotShipEntersTheStarSystem() => _ = world.Sim;

    [Then(@"the star system holds (\d+) asteroids of the field's asteroid type, each at its max integrity")]
    public void ThenTheStarSystemHoldsAsteroidsOfTheFieldsType(int count)
    {
        var asteroids = world.Sim.System.Asteroids ?? [];
        Assert.Equal(count, asteroids.Count);
        Assert.All(asteroids, a => Assert.Same(_field!.AsteroidType, a.AsteroidType));
        Assert.All(asteroids, a => Assert.Equal(a.AsteroidType.MaxIntegrity, a.Integrity));
    }

    [Then(@"the star system holds (\d+) raider ships of the pack's raider type, each at the maximum structure HP of its ship blueprint")]
    public void ThenTheStarSystemHoldsRaiderShipsOfThePacksType(int count)
    {
        var raiders = world.Sim.System.RaiderShips ?? [];
        Assert.Equal(count, raiders.Count);
        Assert.All(raiders, r => Assert.Same(_pack!.RaiderType, r.RaiderType));
        Assert.All(raiders, r => Assert.Equal(r.RaiderType.ShipBlueprint.StructureMaxHp, r.Structure.CurrentHp));
    }

    [Then("each of them is within the radius of its region, measured from the region's center")]
    public void ThenEachOfThemIsWithinTheRadiusOfItsRegion()
    {
        var state = world.Sim.System;
        Assert.All(state.Asteroids ?? [], a => AssertWithin(_field!, a));
        Assert.All(state.RaiderShips ?? [], r => AssertWithin(_pack!, r));
    }

    static void AssertWithin(Region region, SpaceEntity entity) =>
        Assert.InRange(entity.Position.ToGodot().DistanceTo(region.Center.ToGodot()), 0, region.Radius.Value);

    [Given(@"the pilot ship has broken (\d+) of the (\d+) asteroids of a star system")]
    public void GivenThePilotShipHasBrokenAsteroids(int broken, int count)
    {
        _system = world.Galaxy.StartingSystem;
        _field = world.Galaxy.AsteroidField(System, count);
        ArrangeRoundTrip();
        var asteroids = world.Sim.System.Asteroids!;
        asteroids.RemoveRange(0, broken);
        _asteroidsLeft = [.. asteroids.Select(a => (a, a.Position.ToGodot()))];
    }

    [Given(@"(\d+) fuel pods? (?:is|are) left floating there")]
    public void GivenFuelPodsAreLeftFloatingThere(int count)
    {
        var pods = world.Sim.System.FuelPods ??= [];
        for (var i = 0; i < count; i++)
            pods.Add(new FuelPod { Id = new($"pod-{i}"), FuelAmount = new(10), Position = new Vector3D { X = 100 * i, Y = 0, Z = -500 } });
        _podsLeft = [.. pods.Select(p => (p, p.Position.ToGodot()))];
    }

    [Given(@"a raider ship that has lost ([\d.]+) structure HP and is moving")]
    public void GivenARaiderShipThatHasLostStructureHpAndIsMoving(float lost)
    {
        _system = world.Galaxy.StartingSystem;
        world.Galaxy.RaiderPack(System, 1);
        ArrangeRoundTrip();
        _raider = world.Sim.System.RaiderShips![0];
        _raider.Structure.CurrentHp = new(_raider.Structure.CurrentHp.Value - lost);
        _raider.Velocity = new Vector3D { X = 40, Y = 0, Z = 30 };
    }

    // A neighbouring star system linked both ways, and fuel for the two jumps.
    void ArrangeRoundTrip()
    {
        GalaxyBuilder.Link(System, world.Galaxy.System("elsewhere"));
        world.Sim.Ship.Fuel = world.Sim.Ship.ShipBlueprint.FuelCapacity;
    }

    [When("the pilot ship jumps away and comes back")]
    public void WhenThePilotShipJumpsAwayAndComesBack()
    {
        var home = world.Sim.Ship.CurrentSystem;
        if (_raider is not null)
            _raiderWhenLeft = (_raider.Structure.CurrentHp, Pose.Of(_raider));
        world.Sim.Press(Actions.Jump);
        Assert.True(home != world.Sim.Ship.CurrentSystem, "the pilot ship did not jump away");
        world.Run(1); // a while away, so a left star system that is still simulated would show it
        world.Sim.Press(Actions.Jump);
        Assert.Same(home, world.Sim.Ship.CurrentSystem);
    }

    [Then(@"the star system holds the same (\d+) asteroids, where they were")]
    public void ThenTheStarSystemHoldsTheSameAsteroidsWhereTheyWere(int count)
    {
        var asteroids = world.Sim.System.Asteroids ?? [];
        Assert.Equal(count, asteroids.Count);
        Assert.Equal(_asteroidsLeft.Select(a => a.Asteroid), asteroids);
        Assert.Equal(_asteroidsLeft.Select(a => a.Position), asteroids.Select(a => a.Position.ToGodot()));
    }

    [Then("the same fuel pod, where it was")]
    public void ThenTheSameFuelPodWhereItWas()
    {
        var pods = world.Sim.System.FuelPods ?? [];
        Assert.Equal(_podsLeft.Select(p => p.Pod), pods);
        Assert.Equal(_podsLeft.Select(p => p.Position), pods.Select(p => p.Position.ToGodot()));
    }

    [Then("nothing has spawned again")]
    public void ThenNothingHasSpawnedAgain()
    {
        var state = world.Sim.System;
        Assert.Equal(_asteroidsLeft.Count, state.Asteroids?.Count ?? 0);
        Assert.Empty(state.RaiderShips ?? []);
    }

    [Then("the raider ship has the same structure HP, position, velocity and attitude as when the pilot ship left")]
    public void ThenTheRaiderShipIsAsWhenThePilotShipLeft()
    {
        var (structureHp, pose) = _raiderWhenLeft!.Value;
        Assert.Same(_raider, Assert.Single(world.Sim.System.RaiderShips ?? []));
        Assert.Equal(structureHp, _raider!.Structure.CurrentHp);
        Assert.Equal(pose, Pose.Of(_raider));
    }
}
