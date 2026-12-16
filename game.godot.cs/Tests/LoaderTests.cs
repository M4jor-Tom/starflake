using System.Text.Json.Nodes;
using Godot;
using Starflake.Domain;

namespace Starflake.Tests;

public class LoaderTests
{
    [Fact]
    public void The_shipped_galaxy_loads()
    {
        var g = GalaxyLoader.Parse(File.ReadAllText(Paths.Content));
        Assert.Equal(5, g.StarSystems.Count);
        var scout = g.ShipBlueprints!.Single(s => s.Id == new ShipBlueprintId("scout"));
        Assert.Equal(new Distance(30), scout.ScoopRadius);
        Assert.Equal(new StarSystemId("sol"), g.StarSystems[0].Id);
        Assert.Same(g.StarSystems[0], g.StarSystems[1].JumpTargets![0]);
    }

    [Fact]
    public void An_unknown_reference_names_the_key_and_id()
    {
        var e = Assert.Throws<InvalidDataException>(() => GalaxyLoader.Parse(Galaxies.WithUnknownRaiderType));
        Assert.Contains("raider_type", e.Message);
        Assert.Contains("ghost", e.Message);
    }

    [Fact]
    public void Optional_lists_may_be_absent()
    {
        var g = GalaxyLoader.Parse(Galaxies.Minimal);
        Assert.Empty(g.StarSystems[0].JumpTargets ?? []);
        Assert.Empty(g.ShipBlueprints![0].Weapons ?? []);
    }

    static JsonNode GalaxyJson() => JsonNode.Parse(File.ReadAllText(Paths.Content))!;

    [Fact]
    public void Both_structural_links_resolve_to_the_same_material()
    {
        var root = GalaxyJson();
        root["materials"] = JsonNode.Parse("""[{"id":"iron","name":"Iron","reference_melting_point":1811.125001}]""");
        root["ship_blueprints"]![0]!["structural_materials"] = new JsonArray("iron");
        root["asteroid_types"]![0]!["structural_materials"] = new JsonArray("iron");
        var galaxy = GalaxyLoader.Parse(root.ToJsonString());
        var iron = Assert.Single(galaxy.Materials!);
        Assert.Equal(1811.125001, iron.ReferenceMeltingPoint);
        Assert.Same(iron, Assert.Single(galaxy.ShipBlueprints![0].StructuralMaterials!));
        Assert.Same(iron, Assert.Single(galaxy.AsteroidTypes![0].StructuralMaterials!));
    }

    [Theory]
    [InlineData("ship_blueprints")]
    [InlineData("asteroid_types")]
    public void Missing_material_names_the_slot_and_id(string catalog)
    {
        var root = GalaxyJson();
        root[catalog]![0]!["structural_materials"] = new JsonArray("ghost");
        var e = Assert.Throws<InvalidDataException>(() => GalaxyLoader.Parse(root.ToJsonString()));
        Assert.Contains("structural_materials", e.Message);
        Assert.Contains("ghost", e.Message);
    }

    [Theory]
    [InlineData("controls", "actions")]
    [InlineData("controls", "bindings", "actions")]
    [InlineData("hud", "messages")]
    [InlineData("hud", "readouts")]
    [InlineData("menus", "menus")]
    [InlineData("menus", "buttons", "menus")]
    [InlineData("galaxy", "star_systems")]
    public void Required_arrays_report_the_input_slot_and_bad_row(string file, string key, string? parent = null)
    {
        foreach (var bad in new[] { null, "null", "{}", "[]", "[null]", "[1]" })
        {
            void Edit(JsonNode root)
            {
                var obj = (parent == null ? root : root[parent]![0]!).AsObject();
                if (bad == null)
                    obj.Remove(key);
                else
                    obj[key] = JsonNode.Parse(bad);
            }

            var e = Assert.Throws<InvalidDataException>(() =>
            {
                if (file == "galaxy")
                {
                    var root = GalaxyJson();
                    Edit(root);
                    GalaxyLoader.Parse(root.ToJsonString());
                }
                else
                    Specs.LoadWith(file, Specs.Edited(file, Edit));
            });
            Assert.Contains(file, e.Message);
            Assert.Contains(bad is "[null]" or "[1]" ? $"{key}[0]" : key, e.Message);
        }
    }

    [Fact]
    public void Region_counts_do_not_round_through_float()
    {
        var root = GalaxyJson();
        root["star_systems"]![0]!["asteroid_fields"]![0]!["count"] = 16777217;
        Assert.Equal(16777217, GalaxyLoader.Parse(root.ToJsonString()).StarSystems[0].AsteroidFields![0].Count);
    }

    [Theory]
    [InlineData("hud", "number_decimals", "1.5")]
    [InlineData("hud", "number_decimals", "-1")]
    [InlineData("session", "max_players", "2147483648")]
    [InlineData("session", "max_players", "0")]
    public void Invalid_spec_integers_name_the_file_and_slot(string file, string key, string value)
    {
        var text = Specs.Edited(file, root => root[key] = JsonNode.Parse(value));
        var e = Assert.Throws<InvalidDataException>(() => Specs.LoadWith(file, text));
        Assert.Contains(file + ".json", e.Message);
        Assert.Contains(key, e.Message);
    }

    [Theory]
    [InlineData("asteroid_fields", "2147483648")]
    [InlineData("raider_packs", "1.5")]
    [InlineData("raider_packs", "0")]
    public void Invalid_region_counts_name_the_slot(string region, string value)
    {
        var root = GalaxyJson();
        root["star_systems"]![0]![region]![0]!["count"] = JsonNode.Parse(value);
        var e = Assert.Throws<InvalidDataException>(() => GalaxyLoader.Parse(root.ToJsonString()));
        Assert.Contains("count", e.Message);
    }

    [Fact]
    public void Godot_maths_runs_without_the_engine()
    {
        Assert.Equal(new Vector3(0, 0, -1), Basis.Identity * Vector3.Forward);
    }

    [Fact]
    public void The_synced_spec_loads_against_the_shipped_galaxy()
    {
        var s = Specs.Load();
        Assert.Equal(new ShipBlueprintId("scout"), s.Session.StartingShipBlueprint.Id);
        Assert.Equal(s.Raw["controls"]["actions"]!.AsArray().Count, s.Controls.Actions.Count);
        Assert.Equal(s.Tuning.Flight.DragFraction, s.Number("flight.drag_fraction"));
        Assert.Equal(s.Camera.FovDegrees, s.Number("camera.fov_degrees"));
    }

    [Fact]
    public void A_starting_system_missing_from_the_galaxy_fails_naming_it()
    {
        var e = Assert.Throws<InvalidDataException>(() => Specs.LoadWith("session", Specs.Edited("session", s => s["starting_system"] = "nowhere")));
        Assert.Contains("starting_system", e.Message);
        Assert.Contains("nowhere", e.Message);
    }

    [Fact]
    public void A_missing_key_names_its_file()
    {
        var e = Assert.Throws<InvalidDataException>(() => Specs.LoadWith("tuning", "{\"flight\":{}}"));
        Assert.Contains("tuning", e.Message);
        Assert.Contains("raider_ai", e.Message);
    }

    [Fact]
    public void An_unknown_key_names_its_file_and_the_key()
    {
        var tuning = Specs.Edited("tuning", t => t["flight"]!["drag_fractoin"] = 0);
        var e = Assert.Throws<InvalidDataException>(() => Specs.LoadWith("tuning", tuning));
        Assert.Contains("tuning.json", e.Message);
        Assert.Contains("'drag_fractoin'", e.Message);
    }

    [Fact]
    public void An_unknown_id_lookup_names_it()
    {
        Assert.Contains("warp", Assert.Throws<InvalidDataException>(() => Specs.Load().Action("warp")).Message);
    }

    [Fact]
    public void An_unknown_slot_path_fails()
    {
        Assert.Throws<InvalidDataException>(() => Specs.Load().Number("flight.nope"));
    }
}
