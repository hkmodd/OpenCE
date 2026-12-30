#!/usr/bin/env python3
"""Judges what a headset makes of maps' weapons and vehicles, from a game's logs (debug.vr_survey; port/linux/game/vr_survey.c).

    HALO_VR=1 HALO_VR_SIMULATE=1 HALO_NETWORK_TEST="local:custom_maps\\coldsnap" HALO_VR_SURVEY=all \\
    HALO_VR_SIMULATE_INPUT="1-999999:right.grip 1-999999:left.grip 1-999999:left.aim=20,5,0 1-999999:right.aim=-15,0,0" halo > coldsnap.txt
    python tools/vr_survey.py coldsnap.txt another.txt...      # what is wrong, by weapon and seat, and the counts
    python tools/vr_survey.py --all coldsnap.txt               # every one, as it was found

A campaign's map is given as "local:<map>:coop". The two hands point apart, so that a shot of one along the other's
barrel shows. Each weapon and seat is one of: right, everything where the model has it; a fallback, which its model says
less of (no marker at its muzzle, no hand on it, a vehicle's controls not known) but which is held, shot and driven all
the same; or wrong, past the bounds below.
"""
import argparse
import collections
import math
import re
import sys
from pathlib import Path

# (metres, degrees) the game's own weapons: a palm within 0.06 of the weapon, a muzzle within 0.09 of its surface. (A map's koto
# is played with the hands 0.18 over its strings.)
PALM = 0.2
MUZZLE = 0.15
SHOT_AWAY = 0.05
SHOT_OFF = 1.0
EYES_FROM_HEAD = 0.5
EYES_SHUT = 5  # of the 9 rays ahead

NUMBER = r"(-?[\d.]+|-?nan\S*)"
WEAPON = re.compile(r"vr survey: weapon (?P<name>.*) label (?P<label>.*) flags (?P<flags>\w+) held (?P<held>\d)")
PLACES = re.compile(r"vr survey: (?P<hand>main|other) hand rest \d by (?P<by>\d) muzzle .* marker (?P<marker>\d) mesh (?P<mesh>\d) "
                    rf"palm-off {NUMBER} other-off {NUMBER} muzzle-off {NUMBER} muzzle-ahead {NUMBER} front {NUMBER}")
SHOT = re.compile(rf"vr survey: (?P<hand>main|other) hand trigger (?P<trigger>\d) flags (?P<flags>\w+) shoots (?P<shoots>\d) "
                  rf"from-muzzle {NUMBER} from-marker-way {NUMBER} from-barrel {NUMBER}")
VEHICLE = re.compile(r"vr survey: vehicle (?P<name>.*) seats (?P<seats>\d+)")
SEAT = re.compile(rf"vr survey: seat (?P<seat>\d+) (?P<label>.*) type (?P<type>-?\d+) flags (?P<flags>\w+) seen (?P<seen>\d) "
                  rf"eye (?P<eye>\d) .* head-off {NUMBER} shut (?P<shut>\d) wheel (?P<wheel>\d) sticks (?P<sticks>\d) "
                  rf"turret (?P<turret>\d) held (?P<held>\d) gun (?P<gun>\d)")
UNTAKEN = re.compile(r"vr survey: seat (?P<seat>\d+) (?P<why>refused|not taken|outside the level)")
BY = {0: "not learnt", 1: "its marker", 2: "its surface", 3: "the hand"}
DRIVER, GUNNER = 1 << 2, 1 << 3



def judge_weapon(places, shots):
    """(verdict, reasons) of one weapon, from its lines"""
    wrong, less = [], []
    main = places.get("main")
    if main is None:
        return "wrong", ["not in the hand"]
    by = int(main["by"])
    palm, _, muzzle, ahead, _ = main["numbers"]
    if by == 0:
        wrong.append("not learnt" + ("" if main["marker"] == "1" else ": no marker"))
    elif by > 1:
        less.append(f"its barrel by {BY[by]}")
    if by and main["mesh"] == "1":
        if not palm <= PALM:
            wrong.append(f"the hand {palm:.2f} m from it")
        if not muzzle <= MUZZLE:
            wrong.append(f"its muzzle {muzzle:.2f} m from it")
        if not ahead > -0.05:
            wrong.append(f"its muzzle {-ahead:.2f} m behind the hand")
    elif by:
        less.append("nothing of it drawn")
    for shot in shots:
        away, _, barrel = shot["numbers"]
        if shot["shoots"] == "1" and not (away <= SHOT_AWAY and barrel <= SHOT_OFF):
            wrong.append(f"the {shot['hand']} hand's trigger {shot['trigger']} shoots {away:.2f} m from its muzzle, {barrel:.0f} degrees off")
    return ("wrong", wrong) if wrong else ("fallback", less) if less else ("right", [])


def judge_seat(seat):
    wrong, less = [], []
    flags = int(seat["flags"], 16)
    if seat["seen"] != "1" or seat["eye"] != "1":
        wrong.append("not seen from it")
    if not 0 <= seat["numbers"][0] <= EYES_FROM_HEAD:
        wrong.append(f"the eyes {seat['numbers'][0]:.1f} m from the head")
    kind = int(seat["type"])
    # (a hull closed for a shot is often open to the eyes, its faces seen from behind not drawn: a picture tells)
    if int(seat["shut"]) >= EYES_SHUT:
        less.append(f"its own body before the eyes, {seat['shut']} of 9")
    if flags & DRIVER and kind in (1, 4) and seat["wheel"] == seat["sticks"] == "0":
        less.append("driven by the thumbstick")
    if flags & GUNNER and not flags & DRIVER and seat["turret"] == "0":
        less.append("its gun held where the game's gunner has it")
    return ("wrong", wrong) if wrong else ("fallback", less) if less else ("right", [])


def survey(lines):
    """the weapons and the seats of one log: (what, name, verdict, reasons)"""
    found, vehicle, name, places, shots = [], None, None, {}, []

    def close():
        if name is not None:
            found.append(("weapon", name, *judge_weapon(places, shots)))

    for line in lines:
        if "vr survey: " not in line:
            continue
        if match := WEAPON.search(line):
            close()
            name, places, shots = match["name"], {}, []
        elif match := PLACES.search(line):
            places[match["hand"]] = {**match.groupdict(), "numbers": [float(value) for value in match.groups()[-5:]]}
        elif match := SHOT.search(line):
            shots.append({**match.groupdict(), "numbers": [float(value) for value in match.groups()[-3:]]})
        elif match := VEHICLE.search(line):
            close()
            name, vehicle = None, match["name"]
        elif match := SEAT.search(line):
            seat = match.groupdict()
            seat["numbers"] = [float(match.group(match.re.groupindex["eye"] + 1))]
            found.append(("seat", f"{vehicle} ({seat['label']})", *judge_seat(seat)))
        elif match := UNTAKEN.search(line):
            found.append(("seat", f"{vehicle} (seat {match['seat']})", "unmeasured" if "outside" in match["why"] else "refused", [match["why"]]))
    close()
    return found


def main(arguments):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("logs", nargs="+", type=Path)
    parser.add_argument("--all", action="store_true", help="the right ones too")
    options = parser.parse_args(arguments)
    total = collections.Counter()
    seen = collections.defaultdict(list)
    for log in options.logs:
        counts = collections.Counter()
        for what, name, verdict, reasons in survey(log.read_text(encoding="utf-8", errors="replace").splitlines()):
            counts[what, verdict] += 1
            seen[what, name, verdict, "; ".join(reasons)].append(log.stem)
        total += counts
        print(f"{log.stem}: " + "; ".join(f"{what}s " + ", ".join(
            f"{counts[what, verdict]} {verdict}" for verdict in ("right", "fallback", "wrong", "refused", "unmeasured") if counts[what, verdict])
            for what in ("weapon", "seat")))
    for (what, name, verdict, reasons), logs in sorted(seen.items(), key=lambda item: (item[0][0], item[0][2], item[0][1])):
        if options.all or verdict == "wrong":
            print(f"{verdict}: {what} {name} [{len(logs)}, {logs[0]}] {reasons}")
    print("all: " + "; ".join(f"{total[key]} {key[0]}s {key[1]}" for key in sorted(total, reverse=True)))
    return 1 if any(verdict == "wrong" for _, verdict in total) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
