"""Tests for the packages of docs/modding-guide.md: good, wrong, hostile and damaged ones.

    python tests/mods/packages.py                 all of them, about 30 seconds
    python tests/mods/packages.py h_loop z_up     only these, with their log
    python tests/mods/packages.py --fuzz 60       a minute of random damage in models, textures, pictures, songs and zip files

It needs Python 3.10 and a finished build (zig build) with its gamedata; --fuzz also needs the sample packages in it. The packages are made in a temporary folder;
nothing is written into the game or to the player's notebooks. For each package it says what the client has to log.
"""
import glob, io, json, os, random, shutil, struct, subprocess, sys, tempfile, time, zipfile, zlib
from concurrent.futures import ThreadPoolExecutor

NATIVE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
exe = os.path.join(NATIVE, 'zig-out', 'bin', 'kit-mystery.exe' if os.name == 'nt' else 'kit-mystery'); src = os.path.join(NATIVE, 'zig-out', 'bin', 'mods')
if not os.path.exists(exe): sys.exit(exe + ' is missing. Run zig build first.')
if '--fuzz' in sys.argv and not all(os.path.exists(os.path.join(src, m, 'mod.xml')) for m in ('meme_plaza', 'detective_kit')): sys.exit('--fuzz needs the sample packages in ' + src + ', see README.md, Mods.')
env = dict(os.environ, WF_HEADLESS='1'); work = tempfile.mkdtemp(prefix='kit-mods-'); FUZZ = '--fuzz' in sys.argv

# ---- making the packages --------------------------------------------------------------------------------------------

out = os.path.join(work, 'packages'); os.makedirs(out)
def xml(id, body='', **a):
    at = dict(id=id, name=id.title(), version='1.0', api='1', author='Test', license='CC0'); at.update(a)
    return '<mod ' + ' '.join(f'{k}="{v}"' for k, v in at.items() if v is not None) + '>' + body + '</mod>'
def pack(name, files):
    for f, d in files.items():
        p = os.path.join(out, name, f); os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, 'wb').write(d.encode() if isinstance(d, str) else d)
ADD = 'addons/Scripts/Scripts_Attic.lua'
# --- good ones
pack('one', {'mod.xml': xml('one', '<description>First\n   package.</description><save flags="Flag_one_A, Flag_one_B" numbers="Number_one_N" items="Item_one_I"/><outfit actor="KitSchool" name="School again"/>'),
             ADD: 'one_ran = (one_ran or 0) + 1\nfunction Area.Desk_OnTap() Dialog("one") end\nprint("ADDON one", LuaVar.Flag_one_A, LuaVar.Number_one_N, LuaVar.Item_one_I)',
             'game/Dialogs/English/one.lua': 'Dialogs.one = "from one"',
             'ui/texts.xml': '<texts><name of="Desk">Old desk</name><replace><was>zebra</was><now>horse {1+1}</now></replace></texts>',
             'ui/theme.xml': '<theme><color name="gold" value="#80ff80"/></theme>', 'README.md': 'x', 'source/x.blend': b'\0\1', 'game/.DS_Store': 'x'})
pack('two', {'mod.xml': xml('two', '<needs mod="one" version="1.0"/>'), ADD: '\ufeffprint("ADDON two", one_ran)\nlocal was = Area.Desk_OnTap\nfunction Area.Desk_OnTap() was() Dialog("two") end',
             'game/Dialogs/English/one.lua': 'Dialogs.one = "from two"', 'ui/screens/map.xml': '<screen movie="Map*" on-back="back_to_area()"><text x="100" y="100" size="60">MAP OF TWO</text></screen>'})
# --- wrong ones: name -> what must be said
W = {}
def wrong(name, files, words): pack(name, files); W[name] = words
wrong('w_xml', {'mod.xml': '<mod id="w_xml" name="X" version="1" api="1">\n<area name="A"\n</mod>'}, 'mod.xml:')
wrong('w_none', {'mod.xml': ''}, 'mod.xml')
wrong('w_id', {'mod.xml': xml('Big')}, 'lower-case')
wrong('w_api', {'mod.xml': xml('w_api', api='7')}, 'newer version')
wrong('w_noapi', {'mod.xml': xml('w_noapi', api=None)}, 'api=')
wrong('w_elem', {'mod.xml': xml('w_elem', '<ares name="x"/>')}, 'no element <ares>')
wrong('w_attr', {'mod.xml': xml('w_attr', '<area name="x" titel="y"/>')}, 'no attribute titel')
CASE = '<case title="A case" area="Attic" proofs="1"><page text="End"/></case>'
wrong('c_title', {'mod.xml': xml('c_title', '<case area="Attic"/>')}, '<case> needs a title')
wrong('c_long', {'mod.xml': xml('c_long', '<case title="' + 'x' * 37 + '" area="Attic"/>')}, '36 characters')
wrong('c_area', {'mod.xml': xml('c_area', '<case title="X"/>')}, '<case> needs area')
wrong('c_where', {'mod.xml': xml('c_where', '<case title="X" area="../Attic"/>')}, '<case> needs area')
wrong('c_two', {'mod.xml': xml('c_two', CASE + CASE)}, 'only one <case>')
wrong('c_proofs', {'mod.xml': xml('c_proofs', '<case title="X" area="Attic" proofs="12"/>')}, 'proofs is a number')
wrong('c_page', {'mod.xml': xml('c_page', '<case title="X" area="Attic"><page picture="x.png"/></case>')}, '<page> needs text')
wrong('c_picture', {'mod.xml': xml('c_picture', '<case title="X" area="Attic" picture="x.png"/>')}, 'no picture ui/x.png')
wrong('c_picture2', {'mod.xml': xml('c_picture2', '<case title="X" area="Attic"><page picture="y.png" text="a b"/></case>')}, 'no picture ui/y.png')
wrong('c_none', {'mod.xml': xml('c_none'), 'case/Attic.lua': ''}, 'no <case>')
wrong('c_deep', {'mod.xml': xml('c_deep', CASE), 'case/more/Attic.lua': ''}, 'without further folders')
wrong('c_byte', {'mod.xml': xml('c_byte', CASE), 'case/Attic.lua': b'\x1bLuaQ\0\1\4\4\4\4\1'}, 'This one is compiled')
wrong('c_nowhere', {'mod.xml': xml('c_nowhere', '<case title="X" area="Nowhere"/>')}, 'has no game/areas/Nowhere')
wrong('c_file', {'mod.xml': xml('c_file', CASE), 'case/notes.txt': ''}, 'only for scripts')
wrong('w_area', {'mod.xml': xml('w_area', '<area name="W_Area_X"/>')}, 'has no game/areas/W_Area_X')
wrong('w_outfit', {'mod.xml': xml('w_outfit', '<outfit actor="W_Kit" name="W"/>')}, 'has no game/Actors')
wrong('w_map', {'mod.xml': xml('w_map', '<area name="Attic" map="m.png"/>')}, 'no picture ui/m.png')
wrong('w_lua', {'mod.xml': xml('w_lua'), ADD: 'x = = 1'}, 'addons/Scripts/Scripts_Attic.lua:1:')
wrong('w_byte', {'mod.xml': xml('w_byte'), 'game/Scripts/Balance.lua': b'\x1bLuaQ\0\1\4\4\4\4\1'}, 'compiled')
wrong('w_ui', {'mod.xml': xml('w_ui'), 'ui/screens/x.xml': '<screen><bux/></screen>'}, 'no element <bux>')
wrong('w_uilua', {'mod.xml': xml('w_uilua'), 'ui/widgets.xml': '<widgets><script>x = = 2</script></widgets>'}, 'widgets.xml:1')
wrong('w_uirun', {'mod.xml': xml('w_uirun'), 'ui/widgets.xml': '<widgets><script>error("boom")</script></widgets>'}, 'boom')
wrong('w_uiloop', {'mod.xml': xml('w_uiloop'), 'ui/widgets.xml': '<widgets><script>while true do end</script></widgets>'}, 'runs too long')
wrong('w_uibyte', {'mod.xml': xml('w_uibyte'), 'ui/widgets.xml': '<widgets><script>&#27;Lua</script></widgets>'}, 'compiled')
wrong('w_font', {'mod.xml': xml('w_font'), 'ui/f.ttf': 'x'}, 'only for .xml')
wrong('w_font2', {'mod.xml': xml('w_font2'), 'ui/theme.xml': '<theme><font name="body" file="../x.ttf"/></theme>'}, 'not <font>')
wrong('w_needs', {'mod.xml': xml('w_needs', '<needs mod="nobody"/>')}, 'which is not there')
wrong('w_core', {'mod.xml': xml('w_core'), 'game/Scripts/Commands.lua': 'error("no")'}, 'cannot start')
wrong('w_main', {'mod.xml': xml('w_main'), 'game/Scripts/main.lua': '-- nothing'}, 'cannot start')
wrong('w_addfile', {'mod.xml': xml('w_addfile'), 'addons/x.txt': ''}, 'only for scripts')
pack('ring_a', {'mod.xml': xml('ring_a', '<needs mod="ring_b"/>')}); pack('ring_b', {'mod.xml': xml('ring_b', '<needs mod="ring_a"/>')})
pack('foe', {'mod.xml': xml('foe', '<conflicts mod="one"/>')}); pack('old', {'mod.xml': xml('old', '<needs mod="one" version="1.10"/>')})
# --- mysteries: name -> what the script of the attic does in it
def case(name, code, more=(), head=CASE): pack(name, {'mod.xml': xml(name, head + f'<save flags="Flag_{name}_A" items="Item_{name}_I"/>'), 'case/Attic.lua': code, 'case/dialogs.lua': 'Dialogs = { End = "The end.", mine = "from ' + name + '" }', **dict(more)})
case('c_ok', 'print("CASE", LuaVar.Number_Mystery, LuaVar.Flag_c_ok_A, LuaVar.Item_c_ok_I, Area.KitBed_OnTap ~= nil)\nfunction Area.PostLoad() print("TEXTS", Dialogs.mine, Dialogs.Typewriter ~= nil) end\nfunction Area.only_here() end',
     {ADD: 'print("ADDON after", Area.only_here ~= nil)', 'case/inventory.lua': 'InventoryItemNames = { "c_ok_I" } InventoryItems = { c_ok_I_Type = "Fact", c_ok_I_Label = "L", c_ok_I_Description = "D", c_ok_I_Proof = true } print("LIST")'})
case('c_err', 'function Area.PostLoad() end\nlocal x = nil x.y = 1'); case('c_loop', 'while true do end'); case('c_file2', 'dofile("../../../mod.xml") dofile("case/Attic.lua") print("STILL HERE")')
case('c_vars', 'function Area.PostLoad() LuaVar.Number_Mystery = nil LocationSave("Attic", "Entry01") LuaVar.Number_Mystery = {} SlotSaveInsideFlash(LuaVar.SlotGame) end')
case('c_entry', '', head='<case title="X" area="Attic" entry="Nothing"/>')
# --- hostile scripts
def script(name, code): pack(name, {'mod.xml': xml(name), ADD: code})
script('h_loop', 'while true do end')
script('h_loop2', 'function Area.OnLoad() while true do end end')
script('h_loop3', 'function Area.OnLoad() while true do pcall(function() while true do end end) end end')
script('h_loop4', 'function Area.PostLoad() local t = setmetatable({}, {__index = function(t, k) return t[k + 1] end}) while true do pcall(function() return t[1] end) end end')
script('h_mem', 'function Area.OnLoad() local s = "x" while true do s = s .. s end end')
script('h_mem2', 'hoard = {} function Area.OnLoad() local i = 0 while true do i = i + 1 hoard[i] = {i} end end')
script('h_mem3', 'function Area.OnLoad() local s = string.rep("x", 2^30) print("REP", #s) end')
script('h_names', 'print("NAMES", io, os, debug, load, loadfile, coroutine, require, package, setfenv, collectgarbage)')
script('h_byte', 'local f, e = loadstring("\\27LuaQ") print("LOADED", f, e) print("TEXT", loadstring("return 6*7")())')
script('h_dump', 'local f, e = loadstring(string.dump(function() return 1 end)) print("LOADED", f, e)')
script('h_file', 'dofile("../../../../../../Windows/win.ini") dofile("C:/Windows/win.ini") dofile("Scripts/../../ui/patches.lua") print("STILL HERE")')
script('h_nil', 'function Area.PostLoad() LuaVar = nil Area = nil Actor = 3 Dialogs = "x" end')
script('h_err', 'function Area.PostLoad() local x = nil x.y = 1 end')
script('h_print', 'function Area.PostLoad() for i = 1, 3 do print(("%d"):format(i)) end ui = nil opt = nil hud = 1 toast = 2 end')
# --- people: clips with the same mesh share it, although each file rounds the points in its own way
def person(scale, points):
    """A .dss with one skin on two bones, see docs/model-format.md. points: x, y, z and how much of each hangs on the second bone"""
    fx = lambda *v: struct.pack('<%di' % len(v), *(round(x * 4096) for x in v)); u16 = lambda *v: struct.pack('<%dH' % len(v), *v); name = lambda s: bytes([len(s)]) + s.encode()
    bone = lambda i, s: u16(i) + b'\x11' + name(s) + u16(0, 0)
    held = [[(i, x, y, z, w if b else 1 - w) for i, (x, y, z, w) in enumerate(points)] for b in (0, 1)]; seen = set(); skin = b''
    for b, recs in enumerate(held):
        recs = [r for r in recs if r[4] > 0]; skin += bone(4 + b, 'Bone%d' % b) + u16(len(recs))
        for i, x, y, z, w in recs: skin += struct.pack('<i', ~i if i in seen else i) + fx(*(v * w / scale for v in (x, y, z, 1))); seen.add(i)
    tris = [(0, 1, 2), (0, 2, 3), (0, 3, 1), (1, 3, 2)]
    skin = b'\x74' + fx(0, 0, 0) + fx(scale, scale, scale) + b'\2' + skin + u16(len(points), 1) + u16(0, 0) + b'\1' + b'\0' + u16(len(tris)) + b''.join(u16(*t, 0, 0, 0) for t in tris)
    return u16(6) + u16(1) + b'\x11' + name('Root') + u16(1) + u16(2) + b'\x12' + name('Body') + u16(0, 0) + u16(3) + skin + u16(6) + b'\x91' + u16(0x83ff) + u16(0)
BODY = [(0, 0, 1.3, 1), (0.31, 0.02, 0.1, 0), (-0.17, 0.27, 0.7, 0.35), (-0.15, -0.26, 0.6, 0.6)]
pack('p_share', {'mod.xml': xml('p_share'), 'game/Actors/p_share_Clara.lua': 'Actor_Anim_Names = { "Stand", "Walk", "Wave" } Actor_Anim = { Stand_File = "a.dss", Walk_File = "b.dss", Wave_File = "c.dss" }',
     'game/actors/p_share_Clara/a.dss': person(0.2, BODY), 'game/actors/p_share_Clara/b.dss': person(0.37, BODY), 'game/actors/p_share_Clara/c.dss': person(0.2, BODY[:3] + [(-0.15, -0.26, 0.65, 0.6)])})
# --- songs: tone.ogg is a tone of two seconds; the other one has two notes, of an instrument of its own and of one of the game
TONE = open(os.path.join(NATIVE, 'tests', 'mods', 'tone.ogg'), 'rb').read()
def sealed(page, no):
    """A page with another number for its stream, and with the checksum that belongs to it"""
    page = page[:14] + struct.pack('<I', no) + page[18:22] + bytes(4) + page[26:]; crc = 0
    for b in page:
        crc ^= b << 24
        for _ in range(8): crc = (crc << 1 ^ (0x04c11db7 if crc & 0x80000000 else 0)) & 0xffffffff
    return page[:22] + struct.pack('<I', crc) + page[26:]
def ogg(*packets):
    out = b''
    for i, p in enumerate(packets):
        seg = bytes([255] * (len(p) // 255) + [len(p) % 255]); page = b'OggS\0' + bytes([2 if i == 0 else 4 if i == len(packets) - 1 else 0]) + struct.pack('<QIII', 0, 7, i, 0) + bytes([len(seg)]) + seg + p; out += sealed(page, 7)
    return out
def second(d): return b''.join(sealed(b'OggS' + p, 9) for p in d.split(b'OggS')[1:])
def bits(fields):
    v = n = 0
    for x, w in fields: v |= x << n; n += w
    return v.to_bytes((n + 7) // 8, 'little')
HEAD = b'\1vorbis' + struct.pack('<IBIiiiBB', 0, 1, 44100, 0, 0, 0, 0xb8, 1); NOTE = b'\3vorbis' + struct.pack('<II', 0, 0) + b'\1'
GREEDY = ogg(HEAD, NOTE, b'\5vorbis' + bits([(255, 8)] + [(0x564342, 24), (1, 16), (1 << 22, 24), (1, 1), (21, 5), (1 << 22, 23), (0, 4)] * 256), bytes(200)) # 256 tables with four million entries each, in 3 KB
def notes(*ins): return struct.pack('<II', 1, 8) + bytes([8]) + b''.join(bytes([k + 1, 7, 60, i, 64]) for k, i in enumerate(ins)) + bytes(8)
BEEP = struct.pack('<hBB', 0, 40, 0) + bytes([0x77, 0x77, 0xff, 0xff]) * 50
def songs(body): return '<sounds>' + body + '</sounds>'
def song(id, body, **files): return {'mod.xml': xml(id), 'ui/sounds.xml': songs(body), **{'game/musics/' + k.replace('__', '.'): v for k, v in files.items()}}
OWN = '<song name="s_ok_Notes" file="musics/n.music" tempo="125" speed="3" order="0 0"><instrument id="26" file="Musics/Beep.sample" rate="22050" loop="0"/></song>'
pack('s_ok', song('s_ok', '<song name="s_ok_Tone" file="musics/tone.ogg" loop="0.5" gain="0.8"/>' + OWN, tone__ogg=TONE, n__music=notes(26, 3), beep__sample=BEEP) | {'addons/Scripts/Scripts_Attic.lua': 'print("SONGS", Music.Menu, type(Music.s_ok_Tone), type(Music.s_ok_Notes))'})
pack('s_menu', song('s_menu', '<song name="Menu" file="musics/tone.ogg"/><song name="s_ok_Tone" file="musics/tone.ogg"/>', tone__ogg=TONE))
pack('s_junk', song('s_junk', '<song name="s_junk_A" file="musics/a.ogg"/><song name="s_junk_B" file="musics/b.ogg"/><song name="s_junk_C" file="musics/c.music" tempo="125" speed="3" order="0"/><song name="s_junk_D" file="musics/d.ogg" loop="99"/><song name="s_junk_E" file="musics/e.ogg"/><song name="s_junk_F" file="musics/f.ogg"/>',
                    a__ogg=os.urandom(3000), b__ogg=TONE[:90], c__music=notes(26)[:12], d__ogg=TONE, e__ogg=GREEDY, f__ogg=TONE + second(TONE)))
wrong('s_id', song('s_id', '<song id="4" name="A" file="musics/a.ogg"/>', a__ogg=TONE), 'Leave out id')
wrong('s_name', song('s_name', '<song name="My song" file="musics/a.ogg"/>', a__ogg=TONE), 'needs a name made of letters')
wrong('s_none', song('s_none', '\n<song name="A" file="musics/b.ogg"/>'), 'sounds.xml:2: There is no file game/musics/b.ogg')
wrong('s_mp3', song('s_mp3', '<song name="A" file="musics/a.mp3"/>', a__mp3=b'x'), 'a .music or an .ogg file')
wrong('s_loop', song('s_loop', '<song name="A" file="musics/a.ogg" loop="end"/>', a__ogg=TONE), 'number of seconds')
wrong('s_tempo', song('s_tempo', '<song name="A" file="musics/a.ogg" tempo="125"/>', a__ogg=TONE), 'has no tempo')
wrong('s_order', song('s_order', '<song name="A" file="musics/a.music" tempo="125" speed="3" order="0 x"/>', a__music=notes(3)), 'order has to be')
wrong('s_sound', song('s_sound', '<sound id="3" file="musics/a.sample" rate="8000"/>', a__sample=BEEP), 'only <song> belongs here')
wrong('s_part', song('s_part', '<song name="A" file="musics/a.ogg"><instrument id="26" file="musics/b.sample" rate="8000"/></song>', a__ogg=TONE, b__sample=BEEP), 'A recording has no <instrument>')
wrong('s_twice', song('s_twice', OWN.replace('</song>', '<instrument id="26" file="musics/beep.sample" rate="8000"/></song>'), n__music=notes(26), beep__sample=BEEP), 'no other instrument of this song')
wrong('s_ins', song('s_ins', OWN, n__music=notes(26)), 'There is no file game/Musics/Beep.sample')
wrong('s_root', {'mod.xml': xml('s_root'), 'ui/sounds.xml': '<songs/>'}, 'must be <sounds>')
# --- zip files
def z(name, id, extra=(), prefix='', mod=None, comment=b'', method=zipfile.ZIP_DEFLATED):
    p = os.path.join(out, name + '.zip')
    with zipfile.ZipFile(p, 'w', method) as f:
        f.writestr(prefix + 'mod.xml', mod or xml(id)); f.writestr(prefix + ADD, 'print("ZIPPED ' + id + '")' + '\n-- ' + 'filler ' * 500)
        for n, d in extra:
            i = n if isinstance(n, zipfile.ZipInfo) else zipfile.ZipInfo(n); i.compress_type = method; f.writestr(i, d)
        f.comment = comment
    return p
z('s_zip', 's_zip', [('ui/sounds.xml', songs('<song name="s_zip_Tone" file="musics/t.ogg"/>')), ('game/musics/t.ogg', TONE)]); z('z_ok', 'z_ok'); z('z_stored', 'z_stored', method=zipfile.ZIP_STORED, comment=b'hello PK\5\6 there'); z('z_folder', 'z_folder', prefix='z_folder-main/')
p = z('z_back', 'z_back', prefix='top/'); d = open(p, 'rb').read(); open(p, 'wb').write(d.replace(b'top/addons/Scripts/', b'top\\addons\\Scripts\\').replace(b'top/mod.xml', b'top\\mod.xml'))
def zw(name, words, *a, **k): p = z(name, name, *a, **k); W[name + '.zip'] = words; return p
zw('z_up', 'not allowed', [('../evil.txt', 'x')]); zw('z_up2', 'not allowed', [('game/../../evil.txt', 'x')]); zw('z_abs', 'not allowed', [('/evil.txt', 'x')]); zw('z_drive', 'not allowed', [('C:/evil.txt', 'x')])
i = zipfile.ZipInfo('game/link.lua'); i.create_system = 3; i.external_attr = 0o120777 << 16; zw('z_link', 'link', [(i, '/etc/passwd')])
zw('z_caps', 'differ only', [('game/A.txt', 'x'), ('game/a.txt', 'y')])
p = zw('z_cut', 'zip file'); d = open(p, 'rb').read(); open(p, 'wb').write(d[:len(d) // 2])
p = zw('z_crc', 'cannot be read'); d = bytearray(open(p, 'rb').read()); k = d.index(b'addons/Scripts/Scripts_Attic.lua') + 40; d[k] ^= 0xff; open(p, 'wb').write(d)
p = zw('z_bomb', 'too large', [('game/big.bin', b'\0' * (70 << 20))])
p = zw('z_lie', 'cannot be read', [('game/liar.lua', b'-- ' + b' ' * 100000)]); d = bytearray(open(p, 'rb').read()); c = d.rindex(b'game/liar.lua'); d[c - 46 + 24:c - 46 + 28] = struct.pack('<I', 50); open(p, 'wb').write(d)
zw('z_empty', 'no mod.xml', mod=None); os.remove(os.path.join(out, 'z_empty.zip'))
with zipfile.ZipFile(os.path.join(out, 'z_empty.zip'), 'w') as f: f.writestr('readme.txt', 'x')
open(os.path.join(out, 'z_junk.zip'), 'wb').write(os.urandom(5000)); W['z_junk.zip'] = 'zip file'
p = zw('z_lock', 'password'); d = bytearray(open(p, 'rb').read()); c = d.rindex(b'PK\1\2'); d[c + 8] |= 1; open(p, 'wb').write(d)

# ---- running them ---------------------------------------------------------------------------------------------------

only = [a for a in sys.argv[1:] if not a.startswith('-')]
def run(mods, auto='skip:120 state', extra=()):
    a = [exe, '--hidden', '--fast', '--mods', os.path.join(out, 'nothing'), *extra]
    for m in mods: a += ['--mod', os.path.join(out, m)]
    t = time.time()
    try: r = subprocess.run(a + ([] if '--check' in extra else ([] if '--mystery' in extra else ['--area', 'Attic']) + ['--auto', auto]), capture_output=True, timeout=60, env=env, cwd=out)
    except subprocess.TimeoutExpired as e: return -99, (e.stderr or b'').decode('utf8', 'replace'), 60
    return r.returncode, r.stderr.decode('utf8', 'replace'), time.time() - t
def mystery(name): return ('--mystery', name)
jobs = []
def job(name, mods, need, auto='skip:120 state', no=(), code=None, extra=()):
    if not only or name in only: jobs.append((name, mods, [need] if isinstance(need, str) else need, auto, no, code, extra))
for n, w in W.items(): job(n, [n], ['is not used', w, 'area=Attic phase=5'], code=None if n == 'w_core' else 0)
job('one', ['one'], ['ADDON one false 0 0', 'package one 1.0: 4 files', 'area=Attic phase=5'], code=0)
job('both', ['two', 'one'], ['ADDON one', 'ADDON two 1', 'game/Dialogs/English/one.lua is also in the package one', 'OUT from two'], auto='skip:120 eval:dofile("Dialogs/English/one.lua") eval:print("OUT",Dialogs.one) state', code=0)
job('two', ['two'], ['which is not there']); job('ring', ['ring_a', 'ring_b'], ['that one needs this one', 'cannot be used']); job('foe', ['one', 'foe'], ['does not work together with the package one', 'ADDON one'])
job('old', ['one', 'old'], ['It needs version 1.10 of the package one. Version 1.0 is there']); job('twice', ['one', 'one'], ['area=Attic'])
for n in ('h_loop', 'h_loop2', 'h_loop3', 'h_loop4'): job(n, [n], ['runs too long', n + ': addons', 'phase=5'])
for n in ('h_mem', 'h_mem2', 'h_mem3'): job(n, [n], ['memory', 'phase=5'])
job('h_names', ['h_names'], ['NAMES nil nil nil nil nil nil nil nil nil nil'], code=0); job('h_byte', ['h_byte'], ['LOADED nil compiled scripts are not allowed', 'TEXT 42'], code=0); job('h_dump', ['h_dump'], ['LOADED nil'], code=0)
job('h_file', ['h_file'], ['STILL HERE', 'not found']); job('h_nil', ['h_nil'], ['phase'], auto='wait:60 up:20 key:Escape wait:10 key:Escape wait:10 state'); job('h_err', ['h_err'], ['h_err: addons', 'phase=5']); job('h_print', ['h_print'], ['phase=5'], auto='wait:60 key:L wait:5 key:Escape wait:5 state')
job('c_ok', ['c_ok'], ['CASE c_ok false 0 true', 'ADDON after true', 'LIST', 'TEXTS from c_ok true', 'phase=5'], code=0, extra=mystery('c_ok')); job('c_six', ['c_ok'], ['ADDON after false', 'phase=5'], no=('CASE', 'LIST'), code=0)
job('c_end', ['c_ok'], ['screen MysteryEndingc_ok', 'screen AccomplishmentScreen'], auto='skip:90 eval:MysteryEndingShow() wait:60 key:Escape wait:60 key:Return wait:60', no=('Mystery1',), code=0, extra=mystery('c_ok'))
job('c_err', ['c_err'], ['c_err: case/Attic.lua:2:', 'phase=5'], extra=mystery('c_err')); job('c_loop', ['c_loop'], ['runs too long', 'phase=5'], extra=mystery('c_loop'))
job('c_file2', ['c_file2'], ['STILL HERE', 'phase=5'], extra=mystery('c_file2')); job('c_vars', ['c_vars'], ['phase='], auto='wait:60 key:J wait:30 key:Escape wait:30 key:F5 wait:60 state', extra=('--devtilde', *mystery('c_vars'))); job('c_entry', ['c_entry'], ['has no node "Nothing"', 'phase=5'], extra=mystery('c_entry'))
job('p_share', ['p_share'], ['p_share_clara: c.dss takes memory for a mesh of its own', 'check: package p_share'], no=('b.dss takes', 'a.dss takes', 'problem:'), code=0, extra=('--check',))
job('p_play', ['p_share'], ['phase=5'], auto='skip:120 eval:ActorAdd3D("p_share_Clara","Entry01") wait:20 eval:AnimLoop3D("p_share_Clara","Walk") wait:9 eval:AnimLoop3D("p_share_Clara","Wave") wait:9 mem eval:ActorRemove3D("p_share_Clara") wait:5 state', no=('warning: ', 'FAIL'), code=0)
PLAY = 'skip:60 eval:MusicPlay(Music.%s) wait:%d sound state'
job('s_ok', ['s_ok'], ['SONGS 10 number number', 's_ok_Tone  0:0', 'phase=5'], auto=PLAY % ('s_ok_Tone', 100), no=('warning: ',), code=0); job('s_notes', ['s_ok'], ['s_ok_Notes  place', '2 notes'], auto=PLAY % ('s_ok_Notes', 2), no=('warning: ',), code=0)
job('s_check', ['s_ok'], ['song s_ok_Tone', 'song s_ok_Notes', '15 songs'], no=('problem:', 'warning: ', 'does not contain'), code=0, extra=('--check',)); job('s_note', ['s_menu'], ['the name of the song Menu does not contain s_menu', '14 songs'], code=0, extra=('--check',))
job('s_menu', ['s_menu'], ['music 10 Menu  0:0'], auto=PLAY % ('Menu', 40), no=('warning: ',), code=0); job('s_both', ['s_ok', 's_menu'], ['s_ok_Tone  0:0', 'phase=5'], auto=PLAY % ('s_ok_Tone', 40), no=('warning: ',), code=0)
job('s_f5', ['s_ok'], ['ui: read again', 's_ok_Tone  0:0', 'phase=5'], auto='skip:60 eval:MusicPlay(Music.s_ok_Tone) wait:20 key:F5 skip:60 eval:MusicPlay(Music.s_ok_Tone) wait:9 sound state', no=('warning: ',), extra=('--devtilde',))
job('s_no_f5', ['s_ok'], ['phase=5'], auto='skip:60 key:F3 key:F4 key:F5 skip:60 state', no=('ui: read again', 'warning: '), code=0) # these keys need --dev or --devtilde
job('s_zip', ['s_zip.zip'], ['s_zip_Tone  0:0'], auto=PLAY % ('s_zip_Tone', 40), no=('warning: ',), code=0)
job('s_junk', ['s_junk'], ['a.ogg is no Ogg Vorbis file', 'b.ogg is no Ogg Vorbis file', 'c.music is damaged', 'd.ogg is 2.0 seconds long, so it cannot go on at 99.0', 'e.ogg asks for more memory', 'f.ogg holds several recordings', 'phase=5'], auto='skip:60 ' + ' '.join('eval:MusicPlay(Music.s_junk_%s) wait:9' % c for c in 'ABCDEF') + ' state')
job('s_jcheck', ['s_junk'], ['a.ogg is no Ogg Vorbis file', 'c.music is damaged'], code=1, extra=('--check',))
for n in ('z_ok', 'z_stored', 'z_folder', 'z_back'): job(n, [n + '.zip'], ['ZIPPED ' + n, 'phase=5'], code=0)
def one(j):
    name, mods, need, auto, no, code, extra = j; c, log, t = run(mods, auto, extra); low = log
    miss = [w for w in need if w not in low] + ['not ' + w for w in no if w in low]; bad = miss or c == -99 or (code is not None and c != code) or c not in (0, 1) or 'fatal' in log
    return (name, bad, c, t, miss, log)
def packages():
    with ThreadPoolExecutor(8) as ex: res = list(ex.map(one, jobs))
    for name, bad, c, t, miss, log in res:
        why = [l for l in log.splitlines() if 'is not used' in l or 'too long' in l or 'memory' in l or 'fatal' in l]
        print(('BAD ' if bad else 'ok  ') + f'{name:12} exit {c} {t:4.1f}s ' + (why[0][:190] if why else ''), ('   MISSING ' + repr(miss)) if miss else '')
        if bad and only: print(log[-3000:])
    n = sum(1 for r in res if r[1]); print(len(res) - n, 'of', len(res), 'packages behave as they should'); return n

# ---- random damage ---------------------------------------------------------------------------------------------------

def fuzz(secs):
    out = os.path.join(work, 'fuzz'); os.makedirs(out)
    G = lambda p: open(os.path.join(src, p), 'rb').read()
    dss = [G('meme_plaza/game/areas/meme_plaza/meme_plaza.dss'), G('meme_plaza/game/actors/meme_plaza_bot/MemeBot_walk.dss'), G('detective_kit/game/actors/kit/Kit_run.dss')]
    tex = [open(f, 'rb').read() for f in glob.glob(os.path.join(src, 'meme_plaza/game/a*/*/*.dstex'))]
    b = io.BytesIO(); z = zipfile.ZipFile(b, 'w', zipfile.ZIP_DEFLATED); [z.writestr(n, G('meme_plaza/' + n)) for n in ('mod.xml', 'game/Scripts/Scripts_Meme_Plaza.lua', 'game/areas/meme_plaza/meme_plaza.dss', 'ui/texts.xml', 'ui/plaza.png', 'game/Actors/Meme_Plaza_Bot.lua')]; z.close(); ZIP = b.getvalue(); PNG = G('meme_plaza/ui/plaza.png')

    def hurt(r, d, head=0):
        d = bytearray(d)
        for _ in range(r.choice((1, 1, 2, 4, 12, 40))):
            k = r.randrange(7); i = r.randrange(min(len(d), head) if head and r.random() < .5 else len(d))
            if k == 0: d[i] = r.randrange(256)
            elif k == 1: d[i] ^= 1 << r.randrange(8)
            elif k == 2: d[i:i + 2] = b'\xff\xff'
            elif k == 3: d[i:i + 4] = r.choice((b'\xff\xff\xff\x7f', b'\0\0\0\x80', b'\0\0\0\0', b'\xff\xff\xff\xff'))
            elif k == 4: del d[i:i + r.choice((1, 2, 4, 64, 4096))]
            elif k == 5: d[i:i] = bytes(r.randrange(256) for _ in range(r.choice((1, 2, 4, 32))))
            else: d = d[:max(1, i)]
            if not d: d = bytearray(b'x')
        return bytes(d)
    def w(p, d): os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(d)
    def job(n):
        r = random.Random(n); d = os.path.join(out, 'j%d' % n); kind = n % 4; count = 0
        if kind == 0:     # many models and textures in one package, looked at by --check
            m = os.path.join(d, 'fz'); w(m + '/mod.xml', b'<mod id="fz" name="Fz" version="1" api="1" author="x" license="x"/>')
            for i in range(260): x = i % len(dss); w(m + '/game/areas/fz%d/fz%d.dss' % (i, i), hurt(r, dss[x], 3000)); w(m + '/game/areas/fz%d/t%d.dstex' % (i, i), hurt(r, r.choice(tex), 40)); count += 2
            a = [exe, '--mods', d + '/none', '--mod', m, '--check']
        elif kind == 1:   # zip files in the mods folder
            for i in range(60): w(d + '/z%02d.zip' % i, hurt(r, ZIP, 200) if r.random() < .5 else (ZIP[:-900] + hurt(r, ZIP[-900:]))); count += 1
            a = [exe, '--hidden', '--fast', '--menu', '--saves', d + '/sv', '--mods', d, '--auto', 'wait:20 ui:ui.open("mods") wait:5 ui:ui.use_mods("' + ','.join('meme_plaza?%d' % i for i in range(9)) + '") wait:30 ui:ui.use_mods("meme_plaza") wait:40 state']
        elif kind == 3:   # recordings and note files, played to their end by --check
            m = os.path.join(d, 'fz'); w(m + '/mod.xml', b'<mod id="fz" name="Fz" version="1" api="1" author="x" license="x"/>'); x = ''
            for i in range(40):
                w(m + '/game/musics/r%d.ogg' % i, hurt(r, TONE, 200)); w(m + '/game/musics/n%d.music' % i, hurt(r, notes(26, 3))); w(m + '/game/musics/s%d.sample' % i, hurt(r, BEEP)); count += 3
                x += '<song name="fz_R%d" file="musics/r%d.ogg"/><song name="fz_N%d" file="musics/n%d.music" tempo="125" speed="3" order="0 0"><instrument id="26" file="musics/s%d.sample" rate="22050" loop="3"/></song>' % (i, i, i, i, i)
            w(m + '/ui/sounds.xml', songs(x).encode()); a = [exe, '--mods', d + '/none', '--mod', m, '--check']
        else:             # a damaged area, character and picture, really used
            m = os.path.join(d, 'meme_plaza'); shutil.copytree(os.path.join(src, 'meme_plaza'), m, ignore=shutil.ignore_patterns('*.blend')); x = r.randrange(4)
            if x in (0, 3): w(m + '/game/areas/meme_plaza/meme_plaza.dss', hurt(r, dss[0], 4000))
            if x in (1, 3): w(m + '/game/actors/meme_plaza_bot/MemeBot_stand.dss', hurt(r, dss[1], 2000))
            if x in (2, 3): w(m + '/ui/plaza.png', hurt(r, PNG, 60)); w(m + '/game/areas/meme_plaza/plaza_props.dstex', hurt(r, r.choice(tex), 30))
            count = 1; a = [exe, '--hidden', '--fast', '--mods', d + '/none', '--mod', m, '--area', 'Meme_Plaza', '--auto', 'wait:20 skip:60 up:20 eval:MapShow() wait:20 state']
        try: q = subprocess.run(a, capture_output=True, timeout=50, env=env, cwd=d); c, l = q.returncode, q.stderr.decode('utf8', 'replace')
        except subprocess.TimeoutExpired as e: c, l = -99, (e.stderr or b'').decode('utf8', 'replace')
        ok = c in (0, 1) and ('check: package fz' in l if kind in (0, 3) else 'state:' in l)
        if ok: shutil.rmtree(d, ignore_errors=True)
        else: open(os.path.join(d, 'log.txt'), 'w', encoding='utf8').write(l)
        return kind, count, ok, n, c, l[-300:]
    t = time.time(); tot = [0] * 4; runs = 0; bad = []; n = random.randrange(10**6)
    with ThreadPoolExecutor(8) as ex:
        while time.time() - t < secs and len(bad) < 12:
            for kind, count, ok, i, c, l in ex.map(job, range(n, n + 48)):
                tot[kind] += count; runs += 1
                if not ok: bad.append((i, kind, c, l))
            n += 48
    print(runs, 'runs:', tot[0], 'models and textures,', tot[1], 'zip files,', tot[2], 'damaged areas,', tot[3], 'songs and instruments;', len(bad), 'bad')
    for x in bad: print(x)
    if bad: print('kept for a closer look:', out)
    return len(bad)

if FUZZ: failed = fuzz(float(only[0]) if only else 60)
else: failed = packages()
if not failed: shutil.rmtree(work, ignore_errors=True)
sys.exit(1 if failed else 0)
