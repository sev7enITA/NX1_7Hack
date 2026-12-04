#!/usr/bin/env python3
"""Live Telnet runner and diagnostic harness for Samsung NX1 running 7Hack."""

import argparse
import base64
import concurrent.futures
import os
import re
import socket
import stat
import sys
import time

IAC = 255
DONT = 254
DO = 253
WONT = 252
WILL = 251
SB = 250
SE = 240


class NX1Telnet:
    """Minimal pure-stdlib Telnet client tailored for busybox telnetd + tlogin.sh."""

    def __init__(self, host, port=23, password="sev7en@lab", timeout=8.0):
        self.host = host
        self.port = port
        self.password = password
        self.timeout = timeout
        self.sock = None
        self.buf = b""

    def connect(self):
        self.sock = socket.create_connection((self.host, self.port), timeout=self.timeout)
        self.sock.settimeout(self.timeout)
        prompt = self._read_until(b"7Hack password:", timeout=self.timeout)
        if b"7Hack password:" not in prompt:
            raise RuntimeError(f"Expected password prompt, got: {prompt!r}")
        self.sock.sendall((self.password + "\n").encode("utf-8"))
        # Wait briefly for either denied message or interactive shell banner/prompt
        time.sleep(0.4)
        tail = self._drain(0.6)
        if b"denied" in tail:
            raise RuntimeError("Telnet authentication denied (check password)")
        # Switch to plain /bin/sh with echo off so echoed commands cannot mimic markers
        self.sock.sendall(b"exec /bin/sh\n")
        self._drain(0.35)
        self.sock.sendall(b"stty -echo 2>/dev/null || true\n")
        self._drain(0.35)

    def close(self):
        if self.sock is not None:
            try:
                self.sock.sendall(b"exit\n")
            except OSError:
                pass
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    def _strip_iac(self, data):
        out = bytearray()
        i = 0
        n = len(data)
        while i < n:
            b = data[i]
            if b == IAC and i + 1 < n:
                cmd = data[i + 1]
                if cmd in (WILL, WONT, DO, DONT) and i + 2 < n:
                    opt = data[i + 2]
                    if cmd == DO:
                        self.sock.sendall(bytes([IAC, WONT, opt]))
                    elif cmd == WILL:
                        self.sock.sendall(bytes([IAC, DONT, opt]))
                    i += 3
                    continue
                if cmd == SB:
                    j = i + 2
                    while j + 1 < n and not (data[j] == IAC and data[j + 1] == SE):
                        j += 1
                    i = j + 2 if j + 1 < n else n
                    continue
                i += 2
                continue
            out.append(b)
            i += 1
        return bytes(out)

    def _read_until(self, needle, timeout=10.0):
        end = time.monotonic() + timeout
        while needle not in self.buf:
            rem = end - time.monotonic()
            if rem <= 0:
                break
            self.sock.settimeout(min(rem, 1.0))
            try:
                chunk = self.sock.recv(4096)
            except socket.timeout:
                continue
            if not chunk:
                break
            self.buf += self._strip_iac(chunk)
        return self.buf

    def _drain(self, wait=0.3):
        end = time.monotonic() + wait
        while time.monotonic() < end:
            self.sock.settimeout(0.15)
            try:
                chunk = self.sock.recv(4096)
                if not chunk:
                    break
                self.buf += self._strip_iac(chunk)
            except socket.timeout:
                continue
        data = self.buf
        self.buf = b""
        return data

    def run(self, command, timeout=20.0):
        tag = f"7H_{int(time.time() * 1000)}"
        b_mark = f"__B_{tag}__".encode("ascii")
        e_mark = f"__E_{tag}__:".encode("ascii")
        payload = (
            f"printf '__B''_{tag}__\\n'; {command}; __rc=$?; printf '\\n__E''_{tag}__:%d\\n' $__rc\n"
        ).encode("utf-8")
        self.buf = b""
        self.sock.settimeout(max(8.0, timeout))
        self.sock.sendall(payload)
        raw = self._read_until(e_mark, timeout=timeout)
        # Ensure full exit-code line has arrived
        raw += self._read_until(b"\n", timeout=1.0)
        b_idx = raw.find(b_mark)
        e_idx = raw.find(e_mark)
        if b_idx < 0 or e_idx < 0:
            raise TimeoutError(f"Command timed out or lost framing: {raw!r}")
        body = raw[b_idx + len(b_mark) : e_idx].decode("utf-8", errors="replace").lstrip("\r\n")
        after = raw[e_idx + len(e_mark) :].decode("utf-8", errors="replace")
        m = re.match(r"(\d+)", after.strip())
        rc = int(m.group(1)) if m else 1
        # Keep leftover after exit line
        nl = after.find("\n")
        self.buf = after[nl + 1 :].encode("utf-8") if nl >= 0 else b""
        return rc, body.replace("\r\n", "\n")

    def push(self, local_path, remote_path):
        data = open(local_path, "rb").read()
        b64 = base64.b64encode(data).decode("ascii")
        wrapped = "\n".join(b64[i : i + 76] for i in range(0, len(b64), 76))
        is_exec = bool(os.stat(local_path).st_mode & stat.S_IXUSR)
        mode = "0755" if is_exec else "0644"
        cmd = (
            f"busybox base64 -d > '{remote_path}.tmp' <<'__7H_B64_EOF__'\n"
            f"{wrapped}\n"
            f"__7H_B64_EOF__\n"
            f"chmod {mode} '{remote_path}.tmp' && mv '{remote_path}.tmp' '{remote_path}' && sync"
        )
        rc, out = self.run(cmd, timeout=max(20.0, len(b64) / 20000.0))
        if rc != 0:
            raise RuntimeError(f"Remote push failed ({remote_path}): {out}")


def scan_subnet(prefix, port=23):
    def probe(host):
        try:
            with socket.create_connection((host, port), timeout=0.25):
                return host
        except OSError:
            return None

    hosts = [f"{prefix}.{i}" for i in range(1, 255)]
    with concurrent.futures.ThreadPoolExecutor(max_workers=64) as ex:
        found = [h for h in ex.map(probe, hosts) if h]
    return found


DIAG_COMMANDS = [
    ("VERSION & INSTALL", "cat /opt/usr/7hack/VERSION 2>/dev/null; ls -l /opt/usr/7hack/bin/7h-* /opt/usr/7hack/scripts/env.sh"),
    ("DISPLAY / MONITOROUT", "/usr/bin/st cap capdtm getusr MONITOROUT 2>&1 | tr -d '\\0'"),
    ("LV TAP (0x20830000)", "/opt/usr/7hack/bin/7h-vision hist 2>&1"),
    ("EFL PROBES", "DISPLAY=:0 /opt/usr/7hack/bin/7h-hud --probe 2>&1; DISPLAY=:0 /opt/usr/7hack/bin/7h-popup --probe 2>&1"),
    ("AF POSITION", "/opt/usr/7hack/bin/7h-ctl focus pos 2>&1"),
    ("PROCESSES", "ps | grep -E '7h-|di-camera|onscreen|telnetd|httpd'"),
    ("SD DCIM & LOGS", "ls -la /opt/storage/sdcard/DCIM/1017HACK 2>&1; ls -la /opt/storage/sdcard/7hack/logs 2>&1"),
    ("RECENT LOGS", "tail -n 30 /tmp/7h-menu.log /tmp/7h-hud.log /tmp/7h-popup.log /opt/storage/sdcard/7hack/logs/trace.log /opt/storage/sdcard/7hack/logs/actions.log 2>&1"),
    ("DMESG TAIL", "dmesg | tail -n 25"),
]


def main():
    ap = argparse.ArgumentParser(description="Live Samsung NX1 7Hack Telnet test runner")
    ap.add_argument("host", nargs="?", help="Camera IP address")
    ap.add_argument("--scan", metavar="PREFIX", help="Scan /24 subnet prefix (e.g. 192.168.188) for port 23")
    ap.add_argument("--password", default="sev7en@lab", help="7Hack Telnet password (default: sev7en@lab)")
    ap.add_argument("--port", type=int, default=23)
    ap.add_argument("--cmd", help="Execute a single shell command on NX1")
    ap.add_argument("--diag", action="store_true", help="Run full live NX1 diagnostics")
    ap.add_argument("--out", help="Write --diag report to local file")
    ap.add_argument("--push", nargs=2, metavar=("LOCAL", "REMOTE"), help="Push a local file to NX1")
    args = ap.parse_args()

    host = args.host
    if args.scan:
        found = scan_subnet(args.scan, args.port)
        if not found:
            print(f"No hosts listening on {args.scan}.0/24:{args.port}", file=sys.stderr)
            return 1
        print("Found Telnet host(s):", ", ".join(found))
        if not host:
            host = found[0]
    if not host:
        ap.error("Specify host IP or --scan PREFIX")

    cli = NX1Telnet(host, port=args.port, password=args.password)
    cli.connect()
    try:
        if args.push:
            cli.push(args.push[0], args.push[1])
            print(f"Pushed {args.push[0]} -> {host}:{args.push[1]}")
            return 0
        if args.cmd:
            rc, out = cli.run(args.cmd)
            sys.stdout.write(out)
            if out and not out.endswith("\n"):
                sys.stdout.write("\n")
            return rc
        if args.diag or (not args.cmd and not args.push):
            lines = [f"=== NX1 Live Diagnostics ({host}:{args.port}) ==="]
            for title, cmd in DIAG_COMMANDS:
                rc, out = cli.run(cmd, timeout=20.0)
                lines.append(f"\n--- {title} (rc={rc}) ---")
                lines.append(out.rstrip("\n"))
            report = "\n".join(lines) + "\n"
            sys.stdout.write(report)
            if args.out:
                with open(args.out, "w", encoding="utf-8") as f:
                    f.write(report)
            return 0
    finally:
        cli.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
