"""Typed flight actions, steering and physical binding admission."""

import math
from copy import deepcopy

import pytest
from test_gamepad import HOLDS, STRAFES, xbox_error
from test_spec import errors, load


def stick_error(stick: dict) -> str | None:
    neutral, full = stick["neutral_vh"], stick["full_vh"]
    if stick["right"] != "yaw":
        return "controls.steering.right must be yaw"
    if stick["up"] != "pitch":
        return "controls.steering.up must be pitch"
    if not math.isfinite(neutral) or neutral < 0:
        return "controls.steering.neutral_vh must be finite and non-negative"
    if not math.isfinite(full) or full <= neutral:
        return "controls.steering.full_vh must be finite and exceed neutral_vh"
    return None


def test_controls_are_valid():
    controls = load("controls")
    assert errors(controls, "ControlScheme") == []
    assert [a["id"] for a in controls["actions"]] == [
        "thrust",
        "reverse",
        "roll_left",
        "roll_right",
        "fire",
        "next_target",
        "jump",
        "pause",
        "steer_aim",
        "menu_up",
        "menu_down",
        "menu_confirm",
        *STRAFES,
    ]
    assert stick_error(controls["steering"]) is None
    assert xbox_error(controls) is None


@pytest.mark.parametrize(
    "field, value",
    [
        ("up", "yaw"),
        ("right", "pitch"),
        ("neutral_vh", -1),
        ("full_vh", 1 / 90),
        ("full_vh", 0),
        ("full_vh", -1),
        ("neutral_vh", math.inf),
        ("neutral_vh", -math.inf),
        ("full_vh", math.nan),
        ("full_vh", -math.inf),
        ("full_vh", math.inf),
        ("neutral_vh", math.nan),
    ],
)
def test_invalid_steering(field, value):
    error = stick_error(load("controls")["steering"] | {field: value})
    assert error and error.startswith(f"controls.steering.{field} ")


def test_steering_allows_zero_neutral():
    controls = load("controls")
    controls["steering"]["neutral_vh"] = 0
    assert errors(controls, "ControlScheme") == []
    assert stick_error(controls["steering"]) is None


@pytest.mark.parametrize("field", ["steering", "right", "up", "neutral_vh", "full_vh"])
def test_steering_requires_fields(field):
    controls = load("controls")
    parent = controls if field == "steering" else controls["steering"]
    del parent[field]
    assert errors(controls, "ControlScheme") != []


@pytest.mark.parametrize("field", ["steering", "neutral_vh", "full_vh"])
@pytest.mark.parametrize("value", [None, [], "invalid", {}])
def test_steering_rejects_wrong_shapes(field, value):
    controls = load("controls")
    parent = controls if field == "steering" else controls["steering"]
    parent[field] = value
    assert errors(controls, "ControlScheme")


@pytest.mark.parametrize("field", ["right", "up"])
def test_steering_rejects_unknown_axis(field):
    controls = load("controls")
    controls["steering"][field] = "roll"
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


def test_strafe_bindings():
    controls = load("controls")
    actions = {a["id"]: a for a in controls["actions"]}
    for name, key in zip(STRAFES, ("KeyA", "KeyD", "Space", "Ctrl"), strict=True):
        assert name in actions
        assert actions[name]["kind"] == "hold"
        assert actions[name]["bindings"] == [
            {"device": "keyboard", "key": key},
            {"device": "xbox", "left_stick": name.removeprefix("strafe_")},
        ]
    assert controls["strafe_dead_zone"] == 0.15


def test_point_is_an_action():
    scheme = load("controls")
    actions = {a["id"]: a for a in scheme["actions"]}
    assert "persistent_mouse" not in scheme
    assert actions["steer_aim"]["kind"] == "point"
    assert scheme["steering"]["full_vh"] == pytest.approx(2 / 9)
    assert errors(scheme, "ControlScheme") == []


def test_steer_aim_prompt_is_a_binding_token():
    text = next(
        r["text"] for r in load("hud")["readouts"] if r["id"] == "controls_help"
    )
    assert "{binding:steer_aim} steer/aim" in text


def action_error(scheme):
    expected = dict.fromkeys(HOLDS, "hold")
    expected.update(
        dict.fromkeys(
            ("next_target", "jump", "pause", "menu_up", "menu_down", "menu_confirm"),
            "press",
        )
    )
    expected["steer_aim"] = "point"
    rows = scheme["actions"]
    if len(rows) != len(expected) or {a["id"]: a["kind"] for a in rows} != expected:
        return "actions"
    for row in rows:
        for binding in row["bindings"]:
            gain = binding.get("relative_vh_per_unit")
            if row["kind"] == "point" and binding["device"] != "xbox":
                if gain is None or not math.isfinite(gain) or gain <= 0:
                    return "motion"
            elif row["kind"] != "point" and (gain is not None or "stick" in binding):
                return "digital"
    return None


def test_action_contract():
    scheme = load("controls")
    assert action_error(scheme) is None
    for change in ("duplicate", "missing", "unknown", "kind", "misbound"):
        edited = deepcopy(scheme)
        rows = edited["actions"]
        if change == "duplicate":
            rows.append(rows[0])
        elif change == "missing":
            rows.pop()
        elif change == "unknown":
            rows[0]["id"] = "unknown"
        elif change == "kind":
            rows[0]["kind"] = "press"
        else:
            next(a for a in rows if a["id"] == "steer_aim")["bindings"] = rows[0][
                "bindings"
            ]
        assert action_error(edited)


@pytest.mark.parametrize("gain", [0, -1, -1e-50, math.nan, math.inf, -math.inf])
def test_motion_gain_must_be_positive_finite(gain):
    scheme = load("controls")
    next(a for a in scheme["actions"] if a["id"] == "steer_aim")["bindings"][0][
        "relative_vh_per_unit"
    ] = gain
    assert action_error(scheme) == "motion"


@pytest.mark.parametrize(
    "binding",
    [
        {},
        {"key": "KeyW"},
        {"device": "mouse"},
        {"device": "mouse", "button": "left", "relative_vh_per_unit": 1},
        {"device": "keyboard", "key": "KeyW", "relative_vh_per_unit": 1},
        {"device": "mouse", "key": "KeyW", "relative_vh_per_unit": 1},
        {"device": "mouse", "relative_vh_per_unit": "fast"},
    ],
)
def test_binding_payload_shapes(binding):
    scheme = load("controls")
    next(a for a in scheme["actions"] if a["id"] == "steer_aim")["bindings"] = [binding]
    assert errors(scheme, "ControlScheme")


@pytest.mark.parametrize(
    "binding",
    [
        {"device": "mouse", "button": "left"},
        {"device": "mouse", "relative_vh_per_unit": 1 / 720},
        {"device": "keyboard", "key": "KeyW"},
    ],
)
def test_binding_payload_admission(binding):
    scheme = load("controls")
    scheme["actions"][0]["bindings"] = [binding]
    assert errors(scheme, "ControlScheme") == []
