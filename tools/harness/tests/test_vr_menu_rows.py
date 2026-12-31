"""VR SETUP's pages: every row a page at a time, few enough to read, and those another choice makes idle hidden."""
import itertools
import json
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import port_settings  # noqa: E402
from harness import CHECK_FAILED, build, function, mutated, read, run, structure  # noqa: E402

PAGES = {name: spec for name, spec in port_settings.SCREENS.items() if name.startswith('vr_setup/')}
# (the row, and what must be chosen on its page for it to do anything)
FOLLOWS = {
    'vr.snap_turn': {'vr.turning': ['snap']},
    'vr.smooth_turn_speed': {'vr.turning': ['smooth']},
    'vr.still_change': {'vr.still_edges': ['0.5', '0.75', '1']},
    'vr.hook_steer': {'vr.hook': ['true']},
    'vr.grip_toggle': {'vr.hands': ['physical']},
    'vr.reload_gesture': {'vr.hands': ['physical']},
    'vr.reload_steps': {'vr.hands': ['physical'], 'vr.reload_gesture': ['true']},
    'vr.empty_reload': {'vr.reload_gesture': ['true']},
    'vr.helmet': {'vr.gestures': ['true']},
    'vr.hud_spread': {'vr.hud': ['helmet']},
}
LEADERS = {leader for follows in FOLLOWS.values() for leader in follows}


def key(setting):
    return setting.split('.', 1)[1]


def generated(fault=None):
    source = read('port/linux/game/menu_functions.c')
    rules = re.search(r'static struct\n\{\n\tchar const \*row, \*spinner.*?\n\};\n', source, re.S).group(0)
    names = ['spinner_item', 'descendant', 'named', 'focus_row', 'sibling_index', 'shadow_setting_choice']
    step = re.search(r'#define VR_ROW_STEP \d+\n', source).group(0)
    code = step + '\n'.join(function(source, name) for name in names) + '\n' + rules + function(source, 'vr_rows_show')
    if fault:
        code = mutated(code, *fault)
    pages, choices = [], []
    for place, (name, spec) in enumerate(PAGES.items()):
        rows = spec['rows']
        pages.append('{ %s, %d, { %s } }' % (json.dumps(name), len(rows), ', '.join(
            '{ "op_%s", "%s_spinner", %d, { %s } }' % (key(row[1]), key(row[1]), len(row[2]),
                                                       ', '.join(json.dumps(value) for _, value in row[2]))
            for row in rows)))
        # (-1: a value of config.toml that the row does not offer)
        for chosen in itertools.product(*[range(-1, len(row[2])) if row[1] in LEADERS else (0,) for row in rows]):
            value = {row[1]: row[2][index][1] if index >= 0 else None for row, index in zip(rows, chosen)}
            visible = [all(value[leader] is None or value[leader] in values
                           for leader, values in FOLLOWS.get(row[1], {}).items()) for row in rows]
            choices.append('{ %d, { %s }, { %s } }' % (place, ', '.join(map(str, chosen)),
                                                       ', '.join(str(int(shown)) for shown in visible)))
    spacing = {spec['spacing'] for spec in PAGES.values()}
    assert len(spacing) == 1
    data = '#define SPACING %d\nstatic const struct page pages[] = {\n%s\n};\nstatic const struct choice choices[] = {\n%s\n};\n' % (
        spacing.pop(), ',\n'.join(pages), ',\n'.join(choices))
    return (('under_test_types.inc', structure(source, 'pc_menu_setting')), ('under_test.inc', code), ('pages.inc', data))


def test_rows():
    status, output = run(build('vr_menu_rows', generated()), 'all')
    assert status == 0, output


@pytest.mark.parametrize('fault', [
    ('"op_hook_steer", "hook_spinner", "true", TRUE', '"op_hook_steer", "hook_spinner", "true", FALSE'),
    ('{ "op_reload_steps", "hands_spinner", "physical", TRUE },', ''),
    ('"still_edges_spinner", "0", FALSE', '"still_edges_spinner", "0", TRUE'),
    ('row->visible = TRUE;', ''),
    ('top += VR_ROW_STEP;', 'top += VR_ROW_STEP - 1;'),
    ('else if (list->focused_child == row && above)', 'else if (FALSE)'),
    ('if (choice && ', 'if ('),
])
def test_negative_control(fault):
    status, output = run(build('vr_menu_rows', generated(fault)), 'all')
    assert status not in (0,), output
    if fault[0] != 'if (choice && ':
        assert status == CHECK_FAILED, output


def test_a_page_with_rows_that_follow_asks_for_them():
    for name, spec in PAGES.items():
        follows = [row[1] for row in spec['rows'] if row[1] in FOLLOWS]
        assert ('port vr rows' in spec.get('inputs', ())) == bool(follows), name
        for row in follows:
            place = [other[1] for other in spec['rows']]
            assert all(place.index(leader) < place.index(row) for leader in FOLLOWS[row]), (name, row)


def test_pages():
    first = port_settings.SCREENS['vr_setup']
    assert [category[1] for category in first['categories']] == list(PAGES)
    titles = set()
    settings = []
    for (label, folder, *_), spec in zip(first['categories'], PAGES.values()):
        assert len(spec['rows']) <= 9, folder
        # the page is named as the row that opens it
        assert port_settings.TITLES[spec['header'][1]] + ':' == label
        titles.add(label)
        settings += [row[1] for row in spec['rows']]
        labels = [row[0] for row in spec['rows']]
        assert len(set(labels)) == len(labels)
        last = 73 + len(spec['rows']) * spec['spacing']
        assert last <= spec.get('help_top', 350), (folder, 'its last row is on the help')
    assert len(titles) == len(PAGES)
    assert len(set(settings)) == len(settings)
    # no label of a row is a page's name too
    assert not titles & {row[0] for spec in PAGES.values() for row in spec['rows']}


def test_words_fit():
    """the help's two lines and the values, in the font the menus draw them with"""
    image_font = pytest.importorskip('PIL.ImageFont')
    font = image_font.truetype(str(Path(port_settings.__file__).parents[1] / 'port/assets/fonts/Overpass-750.ttf'), 1000)

    def width(text):
        # (measured on the screens drawn: 18.8 units to the em)
        return font.getlength(text) * 0.0188

    first = port_settings.SCREENS['vr_setup']
    helps = [(row[0], row[3]) for spec in [first, *PAGES.values()] for row in spec['rows']]
    helps += [(category[0], category[2]) for category in first['categories']]
    for label, text in helps:
        lines = text.split('\n')
        assert len(lines) <= 2 and max(map(width, lines)) <= 470, (label, text)
    for spec in PAGES.values():
        for label, _, values, *_ in spec['rows']:
            assert width(label) < 250 and max(width(shown) for shown, _ in values) <= 147, label


def test_every_setting_has_its_row():
    """each vr. setting of config.toml is on a page, but those no person chooses there"""
    defined = set(re.findall(r'\{ "(vr\.[a-z_]+)", _config', read('port/linux/src/port_config.c')))
    shown = {row[1] for spec in PAGES.values() for row in spec['rows']}
    assert defined - shown == {'vr.bindings', 'vr.image_rows', 'vr.vibration_pitch', 'vr.visibility_mask', 'vr.weapon_trim'}
    assert shown - defined == {'network.vr_rules'}
