"""tools/patches.py _link_action_enter without game files: the names agree with the runtime's table, and the classes are
found by name in made-up code; a class that can't be read is left out, never guessed.

Usage: test_link_actions.py
"""
import contextlib
import io
import os
import re
import struct
import zlib
from types import SimpleNamespace

import game_sites as gs
import patches
from test_game_sites import BASE, NOP, RET, add_lo12, adrp, bl

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
ENTER, DATA = 0x100, 0x2000
STP = 0xa9be7bfd               # stp x29, x30, [sp, #-0x20]!
STR, STR_POST = 0xf9000268, 0xf8020668  # str x8, [x19] / str x8, [x19], #0x20


def made_up(actions):
    """A module with the shared enter at ENTER and, for each {name: (store, calls the shared enter)}, its table entry,
    maker, constructor, vtable and enter"""
    img, relocs, fdes = bytearray(0x4000), [], []
    struct.pack_into('<1024I', img, 0, *[NOP] * 1024)

    def fn(at, words):
        struct.pack_into(f'<{len(words)}I', img, at, *words)
        fdes.append((BASE + at, BASE + at + 4 * len(words)))

    fn(ENTER, [STP, RET])
    vtables = {}
    for i, (name, (store, shared)) in enumerate(actions.items()):
        make, ctor, enter = 0x200 + 0x100 * i, 0x240 + 0x100 * i, 0x280 + 0x100 * i
        entry, vt = DATA + 0x10 * i, DATA + 0x400 + 0x100 * i
        fn(make, [bl(make, ctor), RET])
        fn(ctor, [adrp(8, BASE + ctor, BASE + vt), add_lo12(8, 8, BASE + vt), store, RET])
        fn(enter, [bl(enter, ENTER) if shared else NOP, RET])
        struct.pack_into('<I', img, entry, zlib.crc32(name.encode()))
        relocs += [(entry + 8, 1027, 0, make), (vt + 8 * patches.ACTION_ENTER_SLOT, 1027, 0, enter)]
        vtables[name] = BASE + vt
    nso = SimpleNamespace(image=bytes(img), relocs=relocs, data=(DATA, 0x1000))
    return SimpleNamespace(base=BASE, nso=nso, fdes=fdes,
                           in_text=lambda a: BASE <= a < BASE + 0x1000 and a % 4 == 0), vtables


def main():
    table = open(os.path.join(ROOT, 'runtime', 'dualsense', 'link_actions_table.h'), encoding='utf-8').read()
    listed = re.findall(r'^X\((\w+), 0x([0-9a-f]{8})u\)$', table, re.M)
    assert [n for n, _ in listed] == list(patches.LINK_ACTIONS), 'the same names in the same order'
    assert all(zlib.crc32(n.encode()) == int(c, 16) for n, c in listed), 'every CRC is its name\'s'

    # by pattern only: a KNOWN address would patch code that changed
    assert 'link_action_enter' in gs.OPTIONAL and all('link_action_enter' not in k for k in gs.KNOWN.values())

    g, vt = made_up({'PlayerJump': (STR, True), 'PlayerDamage': (STR_POST, True),
                     'PlayerIce': (STR, False),    # (starts without the shared function)
                     'PlayerLand': (NOP, True)})   # (its constructor stores no vtable)
    found = patches.link_action_vtables(g, BASE + ENTER)
    assert found == {n: vt[n] for n in ('PlayerJump', 'PlayerDamage')}, found
    err = io.StringIO()
    with contextlib.redirect_stderr(err):
        code = patches.PATCHES['link_action_enter'](g, BASE + ENTER)
    assert f'case {vt["PlayerJump"]:#x}ull: k = {zlib.crc32(b"PlayerJump"):#x}u;' in code and code.count('case ') == 2
    assert 'PlayerIce' in err.getvalue() and 'PlayerLand' in err.getvalue() and 'PlayerJump,' not in err.getvalue()
    # the replaced instruction, whole
    assert 'ea = c->sp - 0x20; ST64(ea, c->x[29]); ST64(ea + 8, c->x[30]); c->sp = ea;' in code
    try:
        patches.PATCHES['link_action_enter'](g, BASE + ENTER + 4)
    except AssertionError:
        pass
    else:
        raise SystemExit('FAIL: another instruction accepted')
    print(f'ok: {len(listed)} actions')


if __name__ == '__main__':
    main()
