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
p.add_argument('--monitor', default='mono', help='mono, rgb, vga, tv')
p.add_argument('--memsize', default='4096')
p.add_argument('--timeout', type=float, default=120)
p.add_argument('--hatari-arg', action='append', default=[], help='extra Hatari option (repeatable), e.g. --hatari-arg=--cpulevel=4')
p.add_argument('--keep', action='store_true', help="don't rebuild the drive")
p.add_argument('--second', default='', help='MiNT only: also run a second Files (C:\\TWO) with this script')
p.add_argument('--put', action='append', default=[], help='copy a file or folder onto C: (local=PATH\\ON\\C), repeatable')
p.add_argument('--mint', default=os.environ.get('FILES_MINT', ''),
               help='unpacked FreeMiNT bootable snapshot (auto/, mint/): boots MiNT + XaAES, which runs Files')
p.add_argument('--magic-rom', default=os.environ.get('FILES_MAGIC_ROM', ''),
               help='MagiC ROM image (e.g. MAG62AM.IMG); a patched copy is used as TOS')
p.add_argument('--magic-disk', default=os.environ.get('FILES_MAGIC_DISK', ''),
               help='hard disk image with MagiC installed on C: (e.g. mag62wd.img); a copy gets Files')
p.add_argument('--magic-root', default=os.environ.get('FILES_MAGIC_ROOT', ''),
               help='a localised MagiC release tree (e.g. 6.3 MAGIC.A) to put on that disk instead; boots via AUTO under --tos')
a = p.parse_args()
if not a.tos and not a.magic_rom:
    sys.exit('set --tos or FILES_TOS to a TOS image (TOS 1.04/2.06, or EmuTOS)')

out = os.path.join(here, 'out'); drive = os.path.join(out, 'drive'); shots = os.path.join(out, 'shots')
subprocess.run(['make', '-s', '-C', root, 'test'], check=True)
if not a.keep and os.path.exists(drive): shutil.rmtree(drive)
if not os.path.exists(drive): shutil.copytree(os.path.join(here, 'data'), drive)
os.makedirs(os.path.join(drive, 'OUT'), exist_ok=True)   # git doesn't keep the empty folder
os.makedirs(shots, exist_ok=True)
for f in glob.glob(os.path.join(shots, 'grab*.png')): os.unlink(f)
shutil.copy(os.path.join(root, 'build', 'FILESTST.PRG'), os.path.join(drive, 'FILES.PRG'))
for stub in ('BIN/NEOVIEW.PRG', 'BIN/VIEWER.PRG', 'ZVIEW/ZVIEW.APP'):   # stand-in programs that report their arguments
    os.makedirs(os.path.dirname(os.path.join(drive, stub)), exist_ok=True)
    shutil.copy(os.path.join(root, 'build', 'STUB.PRG'), os.path.join(drive, stub))
if a.second:
    os.makedirs(os.path.join(drive, 'TWO'), exist_ok=True)
    shutil.copy(os.path.join(root, 'build', 'FILESTST.PRG'), os.path.join(drive, 'TWO', 'FILES.PRG'))
    shutil.copy(a.second, os.path.join(drive, 'TWO', 'FILESTST.SCR'))
for spec in a.put:   # --put local=DRIVE\PATH
    src_, dst_ = spec.split('=', 1)
    dst_ = os.path.join(drive, *dst_.replace('\\', '/').strip('/').split('/'))
    os.makedirs(os.path.dirname(dst_), exist_ok=True)
    if os.path.isdir(src_): shutil.copytree(src_, dst_, dirs_exist_ok=True)   # a whole folder
    else: shutil.copy(src_, dst_)
shutil.copy(a.script, os.path.join(drive, 'FILESTST.SCR'))
if a.mint:
    for d in ('auto', 'mint'):
        shutil.copytree(os.path.join(a.mint, d), os.path.join(drive, d.upper()), dirs_exist_ok=True)
    for cnf in glob.glob(os.path.join(drive, 'MINT', '*', 'xaaes', 'xaaes.cnf')):
        text = open(cnf, encoding='latin-1').read()
        text = text.replace('run u:\\opt\\GEM\\toswin2\\toswin2.app', 'run u:\\opt\\GEM\\toswin2\\toswin2.app\nrun c:\\files.prg')
        if 'run c:\\files.prg' not in text: text += '\nrun c:\\files.prg\n'
        if a.second: text = text.replace('run c:\\files.prg', 'run c:\\files.prg\nrun c:\\two\\files.prg')
        open(cnf, 'w', encoding='latin-1').write(text)
    a.memsize = '14336'
    a.timeout = max(a.timeout, 300)
disk = None
if a.magic_rom or a.magic_root:   # MagiC can't use Hatari's emulated folder, so C: goes on an ACSI disk image
    disk = os.path.join(out, 'magic-disk.img')
    shutil.copy(a.magic_disk, disk)
    size = os.path.getsize(disk)
    if size % 512:   # Hatari wants whole sectors
        with open(disk, 'ab') as f: f.write(b'\0' * (512 - size % 512))
    att = subprocess.run(['hdiutil', 'attach', '-imagekey', 'diskimage-class=CRawDiskImage', disk],
                         check=True, capture_output=True, text=True).stdout
    dev = att.split()[0]
    vol = [l.split('\t')[-1].strip() for l in att.splitlines() if '/Volumes/' in l][0]
    if a.magic_root:   # swap the disk's MagiC for this release; its hard disk driver stays
        for old in ('MAGIC.RAM', 'MAGX.INF', 'MAGXBOOT.PRG', 'MAGXCONF.CPX', 'BOOT.LOG', 'GEMSYS'):
            p_ = os.path.join(vol, old)
            if os.path.isdir(p_): shutil.rmtree(p_)
            elif os.path.exists(p_): os.unlink(p_)
        subprocess.run(['cp', '-RpX', a.magic_root + '/.', vol], check=True)
        shutil.rmtree(os.path.join(vol, 'LANG'), ignore_errors=True)
        boot = os.path.join(vol, 'AUTO', 'MAGXBOOT.TOS')
        if os.path.exists(boot): os.replace(boot, boot[:-4] + '.PRG')
    subprocess.run(['cp', '-RpX', drive + '/.', vol], check=True)
    start = os.path.join(vol, 'GEMSYS', 'MAGIC', 'START')
    shutil.copy(os.path.join(drive, 'FILES.PRG'), start)
    shutil.copy(a.script, os.path.join(start, 'FILESTST.SCR'))
    subprocess.run(['find', vol, '-name', '._*', '-delete'], capture_output=True)
    for junk in ('.fseventsd', '.Spotlight-V100', '.Trashes'): shutil.rmtree(os.path.join(vol, junk), ignore_errors=True)
    subprocess.run(['hdiutil', 'detach', dev], check=True, capture_output=True)
    if a.magic_rom:
        rom = bytearray(open(a.magic_rom, 'rb').read())
        if rom[2:4] == b'\x06\x20': rom[2:4] = b'\x02\x06'   # Hatari only accepts TOS-like versions
        a.tos = os.path.join(out, 'magic-rom.img')
        open(a.tos, 'wb').write(rom)
    a.machine = 'megaste'
    a.memsize = '4096'
    a.timeout = max(a.timeout, 200)
home = os.path.join(out, 'home'); os.makedirs(home, exist_ok=True)   # keeps your own hatari.cfg out of it

sock_path = '/tmp/files-hatari-%d.sock' % os.getpid()
srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); srv.bind(sock_path); srv.listen(1)
env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', HOME=home)
args = ['hatari', '--confirm-quit', 'no', '--control-socket', sock_path, '--natfeats', 'yes',
        '--machine', a.machine, '--tos', a.tos, '--memsize', a.memsize,
        '--fast-forward', 'yes', '--sound', 'off', '--screenshot-dir', shots,
        '--gemdos-case', 'upper']
args += ['--acsi', '0=' + disk] if disk else ['--harddrive', drive]
for extra in a.hatari_arg: args += extra.split('=', 1) if extra.startswith('--') and '=' in extra else [extra]
if not a.mint and not a.magic_rom and not a.magic_root: args += ['--auto', 'C:\\FILES.PRG']
args += ['--monitor', 'rgb', '--tos-res', 'med'] if a.medium else ['--monitor', a.monitor]
proc = subprocess.Popen(args, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
srv.settimeout(20); ctl, _ = srv.accept()

def send(cmd): ctl.sendall((cmd + '\n').encode())

deadline = time.time() + a.timeout
ok = False
later = []   # (when, command): HOSTAFTER lines, for programs that run while Files waits
os.set_blocking(proc.stdout.fileno(), False)
buf = ''
while time.time() < deadline:
    try: chunk = proc.stdout.read()
    except (TypeError, BlockingIOError): chunk = None
    if chunk: buf += chunk
    while '\n' in buf:
        line, buf = buf.split('\n', 1)
        if not line.startswith('T: '):
            if os.environ.get('HLOG'): open(os.environ['HLOG'], 'a').write(line + '\n')
            continue
        print(line[3:])
        if line.startswith('T: SHOT '):
            name = line[8:].strip()
            send('hatari-option --fast-forward no'); time.sleep(0.4)   # the app waits ~1.5 s
            send('hatari-shortcut screenshot'); time.sleep(0.6)
            send('hatari-option --fast-forward yes')
            grabs = sorted(glob.glob(os.path.join(shots, 'grab*.png')))
            if grabs: os.replace(grabs[-1], os.path.join(shots, name + '.png'))
        if line.startswith('T: HOST '):   # pass a command to Hatari (e.g. a key press for another program)
            send(line[8:].strip())
        if line.startswith('T: HOSTAFTER '):   # HOSTAFTER seconds command
            secs, cmd = line[13:].strip().split(' ', 1)
            later.append((time.time() + float(secs), cmd))
        if line.startswith('T: DONE'): ok = True
    for item in [x for x in later if x[0] <= time.time()]:
        later.remove(item)
        print('(host) ' + item[1])
        send(item[1])
    if ok or proc.poll() is not None: break
    time.sleep(0.05)
if not ok:   # see where it got stuck
    try:
        send('hatari-option --fast-forward no'); time.sleep(0.3)
        send('hatari-shortcut screenshot'); time.sleep(0.8)
        grabs = sorted(glob.glob(os.path.join(shots, 'grab*.png')))
        if grabs: os.replace(grabs[-1], os.path.join(shots, 'timeout.png'))
    except OSError: pass
try: send('hatari-shortcut quit')
except OSError: pass
try: proc.wait(5)
except subprocess.TimeoutExpired: proc.kill()
os.unlink(sock_path)
if not ok: print('TIMEOUT or crash (no DONE)'); sys.exit(1)
