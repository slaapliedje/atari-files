#!/usr/bin/env python3
"""Runs FILESTST.PRG in a hidden Hatari with a script, collecting its NatFeats output.

  tests/run.py tests/basic.scr [--tos PATH] [--machine st|ste|megaste|tt|falcon] [--mono|--medium]

C: is tests/out/drive (rebuilt each run from tests/data). Script lines are described in
src/test.c. 'shot NAME' saves tests/out/NAME.png. Output lines starting 'T: ' are printed.
"""
import argparse, os, shutil, socket, subprocess, sys, time, glob

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
p = argparse.ArgumentParser()
p.add_argument('script')
p.add_argument('--tos', default=os.environ.get('FILES_TOS', ''))
p.add_argument('--machine', default='megaste')
p.add_argument('--medium', action='store_true')
p.add_argument('--memsize', default='4096')
p.add_argument('--timeout', type=float, default=120)
p.add_argument('--keep', action='store_true', help="don't rebuild the drive")
p.add_argument('--mint', default=os.environ.get('FILES_MINT', ''),
               help='unpacked FreeMiNT bootable snapshot (auto/, mint/): boots MiNT + XaAES, which runs Files')
a = p.parse_args()
if not a.tos:
    sys.exit('set --tos or FILES_TOS to a TOS image (TOS 1.04/2.06, or EmuTOS)')

out = os.path.join(here, 'out'); drive = os.path.join(out, 'drive'); shots = os.path.join(out, 'shots')
subprocess.run(['make', '-s', '-C', root, 'test'], check=True)
if not a.keep and os.path.exists(drive): shutil.rmtree(drive)
if not os.path.exists(drive): shutil.copytree(os.path.join(here, 'data'), drive)
os.makedirs(shots, exist_ok=True)
for f in glob.glob(os.path.join(shots, 'grab*.png')): os.unlink(f)
shutil.copy(os.path.join(root, 'build', 'FILESTST.PRG'), os.path.join(drive, 'FILES.PRG'))
if a.mint:
    for d in ('auto', 'mint'):
        shutil.copytree(os.path.join(a.mint, d), os.path.join(drive, d.upper()), dirs_exist_ok=True)
    for cnf in glob.glob(os.path.join(drive, 'MINT', '*', 'xaaes', 'xaaes.cnf')):
        text = open(cnf, encoding='latin-1').read()
        text = text.replace('run u:\\opt\\GEM\\toswin2\\toswin2.app', 'run u:\\opt\\GEM\\toswin2\\toswin2.app\nrun c:\\files.prg')
        if 'run c:\\files.prg' not in text: text += '\nrun c:\\files.prg\n'
        open(cnf, 'w', encoding='latin-1').write(text)
    a.memsize = '14336'
    a.timeout = max(a.timeout, 300)
shutil.copy(a.script, os.path.join(drive, 'FILESTST.SCR'))
home = os.path.join(out, 'home'); os.makedirs(home, exist_ok=True)   # keeps your own hatari.cfg out of it

sock_path = '/tmp/files-hatari-%d.sock' % os.getpid()
srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); srv.bind(sock_path); srv.listen(1)
env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', HOME=home)
args = ['hatari', '--confirm-quit', 'no', '--control-socket', sock_path, '--natfeats', 'yes',
        '--machine', a.machine, '--tos', a.tos, '--memsize', a.memsize, '--harddrive', drive,
        '--fast-forward', 'yes', '--sound', 'off', '--screenshot-dir', shots,
        '--gemdos-case', 'upper']
if not a.mint: args += ['--auto', 'C:\\FILES.PRG']
args += ['--monitor', 'rgb', '--tos-res', 'med'] if a.medium else ['--monitor', 'mono']
proc = subprocess.Popen(args, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
srv.settimeout(20); ctl, _ = srv.accept()

def send(cmd): ctl.sendall((cmd + '\n').encode())

deadline = time.time() + a.timeout
ok = False
os.set_blocking(proc.stdout.fileno(), False)
buf = ''
while time.time() < deadline:
    try: chunk = proc.stdout.read()
    except (TypeError, BlockingIOError): chunk = None
    if chunk: buf += chunk
    while '\n' in buf:
        line, buf = buf.split('\n', 1)
        if not line.startswith('T: '): continue
        print(line[3:])
        if line.startswith('T: SHOT '):
            name = line[8:].strip()
            send('hatari-option --fast-forward no'); time.sleep(0.4)   # the app waits ~1.5 s
            send('hatari-shortcut screenshot'); time.sleep(0.6)
            send('hatari-option --fast-forward yes')
            grabs = sorted(glob.glob(os.path.join(shots, 'grab*.png')))
            if grabs: os.replace(grabs[-1], os.path.join(shots, name + '.png'))
        if line.startswith('T: DONE'): ok = True
    if ok or proc.poll() is not None: break
    time.sleep(0.05)
try: send('hatari-shortcut quit')
except OSError: pass
try: proc.wait(5)
except subprocess.TimeoutExpired: proc.kill()
os.unlink(sock_path)
if not ok: print('TIMEOUT or crash (no DONE)'); sys.exit(1)
