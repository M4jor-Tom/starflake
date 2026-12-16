using Godot;
using Starflake.Design;
using Starflake.Domain;
using Starflake.Sim;

namespace Starflake.Tests.Steps;

/// <summary>
/// The context of one scenario, injected into every step class: a galaxy the Givens shape,
/// the real synced spec bound to it, and the simulation, started on first use.
/// </summary>
public sealed class World
{
    public const float Tolerance = 1e-3f;
    public const float StepSeconds = 1f / 60;

    // How far from its target FireAt stages a projectile: outside every hit radius.
    const float Approach = 310;

    Simulation? _sim;
    HashSet<string> _held = [];

    public World()
    {
        Galaxy = new GalaxyBuilder(Specs.SessionValue("starting_ship_blueprint"), Specs.SessionValue("starting_system"));
        Spec = Specs.Load(Galaxy.Galaxy);
    }

    /// <summary>The real spec; its session's starting ship blueprint and system are this world's.</summary>
    public Spec Spec { get; }

    public GalaxyBuilder Galaxy { get; }

    public FakeKeyLabels Keys { get; } = new();

    public Simulation Sim => _sim ??= Simulation.Start(Galaxy.Galaxy, Spec, new Random(1), Keys);

    /// <summary>The pilot ship's pose when the last <see cref="Run"/> began.</summary>
    public Pose Before { get; private set; }

    /// <summary>The pilot ship's speed when the last <see cref="Run"/> began, then after each of its steps.</summary>
    public List<float> Speeds { get; } = [];

    /// <summary>The camera position when the last step of the last <see cref="Run"/> began.</summary>
    public Vector3 CameraBeforeLastStep { get; private set; }

    /// <summary>The steps run so far in this world.</summary>
    public int Steps { get; private set; }

    /// <summary>Each projectile that appeared during a <see cref="Run"/>, with the number of the step it appeared in.</summary>
    public List<(int Step, Projectile Projectile)> Fired { get; } = [];

    /// <summary>Sets the hold actions that are down during <see cref="Run"/>.</summary>
    public void Hold(params string[] actionIds) => _held = [.. actionIds];

    /// <summary>Steps the simulation for the given time in fixed steps of 1/60 s.</summary>
    public void Run(float seconds)
    {
        var input = new PilotInput(_held);
        Before = Pose.Of(Sim.Ship);
        Speeds.Clear();
        Speeds.Add(Before.Velocity.Length());
        for (var i = 0; i < StepsIn(seconds); i++)
        {
            var inFlight = Sim.Projectiles.ToHashSet();
            CameraBeforeLastStep = Sim.Camera.Position;
            Sim.Step(StepSeconds, input);
            Steps++;
            Fired.AddRange(Sim.Projectiles.Where(p => !inFlight.Contains(p)).Select(p => (Steps, p)));
            Speeds.Add(Pose.Of(Sim.Ship).Velocity.Length());
        }
    }

    /// <summary>Adds a real projectile <see cref="Approach"/> metres short of the target, flying straight at its center.</summary>
    public Projectile FireAt(SpaceEntity target, WeaponBlueprint weapon, bool byPilot)
    {
        var start = target.Position.ToGodot() + Vector3.Left * Approach;
        var projectile = new Projectile
        {
            Weapon = weapon, ByPilot = byPilot, Origin = start, Position = start, Velocity = Vector3.Right * weapon.ProjectileSpeed.Value,
        };
        Sim.Spawn(projectile);
        return projectile;
    }

    /// <summary>Runs to the first step whose end brings the projectile within the radius of the entity's center.</summary>
    public void RunUntilWithin(Projectile projectile, SpaceEntity entity, float radius)
    {
        var along = (entity.Position.ToGodot() - projectile.Position).Dot(projectile.Velocity.Normalized());
        Run(MathF.Ceiling((along - radius) / (projectile.Velocity.Length() * StepSeconds)) * StepSeconds);
    }

    /// <summary>Runs to the first step whose end takes the projectile out the far side of the radius around the entity.</summary>
    public void RunUntilThrough(Projectile projectile, SpaceEntity entity, float radius) =>
        RunUntilWithin(projectile, entity, -radius);

    /// <summary>Fires one projectile that takes the structure HP or integrity of the target to 0, and runs until it has hit.</summary>
    public void HitToZero(SpaceEntity target)
    {
        var weapon = Galaxy.Weapon();
        (weapon.Damage, var radius) = target switch
        {
            Ship ship => (ship.Structure.CurrentHp, Spec.Tuning.Flight.ShipHitRadius),
            Asteroid asteroid => (asteroid.Integrity, asteroid.AsteroidType.Radius.Value),
            _ => throw new ArgumentException($"{target.IdValue} cannot be hit", nameof(target)),
        };
        RunUntilWithin(FireAt(target, weapon, byPilot: target is not PilotShip), target, radius);
    }

    public static int StepsIn(float seconds) => (int)MathF.Round(seconds / StepSeconds);

    /// <summary>Asserts a value measured over discrete steps.</summary>
    public static void AssertMeasured(float expected, float actual) =>
        Assert.InRange(actual, expected - Tolerance * 100, expected + Tolerance * 100);
}

/// <summary>Position, velocity and attitude of an entity, with the domain defaults for absent ones.</summary>
public readonly record struct Pose(Vector3 Position, Vector3 Velocity, Quaternion Attitude)
{
    public static Pose Of(SpaceEntity entity) => new(entity.Position.ToGodot(),
        entity.Velocity?.ToGodot() ?? Vector3.Zero, entity.Orientation?.ToGodot() ?? Quaternion.Identity);

    public Vector3 Nose => Attitude * Vector3.Forward;
}

/// <summary>The player's keyboard layout: the label printed on each physical key, which the Givens set.
/// Each key starts labelled with its enum name, a label no scenario states; an unset key throws.</summary>
public sealed class FakeKeyLabels : IKeyLabels
{
    public Dictionary<PhysicalKey, string> Labels { get; } = Enum.GetValues<PhysicalKey>().ToDictionary(k => k, k => k.ToString());

    public string LabelOf(PhysicalKey key) => Labels[key];
}

/// <summary>
/// A galaxy for one scenario: a starting ship blueprint and star system under the session's ids,
/// plus whatever the Givens add. Values a scenario does not state are plausible defaults.
/// </summary>
public sealed class GalaxyBuilder
{
    public GalaxyBuilder(string startingShipBlueprintId, string startingSystemId)
    {
        StartingShipBlueprint = NewShipBlueprint(startingShipBlueprintId);
        StartingSystem = NewSystem(startingSystemId, 12000, 11);
        Galaxy = new Galaxy
        {
            Id = new("test"), Name = "Test", ShipBlueprints = [StartingShipBlueprint], StarSystems = [StartingSystem],
            RaiderTypes = [], AsteroidTypes = [], WeaponBlueprints = [],
        };
    }

    public Galaxy Galaxy { get; }

    public ShipBlueprint StartingShipBlueprint { get; }

    public StarSystem StartingSystem { get; }

    public ShipBlueprint ShipBlueprint(string id)
    {
        var shipBlueprint = NewShipBlueprint(id);
        Galaxy.ShipBlueprints!.Add(shipBlueprint);
        return shipBlueprint;
    }

    public StarSystem System(string id, float boundsRadius = 12000, float jumpCost = 11)
    {
        var system = NewSystem(id, boundsRadius, jumpCost);
        Galaxy.StarSystems.Add(system);
        return system;
    }

    /// <summary>A weapon of the galaxy, mounted on the ship blueprint when one is given.</summary>
    public WeaponBlueprint Weapon(ShipBlueprint? mountedOn = null)
    {
        var weapon = new WeaponBlueprint
        {
            Id = new($"gun-{Galaxy.WeaponBlueprints!.Count}"), Name = "Gun",
            Damage = new(7), FireRate = new(4), ProjectileSpeed = new(430), MaxRange = new(1700),
        };
        Galaxy.WeaponBlueprints.Add(weapon);
        if (mountedOn is not null)
            (mountedOn.Weapons ??= []).Add(weapon);
        return weapon;
    }

    public AsteroidField AsteroidField(StarSystem system, int count)
    {
        var type = new AsteroidType
        {
            Id = new($"rock-{Galaxy.AsteroidTypes!.Count}"), Name = "Rock", Radius = new(23), FuelYield = new(13), MaxIntegrity = new(37),
        };
        Galaxy.AsteroidTypes.Add(type);
        var field = new AsteroidField { AsteroidType = type, Center = At(0, 0, -2100), Radius = new(470), Count = count };
        (system.AsteroidFields ??= []).Add(field);
        return field;
    }

    public RaiderPack RaiderPack(StarSystem system, int count)
    {
        var type = new RaiderType
        {
            Id = new($"raider-{Galaxy.RaiderTypes!.Count}"), Name = "Raider",
            ShipBlueprint = ShipBlueprint($"raider-blueprint-{Galaxy.RaiderTypes.Count}"),
            FuelYield = new(21), DetectionRange = new(2300), KeepDistance = new(270),
        };
        Galaxy.RaiderTypes.Add(type);
        var pack = new RaiderPack { RaiderType = type, Center = At(0, 0, -3100), Radius = new(310), Count = count };
        (system.RaiderPacks ??= []).Add(pack);
        return pack;
    }

    /// <summary>Links two star systems both ways, so a ship can jump from one to the other and back.</summary>
    public static void Link(StarSystem a, StarSystem b)
    {
        (a.JumpTargets ??= []).Add(b);
        (b.JumpTargets ??= []).Add(a);
    }

    static Vector3D At(float x, float y, float z) => new() { X = x, Y = y, Z = z };

    static ShipBlueprint NewShipBlueprint(string id) => new()
    {
        Id = new(id), Name = id, StructureMaxHp = new(137), MaxSpeed = new(610), Acceleration = new(17), TurnRate = new(0.7f),
        FuelCapacity = new(130), ScoopRadius = new(33), TractorRange = new(210), TractorSpeed = new(47),
    };

    static StarSystem NewSystem(string id, float boundsRadius, float jumpCost) => new()
    {
        Id = new(id), Name = id, StarClass = SpectralClass.G, BoundsRadius = new(boundsRadius), JumpFuelCost = new(jumpCost),
    };
}
