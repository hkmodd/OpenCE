#!/usr/bin/env python3
"""Reads a VR session's trace (debug.vr_trace; port/linux/src/vr_trace.c has the format).

    python tools/vr_trace.py vr_trace-....bin                  # the log's lines with their times
    python tools/vr_trace.py vr_trace-....bin --find "let fall" --around 0.4   # and the hands around each
"""
import argparse
import math
import struct
import sys
from typing import NamedTuple

POSE = struct.Struct('<7h')
HAND = struct.Struct('<BB7hBBBBbb')
FRAME = struct.Struct('<7h' + 'BB7hBBBBbb' * 2)


class Hand(NamedTuple):
    tracked: bool
    guessed: bool
    buttons: int
    position: tuple
    orientation: tuple
    trigger: float
    squeeze: float
    index: float
    thumb: float
    stick: tuple


class Frame(NamedTuple):
    time: float
    head: tuple
    head_orientation: tuple
    hands: tuple


class Line(NamedTuple):
    time: float
    text: str


def pose(values):
    return tuple(value / 1000 for value in values[:3]), tuple(value / 32767 for value in values[3:7])


def read(data):
    """The records in order; one cut short at the end (a crash) is left out."""
    if data[:4] != b'HVT1':
        raise ValueError('not a VR trace')
    at = 4
    while at + 5 <= len(data):
        kind, time = data[at:at + 1], struct.unpack_from('<I', data, at + 1)[0] / 10000
        at += 5
        if kind == b'F':
            if at + FRAME.size > len(data):
                return
            hands = []
            for start in (at + POSE.size, at + POSE.size + HAND.size):
                values = HAND.unpack_from(data, start)
                hands.append(Hand(bool(values[0] & 1), bool(values[0] & 2), values[1], *pose(values[2:9]),
                                  *(value / 255 for value in values[9:13]), (values[13] / 127, values[14] / 127)))
            yield Frame(time, *pose(POSE.unpack_from(data, at)), tuple(hands))
            at += FRAME.size
        elif kind == b'L':
            if at + 2 > len(data):
                return
            length = struct.unpack_from('<H', data, at)[0]
            if at + 2 + length > len(data):
                return
            yield Line(time, data[at + 2:at + 2 + length].decode('utf-8', 'replace'))
            at += 2 + length
        else:
            raise ValueError(f'a record of no kind at byte {at - 5}')


def speeds(frames, hand):
    """Each frame's speed of the hand from the one before (metres a second)."""
    result = [0.0]
    for before, now in zip(frames, frames[1:]):
        seconds = now.time - before.time
        result.append(math.dist(now.hands[hand].position, before.hands[hand].position) / seconds if seconds > 0 else 0.0)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('trace')
    parser.add_argument('--find', help='only the lines with this in them')
    parser.add_argument('--around', type=float, default=0.0, help='the frames this many seconds before and after each')
    options = parser.parse_args()
    with open(options.trace, 'rb') as file:
        records = list(read(file.read()))
    frames = [record for record in records if isinstance(record, Frame)]
    for line in (record for record in records if isinstance(record, Line)):
        if options.find and options.find not in line.text:
            continue
        print(f'{line.time:10.3f}  {line.text}')
        near = [frame for frame in frames if abs(frame.time - line.time) <= options.around] if options.around else []
        fast = [speeds(near, hand) for hand in (0, 1)]
        for index, frame in enumerate(near):
            print(f'{frame.time - line.time:+10.3f}  head {frame.head[1]:5.2f}' + ''.join(
                f'  | {name} {hand.position[0]:5.2f} {hand.position[1]:5.2f} {hand.position[2]:5.2f} '
                f'{fast[side][index]:5.2f} m/s grip {hand.squeeze:.2f} trigger {hand.trigger:.2f}'
                f'{" guessed" if hand.guessed else ""}'
                for side, (name, hand) in enumerate(zip(('left', 'right'), frame.hands))))
    if frames:
        print(f'{len(frames)} frames in {frames[-1].time - frames[0].time:.1f} s', file=sys.stderr)


if __name__ == '__main__':
    main()
