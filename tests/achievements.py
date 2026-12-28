"""Tests for the achievements that need files or a launcher. When each one is earned is tested by tests/play/achievements.txt.

    python tests/achievements.py          all of them, about 10 seconds
    python tests/achievements.py -v       with everything that the game says to the launcher

It needs Python 3.10 and a finished build (zig build) with its gamedata. The notebooks are made in a temporary folder. For RecompLauncher there is a stand-in: a
pipe on Windows, a socket elsewhere, as described in docs/SPEC.md of https://github.com/elripalda/RecompAchievements.
"""
import json, os, re, shutil, socket, subprocess, sys, tempfile, threading, time
import xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor

NATIVE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
exe = os.path.join(NATIVE, 'zig-out', 'bin', 'kit-mystery.exe' if os.name == 'nt' else 'kit-mystery')
if not os.path.exists(exe): sys.exit(exe + ' is missing. Run zig build first.')
work = tempfile.mkdtemp(prefix='kit-achievements-')
OPEN = 'key:Return wait:20 key:Return wait:40'   # from the main menu into notebook 1

def notebook(name, *lines, kept=None):
    d = os.path.join(work, name); os.makedirs(os.path.join(d, 'none'))
    def put(f, t): open(os.path.join(d, f), 'w', newline='\n').write(t)
    put('slot0.txt', 'kit-save 1\nSlot1Used\tb\t1\n'); put('slot1.txt', 'kit-save 1\n' + ''.join('\t'.join(l.split()) + '\n' for l in lines))
    if kept: put('achievements.txt', 'kit-achievements 1\n' + kept)
    return d
def play(d, auto, *extra, session=None):
    env = dict(os.environ, WF_HEADLESS='1'); env.pop('RL_SESSION', None)
    if session: env['RL_SESSION'] = session
    r = subprocess.run([exe, '--hidden', '--menu', '--mods', os.path.join(d, 'none'), '--saves', d, *extra, '--auto', auto], capture_output=True, timeout=60, env=env)
    f = os.path.join(d, 'achievements.txt'); return r.returncode, r.stderr.decode('utf8', 'replace'), open(f).read() if os.path.exists(f) else ''

# ---- the launcher ----------------------------------------------------------------------------------------------------

class Pipe:
    """One end of the channel at a time. Windows: a pipe in byte mode; others: a Unix socket."""
    def __init__(self, name):
        if os.name == 'nt':
            import ctypes, ctypes.wintypes as w
            self.c, self.w, k = ctypes, w, ctypes.WinDLL('kernel32'); self.k = k; self.name = r'\\.\pipe\kit-test-%d-%s' % (os.getpid(), name); k.CreateNamedPipeW.restype = w.HANDLE
            k.CreateNamedPipeW.argtypes = [w.LPCWSTR, *[w.DWORD] * 6, w.LPVOID]; k.ConnectNamedPipe.argtypes = [w.HANDLE, w.LPVOID]; k.CloseHandle.argtypes = [w.HANDLE]
            for f in (k.ReadFile, k.WriteFile): f.argtypes = [w.HANDLE, w.LPVOID, w.DWORD, w.LPVOID, w.LPVOID]
        else: self.name = os.path.join(work, name + '.sock'); self.s = socket.socket(socket.AF_UNIX); self.s.bind(self.name); self.s.listen(1)
        self.make()
    def make(self):
        if os.name == 'nt': self.h = self.k.CreateNamedPipeW(self.name, 3, 0, 255, 65536, 65536, 0, None)
    def wait(self):
        if os.name == 'nt': self.k.ConnectNamedPipe(self.h, None)
        else: self.h, _ = self.s.accept()
    def read(self):
        if os.name != 'nt': return self.h.recv(4096)
        b = self.c.create_string_buffer(4096); n = self.w.DWORD(); return b.raw[:n.value] if self.k.ReadFile(self.h, b, 4096, self.c.byref(n), None) else b''
    def write(self, d):
        if os.name == 'nt': self.k.WriteFile(self.h, d, len(d), self.c.byref(self.w.DWORD()), None)
        else: self.h.sendall(d)
    def close(self): self.k.CloseHandle(self.h) if os.name == 'nt' else self.h.close()
def launcher(name, quiet, hang_up=False):
    p = Pipe(name); got = []
    def serve():
        for turn in range(2 if hang_up else 1):
            if turn: p.make()
            p.wait(); rest = b''
            while d := p.read():
                *lines, rest = (rest + d).split(b'\n')
                for l in lines: got.append(json.loads(l))
                if any(b'"hello"' in l for l in lines):
                    if hang_up and not turn: break
                    p.write((json.dumps({'t': 'list', 'achievements': [], 'long': 'x' * 40000}) + '\n' + ('{"t": "quiet"}\n' if quiet else '')).encode())
            p.close()
    threading.Thread(target=serve, daemon=True).start(); return p.name, got

# ---- the tests -------------------------------------------------------------------------------------------------------

def old_without_faults():
    c, log, kept = play(notebook('clean', 'Flag_Mys1Solved b 1', 'Number_FailedConfronts n 0'), 'wait:20 ' + OPEN, '--fast'); return c == 0 and 'amazing-grace = ' in kept and 'truth-doubt-and-lie = ' in kept
def old_with_faults(): # nobody knows any more who was accused
    c, log, kept = play(notebook('faults', 'Flag_Mys1Solved b 1', 'Number_FailedConfronts n 3'), 'wait:20 ' + OPEN, '--fast'); return c == 0 and 'amazing-grace = ' in kept and 'truth' not in kept
def kept_lines(): # those of a newer version stay, and the first date counts
    c, log, kept = play(notebook('kept', 'Flag_Mys1Solved b 1', kept='amazing-grace = 2020-02-02\nof-a-newer-game = 2030-01-01\n'), 'wait:20 ' + OPEN, '--fast')
    return c == 0 and 'amazing-grace = 2020-02-02\n' in kept and 'of-a-newer-game = 2030-01-01\n' in kept and 'achievement: Amazing' not in log
def free_play(): # does not count
    c, log, kept = play(notebook('free'), 'wait:40 eval:LuaVar.Number_EggsSoldTotal=5 wait:60 eval:LuaVar.Number_EggsSoldTotal=5 state', '--fast', '--area', 'Attic'); return c == 0 and 'state: area=Attic' in log and not kept
SOLVED, EARLY = ['Flag_Mys1Solved b 1', 'Number_FailedConfronts n 1'], 'egg-citement = 2020-02-02\n'
EXPECT = [('hello', None, None), ('event', 'egg-citement', True), ('save_loaded', None, None), ('event', 'amazing-grace', True), ('event', 'breadwinner', None)]
BUY = ' eval:for~_,c~in~ipairs({5,15,25,50,100,250,500,700,1000})~do~LuaVar["Flag_Bought"..c]=true~end wait:30 ui:if~achieved~and~achieved.id=="breadwinner"~then~print("OWN~NOTICE")~end'
def told(quiet): # the game shows its own notice only if the launcher does not
    name, got = launcher('told%d' % quiet, quiet); c, log, _ = play(notebook('told%d' % quiet, *SOLVED, kept=EARLY), 'wait:40 ' + OPEN + ' wait:260' + BUY, session=name); time.sleep(0.2)
    say(got); return c == 0 and [(m['t'], m.get('name'), m.get('earlier')) for m in got] == EXPECT and ('OWN NOTICE' in log) != quiet
def hung_up(): # the lines wait until the launcher is there again
    name, got = launcher('hung', True, hang_up=True); c, log, _ = play(notebook('hung', *SOLVED, kept=EARLY), 'wait:140 ' + OPEN, session=name); time.sleep(0.2)
    say(got); first = [m['t'] for m in got].index('hello', 1); return c == 0 and got[first + 1]['name'] == 'egg-citement' and got[-1]['name'] == 'amazing-grace'
def console(): # a command makes the session casual, once
    name, got = launcher('console', True); c, log, _ = play(notebook('console'), 'wait:20 key:` type:mem key:Return wait:5 type:where key:Return wait:20', '--devtilde', session=name); time.sleep(0.2)
    say(got); return c == 0 and [m['t'] for m in got] == ['hello', 'casual']
def say(got):
    if '-v' in sys.argv: print('\n'.join('    ' + json.dumps(m) for m in got))
def nobody(): # RL_SESSION names a launcher that is gone
    t = time.time(); c, log, kept = play(notebook('nobody', *SOLVED), 'wait:20 ' + OPEN, session=r'\\.\pipe\kit-nobody' if os.name == 'nt' else work + '/nobody.sock'); return c == 0 and 'amazing-grace' in kept and time.time() - t < 20

def same_list(): # the list for the website of the launcher, in docs/achievements.md
    text = open(os.path.join(NATIVE, 'docs', 'achievements.md'), encoding='utf-8').read(); told = json.loads(re.search(r'```json\n(.*?)```', text, re.S)[1])['achievements']
    here = ET.parse(os.path.join(NATIVE, 'ui', 'achievements.xml')).getroot().findall('achievement'); points = {'bronze': 10, 'silver': 25, 'gold': 50}
    return [(a['id'], a['event'], a['title'], a['description'], a['points']) for a in told] == [(i + 1, a.get('id'), a.get('name'), a.get('text'), points[a.get('grade')]) for i, a in enumerate(here)]

tests = [same_list, old_without_faults, old_with_faults, kept_lines, free_play, lambda: told(True), lambda: told(False), hung_up, console, nobody]
names = ['list for the launcher', 'old notebook', 'old notebook with failed accusations', 'lines of other versions', 'free play', 'launcher shows notices', 'launcher without notices', 'launcher hangs up', 'console makes it casual', 'launcher is gone']
def one(t):
    try: return t(), ''
    except Exception as e: return False, repr(e)
with ThreadPoolExecutor(4) as ex: results = list(ex.map(one, tests))
for n, (ok, why) in zip(names, results): print('ok   ' if ok else 'FAIL ', n, why)
shutil.rmtree(work, ignore_errors=True); sys.exit(not all(ok for ok, _ in results))
