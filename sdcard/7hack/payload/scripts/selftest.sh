#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD_ROOT=${SEVENH_SD:-$SD}
ST=${SEVENH_ST:-/usr/bin/st}

mkdir -p "$SD_ROOT/7hack-logs"
REP="$SD_ROOT/7hack-logs/selftest.txt"
PASS=0
FAIL=0

{
  echo "=== 7Hack Hardware Self-Test $(cat "$D/VERSION" 2>/dev/null) ==="
  date 2>/dev/null || true

  # 1. MONITOROUT (raw vs NUL-stripped)
  RAW_MON=$("$ST" cap capdtm getusr MONITOROUT 2>/dev/null | tr '\0' '@' | tr -d '\r\n')
  if monitor_sure_lcd; then
    echo "[PASS] MONITOROUT=LCD (raw=${RAW_MON})"
    PASS=$((PASS + 1))
  else
    echo "[FAIL] MONITOROUT!=LCD (raw=${RAW_MON})"
    FAIL=$((FAIL + 1))
  fi

  # 2. DP PPU 0x20830000 Live-View grab + luma hist
  HIST_OUT=$("$D/bin/7h-vision" hist 2>&1)
  if echo "$HIST_OUT" | grep -q "mean_y="; then
    MY=$(echo "$HIST_OUT" | sed -n 's/.*mean_y=\([^ ]*\).*/\1/p')
    echo "[PASS] LV_TAP_0x20830000: $HIST_OUT"
    PASS=$((PASS + 1))
  else
    MY="fail"
    echo "[FAIL] LV_TAP_0x20830000: $HIST_OUT"
    FAIL=$((FAIL + 1))
  fi

  # 3. Focus position read
  FPOS=$("$D/bin/7h-ctl" focus pos 2>&1 | tr -d '\r\n')
  case "$FPOS" in
    ''|-1)
      echo "[WARN] AF_POS=${FPOS:-err} (manual lens or AF asleep)" ;;
    *[!0-9-]*)
      echo "[WARN] AF_POS=$FPOS" ;;
    *)
      echo "[PASS] AF_POS=$FPOS"
      PASS=$((PASS + 1)) ;;
  esac

  # 4. Dynamic ELF / EFL HUD probe
  if [ -n "$SEVENH_DYN_RUN" ]; then
    HUD_OUT=$($SEVENH_DYN_RUN "$D/bin/7h-hud" --probe 2>&1)
    STK_OUT=$($SEVENH_DYN_RUN "$D/bin/7h-stack" 2>&1 || true)
    VWR_OUT=$($SEVENH_DYN_RUN "$D/bin/7h-viewer" --probe 2>&1 || true)
  else
    HUD_OUT=$("$D/bin/7h-hud" --probe 2>&1)
    STK_OUT=$("$D/bin/7h-stack" 2>&1 || true)
    VWR_OUT=$("$D/bin/7h-viewer" --probe 2>&1 || true)
  fi
  if echo "$HUD_OUT" | grep -q "elm_init=1"; then
    echo "[PASS] 7h-hud --probe: $HUD_OUT"
    PASS=$((PASS + 1))
  else
    echo "[FAIL] 7h-hud --probe: $HUD_OUT"
    FAIL=$((FAIL + 1))
  fi

  # 5. 7h-stack + bitrate status
  if echo "$STK_OUT" | grep -q "superres"; then
    echo "[PASS] 7h-stack dynamic binary ok"
    PASS=$((PASS + 1))
  else
    echo "[FAIL] 7h-stack probe: $STK_OUT"
    FAIL=$((FAIL + 1))
  fi

  # 6. 7h-viewer --probe
  if echo "$VWR_OUT" | grep -q "viewer_probe=1"; then
    echo "[PASS] 7h-viewer --probe: $VWR_OUT"
    PASS=$((PASS + 1))
  else
    echo "[FAIL] 7h-viewer --probe: ${VWR_OUT:-missing}"
    FAIL=$((FAIL + 1))
  fi
  BR_OUT=$(NX7_BOOT=1 "$D/scripts/bitrate.sh" status 2>&1 | tr '\n' '; ')
  echo "[INFO] bitrate: $BR_OUT"
  echo "SUMMARY PASS=$PASS FAIL=$FAIL LV_Y=$MY AF=$FPOS"
} > "$REP" 2>&1

sync 2>/dev/null || true
echo "selftest pass=$PASS fail=$FAIL report=$REP"
msg "Self-Test: $PASS PASS, $FAIL FAIL (LV_Y=${MY:-?} AF=${FPOS:-?}). Log: 7hack-logs/selftest.txt" 6
