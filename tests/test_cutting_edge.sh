#!/bin/sh
# Cutting-edge 2026 suite verification (v1.0.0) running under Docker/QEMU + camera sysroot glibc 2.13
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VER=$(cat "$ROOT/VERSION" 2>/dev/null || echo "1.0.1")
SYS="$ROOT/build/sysroot"
LD="$SYS/lib/ld-2.13.so --library-path $SYS/lib:$SYS/usr/lib"
BIN="$ROOT/build/bin"
DYN="$ROOT/build/dyn"

W=$(mktemp -d /tmp/7h-ce-XXXXXX)
trap 'rm -rf "$W"' EXIT

pass=0; fail=0
ok()  { pass=$((pass+1)); printf '  [PASS] %s\n' "$1"; }
ko()  { fail=$((fail+1)); printf '  [FAIL] %s\n' "$1"; }
has() { case "$1" in *"$2"*) return 0;; *) return 1;; esac; }

echo "=== Cutting Edge 2026 Test Suite (7Hack v$VER) ==="

# 1. Generate deterministic synthetic NX7L multi-frame NV12 fixtures via Python 3 stdlib
python3 - "$W" <<'PY'
import os, struct, sys
wdir = sys.argv[1]
W, H = 160, 120

def make_nv12(y_fn, u_val=128, v_val=128):
    y = bytearray(W * H)
    for py in range(H):
        for px in range(W):
            y[py * W + px] = max(0, min(255, y_fn(px, py)))
    uv = bytearray([u_val, v_val] * (W * H // 4))
    return bytes(y) + bytes(uv)

def write_nx7l(path, frames):
    with open(path, 'wb') as f:
        for fr in frames:
            f.write(b'NX7L' + struct.pack('<III', W, H, 1))
            f.write(fr)

# Dark uniform frame (ETTR should request positive +EV)
write_nx7l(f'{wdir}/dark.nx7l', [make_nv12(lambda x,y: 42)])
# Highlight-rich gradient frame for scope tests
write_nx7l(f'{wdir}/grad.nx7l', [make_nv12(lambda x,y: int(x * 255 / (W - 1)), 100, 175)])
# Motion trap: 2 identical frames, frame 2 adds a bright 40x40 target in ROI center
write_nx7l(f'{wdir}/motion.nx7l', [
    make_nv12(lambda x,y: 60),
    make_nv12(lambda x,y: 60),
    make_nv12(lambda x,y: 230 if (60 <= x < 100 and 40 <= y < 80) else 60),
])
# Starry AF sweep: 5 frames, frame 2 has pinpoint 250-luma stars in center
def star_frame(sharp):
    if not sharp:
        return make_nv12(lambda x,y: 20)
    pts = {(78,58),(80,60),(84,62),(72,54)}
    return make_nv12(lambda x,y: 245 if (x,y) in pts else 16)
write_nx7l(f'{wdir}/stars.nx7l', [star_frame(False), star_frame(False), star_frame(True), star_frame(False), star_frame(False)])
# Darkening holy-grail sunset sequence (luma drops 140 -> 90 -> 60 -> 35)
write_nx7l(f'{wdir}/sunset.nx7l', [
    make_nv12(lambda x,y: 140),
    make_nv12(lambda x,y: 90),
    make_nv12(lambda x,y: 60),
    make_nv12(lambda x,y: 35),
])
# Checkerboard sharp vs blurred for focus-merge & stacking
write_nx7l(f'{wdir}/sharp.nx7l', [make_nv12(lambda x,y: 220 if ((x//2 + y//2) % 2 == 0) else 30)])
write_nx7l(f'{wdir}/blur.nx7l',  [make_nv12(lambda x,y: 125)])
write_nx7l(f'{wdir}/stripe.nx7l',[make_nv12(lambda x,y: 240 if 50 <= y <= 70 else 20)])
write_nx7l(f'{wdir}/sky_dark.nx7l', [make_nv12(lambda x,y: 70, 160, 110)])
write_nx7l(f'{wdir}/gnd_bright.nx7l', [make_nv12(lambda x,y: 190, 128, 128)])
# Precision AF 7-frame sweep (low -> medium -> crisp peak -> drop -> fine bracket)
def paf_frame(blk, amp):
    return make_nv12(lambda x,y: (128 + amp) if (((x//blk) + (y//blk)) % 2 == 0) else (128 - amp))
write_nx7l(f'{wdir}/paf_sweep.nx7l', [
    paf_frame(6, 20),  # start
    paf_frame(4, 45),  # +coarse step climbs
    paf_frame(2, 95),  # +coarse step peak
    paf_frame(4, 50),  # +coarse drop (stop)
    paf_frame(3, 70),  # fine -step
    paf_frame(2, 95),  # fine center peak
    paf_frame(3, 78),  # fine +step
])
# Focus Trap: 3 blurred frames then sharp target enters focal plane on frame 4
write_nx7l(f'{wdir}/ftrap.nx7l', [
    make_nv12(lambda x,y: 120),
    make_nv12(lambda x,y: 122),
    make_nv12(lambda x,y: 118),
    make_nv12(lambda x,y: 120),
    paf_frame(2, 95),
    paf_frame(3, 55),
])
# Sub-pixel shifted textured burst for Super-Resolution (shifts (0,0), (+1,0), (0,+1), (+1,+1))
def sr_pat(x, y):
    import math
    v = 128 + 65 * math.sin(x * 0.27) * math.cos(y * 0.29) + (30 if ((x // 8 + y // 8) % 2 == 0) else -30)
    return int(max(10, min(245, v)))
for idx, (dx, dy) in enumerate([(0, 0), (1, 0), (0, 1), (1, 1)]):
    def f_fn(x, y, dx=dx, dy=dy, i=idx):
        if i == 3 and 12 <= x < 28 and 12 <= y < 28:
            return 240  # moving corner outlier for Ghost Guard test
        sx = max(0, min(W - 1, x - dx))
        sy = max(0, min(H - 1, y - dy))
        return sr_pat(sx, sy)
    write_nx7l(f'{wdir}/sr{idx}.nx7l', [make_nv12(f_fn)])
# Valid 17x17x17 .cube LUT (identity with warm R gain +0.05)
with open(f'{wdir}/test.cube', 'w') as f:
    f.write('TITLE "TestCube"\nLUT_3D_SIZE 17\n')
    for b in range(17):
        for g in range(17):
            for r in range(17):
                rv = min(1.0, r / 16.0 + 0.05)
                f.write(f'{rv:.4f} {g/16.0:.4f} {b/16.0:.4f}\n')
PY
[ -s "$W/grad.nx7l" ] && ok "fixtures: synthetic NX7L multi-frame NV12 + .cube generated" || ko "fixtures: generation"

# Mock st + prefman simulating real NX1 leading NUL byte + hex AFMODE/MONITOROUT output
cat > "$W/mock-st" <<EOF
#!/bin/sh
echo "\$*" >> "$W/st.log"
case "\$*" in
  *"cap lockinfo"*) printf '\0Av 28 Tv 125 ISO 200\n' ;;
  *"cap iq af pos"*) printf '\0fcs_pos : 100 fcs_pos_test : 100\r\n' ;;
  *"getusr AFMODE"*) printf '\0UserData is AFMODE_SINGLE (0x70000)\r\n' ;;
  *"getusr MONITOROUT"*) printf '\0UserData is MONITOROUT_LCD (0x1)\r\n' ;;
  *"bat get_soc"*) printf '\0 92%%\n' ;;
esac
EOF
cat > "$W/mock-prefman" <<EOF
#!/bin/sh
# Stateful simple k=v store in $W/prefs.db
DB="$W/prefs.db"
touch "\$DB"
case "\$1" in
  get) V=\$(sed -n "s/^\$3=//p" "\$DB" | tail -n 1); echo "value = \${V:-20}" ;;
  set) grep -v "^\$3=" "\$DB" > "\$DB.tmp" 2>/dev/null || true; echo "\$3=\$5" >> "\$DB.tmp"; mv "\$DB.tmp" "\$DB" ;;
esac
EOF
chmod +x "$W/mock-st" "$W/mock-prefman"

# 2. 7h-vision tests
OUT_HIST=$(SEVENH_LV_FILE="$W/grad.nx7l" "$BIN/7h-vision" hist 2>&1)
has "$OUT_HIST" "mean_y=" && has "$OUT_HIST" "ettr_ev=" && ok "7h-vision hist: computes luma & headroom telemetry" || ko "7h-vision hist ($OUT_HIST)"

rm -f "$W/st.log"
OUT_ETTR=$(SEVENH_LV_FILE="$W/dark.nx7l" SEVENH_ST="$W/mock-st" "$BIN/7h-vision" ettr --apply 2>&1)
has "$OUT_ETTR" "ettr_ev=+" && has "$OUT_ETTR" "advisory=1" && ! grep -q "app ae ev" "$W/st.log" && \
  ok "7h-vision ettr: computes +EV dial step in advisory mode without nonexistent st app ae ev" || ko "7h-vision ettr ($OUT_ETTR)"

OUT_PPU=$("$BIN/7h-vision" ppu-test 2>&1)
has "$OUT_PPU" "ppu_test_ok primary=0x428 secondary=0x440 nv12_bit=1" && \
  ok "7h-vision ppu-test: DP PPU 0x428/0x440 + NV12/NV16 bit polarity + 0xC0000000 range" || ko "7h-vision ppu-test ($OUT_PPU)"

OUT_MOT=$(SEVENH_LV_FILE="$W/motion.nx7l" SEVENH_CAPTURE_CMD="echo FIRED >> $W/cap.log" "$BIN/7h-vision" motion 15 0 center 1 3 2>&1)
has "$OUT_MOT" "trigger frame=2" && [ "$(wc -l < "$W/cap.log" 2>/dev/null)" = 1 ] && ok "7h-vision motion: fires capture hook on ROI delta frame" || ko "7h-vision motion ($OUT_MOT)"

rm -f "$W/st.log"
OUT_STAR=$(SEVENH_LV_FILE="$W/stars.nx7l" SEVENH_ST="$W/mock-st" "$BIN/7h-vision" starry-af 5 10 2 2>&1)
has "$OUT_STAR" "best_step=2" && grep -q "cap iq af mv" "$W/st.log" && ok "7h-vision starry-af: locates sharpest star frame (step 2)" || ko "7h-vision starry-af ($OUT_STAR)"

rm -f "$W/st.log"
OUT_PAF=$(SEVENH_LV_FILE="$W/paf_sweep.nx7l" SEVENH_ST="$W/mock-st" "$BIN/7h-vision" precision-af center 20 5 2>&1)
has "$OUT_PAF" "precision_af_ok" && has "$OUT_PAF" "gain_pct=+" && grep -q "cap iq af mv" "$W/st.log" && \
  ok "7h-vision precision-af: climbs focus gradient & locks parabolic peak" || ko "7h-vision precision-af ($OUT_PAF)"

rm -f "$W/ftrap.log"
OUT_FTRAP=$(SEVENH_LV_FILE="$W/ftrap.nx7l" SEVENH_CAPTURE_CMD="echo TRAP_FIRED >> $W/ftrap.log" "$BIN/7h-vision" focus-trap 1.35 50 0 center 1 6 2>&1)
has "$OUT_FTRAP" "focus_trap_trigger frame=4" && [ "$(wc -l < "$W/ftrap.log" 2>/dev/null)" = 1 ] && \
  ok "7h-vision focus-trap: triggers shutter when subject enters focal plane" || ko "7h-vision focus-trap ($OUT_FTRAP)"

rm -f "$W/st.log"
OUT_RACK=$(SEVENH_ST="$W/mock-st" SEVENH_FAST_TEST=1 "$BIN/7h-ctl" rack-ease 1500 500 8 2>&1)
OUT_BAB=$(SEVENH_ST="$W/mock-st" SEVENH_FAST_TEST=1 "$BIN/7h-ctl" bracket-ab 1000 1400 4 10 2>&1)
has "$OUT_RACK" "rack_ease_ok from=100 to=1500" && has "$OUT_BAB" "bracket_ab_ok posA=1000 posB=1400 shots=4" && \
  grep -q "setusr AFMODE 0x70003" "$W/st.log" && \
  grep -q "app nx capture af-mode single" "$W/st.log" && \
  grep -q "setusr AFMODE 0x70000" "$W/st.log" && \
  ok "7h-ctl rack-ease & bracket-ab: S-curve cinema pull & A->B bracket set/restore hex AFMODE" || ko "7h-ctl focus ($OUT_RACK | $OUT_BAB)"

SEVENH_LV_FILE="$W/grad.nx7l" "$BIN/7h-vision" snap "$W/snap.jpg" 85
head -c 2 "$W/snap.jpg" | od -An -tx1 | grep -qi "ff d8" && ok "7h-vision snap: writes valid JPEG SOI" || ko "7h-vision snap"

OUT_MJ=$(SEVENH_LV_FILE="$W/motion.nx7l" "$BIN/7h-vision" mjpeg 10 70 2 | head -c 512 | tr '\0' ' ')
has "$OUT_MJ" "multipart/x-mixed-replace" && ok "7h-vision mjpeg: streams multipart MJPEG boundary" || ko "7h-vision mjpeg"

SCOPE_OK=1
for sm in waveform parade falsecolor zebra peaking histogram; do
  SEVENH_LV_FILE="$W/grad.nx7l" "$BIN/7h-vision" scope-ppm "$sm" "$W/sc_${sm}.ppm" >/dev/null 2>&1 || SCOPE_OK=0
  [ -s "$W/sc_${sm}.ppm" ] && head -n 1 "$W/sc_${sm}.ppm" | grep -q '^P6$' || SCOPE_OK=0
done
SEVENH_LV_FILE="$W/grad.nx7l" "$BIN/7h-vision" scope-ppm lut "$W/sc_lut.ppm" builtin:chrome >/dev/null 2>&1 || SCOPE_OK=0
[ "$SCOPE_OK" = 1 ] && ok "7h-vision scope-ppm: renders all 7 modes to P6 PPM" || ko "7h-vision scope-ppm"

# 3. Dynamic ELF GLIBC<=2.13 check + 7h-hud, 7h-menu, 7h-popup, 7h-button
DYN_ABI=ok
for b in "$DYN/7h-hud" "$DYN/7h-stack" "$DYN/7h-lut3d" "$DYN/7h-menu" "$DYN/7h-popup" "$DYN/7h-button" "$DYN/7h-viewer"; do
  V=$(arm-linux-gnueabi-readelf -V "$b" 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sort -u | tr '\n' ' ')
  case "$V" in *GLIBC_2.1[4-9]*|*GLIBC_2.[2-9][0-9]*) DYN_ABI=ko ;; esac
done
[ "$DYN_ABI" = ok ] && ok "toolchain ABI: all 7 camera-dynamic binaries <= GLIBC_2.13" || ko "toolchain ABI ($V)"

HUD_P=$($LD "$DYN/7h-hud" --probe 2>&1)
has "$HUD_P" "elm_init=1" && ok "7h-hud --probe: initializes EFL 1.7.99 on camera glibc 2.13" || ko "7h-hud --probe ($HUD_P)"

MEN_P=$($LD "$DYN/7h-menu" --probe 2>&1)
POP_P=$($LD "$DYN/7h-popup" --probe 2>&1)
BTN_P=$($LD "$DYN/7h-button" --probe 2>&1)
has "$MEN_P" "efl_probe=1" && has "$POP_P" "efl_probe=1" && has "$BTN_P" "efl_probe=1" && \
  ok "7h-menu/popup/button --probe: initialize EFL 1.7.99 cleanly on softfp glibc 2.13" || \
  ko "7h-menu/popup/button --probe ($MEN_P | $POP_P | $BTN_P)"

SEVENH_LV_FILE="$W/grad.nx7l" $LD "$DYN/7h-hud" --test-render guide:239 "$W/hud_g.ppm" >/dev/null 2>&1
SEVENH_LV_FILE="$W/grad.nx7l" $LD "$DYN/7h-hud" --test-render falsecolor "$W/hud_fc.ppm" >/dev/null 2>&1
[ -s "$W/hud_g.ppm" ] && [ -s "$W/hud_fc.ppm" ] && head -n 1 "$W/hud_fc.ppm" | grep -q '^P6$' && ok "7h-hud --test-render: renders frame guides & scopes (P6 PPM)" || ko "7h-hud --test-render"

GH_OK=1
for gm in full edge-r edge-l edge-b; do
  SEVENH_LV_FILE="$W/grad.nx7l" $LD "$DYN/7h-hud" --test-render "ghost:$gm" "$W/hud_ghost_${gm}.ppm" >/dev/null 2>&1 || GH_OK=0
  [ -s "$W/hud_ghost_${gm}.ppm" ] && head -n 2 "$W/hud_ghost_${gm}.ppm" | grep -q '720 480' || GH_OK=0
done
python3 - "$W/hud_ghost_edge-r.ppm" <<'PY' || GH_OK=0
import sys
d = open(sys.argv[1], 'rb').read()
hdr_end = d.find(b'\n255\n') + 5
px = d[hdr_end:]
assert len(px) == 720 * 480 * 3
def rgb(x, y):
    i = (y * 720 + x) * 3
    return px[i], px[i+1], px[i+2]
# Left 30% (x=100,y=240) has ghost strip blended over slate (12,16,22) -> bright, not raw slate
assert rgb(100, 240) != (12, 16, 22), rgb(100, 240)
# Divider at x=216 is cyan-ish
r_d, g_d, b_d = rgb(216, 10)
assert b_d > r_d and g_d > 150, (r_d, g_d, b_d)
# Right side (x=500,y=240) stays clean unobstructed slate background (alpha=0)
assert rgb(500, 240) == (12, 16, 22), rgb(500, 240)
PY
[ "$GH_OK" = 1 ] && ok "7h-hud ghost: renders full, edge-r, edge-l & edge-b 30% onion-skin PPMs cleanly" || ko "7h-hud ghost"

$LD "$DYN/7h-menu" --test-render "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" "$W/menu.ppm" 1 0 1 >/dev/null 2>&1
$LD "$DYN/7h-popup" --test-render "7Hack $VER toast check on NX1" "$W/pop.ppm" >/dev/null 2>&1
$LD "$DYN/7h-button" --test-render "$W/btn.ppm" >/dev/null 2>&1
[ -s "$W/menu.ppm" ] && [ -s "$W/pop.ppm" ] && [ -s "$W/btn.ppm" ] && \
  head -n 2 "$W/menu.ppm" | grep -q '720 480' && head -n 2 "$W/pop.ppm" | grep -q '680 124' && head -n 2 "$W/btn.ppm" | grep -q '152 48' && \
  ok "7h-menu/popup/button --test-render: valid 720x480 Sony menu, 680x124 toast & 152x48 pill PPM" || \
  ko "7h-menu/popup/button --test-render"

python3 - "$W/nav.ev" <<'PY'
import struct, sys
def ev(c, v=1): return struct.pack('<IIHHi', 0, 0, 1, c, v)
seq = []
for _ in range(5): seq.append(ev(80, 1))    # NXKEY_DOWN x5: cross Boot & Core -> Camera Mods
for _ in range(2): seq.append(ev(75, 1))    # NXKEY_LEFT x2: col 2 -> col 0 (cats)
for _ in range(4): seq.append(ev(80, 1))    # NXKEY_DOWN x4: cat 0 -> cat 4 (LOOK)
seq.append(ev(77, 1))                       # NXKEY_RIGHT: col 0 -> col 1 (grps)
seq.append(ev(80, 1))                       # NXKEY_DOWN x1: grp 0 (LUMIX LUTs) -> grp 1 (Fuji Sim, 10 items)
seq.append(ev(77, 1))                       # NXKEY_RIGHT: col 1 -> col 2 (items)
for _ in range(7): seq.append(ev(163, 1))   # JOG2_CW x7: item 0 -> item 7, scroll_top -> 2
seq.append(ev(127, 1))                      # NXKEY_MENU: exit
with open(sys.argv[1], 'wb') as f:
    f.write(b''.join(seq))
PY
NAV_OUT=$($LD "$DYN/7h-menu" --test-nav "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" "$W/nav.ev" 2>&1)
$LD "$DYN/7h-menu" --test-render "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" "$W/menu_scroll.ppm" 4 1 7 >/dev/null 2>&1
has "$NAV_OUT" "cat=4 grp=1 item=7 scroll=2 col=2 exited=1" && [ -s "$W/menu_scroll.ppm" ] && \
  head -n 2 "$W/menu_scroll.ppm" | grep -q '720 480' && \
  ok "7h-menu --test-nav: NX1 D-Pad + Jog wheel cross groups/cats, scroll & exit ($NAV_OUT)" || \
  ko "7h-menu --test-nav ($NAV_OUT)"

$LD "$DYN/7h-menu" --test-render-help "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" "$W/menu_help.ppm" 1 0 0 >/dev/null 2>&1
$LD "$DYN/7h-menu" --test-render-help "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" "$W/menu_help_ghost.ppm" 5 2 1 >/dev/null 2>&1
python3 - "$W/help_open.ev" "$W/help_close.ev" <<'PY'
import struct, sys
def ev(c, v=1): return struct.pack('<IIHHi', 0, 0, 1, c, v)
with open(sys.argv[1], 'wb') as f:
    f.write(ev(83, 1))                # DEL opens Help modal without exiting
with open(sys.argv[2], 'wb') as f:
    f.write(ev(83, 1) + ev(96, 1))    # DEL opens Help, OK dismisses Help without exiting
PY
H_OPEN=$($LD "$DYN/7h-menu" --test-nav "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" "$W/help_open.ev" 2>&1)
H_CLOSE=$($LD "$DYN/7h-menu" --test-nav "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" "$W/help_close.ev" 2>&1)
[ -s "$W/menu_help.ppm" ] && head -n 2 "$W/menu_help.ppm" | grep -q '720 480' && \
  [ -s "$W/menu_help_ghost.ppm" ] && \
  has "$H_OPEN" "exited=0" && has "$H_OPEN" "help=1" && \
  has "$H_CLOSE" "exited=0" && has "$H_CLOSE" "help=0" && \
  ok "7h-menu ? GUIDE modal: renders 720x480 card & DEL opens / OK dismisses without exit" || \
  ko "7h-menu ? GUIDE ($H_OPEN | $H_CLOSE)"

# 4. 7h-stack streaming JPEG engine (against camera libjpeg.so.8)
SEVENH_LV_FILE="$W/dark.nx7l" "$BIN/7h-vision" snap "$W/j_dark.jpg" 90
SEVENH_LV_FILE="$W/stripe.nx7l" "$BIN/7h-vision" snap "$W/j_stripe.jpg" 90
SEVENH_LV_FILE="$W/sharp.nx7l" "$BIN/7h-vision" snap "$W/j_sharp.jpg" 92
SEVENH_LV_FILE="$W/blur.nx7l" "$BIN/7h-vision" snap "$W/j_blur.jpg" 92
SEVENH_LV_FILE="$W/sky_dark.nx7l" "$BIN/7h-vision" snap "$W/j_sky.jpg" 92
SEVENH_LV_FILE="$W/gnd_bright.nx7l" "$BIN/7h-vision" snap "$W/j_gnd.jpg" 92

$LD "$DYN/7h-stack" composite "$W/out_comp.jpg" "$W/j_dark.jpg" "$W/j_stripe.jpg" >/dev/null 2>&1 && [ -s "$W/out_comp.jpg" ] && ok "7h-stack composite: blends light trails via libjpeg.so.8" || ko "7h-stack composite"
$LD "$DYN/7h-stack" nd "$W/out_nd.jpg" "$W/j_dark.jpg" "$W/j_gnd.jpg" >/dev/null 2>&1 && [ -s "$W/out_nd.jpg" ] && ok "7h-stack nd: averages multiple exposures" || ko "7h-stack nd"
$LD "$DYN/7h-stack" gnd 45 20 "$W/out_gnd.jpg" "$W/j_gnd.jpg" "$W/j_sky.jpg" >/dev/null 2>&1 && [ -s "$W/out_gnd.jpg" ] && ok "7h-stack gnd: smooth horizon Hermite blend" || ko "7h-stack gnd"
$LD "$DYN/7h-stack" astro "$W/j_dark.jpg" "$W/out_astro.jpg" "$W/j_stripe.jpg" "$W/j_sky.jpg" "$W/j_sharp.jpg" >/dev/null 2>&1 && [ -s "$W/out_astro.jpg" ] && ok "7h-stack astro: dark-frame sub + outlier clip" || ko "7h-stack astro"
$LD "$DYN/7h-stack" focus-merge "$W/out_fm.jpg" "$W/j_blur.jpg" "$W/j_sharp.jpg" >/dev/null 2>&1 && [ -s "$W/out_fm.jpg" ] && ok "7h-stack focus-merge: 3-row Laplacian focus stack" || ko "7h-stack focus-merge"
for si in 0 1 2 3; do SEVENH_LV_FILE="$W/sr${si}.nx7l" "$BIN/7h-vision" snap "$W/sr${si}.jpg" 96; done
SR14=$($LD "$DYN/7h-stack" superres 1.4 "$W/sr14.jpg" "$W/sr0.jpg" "$W/sr1.jpg" "$W/sr2.jpg" "$W/sr3.jpg" 2>&1)
SR20=$($LD "$DYN/7h-stack" superres 2.0 "$W/sr20.jpg" "$W/sr0.jpg" "$W/sr1.jpg" "$W/sr2.jpg" "$W/sr3.jpg" 2>&1)
SR10=$($LD "$DYN/7h-stack" superres 1.0 "$W/sr10.jpg" "$W/sr0.jpg" "$W/sr1.jpg" "$W/sr2.jpg" "$W/sr3.jpg" 2>&1)
has "$SR14" "out=224x168" && has "$SR14" "dx=+1." && has "$SR20" "out=320x240" && has "$SR10" "out=160x120" && \
  $LD "$DYN/7h-stack" lut builtin:rec709 "$W/sr14_chk.jpg" "$W/sr14.jpg" >/dev/null 2>&1 && [ -s "$W/sr14_chk.jpg" ] && \
  ok "7h-stack superres: 1.4x (56MP), 2.0x (112MP) & 1.0x clean align sub-pixel & write valid JPEG" || ko "7h-stack superres ($SR14 | $SR20)"
$LD "$DYN/7h-stack" lut "$W/test.cube" "$W/out_cube.jpg" "$W/snap.jpg" >/dev/null 2>&1 && $LD "$DYN/7h-stack" lut builtin:tri-x "$W/out_bw.jpg" "$W/snap.jpg" >/dev/null 2>&1 && [ -s "$W/out_cube.jpg" ] && [ -s "$W/out_bw.jpg" ] && ok "7h-stack lut: bakes .cube and built-in LUTs onto JPEG" || ko "7h-stack lut"

LUT_OK=1
LUT_CNT=0
for cf in "$ROOT/sdcard/7hack/payload/luts"/*.cube; do
  [ -f "$cf" ] || { LUT_OK=0; continue; }
  LUT_CNT=$((LUT_CNT + 1))
  $LD "$DYN/7h-lut3d" inspect "$cf" 2>&1 | grep -q "entries=4913" || LUT_OK=0
done
for lf in \
  "$ROOT/sdcard/7hack/payload/luts/lumix_blockbuster.cube" \
  "$ROOT/sdcard/7hack/payload/luts/lumix_nisebeni.cube" \
  "$ROOT/sdcard/7hack/payload/luts/fuji_classic_neg.cube" \
  "$ROOT/sdcard/7hack/payload/luts/fuji_acros.cube" \
  builtin:lumix_smoky \
  builtin:fuji_velvia; do
  $LD "$DYN/7h-stack" lut "$lf" "$W/out_lcheck.jpg" "$W/snap.jpg" >/dev/null 2>&1 && [ -s "$W/out_lcheck.jpg" ] || LUT_OK=0
done
[ "$LUT_CNT" = 14 ] && [ "$LUT_OK" = 1 ] && ok "7h-stack & 7h-lut3d: all 14 LUMIX/Fuji .cube + built-ins valid & bake JPEGs" || ko "LUMIX/Fuji LUT check (cnt=$LUT_CNT ok=$LUT_OK)"

# 4b. 7h-stack recompress: 4 JPEG compression modes (Q + SOF0 chroma subsampling + monotonic size)
REC_NONE=$($LD "$DYN/7h-stack" recompress none "$W/jpg_none.jpg" "$W/sr0.jpg" 2>&1)
REC_LOW=$($LD "$DYN/7h-stack" recompress low "$W/jpg_low.jpg" "$W/sr0.jpg" 2>&1)
REC_MED=$($LD "$DYN/7h-stack" recompress med "$W/jpg_med.jpg" "$W/sr0.jpg" 2>&1)
REC_HIGH=$($LD "$DYN/7h-stack" recompress high "$W/jpg_high.jpg" "$W/sr0.jpg" 2>&1)
SOF_OK=$(python3 - "$W" <<'PY'
import os, sys
w = sys.argv[1]
def sof0_samp(path):
    d = open(path, 'rb').read()
    i = 2
    while i < len(d) - 4:
        if d[i] != 0xff:
            break
        m = d[i + 1]
        if m == 0xff:
            i += 1; continue
        if m in (0xd8, 0xd9) or (0xd0 <= m <= 0xd7):
            i += 2; continue
        ln = (d[i + 2] << 8) | d[i + 3]
        if m == 0xc0:
            # SOF0: len(2), prec(1), H(2), W(2), ncomp(1), [id(1), samp(1), qt(1)]*
            ncomp = d[i + 9]
            assert ncomp == 3
            samps = [d[i + 10 + c * 3 + 1] for c in range(3)]
            return samps, len(d)
        i += 2 + ln
    raise RuntimeError(f"no SOF0 in {path}")

s_n, sz_n = sof0_samp(f'{w}/jpg_none.jpg')
s_l, sz_l = sof0_samp(f'{w}/jpg_low.jpg')
s_m, sz_m = sof0_samp(f'{w}/jpg_med.jpg')
s_h, sz_h = sof0_samp(f'{w}/jpg_high.jpg')
assert s_n[0] == 0x11 and s_l[0] == 0x11 and s_m[0] == 0x21 and s_h[0] == 0x22, (s_n, s_l, s_m, s_h)
assert sz_n > sz_l > sz_m > sz_h, (sz_n, sz_l, sz_m, sz_h)
print(f"SOF0_OK sizes={sz_n}>{sz_l}>{sz_m}>{sz_h}")
PY
)
has "$SOF_OK" "SOF0_OK" && has "$REC_NONE" "q=100 sub=444" && has "$REC_MED" "q=88 sub=422" && has "$REC_HIGH" "q=75 sub=420" && \
  ok "7h-stack recompress: none(Q100 4:4:4) > low(Q96 4:4:4) > med(Q88 4:2:2) > high(Q75 4:2:0) [$SOF_OK]" || \
  ko "7h-stack recompress ($SOF_OK | $REC_NONE | $REC_MED | $REC_HIGH)"

# 5. 7h-lut3d (camera libudd5.so)
L3D_V=$($LD "$DYN/7h-lut3d" --version 2>&1)
L3D_I=$($LD "$DYN/7h-lut3d" inspect "$W/test.cube" 2>&1)
has "$L3D_V" "LIBRARY_VERSION" && has "$L3D_I" "entries=4913" && ok "7h-lut3d: links camera libudd5.so & validates 17^3 .cube" || ko "7h-lut3d ($L3D_V | $L3D_I)"

# 6. 7h-holygrail
HG_OUT=$(SEVENH_LV_FILE="$W/sunset.nx7l" SEVENH_PREFMAN="$W/mock-prefman" "$BIN/7h-holygrail" 4 1 118 --dry-run --csv "$W/hg.csv" 2>&1)
has "$HG_OUT" "ramp_steps=" && [ "$(wc -l < "$W/hg.csv")" = 5 ] && ! has "$HG_OUT" "ramp_steps=0 " && ok "7h-holygrail: smooth sunset EV ramp & CSV telemetry" || ko "7h-holygrail ($HG_OUT)"

# 7. 7h-exif lossless GPS + Vertical injection
cp "$W/snap.jpg" "$W/exif_test.jpg"
"$BIN/7h-exif" gps "$W/exif_test.jpg" 45.4642 9.1900 120 >/dev/null
"$BIN/7h-exif" vertical "$W/exif_test.jpg" 6 >/dev/null
python3 - "$W/exif_test.jpg" <<'PY'
import sys
b = open(sys.argv[1], 'rb').read()
assert b[:2] == b'\xff\xd8' and b'Exif\x00\x00' in b[:512]
assert b'N\x00' in b and b'E\x00' in b
PY
$LD "$DYN/7h-stack" lut builtin:rec709 "$W/exif_dec.jpg" "$W/exif_test.jpg" >/dev/null 2>&1 && ok "7h-exif: lossless GPS + Orientation=6 preserves decodable JPEG" || ko "7h-exif"

# 8. 7h-precapture ring buffer (DCF 2.0 8.3 names)
SEVENH_LV_FILE="$W/sunset.nx7l" "$BIN/7h-precapture" "$W/ring" "$W/precap_out" 4 75 4 >/dev/null
[ -s "$W/precap_out/PRCP0001.JPG" ] && [ -s "$W/precap_out/PRCP0004.JPG" ] && ok "7h-precapture: flushes chronological ring frames to DCF JPEGs" || ko "7h-precapture"

# 9. Phase 5 Payload scripts & Web Remote v2 in isolated sandbox
P="$W/payload"; USD="$W/sd"
mkdir -p "$P/bin" "$P/state" "$P/scripts/auto" "$USD/DCIM/100PHOTO" "$USD/7hack/logs"
cp -R "$ROOT/sdcard/7hack/payload/scripts/." "$P/scripts/"
cp -R "$ROOT/sdcard/7hack/payload/recipes" "$P/recipes"
cp -R "$ROOT/sdcard/7hack/payload/luts" "$P/luts"
cp -R "$ROOT/sdcard/7hack/payload/www" "$P/www"
cp "$BIN"/7h-* "$P/bin/"
cp "$DYN"/7h-* "$P/bin/"
cp "$W/mock-st" "$P/bin/st"; cp "$W/mock-prefman" "$P/bin/prefman"
cp "$ROOT/vendor/bin/busybox" "$P/bin/busybox"
cp "$W/exif_test.jpg" "$USD/DCIM/100PHOTO/SAM_0001.JPG"
echo "$VER" > "$P/VERSION"

cat > "$P/scripts/env.sh" <<EOF
D=\${SEVENH_D:-$P}
export PATH=\$D/bin:\$D/scripts:\$PATH
SD=$USD
monitor_is_lcd() { return 0; }
monitor_sure_lcd() { return 0; }
menu_settle() { :; }
efl_begin() { :; }
efl_end() { :; }
busy_guard() { return 0; }
busy_watch_start() { :; }
busy_stage() { :; }
busy_watch_stop() { :; }
msg() { echo "MSG: \$1"; }
mod_off_record() { mkdir -p \$D/state; grep -qxF "\$1" \$D/state/mods.off 2>/dev/null || echo "\$1" >> \$D/state/mods.off; }
mod_off_clear() { [ -f \$D/state/mods.off ] || return 0; grep -vxF "\$1" \$D/state/mods.off > \$D/state/mods.off.t 2>/dev/null || true; mv \$D/state/mods.off.t \$D/state/mods.off; }
find_own_proc() { return 1; }
is_auto() { [ -n "\$NX7_BOOT" ]; }
keys_restart() { echo "keys_restart"; }
trigger_mode_get() {
  if [ -r "\$D/config/trigger_mode" ]; then
    case "\$(tr -d ' \t\r\n' < "\$D/config/trigger_mode" 2>/dev/null)" in
      countdown5) echo "countdown5"; return 0 ;;
    esac
  fi
  echo "shutter"
}
run_countdown5() {
  CD_LBL=\${1:-Shoot}
  for CD_T in 5 4 3 2 1; do
    echo "countdown_tick=\$CD_T"
    msg "\${CD_LBL}: \${CD_T}s (Focus & hold steady!)" 1
  done
  ARMED_TRIGGER="countdown"
  return 0
}
arm_shutter_or_countdown() {
  ARM_LBL=\${1:-Shoot}
  ARM_TOUT=\${2:-30}
  ARMED_TRIGGER=""
  if [ "\$SEVENH_FAST_TEST" = "1" ]; then
    ARMED_TRIGGER="fast"
    return 0
  fi
  if [ "\$(trigger_mode_get)" = "countdown5" ]; then
    run_countdown5 "\$ARM_LBL"
    return \$?
  fi
  msg "\${ARM_LBL} ARMED: Press SHUTTER (MENU=cancel)" 2
  "\$D/bin/7h-ctl" wait-shutter "\$ARM_TOUT" >/dev/null 2>&1
  WS_RC=\$?
  case "\$WS_RC" in
    0) ARMED_TRIGGER="shutter"; return 0 ;;
    2|4) msg "\${ARM_LBL} cancelled" 2; return 2 ;;
    *) msg "Shutter wait unavailable -> 5s countdown" 1; run_countdown5 "\$ARM_LBL"; return \$? ;;
  esac
}
EOF

REC_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" PATH="$P/bin:$PATH" sh -c '
  sh "'"$P/scripts/recipe_share.sh"'" apply ClassicChrome
  sh "'"$P/scripts/recipe_share.sh"'" export Roundtrip
  sh "'"$P/scripts/recipe_share.sh"'" list
  sh "'"$P/scripts/recipe_share.sh"'" restore
' 2>&1)
has "$REC_OUT" "recipe_applied name=ClassicChrome" && [ -s "$USD/7hack/recipes/Roundtrip.7hr" ] && ok "scripts .7hr: recipe apply/export/list/restore roundtrip" || ko "scripts .7hr ($REC_OUT)"

FM_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" PATH="$P/bin:$PATH" sh -c '
  sh "'"$P/scripts/film_mode.sh"'" on
  sh "'"$P/scripts/film_mode.sh"'" tick
  cat "'"$P/state/film.roll"'"
  sh "'"$P/scripts/off_film_mode.sh"'"
' 2>&1)
has "$FM_OUT" "film_mode=on" && has "$FM_OUT" "film_frame=1/36" && has "$FM_OUT" "film_mode=off" && ok "scripts film_mode: Q-View off journal + 36-exp roll counter" || ko "scripts film_mode ($FM_OUT)"

cat > "$W/mock-ip" <<'EOF'
#!/bin/sh
echo "mock-ip $*"
exit 0
EOF
chmod +x "$W/mock-ip"
mkdir -p "$W/sysusb/usb0"
echo 1 > "$W/sysusb/usb0/enable"
echo "mtp" > "$W/sysusb/usb0/funcs_fconf"
echo "usb0: 0 0" > "$W/procnet"
RNDIS_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_SYSFS_USB="$W/sysusb/usb0" SEVENH_IP="$W/mock-ip" SEVENH_PROC_NET="$W/procnet" sh "$P/scripts/usb_rndis.sh" 2>&1)
has "$RNDIS_OUT" "usb_rndis=up" && grep -q "rndis" "$W/sysusb/usb0/funcs_fconf" && [ "$(cat "$W/sysusb/usb0/enable" 2>/dev/null)" = "1" ] && ok "scripts usb_rndis: activates SLP usb_mode/usb0 rndis & assigns 192.168.77.1" || ko "scripts usb_rndis ($RNDIS_OUT)"
SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_SYSFS_USB="$W/sysusb/usb0" SEVENH_IP="$W/mock-ip" sh "$P/scripts/off_usb_rndis.sh" >/dev/null 2>&1 || true
grep -q "mtp" "$W/sysusb/usb0/funcs_fconf" && ok "scripts off_usb_rndis: restores SLP usb_mode/usb0 mtp" || ko "scripts off_usb_rndis ($(cat "$W/sysusb/usb0/funcs_fconf" 2>/dev/null))"

# Web Remote v2 CGI checks
FR_HDR=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_LV_FILE="$W/grad.nx7l" QUERY_STRING="a=frame" sh "$P/www/cgi-bin/7h" | head -n 3 | tr '\n' '|')
GPS_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" QUERY_STRING="a=gps&lat=45.46&lon=9.19&alt=120" sh "$P/www/cgi-bin/7h" 2>&1)
ST_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_ST="$W/mock-st" QUERY_STRING="a=status" sh "$P/www/cgi-bin/7h" 2>&1)
has "$FR_HDR" "Content-Type: image/jpeg" && has "$GPS_OUT" "exif_ok" && has "$ST_OUT" "7Hack $VER" && ok "webremote v2 CGI: frame JPEG, EXIF GPS, and status" || ko "webremote v2 ($FR_HDR | $GPS_OUT)"

# v0.8.1 & v1.0.0 regressions: bitrate bench, hud state/mods.off, Clean view/mods.off sync
for sf in "$P/scripts/bitrate.sh" "$P/scripts/onscreen.sh" "$P/scripts/off_onscreen.sh" "$P/scripts/status.sh" "$P/scripts/bbaf.sh" "$P/scripts/off_bbaf.sh" "$P/scripts/uninstall_info.sh"; do
  sed "s|/opt/usr/7hack|$P|g" "$sf" > "$sf.t" && mv "$sf.t" "$sf" && chmod +x "$sf"
done
printf '#!/bin/sh\necho "Write performance =180.5 Mbps"\n' > "$W/mock-st-wperf"; chmod +x "$W/mock-st-wperf"
BENCH_OUT=$(SEVENH_D="$P" SEVENH_ST="$W/mock-st-wperf" sh "$P/scripts/bitrate.sh" bench 2>&1)
printf '#!/bin/sh\necho "Write speed = 25.0 MB/s"\n' > "$W/mock-st-mbs"; chmod +x "$W/mock-st-mbs"
BENCH_MBS=$(SEVENH_D="$P" SEVENH_ST="$W/mock-st-mbs" sh "$P/scripts/bitrate.sh" bench 2>&1)
has "$BENCH_OUT" "181 Mbps" && has "$BENCH_OUT" "safe ceiling <= 126 Mbps" && \
  has "$BENCH_MBS" "200 Mbps" && has "$BENCH_MBS" "safe ceiling <= 140 Mbps" && \
  ok "scripts bitrate bench: parses %5.1f Mbps & MB/s * 8 from st util wperf" || ko "scripts bitrate bench ($BENCH_OUT | $BENCH_MBS)"

HUD_OUT=$(SEVENH_D="$P" SEVENH_DRY_HUD=1 sh -c '
  sh "'"$P/scripts/hud.sh"'" guide 239
  sh "'"$P/scripts/scopes.sh"'" falsecolor
  grep -q "SCOPE=falsecolor" "'"$P/state/hud.conf"'" && grep -q "GUIDE=239" "'"$P/state/hud.conf"'" && echo CONF_OK
  sh "'"$P/scripts/off_hud.sh"'"
' 2>&1)
has "$HUD_OUT" "CONF_OK" && grep -qxF "hud.sh" "$P/state/mods.off" && ok "scripts hud/scopes: persists state/hud.conf & records off in mods.off" || ko "scripts hud ($HUD_OUT)"

echo '#!/bin/sh' > "$P/scripts/auto/onscreen.sh"
ONS_OUT=$(SEVENH_D="$P" sh -c '
  sh "'"$P/scripts/off_onscreen.sh"'"
  [ ! -f "'"$P/scripts/auto/onscreen.sh"'" ] && grep -qxF "onscreen.sh" "'"$P/state/mods.off"'" && echo OFF_OK
  ONSCREEN_XY="600 0" sh "'"$P/scripts/onscreen.sh"'" 2>/dev/null || true
  ! grep -qxF "onscreen.sh" "'"$P/state/mods.off"'" 2>/dev/null && echo ON_OK
' 2>&1)
has "$ONS_OUT" "OFF_OK" && has "$ONS_OUT" "ON_OK" && ok "v0.8.1 Clean view fix: removes auto/onscreen.sh and syncs mods.off" || ko "v0.8.1 Clean view ($ONS_OUT)"

LUT_DEV_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_DYN_RUN="$LD" SEVENH_DRY_HUD=1 PATH="$P/bin:$PATH" sh -c '
  sh "'"$P/scripts/lut_develop.sh"'" lumix_blockbuster
  sh "'"$P/scripts/lut_live.sh"'" fuji_classic_neg
  grep -q "SCOPE=lut:.*fuji_classic_neg.cube" "'"$P/state/hud.conf"'" && echo LIVE_OK
  sh "'"$P/scripts/lut_live.sh"'" off
  grep -q "SCOPE=none" "'"$P/state/hud.conf"'" && echo OFF_OK
' 2>&1)
grep -q -- "--no-pill" "$ROOT/sdcard/7hack/payload/scripts/hud.sh" && grep -q "powersave off" "$ROOT/sdcard/7hack/payload/scripts/nopoweroff.sh" && \
has "$LUT_DEV_OUT" "lut_develop_ok" && has "$LUT_DEV_OUT" "LIVE_OK" && has "$LUT_DEV_OUT" "OFF_OK" && \
  ok "scripts LUT & clean HUD: lut_develop, lut_live, --no-pill hud, and powersave off" || ko "scripts LUT/HUD ($LUT_DEV_OUT)"

FOC_PRO_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_DYN_RUN="$LD" SEVENH_ST="$W/mock-st" SEVENH_FAST_TEST=1 PATH="$P/bin:$PATH" sh -c '
  cp "'"$W/sr0.jpg"'" "'"$USD/DCIM/100PHOTO/SAM_0002.JPG"'"
  cp "'"$W/sr1.jpg"'" "'"$USD/DCIM/100PHOTO/SAM_0003.JPG"'"
  sh "'"$P/scripts/superres.sh"'" merge 1.4 2
  SEVENH_LV_FILE="'"$W/paf_sweep.nx7l"'" sh "'"$P/scripts/precision_af.sh"'" center
  mkdir -p "'"$P/state"'"
  echo 1000 > "'"$P/state/focus.A"'"
  echo 1300 > "'"$P/state/focus.B"'"
  sh "'"$P/scripts/rack_ease.sh"'" 300
  sh "'"$P/scripts/focus_smart_stack.sh"'" 3
' 2>&1)
has "$FOC_PRO_OUT" "superres_sh_ok" && has "$FOC_PRO_OUT" "precision_af_ok" && has "$FOC_PRO_OUT" "rack_ease_ok" && has "$FOC_PRO_OUT" "focus_merge_ok" && \
grep -q "cinema4k" "$ROOT/sdcard/7hack/payload/scripts/bitrate.sh" && grep -q "fhd120" "$ROOT/sdcard/7hack/payload/scripts/bitrate.sh" && \
  ok "scripts v1.1.0 Pro: superres.sh, precision_af.sh, rack_ease.sh, focus_smart_stack.sh & cinema4k bitrate" || ko "scripts v1.1.0 Pro ($FOC_PRO_OUT)"

# Menu integrity: <= 10 items per screen (>=80px tall buttons), zero placeholders, valid @submenus & executables
CFG_OK=1
for cfg in "$ROOT/sdcard/7hack/payload/scripts"/*.cfg "$ROOT/sdcard/7hack/payload/scripts/mod_gui.cfg.NX1" "$ROOT/sdcard/7hack/scripts"/*.cfg "$ROOT/sdcard/7hack/scripts/mod_gui.cfg.NX1"; do
  CNT=0
  CFG_DIR=$(dirname "$cfg")
  while IFS='|' read -r kind lbl act; do
    case "$kind" in
      checkbox|button)
        CNT=$((CNT+1))
        case "$act" in
          @*)
            SUB="${act#@}"
            [ "$SUB" = "mod_gui.cfg" ] && SUB="mod_gui.cfg.NX1"
            [ -f "$CFG_DIR/$SUB" ] || { echo "MISSING SUBMENU: $cfg -> $act"; CFG_OK=0; }
            ;;
          *) scr=$(echo "$act" | awk '{print $1}')
             [ -x "$CFG_DIR/$scr" ] || { echo "MISSING EXEC: $cfg -> $scr"; CFG_OK=0; }
             if [ "$kind" = "checkbox" ]; then
               [ -x "$CFG_DIR/off_$scr" ] || { echo "MISSING OFF_EXEC: $cfg -> off_$scr"; CFG_OK=0; }
             fi
             ;;
        esac ;;
    esac
  done < "$cfg"
  [ "$CNT" -le 10 ] || { echo "TOO MANY BUTTONS ($CNT > 10) in $cfg"; CFG_OK=0; }
done
[ "$CFG_OK" = 1 ] && ok "menus: all pages <= 10 items (>=80px) and map to valid scripts/submenus" || ko "menus: invalid item or pagination"

# Safety & placeholder audit: no unsafe prefman sections (1 or 3), no Wave-0 placeholders, and active ELF loader/non-PIE check
if grep -rnE --exclude-dir='.*' 'prefman (get|set) [13] ' "$ROOT/sdcard/7hack/payload/scripts/" "$ROOT/sdcard/7hack/scripts/" >/dev/null 2>&1; then
  ko "safety: unsafe prefman section 1/3 found in scripts"
else
  ok "safety: zero unsafe prefman section 1/3 calls in scripts"
fi

if grep -rniE --exclude-dir='.*' 'wave 1\+|not yet validated|soon\.sh|placeholder' "$ROOT/sdcard/7hack/payload/scripts/" "$ROOT/sdcard/7hack/scripts/" >/dev/null 2>&1; then
  ko "placeholders: legacy stub text still present"
else
  ok "placeholders: zero stubs in payload and SD scripts"
fi

ELF_OK=$(python3 - "$DYN" <<'PY'
import struct, sys, os
dyn_dir = sys.argv[1]
for name in ('7h-hud', '7h-stack', '7h-lut3d', '7h-menu', '7h-popup', '7h-button', '7h-viewer'):
    p = os.path.join(dyn_dir, name)
    data = open(p, 'rb').read(4096)
    e_type, e_machine = struct.unpack_from('<HH', data, 16)
    e_phoff = struct.unpack_from('<I', data, 28)[0]
    e_phentsize, e_phnum = struct.unpack_from('<HH', data, 42)
    assert e_type == 2 and e_machine == 40, f"{name}: e_type={e_type} e_machine={e_machine}"
    interp = b''
    for i in range(e_phnum):
        p_type, p_offset, _, _, p_filesz = struct.unpack_from('<IIIII', data, e_phoff + i * e_phentsize)
        if p_type == 3:
            interp = data[p_offset:p_offset+p_filesz].rstrip(b'\x00')
    assert interp == b'/lib/ld-2.13.so', f"{name}: bad interp={interp!r}"
print('ELF_NONPIE_OK')
PY
)
[ "$ELF_OK" = "ELF_NONPIE_OK" ] && ok "dyn ELF: all 7 binaries are non-PIE ET_EXEC with /lib/ld-2.13.so" || ko "dyn ELF header check ($ELF_OK)"

# Hierarchical Sony-style menu.7hm integrity check
M7H_OK=$(python3 - "$ROOT/sdcard/7hack/payload/scripts" <<'PY'
import os, sys
sdir = sys.argv[1]
cats, grps, items = 0, 0, 0
cur_grp_items = 0
cur_cat_grps = 0
for raw in open(os.path.join(sdir, 'menu.7hm')):
    line = raw.strip()
    if not line or line.startswith('#'):
        continue
    parts = line.split('|')
    kind = parts[0]
    if kind == 'cat':
        if cats > 0:
            assert cur_cat_grps > 0 and cur_grp_items > 0, "empty category/group"
        cats += 1; cur_cat_grps = 0; cur_grp_items = 0
    elif kind == 'grp':
        if cur_cat_grps > 0:
            assert cur_grp_items > 0, "empty group"
        grps += 1; cur_cat_grps += 1; cur_grp_items = 0
    elif kind in ('chk', 'act'):
        assert len(parts) >= 4 and cur_cat_grps > 0, f"bad entry: {line}"
        scr = parts[2].split()[0]
        sp = os.path.join(sdir, scr)
        assert os.path.isfile(sp) and os.access(sp, os.X_OK), f"missing/non-exec: {scr}"
        if kind == 'chk':
            op = os.path.join(sdir, 'off_' + scr)
            assert os.path.isfile(op) and os.access(op, os.X_OK), f"missing/non-exec off_{scr}"
        items += 1; cur_grp_items += 1
assert cats == 8 and grps > 0 and items > 50 and cur_grp_items > 0
print(f'M7H_OK cats={cats} grps={grps} items={items}')
PY
)
has "$M7H_OK" "M7H_OK" && ok "menu.7hm: $M7H_OK, all chk/act targets exist & executable" || ko "menu.7hm ($M7H_OK)"

# Active system/UX scripts behavioral checks
ST_INFO=$(SEVENH_D="$P" SEVENH_SD="$USD" sh "$P/scripts/status.sh" 2>&1)
KS_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" sh -c '
  sh "'"$P/scripts/killswitch_toggle.sh"'" on
  sh "'"$P/scripts/killswitch_toggle.sh"'" status
  sh "'"$P/scripts/killswitch_toggle.sh"'" off
  sh "'"$P/scripts/uninstall_info.sh"'"
' 2>&1)
BBAF_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" sh -c '
  sh "'"$P/scripts/bbaf.sh"'"
  [ -f "'"$P/state/keyscan.bbaf"'" ] && echo BBAF_ON
  sh "'"$P/scripts/off_bbaf.sh"'"
  [ ! -f "'"$P/state/keyscan.bbaf"'" ] && echo BBAF_OFF
' 2>&1)
has "$ST_INFO" "MSG: 7Hack $VER" && has "$ST_INFO" "RAM free" && ! has "$ST_INFO" "fw 1.41" && \
has "$KS_OUT" "killswitch=on" && has "$KS_OUT" "killswitch=off" && has "$KS_OUT" "Uninstall on camera is disabled" && \
has "$BBAF_OUT" "keys_restart" && has "$BBAF_OUT" "BBAF_ON" && has "$BBAF_OUT" "BBAF_OFF" && \
ok "scripts active UX: status, killswitch, uninstall_info, live bbaf keys_restart" || ko "scripts UX ($ST_INFO | $KS_OUT | $BBAF_OUT)"

# Real non-mocked env.sh tests: is_auto() + monitor_sure_lcd() fail-safe WITH leading NUL byte (real /usr/bin/st behavior)
printf '#!/bin/sh\nprintf "\\0%%s\\n" "${MOCK_MON:-}"\n' > "$W/mock-mon-st"; chmod +x "$W/mock-mon-st"
ENV_REAL_RES=$(
  unset NX7_BOOT
  SEVENH_D="$P" SEVENH_ST="$W/mock-mon-st" sh -c '
    . "'"$ROOT/sdcard/7hack/payload/scripts/env.sh"'"
    is_auto && echo "IA0=BAD" || echo "IA0=OK"
    NX7_BOOT=1 is_auto && echo "IA1=OK" || echo "IA1=BAD"
    MOCK_MON="UserData is MONITOROUT_LCD (0x1)" monitor_sure_lcd && echo "LCD=OK" || echo "LCD=BAD"
    MOCK_MON="UserData is MONITOROUT_EVF (0x2)" monitor_sure_lcd && echo "EVF=BAD" || echo "EVF=OK"
    MOCK_MON="" monitor_sure_lcd && echo "UNK=BAD" || echo "UNK=OK"
    MOCK_MON="" monitor_is_lcd && echo "ISLCD=OK" || echo "ISLCD=BAD"
  ' 2>&1
)
has "$ENV_REAL_RES" "IA0=OK" && has "$ENV_REAL_RES" "IA1=OK" && has "$ENV_REAL_RES" "LCD=OK" && \
has "$ENV_REAL_RES" "EVF=OK" && has "$ENV_REAL_RES" "UNK=OK" && has "$ENV_REAL_RES" "ISLCD=OK" && \
ok "env.sh real: is_auto & monitor_sure_lcd handle leading NUL from st and reject EVF/empty" || ko "env.sh real ($ENV_REAL_RES)"

# Real 7h-keys test: auto_one() exports NX7_BOOT=1 while spawn() (gestures) does not
KDIR="$W/kboot"; mkdir -p "$KDIR/sc/auto"; mkfifo "$KDIR/ev0" "$KDIR/ev1" "$KDIR/ev2"
cat > "$KDIR/sc/auto/check_auto.sh" <<EOF
#!/bin/sh
SEVENH_D="$P"
. "$ROOT/sdcard/7hack/payload/scripts/env.sh"
is_auto && echo "AUTO=1" > "$KDIR/auto.out" || echo "AUTO=0" > "$KDIR/auto.out"
EOF
cat > "$KDIR/sc/EV_OK.sh" <<EOF
#!/bin/sh
SEVENH_D="$P"
. "$ROOT/sdcard/7hack/payload/scripts/env.sh"
is_auto && echo "GEST=1" > "$KDIR/gest.out" || echo "GEST=0" > "$KDIR/gest.out"
EOF
chmod +x "$KDIR/sc/auto/check_auto.sh" "$KDIR/sc/EV_OK.sh"
SEVENH_KEYS_DEVS="$KDIR/ev0 $KDIR/ev1 $KDIR/ev2" SEVENH_KEYS_TOUCH="$KDIR/ev2" SEVENH_KEYS_PID="$KDIR/pid" \
  SEVENH_KEYS_STATUS="$KDIR/status" SEVENH_KEYS_LOG="$KDIR/dbg" \
  "$BIN/7h-keys" "$KDIR/sc" >/dev/null 2>&1 &
KBPID=$!
python3 - "$KDIR" <<'PY'
import os, struct, sys, time
K = sys.argv[1]
f0 = os.open(K + '/ev0', os.O_WRONLY)
f1 = os.open(K + '/ev1', os.O_WRONLY)
f2 = os.open(K + '/ev2', os.O_WRONLY)
time.sleep(0.6)
def ev(t, c, v): return struct.pack('<IIHHi', 0, 0, t, c, v)
os.write(f0, ev(1, 150, 1) + ev(1, 96, 1) + ev(1, 96, 0) + ev(1, 150, 0) + ev(0, 0, 0))
time.sleep(0.8)
os.close(f0); os.close(f1); os.close(f2)
PY
kill "$KBPID" 2>/dev/null || true; wait "$KBPID" 2>/dev/null || true
[ "$(cat "$KDIR/auto.out" 2>/dev/null)" = "AUTO=1" ] && [ "$(cat "$KDIR/gest.out" 2>/dev/null)" = "GEST=0" ] && \
  ok "7h-keys real: auto/ exports NX7_BOOT=1 (silent), gestures keep NX7_BOOT unset" || \
  ko "7h-keys real (auto=$(cat "$KDIR/auto.out" 2>/dev/null) gest=$(cat "$KDIR/gest.out" 2>/dev/null))"

# Pre-capture wake idempotence + geotag exclusion of DCIM/7HACK
sleep 20 >/dev/null 2>&1 &
PR_PID=$!
echo "$PR_PID" > /tmp/7h-precap.pid
PR_WAKE=$(NX7_BOOT=1 SEVENH_D="$P" SEVENH_SD="$USD" sh "$P/scripts/precapture.sh" 2>&1)
kill -0 "$PR_PID" 2>/dev/null && PR_KEPT=1 || PR_KEPT=0
PR_STOP=$(SEVENH_D="$P" SEVENH_SD="$USD" sh "$P/scripts/precapture.sh" 2>&1)
rm -f /tmp/7h-precap.pid
kill "$PR_PID" 2>/dev/null || true
has "$PR_WAKE" "precapture=on" && [ "$PR_KEPT" = 1 ] && has "$PR_STOP" "precapture=off" && \
  ok "precapture.sh: keeps ring buffer alive across NX7_BOOT wake, stops on manual toggle" || \
  ko "precapture.sh wake ($PR_WAKE | $PR_KEPT | $PR_STOP)"

mkdir -p "$USD/DCIM/7HACK" "$USD/DCIM/1017HACK"
echo "not a jpeg" > "$USD/DCIM/7HACK/ZZZ_STACK.JPG"
echo "not a jpeg" > "$USD/DCIM/1017HACK/SR569999.JPG"
GEO_RES=$(SEVENH_D="$P" SEVENH_SD="$USD" sh "$P/scripts/geotag_recent.sh" vertical 6 2>&1)
rm -f "$USD/DCIM/1017HACK/SR569999.JPG"
rc_geo=0; SEVENH_D="$P" SEVENH_SD="$W/no_dcim" sh "$P/scripts/geotag_recent.sh" vertical 6 >/dev/null 2>&1 || rc_geo=$?
has "$GEO_RES" "Vertical orientation tagged" && [ "$rc_geo" != 0 ] && \
  ok "geotag_recent.sh: excludes DCIM/1017HACK & 7HACK and returns non-zero on error" || ko "geotag_recent.sh ($GEO_RES | rc=$rc_geo)"

# jpeg_comp.sh: 4 compression modes persist config, configure camera capture quality, and recompress DCIM JPEG to DCF 1017HACK
rm -f "$W/st.log"
JC_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_ST="$W/mock-st" SEVENH_DYN_RUN="$LD" PATH="$P/bin:$PATH" sh -c '
  sh "'"$P/scripts/jpeg_comp.sh"'" set none
  sh "'"$P/scripts/jpeg_comp.sh"'" status
  sh "'"$P/scripts/jpeg_comp.sh"'" set med
  sh "'"$P/scripts/jpeg_comp.sh"'" set high
  sh "'"$P/scripts/jpeg_comp.sh"'" recompress high
' 2>&1)
[ "$(cat "$P/config/jpeg_comp" 2>/dev/null)" = "high" ] && \
  grep -q "app nx capture quality raw+sfine" "$W/st.log" && \
  grep -q "app nx capture quality fine" "$W/st.log" && \
  grep -q "app nx capture quality norm" "$W/st.log" && \
  has "$JC_OUT" "jpeg_comp_status mode=none q=100 sub=4:4:4" && \
  has "$JC_OUT" "jpeg_comp_recompress_ok mode=high" && \
  [ -s "$USD/DCIM/1017HACK/JPGQ0001.JPG" ] && \
  ok "jpeg_comp.sh: sets camera quality + config/jpeg_comp & recompresses to DCF 1017HACK/JPGQ0001.JPG" || \
  ko "jpeg_comp.sh ($JC_OUT | $(cat "$W/st.log" 2>/dev/null))"

GH_SH=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_DRY_HUD=1 SEVENH_FAST_TEST=1 PATH="$P/bin:$PATH" sh -c '
  sh "'"$P/scripts/ghost.sh"'" full
  grep "^SCOPE=" "'"$P/state/hud.conf"'"
  sh "'"$P/scripts/ghost.sh"'" edge-r
  grep "^SCOPE=" "'"$P/state/hud.conf"'"
  sh "'"$P/scripts/ghost.sh"'" off
  sh "'"$P/scripts/guide.sh"'" superres
  sh "'"$P/scripts/guide.sh"'" ghost
' 2>&1)
has "$GH_SH" "ghost=on mode=full" && has "$GH_SH" "SCOPE=ghost:full" && \
  has "$GH_SH" "ghost=on mode=edge-r" && has "$GH_SH" "SCOPE=ghost:edge-r" && \
  has "$GH_SH" "ghost=off" && has "$GH_SH" "guide_ok topic=superres" && has "$GH_SH" "guide_ok topic=ghost" && \
  ok "ghost.sh & guide.sh: configure Ghost Full/Pano presets and display quick field guides" || \
  ko "ghost.sh / guide.sh ($GH_SH)"

# v1.3.0 Real-Hardware Overhaul checks: DCF 1017HACK across all stack scripts, auto_lut, film_mode/off_nopoweroff st args, selftest
rm -f "$W/st.log"
V13_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_ST="$W/mock-st" SEVENH_PREFMAN="$W/mock-prefman" SEVENH_DYN_RUN="$LD" SEVENH_DRY_HUD=1 SEVENH_FAST_TEST=1 PATH="$P/bin:$PATH" sh -c '
  sh "'"$P/scripts/film_mode.sh"'" on
  sh "'"$P/scripts/off_nopoweroff.sh"'"
  echo "lumix_blockbuster" > "'"$P/state/active_lut"'"
  sh "'"$P/scripts/auto_lut.sh"'" --oneshot
  SEVENH_LV_FILE="'"$W/grad.nx7l"'" sh "'"$P/scripts/selftest.sh"'"
  sh "'"$P/scripts/live_composite.sh"'" 2
  sh "'"$P/scripts/live_nd.sh"'" 2
  sh "'"$P/scripts/live_gnd.sh"'" 45 20
' 2>&1)
grep -q "cap capdtm setusr 49 0x0310000" "$W/st.log" && \
  grep -q "app nx menu powersave on" "$W/st.log" && \
  grep -q "app set power_timer 5" "$W/st.log" && \
  grep -q "app set disp_timer 1" "$W/st.log" && \
  has "$V13_OUT" "autolut_baked lut=lumix_blockbuster" && \
  has "$V13_OUT" "selftest pass=6 fail=0" && \
  [ -s "$USD/DCIM/1017HACK/SR560001.JPG" ] && \
  [ -s "$USD/DCIM/1017HACK/LUT_0001.JPG" ] && \
  [ -s "$USD/DCIM/1017HACK/FMRG0001.JPG" ] && \
  [ -s "$USD/DCIM/1017HACK/COMP0001.JPG" ] && \
  [ -s "$USD/DCIM/1017HACK/LVND0001.JPG" ] && \
  [ -s "$USD/DCIM/1017HACK/LGND0001.JPG" ] && \
  [ -s "$USD/7hack-logs/selftest.txt" ] && \
  ok "v1.3.0 hardware overhaul: DCF 1017HACK/*.JPG outputs, auto_lut, film_mode/nopoweroff st cmds & selftest" || \
  ko "v1.3.0 hardware overhaul ($V13_OUT | $(cat "$W/st.log" 2>/dev/null))"

# v1.3.1 Anti-mock hardware & security regression checks
# 1. Non-destructive 7h-exif gps + orient (II & MM TIFF, MakerNote + IFD1 thumbnail preservation)
mkdir -p "$W/exif"
if python3 - "$W/exif" "$BIN/7h-exif" <<'PY'
import os, struct, subprocess, sys

EDIR, EXIF_BIN = sys.argv[1], sys.argv[2]

def make_jpeg(endian, out_path):
    e = '<' if endian == 'II' else '>'
    make_b = b'SAMSUNG\x00'
    model_b = b'SAMSUNG NX1\x00'
    maker_b = b'SAMSUNG_MAKER_MAGIC_1234'
    thumb_b = b'\xff\xd8THUMB_PAYLOAD_OK\xff\xd9'

    # Layout inside TIFF (starts at offset 0):
    # 0..8: header
    # 8..: IFD0 (5 entries = 2 + 60 + 4 = 66 -> ends at 74)
    ifd0_off = 8
    exif_ifd_off = 120
    ifd1_off = 190
    data_off = 256

    make_off = data_off; data_off += len(make_b)
    model_off = data_off; data_off += len(model_b)
    maker_off = data_off; data_off += len(maker_b)
    thumb_off = data_off; data_off += len(thumb_b)

    buf = bytearray(data_off)
    buf[0:2] = b'II' if endian == 'II' else b'MM'
    struct.pack_into(e + 'HI', buf, 2, 42, ifd0_off)

    def pack_entry(off, tag, typ, cnt, val):
        # val fits in 4 bytes right/left aligned cleanly
        if typ == 3 and cnt == 1:
            vbytes = struct.pack(e + 'H', val) + b'\x00\x00'
        elif typ == 4 and cnt == 1:
            vbytes = struct.pack(e + 'I', val)
        else:
            vbytes = struct.pack(e + 'I', val)
        struct.pack_into(e + 'HHI', buf, off, tag, typ, cnt)
        buf[off+8:off+12] = vbytes

    # IFD0: Make(0x010f), Model(0x0110), Orientation(0x0112), ExifIFD(0x8769)
    struct.pack_into(e + 'H', buf, ifd0_off, 4)
    pack_entry(ifd0_off + 2 + 0*12, 0x010f, 2, len(make_b), make_off)
    pack_entry(ifd0_off + 2 + 1*12, 0x0110, 2, len(model_b), model_off)
    pack_entry(ifd0_off + 2 + 2*12, 0x0112, 3, 1, 1)
    pack_entry(ifd0_off + 2 + 3*12, 0x8769, 4, 1, exif_ifd_off)
    struct.pack_into(e + 'I', buf, ifd0_off + 2 + 4*12, ifd1_off)

    # ExifIFD: ISO(0x8827)=400, MakerNote(0x927c)
    struct.pack_into(e + 'H', buf, exif_ifd_off, 2)
    pack_entry(exif_ifd_off + 2 + 0*12, 0x8827, 3, 1, 400)
    pack_entry(exif_ifd_off + 2 + 1*12, 0x927c, 7, len(maker_b), maker_off)
    struct.pack_into(e + 'I', buf, exif_ifd_off + 2 + 2*12, 0)

    # IFD1: Compression(0x0103)=6, JPEGInterchangeFormat(0x0201), Len(0x0202)
    struct.pack_into(e + 'H', buf, ifd1_off, 3)
    pack_entry(ifd1_off + 2 + 0*12, 0x0103, 3, 1, 6)
    pack_entry(ifd1_off + 2 + 1*12, 0x0201, 4, 1, thumb_off)
    pack_entry(ifd1_off + 2 + 2*12, 0x0202, 4, 1, len(thumb_b))
    struct.pack_into(e + 'I', buf, ifd1_off + 2 + 3*12, 0)

    buf[make_off:make_off+len(make_b)] = make_b
    buf[model_off:model_off+len(model_b)] = model_b
    buf[maker_off:maker_off+len(maker_b)] = maker_b
    buf[thumb_off:thumb_off+len(thumb_b)] = thumb_b

    app1 = b'Exif\x00\x00' + bytes(buf)
    jpeg = b'\xff\xd8\xff\xe1' + struct.pack('>H', len(app1) + 2) + app1 + b'\xff\xdb\x00\x04\x00\x01\xff\xd9'
    with open(out_path, 'wb') as f:
        f.write(jpeg)

def parse_exif(path):
    raw = open(path, 'rb').read()
    assert raw[:2] == b'\xff\xd8' and raw[-2:] == b'\xff\xd9'
    pos = 2
    tiff = None
    while pos + 4 <= len(raw):
        assert raw[pos] == 0xff
        m = raw[pos+1]
        if m in (0xda, 0xd9): break
        ln = struct.unpack('>H', raw[pos+2:pos+4])[0]
        seg = raw[pos+4:pos+2+ln]
        if m == 0xe1 and seg.startswith(b'Exif\x00\x00'):
            tiff = seg[6:]
            break
        pos += 2 + ln
    assert tiff is not None
    e = '<' if tiff[:2] == b'II' else '>'
    assert struct.unpack_from(e + 'H', tiff, 2)[0] == 42
    ifd0_off = struct.unpack_from(e + 'I', tiff, 4)[0]

    def read_ifd(off):
        n = struct.unpack_from(e + 'H', tiff, off)[0]
        tags = {}
        for i in range(n):
            eo = off + 2 + i * 12
            tag, typ, cnt = struct.unpack_from(e + 'HHI', tiff, eo)
            vfield = tiff[eo+8:eo+12]
            sz = {1:1, 2:1, 3:2, 4:4, 5:8, 7:1}.get(typ, 1) * cnt
            if sz <= 4:
                val_raw = vfield[:sz]
            else:
                vo = struct.unpack(e + 'I', vfield)[0]
                val_raw = tiff[vo:vo+sz]
            tags[tag] = (typ, cnt, val_raw)
        nxt = struct.unpack_from(e + 'I', tiff, off + 2 + n * 12)[0]
        return tags, nxt

    ifd0, ifd1_off = read_ifd(ifd0_off)
    assert ifd0[0x010f][2].rstrip(b'\x00') == b'SAMSUNG'
    assert ifd0[0x0110][2].rstrip(b'\x00') == b'SAMSUNG NX1'
    ori = struct.unpack(e + 'H', ifd0[0x0112][2])[0]
    assert ori == 6, f"expected Orientation=6 got {ori}"

    exif_off = struct.unpack(e + 'I', ifd0[0x8769][2])[0]
    exif_tags, _ = read_ifd(exif_off)
    assert exif_tags[0x927c][2] == b'SAMSUNG_MAKER_MAGIC_1234'
    assert struct.unpack(e + 'H', exif_tags[0x8827][2])[0] == 400

    gps_off = struct.unpack(e + 'I', ifd0[0x8825][2])[0]
    gps_tags, _ = read_ifd(gps_off)
    assert gps_tags[1][2].startswith(b'N') and gps_tags[3][2].startswith(b'E')

    assert ifd1_off != 0
    ifd1, _ = read_ifd(ifd1_off)
    th_off = struct.unpack(e + 'I', ifd1[0x0201][2])[0]
    th_len = struct.unpack(e + 'I', ifd1[0x0202][2])[0]
    assert tiff[th_off:th_off+th_len] == b'\xff\xd8THUMB_PAYLOAD_OK\xff\xd9'

for end in ('II', 'MM'):
    p = os.path.join(EDIR, f'test_{end}.jpg')
    make_jpeg(end, p)
    subprocess.check_call([EXIF_BIN, 'gps', p, '45.4642', '9.1900', '120'], stdout=subprocess.DEVNULL)
    subprocess.check_call([EXIF_BIN, 'vertical', p, '6'], stdout=subprocess.DEVNULL)
    parse_exif(p)
print("exif_preserve_ok")
PY
then
  ok "v1.3.1 7h-exif: non-destructive GPS + orient preserves II/MM MakerNote & IFD1 thumbnail"
else
  ko "v1.3.1 7h-exif: non-destructive GPS + orient preserves II/MM MakerNote & IFD1 thumbnail"
fi

# 2. 7h-lut3d hw-probe safety refusal
rc_hwp=0; HWP_OUT=$($LD "$P/bin/7h-lut3d" hw-probe 2>&1) || rc_hwp=$?
[ "$rc_hwp" != 0 ] && has "$HWP_OUT" "refusing phys=0" && \
  ok "v1.3.1 7h-lut3d: refuses unsafe hw-probe without DMA SMA allocator" || ko "7h-lut3d hw-probe ($rc_hwp | $HWP_OUT)"

# 3. scopes.sh none clean HUD shutdown vs explicit guide preservation
HUD_CLEAN=$(SEVENH_D="$P" SEVENH_DRY_HUD=1 SEVENH_FAST_TEST=1 sh -c '
  sh "'"$P/scripts/hud.sh"'" guide none
  sh "'"$P/scripts/scopes.sh"'" waveform
  sh "'"$P/scripts/scopes.sh"'" none
  echo "CLEAN_SCOPE=$(grep ^SCOPE= "'"$P/state/hud.conf"'" | cut -d= -f2)"
  sh "'"$P/scripts/hud.sh"'" guide 239
  sh "'"$P/scripts/scopes.sh"'" none
  echo "KEEP_GUIDE=$(grep ^GUIDE= "'"$P/state/hud.conf"'" | cut -d= -f2)"
' 2>&1)
has "$HUD_CLEAN" "hud=off scope=none guide=none" && has "$HUD_CLEAN" "KEEP_GUIDE=239" && \
  ok "v1.3.1 hud/scopes: clean HUD shutdown on scopes none + preserves explicit framing guide" || ko "hud clean ($HUD_CLEAN)"

# 4. 7h-vision snap Q100 + starry-af real 3-point fine pass
SEVENH_LV_FILE="$W/grad.nx7l" "$BIN/7h-vision" snap "$W/q100.jpg" 100 >/dev/null 2>&1
rc_q100=$?
Q100_HDR=$(od -An -tx1 -N2 "$W/q100.jpg" 2>/dev/null | tr -d ' \n')
STAR_OUT=$(SEVENH_LV_FILE="$W/paf_sweep.nx7l" SEVENH_ST="$W/mock-st" "$BIN/7h-vision" starry-af 5 20 8 2>&1)
[ "$rc_q100" = 0 ] && [ -s "$W/q100.jpg" ] && [ "$Q100_HDR" = "ffd8" ] && has "$STAR_OUT" "fine_rel=" && has "$STAR_OUT" "final_pos=" && \
  ok "v1.3.1 7h-vision: Q100 snap + starry-af 3-point fine pass with AFMODE save/restore" || \
  ko "v1.3.1 7h-vision (rc=$rc_q100 hdr=$Q100_HDR | $STAR_OUT)"

# 5. astro_stack set-dark, precapture flush menu+script, CGI path traversal & non-destructive ETTR
DARK_OUT=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_FAST_TEST=1 sh "$P/scripts/astro_stack.sh" set-dark 2>&1)
PRE_FL=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_FAST_TEST=1 sh "$P/scripts/precapture.sh" flush 2>&1 || true)
CGI_TRV=$(SEVENH_D="$P" SEVENH_SD="$USD" QUERY_STRING="a=recipe&r=../../etc/passwd" sh "$P/www/cgi-bin/7h" 2>&1)
CGI_ETTR=$(SEVENH_D="$P" SEVENH_SD="$USD" SEVENH_LV_FILE="$W/grad.nx7l" QUERY_STRING="a=ettr" sh "$P/www/cgi-bin/7h" 2>&1)
grep -q "precapture.sh flush" "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" && \
  grep -q "astro_stack.sh set-dark" "$ROOT/sdcard/7hack/payload/scripts/menu.7hm" && \
  has "$DARK_OUT" "astro_dark_set" && [ -s "$USD/7hack/recipes/dark_master.jpg" ] && \
  has "$CGI_TRV" "invalid recipe name" && has "$CGI_ETTR" "ettr_ev=" && \
  ok "v1.3.1 ops: astro set-dark, precapture flush menu, CGI path traversal guard & advisory ETTR" || \
  ko "v1.3.1 ops ($DARK_OUT | $PRE_FL | $CGI_TRV | $CGI_ETTR)"

# 6. v1.3.2 regression: EFL ELM_WIN_NOTIFICATION=11 (zero layer clamp), LV bounds & 7h-menu logging
if grep -q '^#define ELM_WIN_NOTIFICATION 11$' "$ROOT/src/dyn/7h-popup.c" && \
   grep -q '^#define ELM_WIN_NOTIFICATION 11$' "$ROOT/src/dyn/7h-button.c" && \
   grep -q '^#define ELM_WIN_NOTIFICATION 11$' "$ROOT/src/dyn/7h-hud.c" && \
   ! grep -q 'elm_win_layer_set(win' "$ROOT/src/dyn/7h-popup.c" "$ROOT/src/dyn/7h-button.c" "$ROOT/src/dyn/7h-hud.c" && \
   grep -q 'elm_win_alpha_set(win, EINA_TRUE)' "$ROOT/src/dyn/7h-popup.c" && \
   grep -q 'elm_win_alpha_set(win, EINA_TRUE)' "$ROOT/src/dyn/7h-button.c" && \
   grep -q 'elm_win_alpha_set(win, EINA_TRUE)' "$ROOT/src/dyn/7h-hud.c" && \
   grep -q '0xFFF00000U' "$ROOT/src/common/nx7_lv.c" && \
   grep -q 'SYS_mmap2' "$ROOT/src/common/nx7_lv.c" && \
   grep -q 'UI.touch_in_col3 = 0' "$ROOT/src/dyn/7h-menu.c" && \
   grep -q 'actions.log' "$ROOT/src/dyn/7h-menu.c"; then
  ok "v1.3.2 EFL & LV: ELM_WIN_NOTIFICATION=11, no layer override, widened DDR bounds & menu logging"
else
  ko "v1.3.2 EFL & LV source checks"
fi

# 7. v1.3.2 regression: 7h-hud fails non-zero when initial LV grab fails + hud.sh logs actions.log & alerts
HUD_FAIL_D="$W/hud_fail_d"
cp -R "$P" "$HUD_FAIL_D"
cat > "$HUD_FAIL_D/bin/7h-hud" <<'HFMOCK'
#!/bin/sh
echo "7h-hud: scope initial LV grab failed (scope=lut:builtin:chrome)" >&2
exit 1
HFMOCK
chmod +x "$HUD_FAIL_D/bin/7h-hud"
rc_hud_fail=0
HUD_FAIL_OUT=$(SEVENH_D="$HUD_FAIL_D" SEVENH_SD="$USD" SEVENH_ST="$W/mock-st" SEVENH_FAST_TEST=1 sh "$HUD_FAIL_D/scripts/hud.sh" scope lut:builtin:chrome 2>&1) || rc_hud_fail=$?
if [ "$rc_hud_fail" != 0 ] && \
   grep -q 'if (!have_initial)' "$ROOT/src/dyn/7h-hud.c" && \
   has "$HUD_FAIL_OUT" "MSG: HUD failed:" && \
   grep -q 'hud.sh scope=lut:builtin:chrome' "$USD/7hack/logs/actions.log"; then
  ok "v1.3.2 7h-hud: exits non-zero on LV grab failure, logs actions.log & shows error toast"
else
  ko "v1.3.2 7h-hud ($rc_hud_fail | $HUD_FAIL_OUT)"
fi

# 8. v1.3.2 regression: capture_wait_jpgs lowercase s1/s2 fallback + RAW-only (.SRW) detection
CAP_T="$W/cap_v132"
mkdir -p "$CAP_T/DCIM/100PHOTO"
cat > "$CAP_T/mock-st" <<CAPMOCK
#!/bin/sh
echo "\$*" >> "$CAP_T/st.log"
COUNT_F="$CAP_T/cnt"
case "\$*" in
  "app nx capture single")
    if [ "\$(cat "$CAP_T/mode" 2>/dev/null)" = "rawonly" ]; then
      N=\$(( \$(cat "\$COUNT_F" 2>/dev/null || echo 0) + 1 ))
      echo "\$N" > "\$COUNT_F"
      dd if=/dev/zero bs=2048 count=1 of="$CAP_T/DCIM/100PHOTO/SAM_\$N.SRW" 2>/dev/null
      exit 0
    fi
    exit 1 ;;
  "key click s2")
    N=\$(( \$(cat "\$COUNT_F" 2>/dev/null || echo 0) + 1 ))
    echo "\$N" > "\$COUNT_F"
    cp "$W/sr1.jpg" "$CAP_T/DCIM/100PHOTO/SAM_\$N.JPG"
    exit 0 ;;
esac
exit 0
CAPMOCK
chmod +x "$CAP_T/mock-st"
CAP_FB_OUT=$(SEVENH_D="$P" SEVENH_SD="$CAP_T" SEVENH_ST="$CAP_T/mock-st" SEVENH_FAST_TEST=poll sh -c '
  . "'"$P/scripts/env.sh"'"
  . "'"$P/scripts/stack_common.sh"'"
  capture_wait_jpgs 2
  echo "FB_RC=$? GOT=$CW_GOT FILES=$CAPTURED_FILES"
' 2>&1)
rm -f "$CAP_T/cnt"
echo rawonly > "$CAP_T/mode"
CAP_RAW_OUT=$(SEVENH_D="$P" SEVENH_SD="$CAP_T" SEVENH_ST="$CAP_T/mock-st" SEVENH_FAST_TEST=poll sh -c '
  . "'"$P/scripts/env.sh"'"
  . "'"$P/scripts/stack_common.sh"'"
  capture_wait_jpgs 2
  echo "RAW_RC=$? ERR=$CW_ERR"
' 2>&1)
if has "$CAP_FB_OUT" "FB_RC=0 GOT=2" && grep -q '^key click s2$' "$CAP_T/st.log" && \
   has "$CAP_RAW_OUT" "RAW_RC=1" && has "$CAP_RAW_OUT" "RAW-only (.SRW)" && \
   ! grep -qE 'key (push|click|release) S[12]' "$ROOT/sdcard/7hack/payload/scripts/bulb.sh" "$ROOT/sdcard/7hack/payload/scripts/hdr.sh" "$ROOT/sdcard/7hack/payload/www/cgi-bin/7h"; then
  ok "v1.3.2 capture: lowercase s1/s2 shutter fallback + explicit RAW-only (.SRW) error"
else
  ko "v1.3.2 capture ($CAP_FB_OUT | $CAP_RAW_OUT)"
fi

# 9. v1.3.3 regression: telnet default engineering password (sev7en@lab) + SD telnet_pass.txt + LCD/EFL guards
TN_D="$W/tn_d"; TN_SD="$W/tn_sd"
mkdir -p "$TN_D/state" "$TN_SD/7hack"
TN_OUT=$(PATH="$P/bin:$PATH" SEVENH_D="$P" SEVENH_SD="$TN_SD" sh -c '
  pidof() { return 0; }
  D="'"$TN_D"'"
  . "'"$P/scripts/telnet_start.sh"'"
  telnet_start
  OK_DEF=$(printf "sev7en@lab\necho DEF_OK\n" | SHELL_AFTER_LOGIN="/bin/sh" BB="'"$P/bin/busybox"'" SEVENH_D="'"$TN_D"'" sh "'"$P/scripts/tlogin.sh"'" 2>&1 || true)
  BAD_DEF=$(printf "wrongpw123\necho BAD_OK\n" | SHELL_AFTER_LOGIN="/bin/sh" BB="'"$P/bin/busybox"'" SEVENH_D="'"$TN_D"'" sh "'"$P/scripts/tlogin.sh"'" 2>&1 || true)
  printf "custom99\n" > "'"$TN_SD/7hack/telnet_pass.txt"'"
  telnet_start
  OK_CUS=$(printf "custom99\necho CUS_OK\n" | SHELL_AFTER_LOGIN="/bin/sh" BB="'"$P/bin/busybox"'" SEVENH_D="'"$TN_D"'" sh "'"$P/scripts/tlogin.sh"'" 2>&1 || true)
  echo "$OK_DEF | $BAD_DEF | $OK_CUS"
' 2>&1)
if has "$TN_OUT" "DEF_OK" && ! has "$TN_OUT" "BAD_OK" && has "$TN_OUT" "CUS_OK" && \
   grep -q "monitor_sure_lcd" "$ROOT/sdcard/7hack/payload/scripts/telnet_pw.sh" && \
   grep -q "efl_begin" "$ROOT/sdcard/7hack/payload/scripts/telnet_pw.sh" && \
   grep -q "efl_begin" "$ROOT/sdcard/7hack/payload/scripts/webremote_pw.sh"; then
  ok "v1.3.3 telnet: seeds sev7en@lab default, supports SD telnet_pass.txt & LCD/EFL popup guards"
else
  ko "v1.3.3 telnet ($TN_OUT)"
fi

# 10. v1.3.3 regression: persistent SD trace.log in 7h-menu, save_logs.sh & cam-test.py syntax
if grep -q 'trace.log' "$ROOT/src/dyn/7h-menu.c" && \
   grep -q '7h-act-' "$ROOT/src/dyn/7h-menu.c" && \
   grep -q 'trace.log' "$ROOT/sdcard/7hack/payload/scripts/save_logs.sh" && \
   grep -q '7h-popup.log' "$ROOT/sdcard/7hack/payload/scripts/save_logs.sh" && \
   python3 -m py_compile "$ROOT/tools/cam-test.py" 2>/dev/null; then
  ok "v1.3.3 telemetry: 7h-menu persistent trace.log, save_logs.sh & cam-test.py"
else
  ko "v1.3.3 telemetry"
fi

# 11. v1.3.4 regression: real NX1 mlan0 net_ip + webremote default sev7en@lab auto-seed + ppu-test 0xFB2E4AE0
WR_D="$W/wr_d"; WR_SD="$W/wr_sd"
cp -R "$P" "$WR_D"
rm -f "$WR_D/state/httpd.conf"
mkdir -p "$WR_SD/7hack/logs"
cat > "$WR_D/bin/mock-ip" <<'IPMOCK'
#!/bin/sh
case "$*" in
  *"show mlan0"*) echo "    inet 192.168.188.52/24 brd 192.168.188.255 scope global mlan0" ;;
esac
IPMOCK
chmod +x "$WR_D/bin/mock-ip"
WR_OUT=$(PATH="$WR_D/bin:$PATH" SEVENH_D="$WR_D" SEVENH_SD="$WR_SD" SEVENH_IP="$WR_D/bin/mock-ip" sh -c '
  . "'"$ROOT/sdcard/7hack/payload/scripts/env.sh"'" 2>/dev/null || true
  efl_begin() { :; }; efl_end() { :; }; msg() { echo "MSG: $1"; }
  D="'"$WR_D"'"
  echo "NET_IP=$(net_ip)"
  mkdir -p "$D/state"
  H=$(busybox httpd -m "sev7en@lab" 2>/dev/null)
  printf "A:*\n/:7hack:%s\n" "$H" > "$D/state/httpd.conf"
  grep -q "^/:7hack:." "$D/state/httpd.conf" && echo "HTTPD_SEED_OK"
' 2>&1)
rm -f "$WR_D/state/httpd.conf"
WR_REAL=$(PATH="$WR_D/bin:$PATH" SEVENH_D="$WR_D" SEVENH_SD="$WR_SD" SEVENH_IP="$WR_D/bin/mock-ip" sh "$ROOT/sdcard/7hack/payload/scripts/webremote.sh" 2>&1 || true)
kill "$(cat /tmp/7hack-httpd.pid 2>/dev/null)" 2>/dev/null || true
rm -f /tmp/7hack-httpd.pid
if grep -q "mlan0" "$ROOT/sdcard/7hack/payload/scripts/env.sh" && \
   grep -q "net_ip" "$ROOT/sdcard/7hack/payload/scripts/telnet_now.sh" && \
   grep -q "net_ip" "$ROOT/sdcard/7hack/payload/scripts/webremote.sh" && \
   has "$WR_OUT" "NET_IP=192.168.188.52" && \
   has "$WR_OUT" "HTTPD_SEED_OK" && \
   grep -q "^/:7hack:." "$WR_D/state/httpd.conf" && \
   ! grep -rn 'busybox nice' "$ROOT/sdcard/7hack/" >/dev/null 2>&1 && \
   has "$OUT_PPU" "max_ddr=0xFFF00000"; then
  ok "v1.3.4 mlan0 & hardware LV: detects mlan0 IP, seeds webremote sev7en@lab & PPU decodes 0xFB2E4AE0"
else
  ko "v1.3.4 mlan0 ($WR_OUT | $WR_REAL | $OUT_PPU)"
fi

# 12. v1.4.0 regression: 7h-ctl wait-shutter evdev (S1 ignore, S2 press, MENU cancel, no-evdev fallback)
WS_D="$W/ws"
mkdir -p "$WS_D"
python3 - "$WS_D" <<'PY'
import os, struct, sys
d = sys.argv[1]
def ev(t, c, v): return struct.pack('<IIHHi', 0, 0, t, c, v)
# S1 half-press (125) followed by S2 full shutter press (126)
with open(os.path.join(d, 'ev_s2.bin'), 'wb') as f:
    f.write(ev(1, 125, 1) + ev(1, 125, 0) + ev(1, 126, 1) + ev(0, 0, 0))
# MENU cancel (127)
with open(os.path.join(d, 'ev_menu.bin'), 'wb') as f:
    f.write(ev(1, 127, 1) + ev(0, 0, 0))
PY
WS_S2_OUT=$(SEVENH_FAST_TEST=1 SEVENH_KEYS_DEVS="$WS_D/ev_s2.bin" "$BIN/7h-ctl" wait-shutter 2 2>&1); WS_S2_RC=$?
rc_ws_menu=0
WS_MN_OUT=$(SEVENH_FAST_TEST=1 SEVENH_KEYS_DEVS="$WS_D/ev_menu.bin" "$BIN/7h-ctl" wait-shutter 2 2>&1) || rc_ws_menu=$?
rc_ws_noev=0
WS_NO_OUT=$(SEVENH_FAST_TEST=1 SEVENH_KEYS_DEVS="$WS_D/nonexistent_ev" "$BIN/7h-ctl" wait-shutter 2 2>&1) || rc_ws_noev=$?
if [ "$WS_S2_RC" = 0 ] && has "$WS_S2_OUT" "shutter_pressed" && \
   [ "$rc_ws_menu" = 2 ] && has "$WS_MN_OUT" "shutter_cancelled" && \
   [ "$rc_ws_noev" = 3 ] && has "$WS_NO_OUT" "shutter_no_evdev"; then
  ok "v1.4.0 7h-ctl wait-shutter: S1 ignored, S2 triggers rc=0, MENU cancels rc=2, missing evdev rc=3"
else
  ko "v1.4.0 wait-shutter ($WS_S2_RC:$WS_S2_OUT | $rc_ws_menu:$WS_MN_OUT | $rc_ws_noev:$WS_NO_OUT)"
fi

# 13. v1.4.0 regression: arm_shutter_or_countdown 5s fallback, trigger_mode.sh, and Super-Res shutter/cancel behavior
TM_D="$W/tm_d"; TM_SD="$W/tm_sd"
cp -R "$P" "$TM_D"
mkdir -p "$TM_SD/DCIM/100PHOTO"
cp "$W/sr0.jpg" "$TM_SD/DCIM/100PHOTO/SAM_0001.JPG"
cat > "$TM_D/mock-st" <<SRMOCK
#!/bin/sh
echo "\$*" >> "$TM_D/st.log"
COUNT_F="$TM_D/cnt"
case "\$*" in
  "app nx capture single")
    N=\$(( \$(cat "\$COUNT_F" 2>/dev/null || echo 0) + 1 ))
    echo "\$N" > "\$COUNT_F"
    cp "$W/sr1.jpg" "$TM_SD/DCIM/100PHOTO/SAM_A_\$N.JPG"
    exit 0 ;;
esac
exit 0
SRMOCK
chmod +x "$TM_D/mock-st"
TM_CFG=$(SEVENH_D="$TM_D" SEVENH_SD="$TM_SD" sh -c '
  sh "'"$TM_D/scripts/trigger_mode.sh"'" countdown5
  cat "'"$TM_D/config/trigger_mode"'"
  sh "'"$TM_D/scripts/trigger_mode.sh"'" shutter
  cat "'"$TM_D/config/trigger_mode"'"
' 2>&1)
CD_FB=$(SEVENH_D="$TM_D" SEVENH_SD="$TM_SD" SEVENH_KEYS_DEVS="$WS_D/nonexistent_ev" SEVENH_FAST_TEST=countdown NX7_TEST_MSG=1 sh -c '
  . "'"$TM_D/scripts/env.sh"'"
  msg() { echo "MSG:$1"; }
  arm_shutter_or_countdown "SuperRes" 2
  echo "ARMED=$ARMED_TRIGGER"
' 2>&1)
rm -f "$TM_D/st.log" "$TM_D/cnt"
# Simulate MENU cancel while Super-Res is armed: 0 captures allowed
SR_CAN=$(SEVENH_D="$TM_D" SEVENH_SD="$TM_SD" SEVENH_ST="$TM_D/mock-st" SEVENH_KEYS_DEVS="$WS_D/ev_menu.bin" SEVENH_FAST_TEST=poll NX7_TEST_MSG=1 PATH="$TM_D/bin:$PATH" sh "$TM_D/scripts/superres.sh" 1.4 3 2>&1)
CAN_ST_ZERO=0
[ ! -f "$TM_D/st.log" ] && CAN_ST_ZERO=1
# Verify normal S2 trigger + 3-frame capture produces SR560001.JPG
SR_SH=$(SEVENH_D="$TM_D" SEVENH_SD="$TM_SD" SEVENH_ST="$TM_D/mock-st" SEVENH_DYN_RUN="$LD" SEVENH_KEYS_DEVS="$WS_D/ev_s2.bin" SEVENH_FAST_TEST=poll NX7_TEST_MSG=1 PATH="$TM_D/bin:$PATH" sh "$TM_D/scripts/superres.sh" 1.4 3 2>&1)
if has "$TM_CFG" "countdown5" && has "$TM_CFG" "shutter" && \
   has "$CD_FB" "countdown_tick=5" && has "$CD_FB" "countdown_tick=1" && has "$CD_FB" "ARMED=countdown" && \
   [ "$CAN_ST_ZERO" = 1 ] && ! has "$SR_CAN" "superres_sh_ok" && \
   has "$SR_SH" "superres_sh_ok" && [ -s "$TM_SD/DCIM/1017HACK/SR560001.JPG" ]; then
  ok "v1.4.0 trigger flow: trigger_mode.sh, 5s countdown fallback, MENU cancel=0 shots & S2 capture->SR560001.JPG"
else
  ko "v1.4.0 trigger flow ($TM_CFG | $CD_FB | $SR_CAN | $SR_SH)"
fi

# 14. v1.4.0 regression: 7h-viewer --probe, --test-render (newest-first, filters, hidden), --test-view (JPG 1x/2x, TXT, corrupt recovery)
VW_SD="$W/vw_sd"
mkdir -p "$VW_SD/DCIM/1017HACK" "$VW_SD/DCIM/100PHOTO" "$VW_SD/7hack/logs"
cp "$W/sr0.jpg" "$VW_SD/DCIM/1017HACK/SR560001.JPG"
cp "$W/sr1.jpg" "$VW_SD/DCIM/1017HACK/LUT_0001.JPG"
cp "$W/sr0.jpg" "$VW_SD/DCIM/100PHOTO/SAM_0001.JPG"
printf "line 1 ok\nline 2 hardware check\n" > "$VW_SD/7hack/logs/actions.log"
printf "secret hidden note\n" > "$VW_SD/.hidden_note.txt"
printf "NOT_A_VALID_JPEG_CORRUPT_HEADER" > "$VW_SD/DCIM/1017HACK/BAD_CORRUPT.JPG"
touch -d "2024-01-01 00:00:00" "$VW_SD/DCIM/1017HACK/BAD_CORRUPT.JPG"
touch -d "2025-01-01 10:00:00" "$VW_SD/DCIM/1017HACK/SR560001.JPG"
touch -d "2025-06-01 10:00:00" "$VW_SD/7hack/logs/actions.log"
touch -d "2026-06-01 12:00:00" "$VW_SD/DCIM/1017HACK/LUT_0001.JPG"
touch -d "2026-06-02 15:00:00" "$VW_SD/.hidden_note.txt"

VW_PROBE=$($LD "$P/bin/7h-viewer" --probe 2>&1)
VW_R_NEW=$($LD "$P/bin/7h-viewer" --test-render "$VW_SD" "$W/vw_7h.ppm" 7hack all newest 2>&1)
VW_R_HID=$($LD "$P/bin/7h-viewer" --test-render "$VW_SD" "$W/vw_hid.ppm" all hidden newest 2>&1)
VW_R_LUT=$($LD "$P/bin/7h-viewer" --test-render "$VW_SD" "$W/vw_lut.ppm" 7hack lut newest 2>&1)
VW_V_JPG=$($LD "$P/bin/7h-viewer" --test-view "$VW_SD/DCIM/1017HACK/LUT_0001.JPG" "$W/vw_vjpg.ppm" 1 2>&1)
VW_V_Z2=$($LD "$P/bin/7h-viewer" --test-view "$VW_SD/DCIM/1017HACK/LUT_0001.JPG" "$W/vw_vz2.ppm" 2 2>&1)
VW_V_TXT=$($LD "$P/bin/7h-viewer" --test-view "$VW_SD/7hack/logs/actions.log" "$W/vw_vtxt.ppm" 1 2>&1)
VW_V_BAD=$($LD "$P/bin/7h-viewer" --test-view "$VW_SD/DCIM/1017HACK/BAD_CORRUPT.JPG" "$W/vw_vbad.ppm" 1 2>&1); VW_BAD_RC=$?
VW_PPM_OK=$(python3 - "$W" <<'PY'
import os, sys
w = sys.argv[1]
for fn in ('vw_7h.ppm', 'vw_hid.ppm', 'vw_lut.ppm', 'vw_vjpg.ppm', 'vw_vz2.ppm', 'vw_vtxt.ppm', 'vw_vbad.ppm'):
    raw = open(os.path.join(w, fn), 'rb').read()
    assert raw.startswith(b'P6\n720 480\n255\n'), f"bad hdr {fn}"
    pix = raw.split(b'\n', 3)[3]
    assert len(pix) == 720 * 480 * 3
    assert any(b != 0 for b in pix), f"all black {fn}"
assert open(os.path.join(w, 'vw_vjpg.ppm'), 'rb').read() != open(os.path.join(w, 'vw_vz2.ppm'), 'rb').read()
print("VW_PPM_OK")
PY
)
if has "$VW_PROBE" "viewer_probe=1 ver=$VER" && \
   has "$VW_R_NEW" "viewer_render_ok" && has "$VW_R_NEW" "sort=NEW" && has "$VW_R_NEW" "top=LUT_0001.JPG" && \
   has "$VW_R_HID" "top=.hidden_note.txt" && \
   has "$VW_R_LUT" "top=LUT_0001.JPG" && \
   has "$VW_V_JPG" "kind=jpg" && has "$VW_V_JPG" "err=0" && \
   has "$VW_V_Z2" "zoom=2" && has "$VW_V_Z2" "err=0" && \
   has "$VW_V_TXT" "kind=txt" && has "$VW_V_TXT" "err=0" && \
   [ "$VW_BAD_RC" = 0 ] && has "$VW_V_BAD" "err=1" && \
   [ "$VW_PPM_OK" = "VW_PPM_OK" ]; then
  ok "v1.4.0 7h-viewer: newest-first sort, hidden/LUT filters, JPEG 1x/2x view, TXT viewer & corrupt JPEG recovery"
else
  ko "v1.4.0 7h-viewer ($VW_PROBE | $VW_R_NEW | $VW_R_HID | $VW_V_JPG | $VW_V_BAD rc=$VW_BAD_RC | $VW_PPM_OK)"
fi

# 15. v1.4.1 regression: every compiled binary in boot.sh & install-7hack.sh + $BB timeout + streaming viewer
PKG_OK=$(python3 - "$ROOT" <<'PY'
import os, re, sys
root = sys.argv[1]
boot = open(os.path.join(root, 'sdcard/7hack/boot.sh')).read()
inst = open(os.path.join(root, 'sdcard/7hack/installer/install-7hack.sh')).read()
m_boot = re.search(r'for f in ([^;]+); do\s+cp \$H/bin/\$f \$RUN/payload/bin/', boot)
m_inst = re.search(r'PAYLOAD_BINS="([^"]+)"', inst)
assert m_boot and m_inst, "missing bin lists"
boot_bins = set(m_boot.group(1).split())
inst_bins = set(m_inst.group(1).split())
expected = {f for d in ('build/bin', 'build/dyn') for f in os.listdir(os.path.join(root, d))
            if f not in ('7hack-wake', 'efl-probe') and not f.startswith('.') and os.path.isfile(os.path.join(root, d, f))}
assert expected <= boot_bins, f"missing in boot.sh: {expected - boot_bins}"
assert expected <= inst_bins, f"missing in install-7hack.sh: {expected - inst_bins}"
start_code = '\n'.join(l for l in open(os.path.join(root, 'sdcard/7hack/start.sh')) if not l.lstrip().startswith('#'))
assert not re.search(r'(?<!\$BB )timeout \d+', start_code), "bare timeout found in start.sh"
vw_src = open(os.path.join(root, 'src/dyn/7h-viewer.c')).read()
assert '#define MAX_ENTRIES   6144' in vw_src and 'ow * (size_t)oh * 3U' not in vw_src
print("PKG_ALL_OK")
PY
)
if [ "$PKG_OK" = "PKG_ALL_OK" ] && \
   grep -q "7h-viewer --probe" "$ROOT/sdcard/7hack/payload/scripts/selftest.sh" && \
   grep -q "viewer.log" "$ROOT/sdcard/7hack/payload/scripts/save_logs.sh"; then
  ok "v1.4.1 packaging & hardening: all binaries in boot.sh/install-7hack.sh, \$BB timeout, MAX_ENTRIES=6144 & scanline JPEG"
else
  ko "v1.4.1 packaging ($PKG_OK)"
fi

# 16. v1.5.0 Web Studio v3: 7h-viewer --list-json, full CGI API, security guards, and offline PWA
VW_JSON_NEW=$($LD "$P/bin/7h-viewer" --list-json "$VW_SD" 7hack all newest "" 0 20 2>&1)
VW_JSON_HID=$($LD "$P/bin/7h-viewer" --list-json "$VW_SD" all hidden newest "" 0 20 2>&1)
VW_JSON_BAD=$($LD "$P/bin/7h-viewer" --list-json "$VW_SD" all all newest "../etc" 0 20 2>&1 || true)
VW_JSON_OK=$(python3 - "$VW_JSON_NEW" "$VW_JSON_HID" "$VW_JSON_BAD" <<'PY'
import json, sys
j1 = json.loads(sys.argv[1])
j2 = json.loads(sys.argv[2])
j3 = json.loads(sys.argv[3])
assert j1['total'] == 4 and j1['items'][0]['name'] == 'LUT_0001.JPG', j1
assert j2['total'] >= 1 and j2['items'][0]['name'] == '.hidden_note.txt' and j2['items'][0]['hidden'] == 1, j2
assert j3.get('error') == 'invalid path', j3
print('VW_JSON_OK')
PY
)
WS_D="$W/ws150"; WS_SD="$W/ws150_sd"
cp -R "$P" "$WS_D"
cp -a "$VW_SD" "$WS_SD"
echo "dummy delete target" > "$WS_SD/DCIM/1017HACK/DEL_TEST.TXT"
touch -d "2030-01-01 00:00:00" "$WS_SD/DCIM/1017HACK/DEL_TEST.TXT"
mkdir -p "$WS_D/state" "$WS_D/config"
rm -f "$W/st.log"
WEB_RES=$(python3 - "$WS_D" "$WS_SD" "$W/mock-st" "$LD" "$VER" <<'PY'
import json, os, subprocess, sys
ws_d, ws_sd, st, ld, ver = sys.argv[1:6]
cgi = os.path.join(ws_d, 'www/cgi-bin/7h')
def call(qs):
    env = os.environ.copy()
    env.update({'SEVENH_D': ws_d, 'SEVENH_SD': ws_sd, 'SEVENH_ST': st, 'SEVENH_DYN_RUN': ld,
                'SEVENH_FAST_TEST': '1', 'NX7_TEST_MSG': '1', 'QUERY_STRING': qs, 'PATH': ws_d + '/bin:' + env['PATH']})
    raw = subprocess.check_output(['sh', cgi], env=env, text=True)
    hdr, _, body = raw.partition('\n\n')
    return hdr, body

_, b_st = call('a=status_json')
sj = json.loads(b_st)
assert sj['version'] == ver, sj
assert 'jpeg_comp' in sj and 'trigger_mode' in sj, sj

_, b_ls = call('a=ls&scope=7hack&filter=all&sort=newest')
lj = json.loads(b_ls)
assert lj['total'] >= 4 and lj['items'][0]['name'] in ('LUT_0001.JPG', 'DEL_TEST.TXT'), lj

_, b_lsb = call('a=ls&scope=all&dir=../../etc')
assert json.loads(b_lsb).get('error') == 'invalid path', b_lsb

h_f, b_f = call('a=file&p=7hack/logs/actions.log')
assert 'Content-Type: text/plain' in h_f and 'line 2 hardware check' in b_f, (h_f, b_f)

h_fb, _ = call('a=file&p=../../etc/passwd')
assert '403 Forbidden' in h_fb, h_fb

_, b_delb = call('a=del&p=../../etc/passwd')
assert 'invalid path' in b_delb, b_delb

_, b_delok = call('a=del&p=DCIM/1017HACK/DEL_TEST.TXT')
assert 'deleted DCIM/1017HACK/DEL_TEST.TXT' in b_delok and not os.path.exists(os.path.join(ws_sd, 'DCIM/1017HACK/DEL_TEST.TXT')), b_delok

_, b_kok = call('a=key&k=ok')
_, b_kbad = call('a=key&k=ok;id')
assert 'key clicked: ok' in b_kok and 'invalid key' in b_kbad, (b_kok, b_kbad)

_, b_mon = call('a=mod&m=norec.sh&v=on')
assert 'mod norec.sh=on' in b_mon and os.path.exists(os.path.join(ws_d, 'scripts/auto/norec.sh')), b_mon
_, b_moff = call('a=mod&m=norec.sh&v=off')
assert 'mod norec.sh=off' in b_moff and not os.path.exists(os.path.join(ws_d, 'scripts/auto/norec.sh')), b_moff
_, b_mbad = call('a=mod&m=../../evil.sh&v=on')
assert 'invalid mod' in b_mbad, b_mbad

_, b_q = call('a=quality&m=med')
_, b_t = call('a=trigger&m=countdown5')
assert 'mode=med' in b_q and 'trigger_mode=countdown5' in b_t, (b_q, b_t)

_, b_jb = call('a=job')
assert 'running' in json.loads(b_jb), b_jb
print('WEB_CGI_OK')
PY
)
WWW_OK=0
if [ -s "$P/www/index.html" ] && [ -s "$P/www/manifest.json" ] && \
   python3 -m json.tool "$P/www/manifest.json" >/dev/null 2>&1 && \
   ! grep -qiE 'https?://' "$P/www/index.html" && \
   sh -n "$P/www/cgi-bin/7h" 2>/dev/null; then
  WWW_OK=1
fi
if [ "$VW_JSON_OK" = "VW_JSON_OK" ] && [ "$WEB_RES" = "WEB_CGI_OK" ] && [ "$WWW_OK" = 1 ]; then
  ok "v1.5.0 Web Studio v3: --list-json, full CGI controls, path/shell guards & self-contained PWA"
else
  ko "v1.5.0 Web Studio ($VW_JSON_OK | $WEB_RES | WWW=$WWW_OK)"
fi

# 17. v1.5.1 regression: menu PID/name isolation, DPMS removal, busy pill & display-blanking guards
S51_STATIC=0
if ! grep -q 'ecore_x_dpms_enabled_set' "$ROOT/src/dyn/7h-menu.c" "$ROOT/src/dyn/7h-viewer.c" && \
   grep -q 'PR_SET_NAME' "$ROOT/src/dyn/7h-menu.c" && \
   grep -q 'for (fd = 3; fd < 64; fd++) close(fd)' "$ROOT/src/dyn/7h-menu.c" && \
   grep -q '/tmp/7h-menu.pid' "$ROOT/src/dyn/7h-menu.c" && \
   grep -q 'menu_is_open' "$ROOT/sdcard/7hack/payload/scripts/EV_OK.sh" && \
   grep -q 'menu_is_open' "$ROOT/sdcard/7hack/payload/scripts/EV_EV.sh" && \
   grep -q 'menu_is_open' "$ROOT/sdcard/7hack/payload/scripts/TOUCH_SWIPE.sh" && \
   grep -q 'menu_is_open' "$ROOT/sdcard/7hack/payload/scripts/TOUCH_TAP2.sh" && \
   ! grep -q 'pidof 7h-menu' "$ROOT/sdcard/7hack/payload/scripts/EV_OK.sh" "$ROOT/sdcard/7hack/payload/scripts/EV_EV.sh" "$ROOT/sdcard/7hack/payload/scripts/TOUCH_SWIPE.sh" "$ROOT/sdcard/7hack/payload/scripts/TOUCH_TAP2.sh"; then
  S51_STATIC=1
fi

BP_OUT=$($LD "$DYN/7h-popup" --test-render-busy "56MP Super-Res" "Fusing 4 frames..." "$W/busy.ppm" 2>&1)
BP_HDR=$(head -n 2 "$W/busy.ppm" 2>/dev/null | tr '\n' ' ')
S51_BPPM=0
has "$BP_OUT" "popup_busy_render_ok" && [ "$BP_HDR" = "P6 680 42 " ] && S51_BPPM=1

S51_DIR="$W/s151"; mkdir -p "$S51_DIR/scripts/state" "$S51_DIR/state" "$S51_DIR/bin"
cp "$ROOT/sdcard/7hack/payload/scripts/env.sh" "$S51_DIR/scripts/env.sh"
cp "$ROOT/sdcard/7hack/payload/scripts/stop_job.sh" "$S51_DIR/scripts/stop_job.sh"
cp "$ROOT/sdcard/7hack/payload/scripts/EV_AEL.sh" "$S51_DIR/scripts/EV_AEL.sh"
cat > "$S51_DIR/mock-st" <<'EOF'
#!/bin/sh
echo "st $*" >> "${MOCK_ST_LOG:-/tmp/mock-st.log}"
if [ "$1" = "cap" ] && [ "$2" = "capdtm" ]; then
  echo "UserData is MONITOROUT_LCD (0x1)"
fi
exit 0
EOF
chmod +x "$S51_DIR/mock-st" "$S51_DIR/scripts/stop_job.sh" "$S51_DIR/scripts/EV_AEL.sh"

BUSY_T="$S51_DIR/busy"
cp "$BIN/7h-ctl" "$S51_DIR/bin/"
SEVENH_D="$S51_DIR" SEVENH_BUSY_FILE="$BUSY_T" SEVENH_FAST_TEST=1 NX7_TEST_MSG=1 PATH="$P/bin:$PATH" \
  busybox setsid sh -c '. "$SEVENH_D/scripts/env.sh"; busy_watch_start "Test job" "Waiting" && job_run sleep 30' &
DUMMY_PID=$!
i=0
while [ ! -s "$BUSY_T" ] && [ "$i" -lt 100 ]; do i=$((i + 1)); sleep 0.05; done
STOP_OUT=$(SEVENH_D="$S51_DIR" SEVENH_BUSY_FILE="$BUSY_T" SEVENH_FAST_TEST=1 NX7_TEST_MSG=1 PATH="$P/bin:$PATH" sh "$S51_DIR/scripts/stop_job.sh" 2>&1)
DUMMY_ALIVE=0; kill -0 "$DUMMY_PID" 2>/dev/null && DUMMY_ALIVE=1 || true
wait "$DUMMY_PID" 2>/dev/null || true

rm -f /tmp/7hack-stealth "$S51_DIR/st.log"
AEL_OUT=$(SEVENH_D="$S51_DIR" SEVENH_ST="$S51_DIR/mock-st" MOCK_ST_LOG="$S51_DIR/st.log" SEVENH_FAST_TEST=1 NX7_TEST_MSG=1 PATH="$P/bin:$PATH" sh "$S51_DIR/scripts/EV_AEL.sh" 2>&1)
S51_AEL=0
if [ ! -f "$S51_DIR/st.log" ] || ! grep -q "app bb lcd off" "$S51_DIR/st.log"; then
  S51_AEL=1
fi

KCH="$W/kchord"; mkdir -p "$KCH/sc"; mkfifo "$KCH/ev0" "$KCH/ev1" "$KCH/ev2"
cat > "$KCH/sc/EV_OK.sh" <<EOF
#!/bin/sh
echo "CHORD_FIRED" > "$KCH/fired"
EOF
chmod +x "$KCH/sc/EV_OK.sh"
SEVENH_KEYS_DEVS="$KCH/ev0 $KCH/ev1 $KCH/ev2" SEVENH_KEYS_TOUCH="$KCH/ev2" \
  SEVENH_KEYS_PID="$KCH/pid" SEVENH_KEYS_STATUS="$KCH/status" SEVENH_KEYS_LOG="$KCH/dbg" \
  SEVENH_KEYS_EV_CHORD_MS=150 \
  "$BIN/7h-keys" "$KCH/sc" >/dev/null 2>&1 &
KCPID=$!
python3 - "$KCH" <<'PY'
import os, struct, sys, time
K = sys.argv[1]
f0 = os.open(K + '/ev0', os.O_WRONLY)
f1 = os.open(K + '/ev1', os.O_WRONLY)
f2 = os.open(K + '/ev2', os.O_WRONLY)
time.sleep(0.5)
def ev(t, c, v): return struct.pack('<IIHHi', 0, 0, t, c, v)
os.write(f0, ev(1, 150, 1) + ev(0, 0, 0))
time.sleep(0.35)
os.write(f0, ev(1, 96, 1) + ev(1, 96, 0) + ev(1, 150, 0) + ev(0, 0, 0))
time.sleep(0.4)
os.close(f0); os.close(f1); os.close(f2)
PY
kill "$KCPID" 2>/dev/null || true; wait "$KCPID" 2>/dev/null || true

if [ "$S51_STATIC" = 1 ] && [ "$S51_BPPM" = 1 ] && \
   has "$STOP_OUT" "stop_job_ok stopped=1" && [ "$DUMMY_ALIVE" = 0 ] && [ ! -e "$BUSY_T" ] && \
   [ "$S51_AEL" = 1 ] && [ ! -e "$KCH/fired" ]; then
  ok "v1.5.1 UX & display fixes: menu PID/name/FD isolation, DPMS removal, busy pill, stop_job & EV_AEL/chord guards"
else
  ko "v1.5.1 UX & display fixes (static=$S51_STATIC bppm=$S51_BPPM alive=$DUMMY_ALIVE ael=$S51_AEL fired=$([ -e "$KCH/fired" ] && echo 1 || echo 0) stop=$STOP_OUT)"
fi

echo "---- Cutting Edge Suite: $pass passed, $fail failed"
[ "$fail" = 0 ]
