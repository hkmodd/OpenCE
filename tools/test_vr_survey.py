"""What tools/vr_survey.py makes of the lines a survey of a map logs (debug.vr_survey)."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import vr_survey  # noqa: E402

WEAPON = "halo: vr survey: weapon weapons\\c bow\\c bow label pp flags 800 held 1 two 1 nodes 38 magazine - reload 1 steps 0 zoom 0"
PLACES = ("halo: vr survey: {hand} hand rest 1 by {by} muzzle 0.1 -0.1 -0.8 along 0.000 0.000 -1.000 grip 0.1 -0.2 -0.4 other 1 0.0 0.0 -0.3 "
          "marker 1 mesh {mesh} palm-off {palm} other-off 0.02 muzzle-off {muzzle} muzzle-ahead {ahead} front 0.42")
SHOT = "halo: vr survey: {hand} hand trigger 0 flags 12000 shoots 1 from-muzzle {away} from-marker-way 0.0 from-barrel {off}"
VEHICLE = "halo: vr survey: vehicle vehicles\\a tank\\a tank seats 3"
SEAT = ("halo: vr survey: seat 0 W-driver type {type} flags {flags} seen {seen} eye {eye} 0.1 0.2 0.6 seat-marker 1 0.0 0.5 -0.1 head-off {head} "
        "shut {shut} wheel {wheel} sticks 0 turret {turret} held 0 gun 1 from-hand 2.0 from-aim 1.0 aim-from-hand 1.0")
GOOD = dict(hand="main", by=1, mesh=1, palm=0.02, muzzle=0.04, ahead=0.4)
SAT = dict(type=1, flags="14", seen=1, eye=1, head=0.02, shut=1, wheel=1, turret=0)


def weapon(away=0.0, off=0.0, **places):
    values = {**GOOD, **places}
    lines = [WEAPON, PLACES.format(**values), SHOT.format(hand="main", away=0.0, off=0.0), SHOT.format(hand="other", away=away, off=off)]
    return vr_survey.survey(lines)[0]


def seat(**values):
    return vr_survey.survey([VEHICLE, SEAT.format(**{**SAT, **values})])[0]


def test_right():
    assert weapon() == ("weapon", "weapons\\c bow\\c bow", "right", [])
    assert seat() == ("seat", "vehicles\\a tank\\a tank (W-driver)", "right", [])


@pytest.mark.parametrize("places", [dict(by=0), dict(palm=0.4), dict(muzzle=0.3), dict(ahead=-0.2), dict(away=0.3), dict(off=35.0),
                                    dict(palm="nan")])
def test_wrong_weapon(places):
    assert weapon(**places)[2] == "wrong"


def test_fallback():
    assert weapon(by=2)[2:] == ("fallback", ["its barrel by its surface"])
    assert weapon(by=3, mesh=0, palm=-1.0, muzzle=-1.0)[2] == "fallback"
    assert seat(wheel=0)[2:] == ("fallback", ["driven by the thumbstick"])
    # (a flier's driver has none to take, and a gun's handles are its gunner's)
    assert seat(wheel=0, type=3)[2] == "right"
    assert seat(shut=6)[2] == "fallback"
    assert seat(flags="8")[2] == "fallback"
    assert seat(flags="8", turret=1)[2] == "right"


@pytest.mark.parametrize("values", [dict(seen=0), dict(eye=0), dict(head=3.0)])
def test_wrong_seat(values):
    assert seat(**values)[2] == "wrong"


def test_not_in_the_hand():
    assert vr_survey.survey([WEAPON, "halo: vr survey: main hand none"])[0][2] == "wrong"


def test_counts(tmp_path, capsys):
    log = tmp_path / "map.txt"
    log.write_text("\n".join([WEAPON, PLACES.format(**GOOD), WEAPON, PLACES.format(**{**GOOD, "by": 0}), VEHICLE, SEAT.format(**SAT),
                              "halo: vr survey: seat 1 refused",
                              "halo: vr survey: seat 2 outside the level"]))
    assert vr_survey.main([str(log)]) == 1
    printed = capsys.readouterr().out
    assert "map: weapons 1 right, 1 wrong; seats 1 right, 1 refused, 1 unmeasured" in printed
    assert "wrong: weapon weapons\\c bow\\c bow [1, map] not learnt" in printed
