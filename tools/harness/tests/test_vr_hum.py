"""What a weapon does between its shots, felt in a headset's hand (port/linux/game/vr_hum.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, mutated, read, run  # noqa: E402


def generated(fault=None):
    code = '\n'.join(read(f'port/linux/game/{name}').replace('\r\n', '\n') for name in ('vr_hum.h', 'vr_hum.c'))
    if fault:
        code = mutated(code, *fault)
    return (('states.inc', enum_with(read('source/items/weapons.h'), '_trigger_charged') +
             enum_with(read('source/items/weapon_datum_flags.h'), '_weapon_overheated_bit')),
            ('under_test.inc', re.sub(r'^#include ".*"$', '', code, flags=re.M)))


@pytest.mark.parametrize('case', ['charge', 'heat'])
def test_case(case):
    status, output = run(build('vr_hum', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('1.0f - trigger->state_timer /', 'trigger->state_timer /'), 'charge'),
    (('deep ? VR_HUM_CHARGE_TO : VR_HUM_HELD_LIGHT', 'VR_HUM_CHARGE_TO'), 'charge'),
    (('&& trigger_definition->charging_time > 0.0f', ''), 'charge'),
    (('if (definition->weapon.triggers.count < 1)\n\t\treturn;', ''), 'charge'),
    (('VR_HUM_VENT * heat *', 'VR_HUM_VENT *'), 'heat'),
    (('game_time_get() & 1 ? VR_HUM_VENT_LOW : 1.0f', '1.0f'), 'heat'),
    (('if (heat > VR_HUM_HOT_FROM)', 'if (heat > 0.0f)'), 'heat'),
])
def test_negative_control(fault, case):
    status, output = run(build('vr_hum', generated(fault)), case)
    assert status == CHECK_FAILED, output
