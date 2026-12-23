"""Typed flight actions, steering and physical binding admission."""

import math
from copy import deepcopy

import pytest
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


def test_space_is_reserved_and_left_click_fires():
    actions = load("controls")["actions"]
    for action in actions:
        for binding in action["bindings"]:
            assert binding.get("key") != "Space"
    fire = next(a for a in actions if a["id"] == "fire")
    assert {"device": "mouse", "button": "left"} in fire["bindings"]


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
    expected = dict.fromkeys(
        ("thrust", "reverse", "roll_left", "roll_right", "fire"), "hold"
    )
    expected.update(dict.fromkeys(("next_target", "jump", "pause"), "press"))
    expected["steer_aim"] = "point"
    rows = scheme["actions"]
    if len(rows) != len(expected) or {a["id"]: a["kind"] for a in rows} != expected:
        return "actions"
    for row in rows:
        for binding in row["bindings"]:
            gain = binding.get("relative_vh_per_unit")
            if row["kind"] == "point":
                if gain is None or not math.isfinite(gain) or gain <= 0:
                    return "motion"
            elif gain is not None:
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
            rows[-1]["bindings"] = rows[0]["bindings"]
        assert action_error(edited)


@pytest.mark.parametrize("gain", [0, -1, -1e-50, math.nan, math.inf, -math.inf])
def test_motion_gain_must_be_positive_finite(gain):
    scheme = load("controls")
    scheme["actions"][-1]["bindings"][0]["relative_vh_per_unit"] = gain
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
    scheme["actions"][-1]["bindings"] = [binding]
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


def xbox_scheme(payload):
    scheme = load("controls")
    row = scheme["actions"][-1 if "stick" in payload else 0]
    row["bindings"] = [{"device": "xbox", **payload}]
    return scheme


def xbox_error(scheme):
    for row in scheme["actions"]:
        for binding in row["bindings"]:
            if "stick" in binding:
                d, b = (binding["stick"][k] for k in ("dead_zone", "full_at"))
                if not (math.isfinite(d) and math.isfinite(b) and 0 <= d < b < 1):
                    return "stick"
            if "trigger" in binding:
                t = binding["trigger"]["threshold"]
                if not math.isfinite(t) or not 0 <= t < 1:
                    return "trigger"
    return None


@pytest.mark.parametrize(
    "dead, full, valid",
    [
        (0.15, 0.75, True),
        (0, 0.6, True),
        (-0.1, 0.75, False),
        (0.75, 0.75, False),
        (0.8, 0.75, False),
        (0.15, 1, False),
        (math.nan, 0.75, False),
        (0.15, math.inf, False),
        (math.inf, 0.75, False),
        (0.15, math.nan, False),
    ],
)
def test_xbox_stick_calibration(dead, full, valid):
    stick = {"axes": "right", "dead_zone": dead, "full_at": full}
    scheme = xbox_scheme({"stick": stick})
    assert (xbox_error(scheme) is None) == valid
    if valid:
        assert errors(scheme, "ControlScheme") == []


@pytest.mark.parametrize("threshold", [0, 0.05, -0.01, 1, math.nan, math.inf])
def test_xbox_trigger_calibration(threshold):
    scheme = xbox_scheme({"trigger": {"axis": "left", "threshold": threshold}})
    valid = threshold in (0, 0.05)
    assert (xbox_error(scheme) is None) == valid
    if valid:
        assert errors(scheme, "ControlScheme") == []


@pytest.mark.parametrize(
    "payload",
    [
        {},
        {"pad_button": "unknown"},
        {"key": "KeyW"},
        {"button": "left"},
        {"relative_vh_per_unit": 1},
        {"stick": {}},
        {"trigger": {}},
        {"stick": {"axes": "left", "dead_zone": 0.15, "full_at": 0.75}},
        {"trigger": {"axis": "middle", "threshold": 0.05}},
        {"trigger": {"axis": "left", "threshold": "slow"}},
    ],
)
def test_xbox_payload_rejection(payload):
    assert errors(xbox_scheme(payload), "ControlScheme")


def test_xbox_payload_exclusivity():
    payloads = [
        {"pad_button": "right_bumper"},
        {"stick": {"axes": "right", "dead_zone": 0.15, "full_at": 0.75}},
        {"trigger": {"axis": "right", "threshold": 0.05}},
    ]
    for payload in payloads:
        for device in ("keyboard", "mouse", "xbox"):
            scheme = load("controls")
            scheme["actions"][0]["bindings"] = [{"device": device, **payload}]
            assert bool(errors(scheme, "ControlScheme")) == (device != "xbox")
        others = [p for p in payloads if p != payload]
        others += [{"key": "KeyW"}, {"button": "left"}, {"relative_vh_per_unit": 1}]
        for other in others:
            assert errors(xbox_scheme(payload | other), "ControlScheme")
