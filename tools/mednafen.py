import os
import signal
import subprocess
import tempfile
from pathlib import Path

def run(cue, seconds=24, options=()):
    """Run a disc in a fresh private profile and return the folder with its autosave."""
    root = Path(tempfile.mkdtemp(dir='build', prefix='mednafen-')).resolve()
    (root/'firmware').symlink_to(Path.home()/'.mednafen/firmware')
    print(root, flush=True)
    with (root/'run.log').open('w') as log:
        p = subprocess.Popen(['mednafen', '-ss.cart', 'none', '-sound', '0',
                              '-autosave', '1', '-force_module', 'ss', '-video.driver', 'softfb', *options,
                              cue], env=dict(os.environ, MEDNAFEN_HOME=str(root),
                                                    SDL_VIDEODRIVER='dummy'),   # with a window it stalls while the Mac's screen is locked,
                             stdout=log, stderr=subprocess.STDOUT)
        try:
            p.wait(timeout=seconds)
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
    return root

if __name__ == '__main__':
    from check_state import check
    check(run('build/saturn/probe.cue'))
