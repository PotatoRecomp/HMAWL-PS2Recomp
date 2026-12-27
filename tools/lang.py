"""The game's text in another language.

    disc_extract <disc> DATA0000.AFS out/lang/DATA0000.AFS      (and DATA0000.DAT), once
    python tools/lang.py show takakura [FROM [COUNT]]           what is left to translate in one file
    python tools/lang.py pack                                   lang/id/*.txt -> src/game/lang_id.h, with its checks

lang/id/NAME.txt has a line for each message: its number in NAME.mes, a space, the text. A message is cut where the game
waits, clears the box or changes a face; the pieces are kept apart by | and there have to be as many as in the original.
In a piece:  / new line (others are made here, 42 letters a line and 3 lines a page)   [ ] coloured   < ] the other colour
             $1 $2 .. $9 $a .. a name or number the game fills in   = as in a message before   \\ a slash
FROM-TO == keeps messages as they are on the disc.
"""
import functools, re, struct, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DISC, TEXT, OUT = ROOT / 'out/lang', ROOT / 'lang/id', ROOT / 'src/game/lang_id.h'
WIDTH, LINES = 42, 3

# length of each control code, as the game's own parser has it (0x3EBBB0)
LENGTH = dict(zip(b'\x01\x02\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x20\x21\x22\x23\x24\x25\x26\x27\x28\x29\x2a\x2b\x2c\x2d'
                  b'\x30\x31\x32\x33\x34\x35\x36\x37\x38\x39\x40\x41\x50\x51\x52\x53\x54',
                  [1, 1, 1, 1, 1, 1, 1, 1, 5, 1, 2, 1, 2, 2, 1, 1, 1, 3, 3, 3, 3, 2, 3, 2, 3, 1,
                   1, 1, 3, 3, 3, 2, 2, 5, 2, 1, 2, 3, 4, 4, 5, 1, 1]))
GLYPHS = {i: c for i, c in enumerate('0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz')}
GLYPHS |= {0x3E: '-', 0x3F: '*', 0x40: '~', 0x41: '?', 0x42: '!', 0x43: ',', 0x44: '.', 0x45: "'", 0x46: '"', 0x47: '%',
           0x48: '&', 0x49: '\\', 0x4C: '(', 0x4D: ')', 0x4E: ':', 0x50: '△', 0x51: '□', 0x52: '○', 0x53: '×', 0x5A: '♪',
           0x5B: '★', 0x5C: '♥', 0x61: '…'}
CODE = {c: i for i, c in GLYPHS.items()}

# the game's order (0x5445B0): the files that talk takes turns in, then those always in memory
FILES = ('badog bahn boy carter daryl david ebony flat flora garfun ghali godey gurat gustafa hugh kate kesaran kris lumina '
         'mash moi mukumuku muumuu nami nina pasaran rock romana rou san sebastian sepilia son suary tay takakura tsurutan '
         'vesta sepilia_wife muumuu_wife nami_wife gustafa_husband rock_husband mash_husband console other son_appeal '
         'son_talk son_baby son_diary son_npccom son_other lumina_wife event debug dt_diary trc system minigame tv tv_vd0 '
         'tv_vd1 tv_vd2 tv_vd3 tv_vd4 itemdoc itemdoc01 itemdoc02 itemdoc03 line people string structure phrase item '
         'farmcrop').split()
LISTS = {'string', 'structure', 'phrase', 'item', 'farmcrop', 'people'}  # labels: their lines stay as they are
ROWS = LISTS | {'system', 'console', 'trc', 'line', 'minigame'}  # shown with their lines, which often are a list
NAMES = '123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ'
NAME = re.compile(r'\$([0-9a-zA-Z])')


@functools.cache
def messages(name):
    """[tokens] of a file; a token is ('c', glyph) or ('x', code and its parameters)"""
    d = (DISC / 'DATA0000.DAT').read_bytes()
    names = [d[16 + 32 * i:44 + 32 * i].split(b'\0')[0].decode() for i in range(struct.unpack_from('<I', d)[0])]
    with open(DISC / 'DATA0000.AFS', 'rb') as f:
        f.seek(8 + 8 * names.index(name + '.mes'))
        at, size = struct.unpack('<II', f.read(8))
        f.seek(at)
        b = f.read(size)
    assert b[:4] == b'\xb0\xb0\xc3\xcd'
    out = []
    for i in struct.unpack_from('<%dI' % struct.unpack_from('<I', b, 4)[0], b, 8):
        tokens = []
        while b[i]:
            if b[i] & 0xF0 == 0x80:
                tokens.append(('c', (b[i] & 15) << 8 | b[i + 1]))
                i += 2
            else:
                n = LENGTH[b[i]]
                tokens.append(('x', b[i:i + n]))
                i += n
        out.append(tokens)
    return out


def split(tokens):
    """-> [(what is before it, its text)], what is last, the names in it. Text as in the files; codes as bytes."""
    names, parts, codes, text = [], [], [], ''
    for kind, v in tokens:
        if kind == 'x' and v[0] >= 0x30:
            if text.strip('\n'):
                parts.append((codes, text))
                codes, text = [], ''
            elif text:
                codes.append(b'\x01' * len(text))
                text = ''
            codes.append(v)
        elif kind == 'c':
            text += GLYPHS.get(v, '{%03x}' % v)
        elif v[0] in (1, 2, 0x13, 0x14, 0x17):
            text += {1: '\n', 2: ' ', 0x13: '[', 0x14: '<', 0x17: ']'}[v[0]]
        else:
            if v not in names:
                names.append(v)
            text += '$' + NAMES[names.index(v)]
    if text.strip('\n'):
        parts.append((codes, text))
        codes = []
    elif text:
        codes.append(b'\x01' * len(text))
    return parts, codes, names


def english(tokens):
    text = ''.join(t for _, t in split(tokens)[0])
    return bool(re.search('[A-Za-z]{2}|\\bI\\b', NAME.sub('', text))) and not re.search(r'\{(?!05|04|06)', text) \
        and len(re.findall(r'\{', text)) < 4


def is_choice(codes):
    return any(c[0] == 0x41 for c in codes)


def shown(name, codes, text):
    """a piece as the files have it: line breaks that only wrap are spaces"""
    core = text.strip('\n')
    if name in ROWS or is_choice(codes) or core.count('\n') > 3 and max(map(len, core.split('\n'))) < 34:
        return core.replace('\n', '/')
    return re.sub(r' *\n', ' ', core)


@functools.cache
def translated(name):
    out = {}
    path = TEXT / (name + '.txt')
    for line in path.read_text('utf-8').splitlines() if path.exists() else ():
        if line.strip() and not line.startswith('#'):
            n, _, text = line.partition(' ')
            first, _, last = n.partition('-')
            for i in range(int(first), int(last or first) + 1):
                assert i not in out, f'{name} {i} twice'
                out[i] = text
    return out


def order():
    """labels first, so that the names in them are known"""
    return ['item', 'structure', 'string', 'farmcrop', 'phrase', 'line', 'system', 'console', 'trc', 'minigame',
            'itemdoc', 'itemdoc01', 'itemdoc02', 'itemdoc03', 'takakura', 'other'] + [
        f for f in FILES if f not in LISTS and f not in ('line', 'system', 'console', 'trc', 'minigame', 'takakura', 'other',
                                                         'boy', 'debug', 'people') and not f.startswith('itemdoc')]


def walk():
    """every English message in order, with the pieces known from one before it as ="""
    memory, whole = {}, {}
    for name in order():
        given = translated(name)
        for k, tokens in enumerate(messages(name)):
            if not english(tokens):
                continue
            parts, tail, names = split(tokens)
            source = [(is_choice(c), shown(name, c, t)) for c, t in parts]
            key = (name in LISTS and name, tuple(source), tuple(names))
            want = []
            for s in source:
                plain = not re.search('[A-Za-z]{2}|\\bI\\b', NAME.sub('', s[1]))
                want.append('=' if plain or ((name in LISTS and name,) + s) in memory else s[1])
            got = given.get(k)
            pieces = None
            if got is None and key in whole:
                pieces = whole[key]
            elif got is not None or all(w == '=' for w in want):
                raw = got.split('|') if got not in (None, '==') else [got or '='] * len(parts)
                if len(raw) != len(parts):
                    yield name, k, parts, tail, names, want, f'{len(raw)} pieces, not {len(parts)}'
                    continue
                pieces = []
                for s, r in zip(source, raw):
                    m = memory.get((name in LISTS and name,) + s)
                    plain = not re.search('[A-Za-z]{2}|\\bI\\b', NAME.sub('', s[1]))
                    if r.strip() == '=' and m is None and not plain:
                        break
                    pieces.append(s[1] if r == '==' or r.strip() == '=' and m is None else m if r.strip() == '='
                                  else r.rstrip(' '))
                if len(pieces) != len(parts):
                    yield name, k, parts, tail, names, want, got and f'piece {len(pieces) + 1} is = but not known yet'
                    continue
            if pieces is not None:
                whole.setdefault(key, pieces)
                for s, p in zip(source, pieces):
                    memory.setdefault((name in LISTS and name,) + s, p)
            else:
                for s in source:  # shown once; the next message with it takes it from here
                    memory.setdefault((name in LISTS and name,) + s, None)
            yield name, k, parts, tail, names, want, pieces


def label(name, code):
    """what a name stands for, and how wide it is on screen"""
    kind, at = code[0], int.from_bytes(code[1:], 'big')
    def look(file, i):
        m = messages(file)
        if i >= len(m):
            return '', 8
        text = ''.join(t for _, t in split(m[i])[0])
        return text, len(translated(file).get(i, text).replace('==', text).replace('$1', 'x' * 8))
    if kind == 0x25 and at < 0x8000:
        return look('item', at)
    if kind == 0x2B and at < 0x80:
        return look('structure', at)
    if kind == 0x20:
        return look('people', at) if at else ('player', 8)
    if kind == 0x2A:
        return 'number', code[2] or 5
    return {0x21: 'animal', 0x22: 'child', 0x23: 'dog', 0x24: 'farm', 0x2D: 'dear'}.get(kind, '%02x' % kind), \
        {0x25: 14, 0x29: 12, 0x18: 0, 0x19: 0, 0x16: 0}.get(kind, 8)


def show(name, start=0, count=10**9):
    for file, k, parts, tail, names, want, pieces in walk():
        if file != name or k < start or isinstance(pieces, list) or all(w == '=' for w in want):
            continue
        if count == 0:
            break
        count -= 1
        line = ''
        for i, ((codes, _), w) in enumerate(zip(parts, want)):
            page = any(c[0] in (0x30, 0x31) for c in codes)
            line += ('' if not i else '|?' if is_choice(codes) else '|' if page else '¦') + w
        used = [f'${NAMES[i]}={label(name, c)[0]}' for i, c in enumerate(names) if f'${NAMES[i]}' in line]
        print(k, line + ('   {' + ' '.join(used) + '}' if used else ''))


def wrap(name, parts, tail, names, pieces, complain):
    """-> bytes of the blob: letters as ASCII, \\n, and \\x0e n followed by n bytes of the game's codes"""
    flows = name not in LISTS
    original = [c for codes, t in parts for c in codes + [t]] + tail
    waits = any(c[0] == 0x30 for c in original if isinstance(c, bytes))
    clears = any(c[0] == 0x31 for c in original if isinstance(c, bytes))
    out, column, lines, waited = [], 0, 1, False
    # lines from one wait to the next: as many as the box has, or as many as the original gets away with
    most, n = LINES, 1
    for c in original:
        if c in (b'\x30', b'\x31'):
            n = 0
        elif isinstance(c, str) and not c.strip('\n'):
            n += len(c)
        elif isinstance(c, str):
            n = max(n, 1) + c.count('\n')
        elif c[0] == 1:
            n += len(c)
        most = max(most, n)

    def newline(page=True):
        nonlocal column, lines, waited
        if waited:
            lines = 0
        elif flows and page and waits and lines >= most:
            out.append(b'\x30\x31' if clears else b'\x30')
            lines = 0
        out.append('\n')
        column, lines, waited = 0, lines + 1, False

    def put_codes(codes):
        nonlocal column, lines, waited
        for c in codes:
            if c[0] == 1:
                for _ in c:
                    newline(False)
                continue
            out.append(c)
            waited |= c[0] in (0x30, 0x31)

    for i, ((codes, given), piece) in enumerate(zip(parts, pieces)):
        put_codes(codes)
        choice = is_choice(codes)
        after = parts[i + 1][0] if i + 1 < len(parts) else tail
        body = given.strip('\n')
        for _ in range(len(given) - len(given.lstrip('\n'))):
            newline()
        if flows and body.startswith(' ') and not piece.startswith(' '):
            piece = ' ' * (len(body) - len(body.lstrip(' '))) + piece
        if flows and body.endswith(' ') and column + len(piece) < WIDTH:
            piece += ' '
        hard = piece.split('/')
        if choice and len(hard) != body.count('\n') + 1:
            complain(f'{len(hard)} choices, not {body.count(chr(10)) + 1}')
        for j, text in enumerate(hard):
            if j:
                newline(not choice)
            gap = ''
            for w in re.split('( +)', text):
                if not w.strip(' '):
                    gap += w
                    continue
                size = sum(label(name, names[NAMES.index(m[1])])[1] if m[1] else 0 if m[0] in '[]<' else 1
                           for m in re.finditer(r'\$(.)|\{\w+\}|.', w))
                if size > WIDTH:
                    complain(f'word of {size} letters')
                if flows and column and column + len(gap) + size > WIDTH:
                    newline(not choice)
                elif gap:
                    out.append(gap)
                    column += len(gap)
                gap = ''
                for m in re.finditer(r'\$(.)|\{(\w+)\}|.', w):
                    if m[1]:
                        out.append(names[NAMES.index(m[1])])
                    elif m[2]:
                        out.append(bytes([0x80 | int(m[2], 16) >> 8, int(m[2], 16) & 255]))
                    elif m[0] in '[<]':
                        out.append({'[': b'\x13', '<': b'\x14', ']': b'\x17'}[m[0]])
                    elif m[0] in CODE:
                        out.append(m[0] if m[0].isascii() else bytes([0x80, CODE[m[0]]]))
                    else:
                        complain(f'no letter {m[0]!r}')
                column += size
                if waited:
                    lines, waited = 1, False
            if gap:
                out.append(gap)
                column += len(gap)
        if not flows and max(map(len, hard)) > max(max(len(x) for x in body.split('\n')) + 8, 17 if name != 'string' else 0):
            complain(f'label {piece!r} is much longer than {body!r}')
        if flows and not choice and not waits and lines > max(most, 1):
            complain(f'{lines} lines and no wait')
        for _ in range(len(given) - len(given.rstrip('\n'))):
            newline(not after or after[0][0] not in (0x30, 0x31, 0x40, 0x41))
    put_codes(tail)
    blob, run = b'', b''
    for x in out + ['']:
        if isinstance(x, bytes):
            run += x
        else:
            while run:
                blob += bytes([14, len(run[:200])]) + run[:200]
                run = run[200:]
            blob += x.encode('ascii')
    return blob


def pack():
    problems, blob, at, table, words, left, done = [], bytearray(b'\0'), {}, {}, 0, 0, 0
    for name, k, parts, tail, names, want, pieces in walk():
        if not isinstance(pieces, list) or None in pieces:
            if isinstance(pieces, str) or isinstance(pieces, list) or translated(name).get(k):
                problems.append(f'{name} {k}: {pieces}')
            left += 1
            continue
        say = lambda what: problems.append(f'{name} {k}: {what}')
        text = '|'.join(pieces)
        given = '|'.join(t for _, t in parts)
        if sorted(set(NAME.findall(given))) != sorted(set(NAME.findall(text))):
            say('not the same names')
            continue
        if text.count('[') + text.count('<') != text.count(']') and given.count('[') + given.count('<') == given.count(']'):
            say('colour not closed')
        b = wrap(name, parts, tail, names, pieces, say)
        if (name, k) == ('string', 392) and len(b) > 14:
            say('longer than its 32 bytes')
        if b not in at:
            at[b] = len(blob)
            blob += b + b'\0'
        table.setdefault(FILES.index(name), {})[k] = (at[b], len(b))
        done += 1
        words += len(text.split())
    assert len(blob) < 1 << 24
    for p in problems:
        print(p)
    print(f'{done} messages, {words} words, {len(blob)} bytes; {left} messages left in English; {len(problems)} problems')
    lines = ['// Made by tools/lang.py from lang/id; do not edit.', '#pragma once', '#include <cstdint>', '']
    files, rows = [], []
    for f, m in sorted(table.items()):
        files.append((f, len(rows), max(m) + 1))
        rows += [m.get(k, (0, 0))[0] for k in range(max(m) + 1)]
    lines.append('struct LangFile { uint8_t file; uint32_t first, count; };')
    lines.append('constexpr LangFile kLangFiles[] = {%s};' % ', '.join('{%d, %d, %d}' % f for f in files))
    lines.append('constexpr uint32_t kLangAt[] = { // in kLangText; 0 is not translated')
    lines += ['    ' + ' '.join('%d,' % r for r in rows[i:i + 20]) for i in range(0, len(rows), 20)] + ['};']
    # ends of messages are found by walking them, so a \\0 among a code's parameters does no harm
    lines.append('constexpr char kLangText[] =')
    for i in range(0, len(blob), 100):
        s = ''.join(chr(c) if 32 <= c < 127 and chr(c) not in '"\\?' else '\\%03o' % c for c in blob[i:i + 100])
        lines.append('    "%s"' % s)
    lines[-1] += ';'
    OUT.write_text('\n'.join(lines) + '\n', 'ascii', newline='\n')
    return problems


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    if sys.argv[1:2] == ['show']:
        show(sys.argv[2], *map(int, sys.argv[3:]))
    elif sys.argv[1:] == ['pack']:
        sys.exit(bool(pack()))
    else:
        print(__doc__)
