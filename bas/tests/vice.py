#!/usr/bin/env python3
"""Check the tests of bas/tests in VICE, the emulator of the Commodore 64.

    bas/tests/vice.py [--roms DIR] [--fs] [--mark] [NAME...]

Each test, by default each marked "VICE: NOT CHECKED", is run in x64sc of
VICE, in warp mode and without a window (xvfb-run, if there is no display),
and what it prints on the screen of the C64 is compared with its .out. The
program is tokenized by petcat, with a line 0 that starts some machine code
after it: that sends what goes to the screen also to a buffer, and when the
program is done, sends the buffer to the printer, device 4, which VICE
writes to a file, and ends VICE. So the program is run as it is, with its
own line numbers, and nothing beyond line 0 is changed.

The output is compared as text: cursor right (as after a number, and for
TAB and SPC) is a space, and READY. at the end is left out. For a test with
.err, an error at the end is left out too, and shown, as stderr is not
compared with a C64. A test is left out if it cannot be run on a C64: one
with a screen to compare (.screen, .keys), with characters that are not
ASCII, with native files (.disk, an embedded directory), or with input
(.in), as the C64 shows what is typed.

--roms DIR  give VICE the ROMs of the C64 in DIR, such as src/runtime/rom,
            if VICE has none of its own (as in Debian)
--fs        give device 8 as a directory of VICE, not as a .d64 image; then
            no drive ROM is needed, but an image of a test (.opts) cannot
            be used
--mark      change "VICE: NOT CHECKED" to "VICE: SAME" in each test that is
            the same

This is a tool for Linux; it needs python3, and petcat, c1541 and x64sc of
VICE.
"""
import glob, os, re, shutil, subprocess, sys, tempfile


def wedge(base):
    """6502 code at 'base': 'init' sends what goes to the screen also to a
    buffer at $E000-$FFFF, under the KERNAL ROM, where programs seldom poke;
    when BASIC is back at READY, the buffer goes to the printer, device 4,
    and VICE ends (debug cartridge)."""
    code, labels, fix = [], {}, []
    def emit(*b): code.extend(b)
    def L(name): labels[name] = base + len(code)
    def ref(kind, name): fix.append((len(code), kind, name)); code.extend([0] * (2 if kind == 'w' else 1))
    L('init')
    emit(0xAD, 0x26, 0x03, 0x8D); ref('w', 'old')          # old = ($0326)
    emit(0xAD, 0x27, 0x03, 0x8D); ref('w', 'old1')
    emit(0xA9); ref('lo', 'out'); emit(0x8D, 0x26, 0x03)  # ($0326) = out
    emit(0xA9); ref('hi', 'out'); emit(0x8D, 0x27, 0x03)
    emit(0xA9); ref('lo', 'endh'); emit(0x8D, 0x02, 0x03) # ($0302) = endh
    emit(0xA9); ref('hi', 'endh'); emit(0x8D, 0x03, 0x03)
    emit(0xA9, 0x00, 0x85, 0xFB, 0xA9, 0xE0, 0x85, 0xFC)  # ($FB) = $E000
    emit(0x60)
    L('out')                                               # CHROUT
    emit(0x48, 0xA5, 0x9A, 0xC9, 0x03, 0xD0); ref('r', 'skip')   # to the screen?
    emit(0xA5, 0xFC, 0xF0); ref('r', 'skip')                      # buffer full?
    emit(0x68, 0x48, 0x8C); ref('w', 'savey')
    emit(0xA0, 0x00, 0x91, 0xFB, 0xE6, 0xFB, 0xD0, 0x02, 0xE6, 0xFC)
    emit(0xAC); ref('w', 'savey')
    L('skip')
    emit(0x68, 0x6C); ref('w', 'old')
    L('endh')                                              # back at READY
    emit(0xAD); ref('w', 'old'); emit(0x8D, 0x26, 0x03)
    emit(0xAD); ref('w', 'old1'); emit(0x8D, 0x27, 0x03)
    emit(0xA9, 0x7F, 0xA2, 0x04, 0xA0, 0xFF, 0x20, 0xBA, 0xFF)    # SETLFS 127,4,255
    emit(0xA9, 0x00, 0x20, 0xBD, 0xFF)                            # SETNAM ""
    emit(0x20, 0xC0, 0xFF)                                        # OPEN
    emit(0xA2, 0x7F, 0x20, 0xC9, 0xFF)                            # CHKOUT 127
    emit(0xA9, 0x00, 0x85, 0xFD, 0xA9, 0xE0, 0x85, 0xFE)          # ($FD) = $E000
    L('loop')
    emit(0xA5, 0xFD, 0xC5, 0xFB, 0xD0); ref('r', 'more')
    emit(0xA5, 0xFE, 0xC5, 0xFC, 0xF0); ref('r', 'done')
    L('more')
    emit(0x78, 0xA9, 0x35, 0x85, 0x01, 0xA0, 0x00, 0xB1, 0xFD)    # read under the KERNAL
    emit(0xA2, 0x37, 0x86, 0x01, 0x58)
    emit(0x20, 0xD2, 0xFF)                                        # CHROUT
    emit(0xE6, 0xFD, 0xD0, 0x02, 0xE6, 0xFE, 0x4C); ref('w', 'loop')
    L('done')
    emit(0x20, 0xCC, 0xFF, 0xA9, 0x7F, 0x20, 0xC3, 0xFF)          # CLRCHN, CLOSE 127
    emit(0xA9, 0x00, 0x8D, 0xFF, 0xD7)                            # end VICE
    L('hang')
    emit(0x4C); ref('w', 'hang')
    L('old'); emit(0); L('old1'); emit(0); L('savey'); emit(0)
    for pos, kind, name in fix:
        a = labels[name]
        if kind == 'w':
            code[pos], code[pos + 1] = a & 0xFF, a >> 8
        elif kind == 'lo':
            code[pos] = a & 0xFF
        elif kind == 'hi':
            code[pos] = a >> 8
        else:
            d = a - (base + pos + 1)
            assert -128 <= d < 128
            code[pos] = d & 0xFF
    return bytes(code), labels


def build_prg(bas_text, path):
    """The program with a line 0 that starts the wedge, which follows it"""
    lines = ['0 sys 00000'] + [l for l in bas_text.splitlines() if l.strip()]
    src = '\n'.join(lines).lower() + '\n'
    r = subprocess.run(['petcat', '-w2', '-o', path, '--'], input=src.encode('latin-1'),
                       capture_output=True)
    if r.returncode or not os.path.exists(path):
        raise RuntimeError('petcat: ' + r.stderr.decode(errors='replace'))
    prg = bytearray(open(path, 'rb').read())
    code, labels = wedge(0x0801 + len(prg) - 2)
    i = prg.find(b'00000')
    prg[i:i + 5] = b'%05d' % labels['init']
    open(path, 'wb').write(prg + code)


def run(bas, rom, work, keys=None, d64=None, fsdir=None, cycles=400000000):
    """What the program 'bas' prints on the screen in VICE, as bytes of
    PETSCII, or None and the log of VICE"""
    prg = os.path.join(work, 't.prg')
    build_prg(open(bas).read(), prg)
    printed = os.path.join(work, 'printed.bin')
    if os.path.exists(printed):
        os.remove(printed)
    args = ['x64sc', '-default']
    if rom:
        args += ['-kernal', rom + '/kernal.rom', '-basic', rom + '/basic.rom',
                 '-chargen', rom + '/chargen.rom']
    args += ['+sound', '-warp', '-debugcart',
            '-limitcycles', str(cycles), '-device4', '1', '-iecdevice4', '-pr4drv', 'raw',
            '-pr4output', 'text', '-pr4txtdev', '0', '-prtxtdev1', printed,
            '-autostartprgmode', '1']
    if os.environ.get('DISPLAY') is None:
        args = ['xvfb-run', '-a'] + args
    if d64:
        args += ['+drive8truedrive', '-virtualdev8', '-8', d64]
    if fsdir:
        args += ['-device8', '1', '-iecdevice8', '-fs8', fsdir]
    if keys:
        args += ['-keybuf', keys]
    args += ['-autostart', prg]
    log = subprocess.run(args, capture_output=True, cwd=work, timeout=600, stdin=subprocess.DEVNULL)
    if not os.path.exists(printed):
        return None, (log.stdout + log.stderr).decode(errors='replace')
    return open(printed, 'rb').read(), None



# Codes that change colours, reverse and the character set, which a compiled
# program does not show on stdout
HIDDEN = {0x05, 0x08, 0x09, 0x0E, 0x12, 0x1C, 0x1E, 0x1F, 0x81, 0x8E, 0x92,
          0x90, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0x9B, 0x9C, 0x9E, 0x9F}


def text(petscii):
    """The PETSCII printed on the screen as text, as stdout of a compiled
    program has it"""
    out = []
    for b in petscii.replace(b'\n', b''):
        if b in HIDDEN:
            continue
        if b == 13:
            out.append('\n')
        elif b == 0x1D:
            out.append(' ')
        elif 0x20 <= b <= 0x5B or b == 0x5D:
            out.append(chr(b))
        elif b in (0x5C, 0x5E, 0x5F):
            out.append({0x5C: '£', 0x5E: '↑', 0x5F: '←'}[b])
        else:
            out.append('{$%02X}' % b)
    t = ''.join(out)
    if t.endswith('\nREADY.\n'):
        t = t[:-len('\nREADY.\n')]
    return t


def why_not(name):
    """Why the test 'name' cannot be run on a C64, or None"""
    base = os.path.join(TESTS, name)
    for ext, why in (('.screen', 'a screen'), ('.keys', 'keys'), ('.in', 'input'),
                     ('.disk', 'native files')):
        if os.path.exists(base + ext):
            return why
    if not os.path.exists(base + '.out'):
        return 'no .out'
    if re.search(rb'[^\x00-\x7f]|[\\|~_`^]', open(base + '.bas', 'rb').read()):
        return 'characters a C64 does not have'
    if os.path.exists(base + '.opts'):
        opts = open(base + '.opts').read()
        if re.search(r'--disk=\d+:[^ ]*,embed', opts) and not re.search(r'\.d64', opts):
            return 'an embedded directory'
    return None


def image_of(name):
    """The .d64 image of device 8 of the test 'name', or None"""
    path = os.path.join(TESTS, name + '.opts')
    if os.path.exists(path):
        m = re.search(r'--disk=8:([^ ,]*\.d64)', open(path).read())
        if m:
            return os.path.join(TOP, m.group(1))
    return None


TESTS = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(os.path.dirname(TESTS))


def main(argv):
    rom, fs, mark, names = None, False, False, []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == '--roms':
            i += 1
            rom = os.path.abspath(argv[i])
        elif a == '--fs':
            fs = True
        elif a == '--mark':
            mark = True
        elif a.startswith('-'):
            sys.exit(__doc__)
        else:
            names.append(os.path.basename(a).removesuffix('.bas'))
        i += 1
    if not names:
        names = sorted(os.path.basename(p)[:-4] for p in glob.glob(os.path.join(TESTS, '*.bas'))
                       if 'VICE: NOT CHECKED' in open(p).read())
    same, differ, left = [], [], []
    for name in names:
        why = why_not(name)
        image = image_of(name)
        if not why and image and fs:
            why = 'an image, with --fs'
        if why:
            left.append((name, why))
            continue
        work = tempfile.mkdtemp(prefix='vice-')
        d64 = fsdir = None
        if fs:
            fsdir = os.path.join(work, 'fs')
            os.makedirs(fsdir)
        else:
            d64 = os.path.join(work, 'disk.d64')
            if image:
                shutil.copy(image, d64)
            else:
                subprocess.run(['c1541', '-format', 'test,00', 'd64', d64], capture_output=True)
        got, log = run(os.path.join(TESTS, name + '.bas'), rom, work, d64=d64, fsdir=fsdir)
        if got is None:
            differ.append(name)
            print('%s: DID NOT FINISH in VICE (in %s)' % (name, work))
            open(os.path.join(work, 'vice.log'), 'w').write(log)
            continue
        got = text(got)
        error = ''
        if os.path.exists(os.path.join(TESTS, name + '.err')):
            # A C64 begins an error on a new line, after the output
            m = re.search(r'\n(\?[^\n]*)$', got)
            if m:
                error = m.group(1)
                got = got[:m.start()]
        want = open(os.path.join(TESTS, name + '.out'), encoding='utf-8').read()
        if error:
            # Whether the output before an error ends a line is not known
            got, want = got.rstrip('\n'), want.rstrip('\n')
        if got == want:
            same.append(name)
            print('%s: same%s' % (name, ' (' + error.strip() + ')' if error else ''))
            shutil.rmtree(work)
        else:
            differ.append(name)
            open(os.path.join(work, 'vice.out'), 'w').write(got)
            diff = subprocess.run(['diff', os.path.join(TESTS, name + '.out'),
                                   os.path.join(work, 'vice.out')], capture_output=True, text=True)
            print('%s: DIFFERS (< .out, > VICE; in %s)\n%s' % (name, work, diff.stdout[:1500]))
    if mark:
        for name in same:
            path = os.path.join(TESTS, name + '.bas')
            s = open(path).read()
            open(path, 'w').write(s.replace('VICE: NOT CHECKED', 'VICE: SAME', 1))
    print('\nsame %d, differ %d, left out %d' % (len(same), len(differ), len(left)))
    for name, why in left:
        print('  left out %s: %s' % (name, why))


if __name__ == '__main__':
    main(sys.argv[1:])
