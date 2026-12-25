"""Xbox shape, calibration and complete authored layouts."""

import math
from copy import deepcopy

import pytest
from test_spec import errors, load

STRAFES = ("strafe_left", "strafe_right", "strafe_up", "strafe_down")
HOLDS = ("thrust", "reverse", "roll_left", "roll_right", "fire", *STRAFES)
PRESSES = ("next_target", "jump", "pause", "menu_up", "menu_down", "menu_confirm")


def xbox_scheme(payload):
    scheme = load("controls")
    row = next(
        a
        for a in scheme["actions"]
        if a["id"] == ("steer_aim" if "stick" in payload else "thrust")
    )
    row["bindings"] = [{"device": "xbox", **payload}]
    return scheme


def xbox_error(scheme):
    if not 0 <= scheme["strafe_dead_zone"] < 1:
        return "strafe_dead_zone"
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
        {"left_stick": "middle"},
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
        {"left_stick": "down"},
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


def binding_error(row, binding):
    if binding["device"] == "xbox" and (row["id"] in STRAFES) != (
        "left_stick" in binding
    ):
        return "left stick action"
    gain = binding.get("relative_vh_per_unit")
    if row["kind"] == "point":
        pad = binding["device"] == "xbox"
        if pad != ("stick" in binding) or (
            not pad and (gain is None or not math.isfinite(gain) or gain <= 0)
        ):
            return "motion"
    elif gain is not None or "stick" in binding:
        return "digital"
    if "trigger" in binding and row["id"] not in ("thrust", "reverse"):
        return "trigger action"
    return None


def layout_error(scheme):
    expected = dict.fromkeys(HOLDS, "hold") | dict.fromkeys(PRESSES, "press")
    expected["steer_aim"] = "point"
    rows = scheme["actions"]
    if len(rows) != len(expected) or {a["id"]: a["kind"] for a in rows} != expected:
        return "actions"
    seen = set()
    for row in rows:
        context = row["id"].startswith("menu_")
        groups = set()
        for binding in row["bindings"]:
            pad = binding["device"] == "xbox"
            groups.add(pad)
            if problem := binding_error(row, binding):
                return problem
            source = (
                context,
                binding["device"],
                binding.get("key")
                or binding.get("pad_button")
                or binding.get("button")
                or binding.get("left_stick")
                or ("trigger", binding.get("trigger", {}).get("axis", "motion")),
            )
            if source in seen:
                return "duplicate binding"
            seen.add(source)
            if row["id"] == "pause":
                menu_source = (True, *source[1:])
                if menu_source in seen:
                    return "duplicate binding"
                seen.add(menu_source)
        if True not in groups or (not context and False not in groups):
            return "incomplete layout"
    return xbox_error(scheme)


def test_default_xbox_layout():
    actions = {a["id"]: a for a in load("controls")["actions"]}
    xbox = {
        name: [b for b in a["bindings"] if b["device"] == "xbox"]
        for name, a in actions.items()
    }
    buttons = {
        "fire": ["left_stick_click", "right_stick_click"],
        "roll_left": ["left_bumper"],
        "roll_right": ["right_bumper"],
        "next_target": ["dpad_right"],
        "jump": ["dpad_up"],
        "pause": ["menu"],
        "menu_up": ["dpad_up"],
        "menu_down": ["dpad_down"],
        "menu_confirm": ["face_a"],
    }
    assert all(xbox.values()), "missing Xbox bindings"
    assert set(xbox) == set(buttons) | {"steer_aim", "thrust", "reverse", *STRAFES}
    for name, expected in buttons.items():
        assert [b["pad_button"] for b in xbox[name]] == expected
        assert actions[name]["kind"] == ("hold" if name in HOLDS else "press")
    assert xbox["steer_aim"] == [
        {
            "device": "xbox",
            "stick": {"axes": "right", "dead_zone": 0.15, "full_at": 0.75},
        }
    ]
    for name, axis in (("thrust", "right"), ("reverse", "left")):
        assert xbox[name] == [
            {"device": "xbox", "trigger": {"axis": axis, "threshold": 0.05}}
        ]
        assert actions[name]["kind"] == "hold"
    desktop = {
        name: [b for b in a["bindings"] if b["device"] != "xbox"]
        for name, a in actions.items()
    }
    for name, key in zip(
        (
            "thrust",
            "reverse",
            "roll_left",
            "roll_right",
            "next_target",
            "jump",
            "pause",
        ),
        ("KeyW", "KeyS", "KeyQ", "KeyE", "Tab", "KeyJ", "Escape"),
        strict=True,
    ):
        assert desktop[name] == [{"device": "keyboard", "key": key}]
    assert desktop["fire"] == [{"device": "mouse", "button": "left"}]
    assert desktop["steer_aim"] == [
        {"device": "mouse", "relative_vh_per_unit": 1 / 720}
    ]
    assert not any(desktop[name] for name in PRESSES[3:])


def test_action_contract_mutations():
    scheme = load("controls")
    assert layout_error(scheme) is None
    for change in (
        "duplicate",
        "missing",
        "unknown",
        "kind",
        "misbound",
        "duplicate binding",
    ):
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
        elif change == "duplicate binding":
            rows[1]["bindings"][0] = rows[0]["bindings"][0]
        else:
            next(a for a in rows if a["id"] == "steer_aim")["bindings"] = rows[0][
                "bindings"
            ]
        assert layout_error(edited)


@pytest.mark.parametrize("pad", [True, False])
def test_last_group_binding_is_required(pad):
    edited = load("controls")
    row = next(a for a in edited["actions"] if a["id"] == "thrust")
    row["bindings"] = [b for b in row["bindings"] if (b["device"] == "xbox") != pad]
    assert layout_error(edited) == "incomplete layout"


def test_pause_source_is_reserved_in_both_contexts():
    scheme = load("controls")
    confirm = next(a for a in scheme["actions"] if a["id"] == "menu_confirm")
    confirm["bindings"][0]["pad_button"] = "menu"
    assert layout_error(scheme) == "duplicate binding"
