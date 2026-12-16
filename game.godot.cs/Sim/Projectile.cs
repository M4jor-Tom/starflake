using System;
using Godot;
using Starflake.Domain;

namespace Starflake.Sim;

/// <summary>A projectile flying straight from where it was fired until it hits or outruns its weapon's range.</summary>
public sealed class Projectile
{
    public required WeaponBlueprint Weapon { get; init; }

    public required bool ByPilot { get; init; }

    public required Vector3 Origin { get; init; }

    public Vector3 Position { get; set; }

    public required Vector3 Velocity { get; init; }

    public static bool SegmentHitsSphere(Vector3 from, Vector3 to, Vector3 center, float radius) =>
        EntryFraction(from, to - from, center, radius) <= 1;

    // Solve on the unnormalized step: rounding a unit vector can move an exact endpoint outside the sweep.
    internal static double EntryFraction(Vector3 from, Vector3 step, Vector3 center, float radius)
    {
        var offset = center - from;
        var gap = Dot(offset, offset) - (double)radius * radius;
        if (gap <= 0)
            return 0;
        var projection = Dot(offset, step);
        var discriminant = projection * projection - Dot(step, step) * gap;
        return projection > 0 && discriminant >= 0
            ? gap / (projection + Math.Sqrt(discriminant))
            : double.PositiveInfinity;
    }

    static double Dot(Vector3 a, Vector3 b) => (double)a.X * b.X + (double)a.Y * b.Y + (double)a.Z * b.Z;
}
