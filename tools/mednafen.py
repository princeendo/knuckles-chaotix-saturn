import os
import signal
import subprocess
import tempfile
from pathlib import Path

root = Path(tempfile.mkdtemp(dir='build', prefix='mednafen-')).resolve()
(root/'firmware').symlink_to(Path.home()/'.mednafen/firmware')
print(root, flush=True)
with (root/'run.log').open('w') as log:
    p = subprocess.Popen(['mednafen', '-ss.cart', 'none', '-sound', '0',
                          '-autosave', '1', '-force_module', 'ss',
                          'build/saturn/probe.cue'], env=dict(os.environ, MEDNAFEN_HOME=str(root)),
                         stdout=log, stderr=subprocess.STDOUT)
    try:
        p.wait(timeout=24)
    except subprocess.TimeoutExpired:
        p.send_signal(signal.SIGINT)
        try:
            p.wait(timeout=10)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()
            raise
if not list((root/'mcs').glob('*')):
    raise SystemExit('No autosave, inspect run.log')
from check_state import check
check(root)
