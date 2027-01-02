"""The grappling hook in a VR server's game: its wire, the bites the host takes and those it gives back, how far and
fast it lets the player go, what it brings them, and who sees it (port/linux/game/network_vr_hook.c)."""
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, inline, mutated, read, run, structure  # noqa: E402


def generated(fault=None):
    header = read('port/linux/game/network_vr_hook.h')
    distributed_header = read('port/linux/game/network_distributed.h')
    distributed = read('port/linux/game/network_distributed.c')
    math = read('source/math/real_math.h')
    pose = read('port/linux/game/network_vr.h')
    enums = '\n'.join([enum_with(read('source/game/game.h'), '_game_connection_local = 0'),
                       enum_with(distributed_header, '_distributed_message_vr_hook_up'),
                       enum_with(distributed_header, '_distributed_to_host,'),
                       enum_with(read('source/networking/network_game_manager.h'), '_network_game_port_vr_hook_bit'),
                       enum_with(read('source/physics/collisions.h'), '_collision_test_front_facing_surfaces_bit = 0'),
                       enum_with(pose, '_network_vr_pose_left_hand_bit'),
                       structure(read('port/linux/game/network_vr_hands.h'), 'network_vr_fingers'), structure(pose, 'network_vr_pose')]) + '\n'
    source = read('port/linux/game/network_vr_hook.c')
    code = '\n'.join(re.findall(r'^#define NETWORK_VR_HOOK_\w+ .*$', header, re.M) +
                     re.findall(r'^#define VR_ROPE_\w+ .*$', read('port/linux/include/vr_rope.h'), re.M) +
                     [enum_with(header, '_network_vr_hook_none'), enum_with(header, '_network_vr_hook_nothing'),
                      structure(header, 'network_vr_hook'),
                      structure(distributed_header, 'distributed_vector'),
                      structure(distributed_header, 'distributed_message_header'),
                      function(distributed, 'distributed_vector_pack'),
                      function(distributed, 'distributed_vector_unpack'),
                      function(distributed, 'distributed_unit_vector_unpack'),
                      function(distributed, 'distributed_point_valid'),
                      inline(math, 'subtract_vectors3d'), inline(math, 'dot_product3d'),
                      inline(math, 'vector_from_points3d'), inline(math, 'magnitude_squared3d'),
                      inline(math, 'distance_squared3d'),
                      'boolean network_vr_hook_place(struct network_vr_hook const *hook, real_point3d *place);',
                      source[source.index('/* ---------- constants */'):],
                      function(distributed, 'distributed_restore_checkpoint')])
    if fault:
        code = mutated(code, *fault)
    return (('enums.inc', enums), ('under_test.inc', code))


@pytest.mark.parametrize('case', ['wire', 'rules', 'bite', 'untrusted', 'bound', 'item', 'foe', 'land', 'send', 'down', 'checkpoint'])
def test_case(case):
    status, output = run(build('network_vr_hook', generated()), case)
    assert status == 0, output


@pytest.mark.parametrize('fault,case', [
    (('return "elsewhere by the same shot";', ';'), 'bite'),
    (('\tif (share > 0.0f && distance', '\tif (distance'), 'foe'),
    (('\t\t\tnetwork_vr_hook_foe(line, &chest);', '\t\t\t;'), 'foe'),
    (('\tnetwork_vr_hook_reset();\n\tvr_hook_checkpoint();', '\tvr_hook_checkpoint();'), 'checkpoint'),
    (('\tnetwork_vr_hook_reset();\n\tvr_hook_checkpoint();', '\tnetwork_vr_hook_reset();'), 'checkpoint'),
    (('\tvr_board_checkpoint();\n', ''), 'checkpoint'),
    (('\tvr_sword_checkpoint();\n', ''), 'checkpoint'),
    (('\t\tline->hook.claw = line->bite.claw;\n', ''), 'bite'),
    (('\t\tline->hook.normal = line->bite.normal;\n', ''), 'bite'),
    (('if (!(magnitude_squared3d(&to) <= NETWORK_VR_HOOK_LONGEST * NETWORK_VR_HOOK_LONGEST))', 'if (FALSE)'), 'item'),
    (('entry->bend_count = (byte)hook->bend_count;', ';'), 'wire'),
    (('entry->node_index = hook->node_index;', ';'), 'wire'),
    (('if (!vr_rules)\n\t\treturn FALSE;', ''), 'rules'),
    (('cooperative && !halo_server_mode()', 'cooperative'), 'rules'),
    (('cooperative && !halo_server_mode()', '!halo_server_mode()'), 'rules'),
    (('TEST_FLAG(game->cooperative_flags, _network_game_port_vr_rules_bit) &&', ''), 'rules'),
    (('!network_vr_hook_rules() || game_time > ', 'game_time > '), 'rules'),
    (('return "the hand holds a weapon";', ';'), 'bite'),
    (('return "out of its reach";', ';'), 'bite'),
    (('return "too soon";', ';'), 'bite'),
    (('return "out of sight";', ';'), 'bite'),
    (('return "not on it";', ';'), 'bite'),
    (('return "no such thing";', ';'), 'bite'),
    (('\t\t\t&over, &under, player->unit_index, &collision))\n\t\t{\n\t\t\treturn "nothing there";',
      '\t\t\t&over, &under, player->unit_index, &collision))\n\t\t{\n\t\t\t;'), 'bite'),
    (('*refused = line->tries >= NETWORK_VR_HOOK_TRIES;', ''), 'bite'),
    (('if (hook.state != _network_vr_hook_holds || line->bitten)\n\t\t\tnetwork_vr_hook_relay',
      '\t\t\tnetwork_vr_hook_relay'), 'bite'),
    (('!distributed_machine_has_player(machine_index, entry.player_index) ||', ''), 'untrusted'),
    (('count < 1 || count > 2 ||', ''), 'untrusted'),
    (('hook->kind < NUMBER_OF_NETWORK_VR_HOOK_KINDS &&', ''), 'untrusted'),
    (('hook->state < NUMBER_OF_NETWORK_VR_HOOK_STATES &&', ''), 'untrusted'),
    (('hook->bend_count <= NETWORK_VR_HOOK_BENDS &&', ''), 'untrusted'),
    (('distributed_point_valid(&hook->claw, bound);', 'TRUE;'), 'untrusted'),
    (('hook->node_index < (long)(object->object.node_matrices.size / (long)sizeof(real_matrix4x3)) ? object : NULL',
      'TRUE ? object : NULL'), 'untrusted'),
    (('game_time > game_time_get() + NETWORK_VR_HOOK_AHEAD', 'FALSE'), 'untrusted'),
    (('if (line->time != NONE && line->taken_time == game_time_get())\n\t\t\tcontinue;', ''), 'untrusted'),
    (('if (line->time != NONE && time <= line->time)', 'if (FALSE)'), 'untrusted'),
    (('age >= 0 &&\n\t\tage <= NETWORK_VR_HOOK_TICKS;', 'TRUE;'), 'bound'),
    (('&object->object.position) <=\n\t\t\tNETWORK_VR_HOOK_LONGEST * NETWORK_VR_HOOK_LONGEST))', '&object->object.position) <= 1.0e9f))'), 'bound'),
    (('if (object->object.position.z <= claw.z + NETWORK_VR_HOOK_OVER)\n', ''), 'bound'),
    (('line->hook.kind == _network_vr_hook_item)\n\t\t\tcontinue;', 'FALSE)\n\t\t\tcontinue;'), 'bound'),
    (('line->time != NONE && line->bitten && line->hook.state', 'line->time != NONE && line->hook.state'), 'bound'),
    (('if (normalize3d(&to) < NETWORK_VR_HOOK_ITEM_NEAR)', 'if (normalize3d(&to) < 0.0f)'), 'item'),
    (('if (!item || item->object.parent_object_index != NONE ||', 'if (!item ||'), 'item'),
    (('network_vr_hooks[player_index].soft--;', ';'), 'land'),
    (('network_vr_hooks[player_index].falls--;', ';'), 'land'),
    (('	network_vr_hooks[player_index].falls = 0;\n', ''), 'land'),
    (('physics->landing_velocity = most;', ';'), 'land'),
    (('network_vr_hook_words[hand]--;', 'continue;'), 'send'),
    (('time == network_vr_hook_sent_time ||', ''), 'send'),
    (('if (hook.state == _network_vr_hook_none)\n', ''), 'down'),
    (('if (count != 1 || !network_vr_hook_rules())', 'if (count != 1)'), 'down'),
    (('age <= NETWORK_VR_HOOK_TICKS ?', 'TRUE ?'), 'down'),
])
def test_negative_control(fault, case):
    status, output = run(build('network_vr_hook', generated(fault)), case)
    assert status == CHECK_FAILED, output


def constant(text, name):
    return float(re.search(r'#define %s \(?([\d.]+)f?' % name, text).group(1))


def test_the_hosts_bounds_are_the_hooks():
    """the host's reach, length and speed leave the hook its own, and no more than what its player flies while the claw
    does; and a word has room for the bends of the longest rope"""
    hook = read('port/linux/game/vr_hook.c')
    rope = read('port/linux/include/vr_rope.h')
    network = read('port/linux/game/network_vr_hook.h')
    metre = constant(rope, 'VR_ROPE_METRE')
    speed = constant(rope, 'VR_ROPE_FASTEST') * metre / 30.0
    reach, longest = constant(hook, 'VR_HOOK_REACH_WORLD'), constant(hook, 'VR_HOOK_LONGEST_WORLD')
    flight = speed * 30.0 * constant(hook, 'VR_HOOK_REACH') / constant(hook, 'VR_HOOK_CLAW')
    assert constant(hook, 'VR_HOOK_REACH') * metre <= reach and constant(hook, 'VR_HOOK_LONGEST') * metre <= longest
    assert reach + 0.99 * flight <= constant(network, 'NETWORK_VR_HOOK_REACH') <= reach + 1.01 * flight
    assert longest <= constant(network, 'NETWORK_VR_HOOK_LONGEST')
    bend = constant(read('port/linux/game/network_vr_hook.c'), 'NETWORK_VR_HOOK_BEND_SCALE')
    assert longest <= 32767 / bend
    assert speed + constant(rope, 'VR_ROPE_GRAVITY') <= constant(network, 'NETWORK_VR_HOOK_SPEED') <= 1.05 * speed
    assert constant(hook, 'VR_HOOK_SOFT_TICKS') == constant(network, 'NETWORK_VR_HOOK_SOFT_TICKS')
