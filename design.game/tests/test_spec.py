"""Checks on spec/ and schema/. Part of `just test`."""

import math
from functools import cache
from pathlib import Path
from string import Formatter

import pytest
import yaml
from linkml.validator import validate
from linkml_runtime import SchemaView

ROOT = Path(__file__).parent.parent
SCHEMA = ROOT / "schema/starflake_design.yaml"


def load(name: str) -> dict:
    return yaml.safe_load((ROOT / "spec" / f"{name}.yaml").read_text())


def errors(data: dict, root_class: str) -> list[str]:
    return [
        result.message for result in validate(data, str(SCHEMA), root_class).results
    ]


def duplicate_ids(items: list[dict]) -> set[str]:
    ids = [item["id"] for item in items]
    return {i for i in ids if ids.count(i) > 1}


@cache
def hud_fields() -> set[str]:
    return set(SchemaView(str(SCHEMA)).get_enum("HudField").permissible_values)


def placeholders(template: str) -> set[str]:
    """`{structure_hp}` gives "structure_hp"; `{binding:jump}` gives "binding:jump"."""
    return {
        f"{field}:{spec}" if spec else field
        for _, field, spec, _ in Formatter().parse(template)
        if field
    }


def binding_placeholders() -> set[str]:
    return {f"binding:{action['id']}" for action in load("controls")["actions"]}


def unknown_placeholders(hud: dict) -> set[str]:
    used = set().union(
        *(placeholders(item["text"]) for item in hud["readouts"] + hud["messages"])
    )
    return used - hud_fields() - binding_placeholders()


def slot_values() -> dict[str, object]:
    """Every scalar or object slot of the spec by path, like "hud.number_decimals"."""
    groups = {
        **load("tuning"),
        **{name: load(name) for name in ("hud", "camera", "session")},
    }
    return {
        f"{group}.{slot}": value
        for group, slots in groups.items()
        for slot, value in slots.items()
        if not isinstance(value, list)
    }


# LinkML has no exclusive minimum: the schema lets these be zero.
POSITIVE = [
    "raider_ai.steering_gain",
    "camera.fov_degrees",
    "camera.follow_rate",
    "camera.look_rate",
]


def not_positive(values: dict[str, object]) -> set[str]:
    return {
        path
        for path in POSITIVE
        if values[path] <= 0 or not math.isfinite(values[path])
    }


def test_schema_imports_the_workspace_ontology():
    view = SchemaView(str(SCHEMA))
    assert "Vector3D" in view.all_classes()
    assert {"Distance", "Speed", "Amount"} <= set(view.all_types())


def stick_error(stick: dict) -> str | None:
    neutral, full = stick["neutral_px"], stick["full_px"]
    if stick["right"] != "yaw":
        return "controls.persistent_mouse.right must be yaw"
    if stick["up"] != "pitch":
        return "controls.persistent_mouse.up must be pitch"
    if not math.isfinite(neutral) or neutral < 0:
        return "controls.persistent_mouse.neutral_px must be finite and non-negative"
    if not math.isfinite(full) or full <= neutral:
        return "controls.persistent_mouse.full_px must be finite and exceed neutral_px"
    return None


def test_controls_are_valid():
    controls = load("controls")
    assert errors(controls, "ControlScheme") == []
    assert {a["id"] for a in controls["actions"]} == {
        "thrust",
        "reverse",
        "roll_left",
        "roll_right",
        "fire",
        "next_target",
        "jump",
        "pause",
    }
    assert stick_error(controls["persistent_mouse"]) is None


@pytest.mark.parametrize(
    "field, value",
    [
        ("up", "yaw"),
        ("right", "pitch"),
        ("neutral_px", -1),
        ("full_px", 8),
        ("full_px", 0),
        ("full_px", math.inf),
        ("neutral_px", math.nan),
    ],
)
def test_invalid_mouse_stick(field, value):
    error = stick_error(load("controls")["persistent_mouse"] | {field: value})
    assert error and error.startswith(f"controls.persistent_mouse.{field} ")


def test_mouse_stick_allows_zero_neutral():
    controls = load("controls")
    controls["persistent_mouse"]["neutral_px"] = 0
    assert errors(controls, "ControlScheme") == []
    assert stick_error(controls["persistent_mouse"]) is None


@pytest.mark.parametrize(
    "field", ["persistent_mouse", "right", "up", "neutral_px", "full_px"]
)
def test_mouse_stick_requires_fields(field):
    controls = load("controls")
    parent = controls if field == "persistent_mouse" else controls["persistent_mouse"]
    del parent[field]
    assert errors(controls, "ControlScheme") != []


@pytest.mark.parametrize("field", ["right", "up"])
def test_mouse_stick_rejects_unknown_axis(field):
    controls = load("controls")
    controls["persistent_mouse"][field] = "roll"
    assert errors(controls, "ControlScheme") != []


@pytest.mark.parametrize(
    "binding",
    [
        {"device": "keyboard", "button": "left"},
        {"device": "mouse", "key": "KeyW"},
        {"device": "keyboard", "key": "KeyW", "button": "left"},
        {"device": "keyboard"},
        {"device": "keyboard", "key": "KeyZ"},
    ],
)
def test_inconsistent_binding_is_rejected(binding):
    scheme = load("controls")
    scheme["actions"][0]["bindings"] = [binding]
    assert errors(scheme, "ControlScheme") != []


def test_action_without_binding_is_rejected():
    scheme = load("controls")
    scheme["actions"][0]["bindings"] = []
    assert errors(scheme, "ControlScheme") != []


def test_duplicate_ids_are_found():
    assert duplicate_ids([{"id": "a"}, {"id": "b"}, {"id": "a"}]) == {"a"}


def test_tuning_and_camera_are_valid():
    assert errors(load("tuning"), "Tuning") == []
    assert errors(load("camera"), "CameraRig") == []


def test_unknown_key_is_rejected():
    tuning = load("tuning")
    tuning["flight"]["drag_fracton"] = 0.5
    assert errors(tuning, "Tuning") != []


def test_missing_slot_is_rejected():
    tuning = load("tuning")
    del tuning["raider_ai"]["aim_cone"]
    assert errors(tuning, "Tuning") != []


@pytest.mark.parametrize(
    "group, slot, value",
    [
        ("flight", "drag_fraction", 1.5),
        ("flight", "ship_hit_radius", -1),
        ("raider_ai", "aim_cone", -0.1),
    ],
)
def test_out_of_range_value_is_rejected(group, slot, value):
    tuning = load("tuning")
    tuning[group][slot] = value
    assert errors(tuning, "Tuning") != []


def test_session_and_menus_are_valid():
    assert errors(load("session"), "SessionRules") == []
    assert errors(load("menus"), "MenuSet") == []


def test_solo_session_with_several_players_is_rejected():
    assert errors(load("session") | {"max_players": 4}, "SessionRules") != []


def test_menu_without_buttons_is_rejected():
    menu = {"id": "m", "title": "M", "buttons": []}
    assert errors({"menus": [menu]}, "MenuSet") != []


def test_list_slots_have_no_path():
    assert "hud.readouts" not in slot_values()


def test_positive_slots_are_positive():
    assert not_positive(slot_values()) == set()


@pytest.mark.parametrize("path", POSITIVE)
@pytest.mark.parametrize("value", [0, -1, math.inf])
def test_invalid_positive_slot_is_rejected(path, value):
    assert not_positive(slot_values() | {path: value}) == {path}


def test_hud_is_valid():
    hud = load("hud")
    assert errors(hud, "Hud") == []
    assert len(hud["readouts"]) == 10 and len(hud["messages"]) == 4
    assert unknown_placeholders(hud) == set()


def test_unknown_placeholder_is_detected():
    hud = load("hud")
    hud["messages"][0]["text"] = "{hul} {key:jump} {binding:jmp} {binding:jump}"
    assert unknown_placeholders(hud) == {"hul", "key:jump", "binding:jmp"}


def test_controls_help_names_every_action_by_its_binding():
    text = next(
        r["text"] for r in load("hud")["readouts"] if r["id"] == "controls_help"
    )
    assert placeholders(text) == binding_placeholders()


def test_placeholders_are_extracted():
    assert placeholders("Jump to {target_name}: {fuel_missing} more") == {
        "target_name",
        "fuel_missing",
    }
    assert placeholders("+") == set()


def test_unknown_anchor_is_rejected():
    hud = load("hud")
    hud["readouts"][0]["anchor"] = "top_center"
    assert errors(hud, "Hud") != []


# Size limits. No published limit exists for LinkML modules: 150 lines keeps
# one module per spec file. ESLint's max-lines defaults to 300 for code.
MAX_LINES = {
    "schema/*.yaml": 150,
    "spec/*.yaml": 150,
    "features/*.feature": 150,
    "tests/*.py": 300,
}


@pytest.mark.parametrize("pattern", MAX_LINES)
def test_files_stay_short(pattern):
    lengths = {
        path.name: len(path.read_text().splitlines()) for path in ROOT.glob(pattern)
    }
    assert lengths, pattern
    assert {name: n for name, n in lengths.items() if n > MAX_LINES[pattern]} == {}
