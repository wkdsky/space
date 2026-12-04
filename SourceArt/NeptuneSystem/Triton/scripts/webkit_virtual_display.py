"""Run the packaged WebKit GTK test on a disposable virtual display."""
import argparse
import os
import secrets
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def run(viewer, display):
    viewer = viewer.resolve()
    cmd = [sys.executable, str(Path(__file__).with_name('verify_viewer_webkit.py')), str(viewer)]
    env = dict(os.environ)
    env.pop('EGL_PLATFORM', None)
    env.update(GDK_BACKEND='x11', WEBKIT_DISABLE_DMABUF_RENDERER='1', LIBGL_ALWAYS_SOFTWARE='1')
    if display:
        subprocess.run(cmd, env={**env, 'DISPLAY': display}, check=True)
        return
    if shutil.which('xvfb-run'):
        subprocess.run(['xvfb-run', '-a', '-s', '-screen 0 1280x800x24', *cmd], env=env, check=True)
        return
    # Some headless Linux images provide the Xorg dummy driver without Xvfb.
    config = Path('/etc/X11/xorg.conf')
    if not config.is_file() or '"dummy"' not in config.read_text():
        raise RuntimeError('Start a dedicated X11 screen and use --display, or install xvfb-run.')
    exe = next((str(p) for p in (Path('/usr/lib/xorg/Xorg'), Path(shutil.which('Xorg') or ''))
                if p.is_file() and os.access(p, os.X_OK)), None)
    if not exe:
        raise RuntimeError('Xorg with a dummy driver or xvfb-run is required.')
    # Keep Xauthority private and use an unused port for the short-lived server.
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        number = probe.getsockname()[1] - 6000
    server = ':' + str(number)
    hostname = '127.0.0.1' + server
    with tempfile.TemporaryDirectory(prefix='triton-webkit-') as tmp:
        auth = Path(tmp) / 'Xauthority'
        auth.touch(mode=0o600)
        subprocess.run(['xauth', '-f', auth, 'add', hostname, '.', secrets.token_hex(16)], check=True)
        env.update(XAUTHORITY=str(auth), DISPLAY=hostname)
        xorg = subprocess.Popen([exe, server, '-auth', auth, '-config', config,
                                 '-logfile', str(Path(tmp) / 'Xorg.log'), '-nolisten', 'local',
                                 '-nolisten', 'unix', '-listen', 'tcp', '-listen', 'inet',
                                 '-nolisten', 'inet6', '-pn', '-noreset'],
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env)
        try:
            for _ in range(50):
                if xorg.poll() is not None:
                    raise RuntimeError('The temporary Xorg dummy display exited during startup.')
                if subprocess.run(['xrandr', '-s', '1280x800'], env=env, capture_output=True).returncode == 0:
                    break
                time.sleep(.15)
            else:
                raise RuntimeError('The temporary Xorg display did not become ready.')
            subprocess.run(cmd, env=env, check=True)
        finally:
            if xorg.poll() is None:
                xorg.terminate()
                try:
                    xorg.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    xorg.kill()
                    xorg.wait()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('viewer', type=Path)
    parser.add_argument('--display', help='Existing dedicated X11 screen, e.g. :99')
    arguments = parser.parse_args()
    run(arguments.viewer, arguments.display)
