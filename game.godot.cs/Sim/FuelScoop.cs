using System;
using System.Linq;
using Godot;
using Starflake.Domain;

namespace Starflake.Sim;

/// <summary>The pilot ship's tractor pulls in nearby fuel pods and its scoop collects them, until the tank is full.</summary>
public static class FuelScoop
{
    public static void Step(PilotShip ship, StarSystemState state, float dt)
    {
        var shipBlueprint = ship.ShipBlueprint;
        var at = ship.Position.ToGodot();
        foreach (var pod in (state.FuelPods ?? []).ToList()) // collecting removes pods mid-loop
        {
            if (Rules.TankFull(ship))
                return;
            var position = pod.Position.ToGodot();
            var distance = position.DistanceTo(at);
            if (distance < shipBlueprint.ScoopRadius.Value)
            {
                ship.Fuel = new(Math.Min(shipBlueprint.FuelCapacity.Value, ship.Fuel.Value + pod.FuelAmount.Value)); // the overflow is lost
                state.FuelPods!.Remove(pod);
            }
            else if (distance < shipBlueprint.TractorRange.Value)
                pod.Position = Vector3D.From(position.MoveToward(at, shipBlueprint.TractorSpeed.Value * dt)); // no direction needed: safe at zero distance
        }
    }
}
