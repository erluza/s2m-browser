#!/bin/sh
# Optional emulator smoke test (not part of default verification).
# Run s2m.elf headless (Xvfb + PCSX2), save one native GS screenshot.
# Usage: tools/pcsx2_smoke.sh [elf] [out.png]
set -e
ELF=${1:-$(pwd)/s2m.elf}
OUT=${2:-$(pwd)/snapshots/ps2.png}
DISP=${S2M_DISPLAY:-:99}
BASE=${S2M_PCSX2_BASE:-/tmp/s2m-pcsx2}
mkdir -p "$(dirname "$OUT")"
rm -rf "$BASE"
mkdir -p "$BASE/PCSX2"
for d in bios inis memcards sstates snaps cheats patches resources textures inputprofiles; do
    [ -d "$HOME/.config/PCSX2/$d" ] && cp -a "$HOME/.config/PCSX2/$d" "$BASE/PCSX2/"
done
python3 - "$BASE/PCSX2/inis/PCSX2.ini" <<'PY'
import re, sys
p = sys.argv[1]
s = open(p).read()
s = re.sub(r'(?m)^Renderer\s*=.*$', 'Renderer = 12', s)
s = re.sub(r'(?m)^Backend\s*=.*$', 'Backend = Null', s)
s = re.sub(r'(?m)^SetupWizardIncomplete\s*=.*$', 'SetupWizardIncomplete = false', s)
s = re.sub(r'(?m)^AspectRatio\s*=.*$', 'AspectRatio = 4:3', s)
open(p, 'w').write(s)
PY
if ! pgrep -x Xvfb >/dev/null 2>&1; then
    Xvfb "$DISP" -screen 0 1280x800x24 -ac +extension GLX +render -noreset \
        >/tmp/s2m-xvfb.log 2>&1 &
    sleep 1
fi
rm -f "$BASE/PCSX2/snaps/"*.png 2>/dev/null || true
env -u WAYLAND_DISPLAY DISPLAY="$DISP" QT_QPA_PLATFORM=xcb \
    LIBGL_ALWAYS_SOFTWARE=1 XDG_CONFIG_HOME="$BASE" \
    pcsx2-qt -nofullscreen -fastboot "$ELF" >/tmp/s2m-pcsx2.log 2>&1 &
PID=$!
sleep "${S2M_SMOKE_WAIT:-30}"
DISPLAY="$DISP" S2M_DISPLAY="$DISP" python3 - <<'PY'
from Xlib import display, X
from Xlib.ext import xtest
import os, time
d = display.Display(os.environ.get('S2M_DISPLAY', ':99'))
root = d.screen().root
def find(w):
    try:
        n = w.get_wm_name()
    except Exception:
        n = None
    if n and str(n).startswith('s2m'):
        ch = w.query_tree().children
        return ch[0] if ch else w
    for c in w.query_tree().children:
        r = find(c)
        if r:
            return r
    return None
w = find(root)
if w:
    w.set_input_focus(X.RevertToParent, X.CurrentTime)
    d.sync()
    time.sleep(0.3)
    xtest.fake_input(d, X.KeyPress, 74)   # F8
    d.sync()
    time.sleep(0.4)
    xtest.fake_input(d, X.KeyRelease, 74)
    d.sync()
    time.sleep(1.5)
PY
kill "$PID" 2>/dev/null || true
SNAP=$(find "$BASE/PCSX2/snaps" -name '*.png' | head -1)
if [ -z "$SNAP" ]; then
    echo "no screenshot; see /tmp/s2m-pcsx2.log" >&2
    exit 1
fi
cp "$SNAP" "$OUT"
echo "$OUT"
