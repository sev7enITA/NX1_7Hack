#!/usr/bin/env python3
"""Publish and stage signed 7Hack SD-payload updates for the NX1."""
import argparse
from datetime import date
import functools
from hashlib import sha256
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import io
import json
from pathlib import Path
import re
import stat
import subprocess
import tarfile
import tempfile
from urllib.parse import urlsplit
from urllib.request import urlopen
import zipfile

LIMIT = 24 * 1024 * 1024
MAX_FILE = 8 * 1024 * 1024
VERSION = r"[A-Za-z0-9][A-Za-z0-9.-]{0,31}"
SEQUENCE = r"[1-9][0-9]{0,7}"
CAMERA_SCRIPT = "/opt/usr/7hack/scripts/ota.sh"
ROOTS = {"art", "bin", "luts", "recipes", "scripts", "www"}
REQUIRED = {"init", "VERSION", "bin/7h-keys", "bin/7h-ota-verify",
            "bin/busybox", "bin/dropbearmulti", "scripts/ota.sh"}


def signature(key, message, sig=None, output=None):
    if sig is None:
        subprocess.run(["openssl", "dgst", "-sha256", "-sign", str(key),
                        "-out", str(output), str(message)], check=True)
    else:
        subprocess.run(["openssl", "dgst", "-sha256", "-verify", str(key),
                        "-signature", str(sig), str(message)],
                       stdout=subprocess.DEVNULL, check=True)


def parse_manifest(raw):
    fields = raw.decode("ascii").splitlines()
    if not raw.endswith(b"\n") or len(fields) != 8 or fields[:3] != [
        "NX1-7HACK-OTA 1", "model=NX1", "firmware=1.41"
    ]:
        raise ValueError("Invalid manifest or incompatible camera")
    vals = []
    for line, name, pattern in zip(fields[3:], ("version", "sequence", "bytes", "sha256", "expires"),
                                   (VERSION, SEQUENCE, SEQUENCE, r"[a-f0-9]{64}", r"\d{4}-\d{2}-\d{2}"), strict=True):
        match = re.fullmatch(name + "=(" + pattern + ")", line)
        if not match:
            raise ValueError(f"Invalid manifest field {name}")
        vals.append(match.group(1))
    version, sequence, size, digest, expiry = vals
    if not 0 < int(size) <= LIMIT or date.fromisoformat(expiry) < date.today():
        raise ValueError("Expired manifest or invalid payload size")
    return version, int(sequence), int(size), digest


def write_payload(package, payload):
    found = set()
    with zipfile.ZipFile(package) as sd, tarfile.open(payload, "w", format=tarfile.USTAR_FORMAT) as tar:
        for entry in sorted(sd.infolist(), key=lambda e: e.filename):
            if entry.is_dir():
                continue
            if entry.filename.startswith("7hack/payload/"):
                name = entry.filename.removeprefix("7hack/payload/")
            elif entry.filename.startswith("7hack/bin/"):
                name = entry.filename.removeprefix("7hack/")
            elif entry.filename == "7hack/VERSION":
                name = "VERSION"
            else:
                continue
            if name.startswith("ota/"):
                continue
            parts = name.split("/")
            if (
                len(name) >= 100 or not re.fullmatch(r"[A-Za-z0-9_./-]+", name)
                or any(not part or part.startswith(".") for part in parts)
                or (name not in {"VERSION", "init"} and (len(parts) < 2 or parts[0] not in ROOTS))
                or name in found or stat.S_ISLNK(entry.external_attr >> 16)
                or entry.file_size > MAX_FILE
            ):
                raise ValueError(f"Invalid or duplicate payload file: {name}")
            found.add(name)
            content = sd.read(entry)
            item = tarfile.TarInfo(name)
            item.mode = 0o755 if (entry.external_attr >> 16) & 0o111 else 0o644
            item.size = len(content)
            tar.addfile(item, io.BytesIO(content))
        release = sd.read("7hack/VERSION").decode("ascii").strip()
    if not REQUIRED <= found:
        raise ValueError("Package lacks the necessary OTA payload files")
    if len(found) > 512 or payload.stat().st_size > LIMIT:
        raise ValueError("Payload exceeds the camera OTA limits")
    return release


def publish(args):
    if not re.fullmatch(SEQUENCE, str(args.sequence)):
        raise ValueError("Invalid release sequence")
    if date.fromisoformat(args.expires) < date.today():
        raise ValueError("Choose a manifest expiry in the future")
    feed = args.feed
    releases = feed / "releases"
    releases.mkdir(parents=True, exist_ok=True)
    latest = feed / "latest.json"
    if latest.exists() and args.sequence <= int(json.loads(latest.read_text())["sequence"]):
        raise ValueError("Release sequence must increase")
    final = releases / str(args.sequence)
    if final.exists():
        raise ValueError("Release sequence already exists")
    with tempfile.TemporaryDirectory(prefix=".publish-", dir=releases) as directory:
        root = Path(directory)
        payload = root / "payload.tar"
        version = write_payload(args.package, payload)
        if not re.fullmatch(VERSION, version):
            raise ValueError("Invalid package version")
        digest = sha256(payload.read_bytes()).hexdigest()
        manifest = root / "manifest"
        manifest.write_text(
            f"NX1-7HACK-OTA 1\nmodel=NX1\nfirmware=1.41\nversion={version}\n"
            f"sequence={args.sequence}\nbytes={payload.stat().st_size}\n"
            f"sha256={digest}\nexpires={args.expires}\n", encoding="ascii"
        )
        signed = root / "signature"
        signature(args.sign_key, manifest, output=signed)
        if signed.stat().st_size != 384:
            raise ValueError("The OTA signing key must be RSA 3072")
        root.chmod(0o755)
        root.rename(final)
    with tempfile.NamedTemporaryFile(mode="w", dir=feed, prefix=".latest-", delete=False) as pointer:
        json.dump({"version": version, "sequence": args.sequence}, pointer)
        pointer.write("\n")
        pointer_path = Path(pointer.name)
    pointer_path.chmod(0o644)
    pointer_path.replace(latest)
    print(f"Published {version} to the local catalogue as sequence {args.sequence}")


def download(base, name, limit):
    orig = urlsplit(base)
    if orig.scheme != "https" and not (orig.scheme == "http" and orig.hostname in {"localhost", "127.0.0.1"}):
        raise ValueError("Use an HTTPS catalogue or a localhost test server")
    if orig.username or orig.password or orig.query or orig.fragment or not orig.hostname:
        raise ValueError("Invalid catalogue URL")
    with urlopen(base.rstrip("/") + "/" + name, timeout=20) as response:
        final = urlsplit(response.geturl())
        if (orig.scheme, orig.netloc) != (final.scheme, final.netloc):
            raise ValueError("Catalogue redirected to another origin")
        data = response.read(limit + 1)
    if len(data) > limit:
        raise ValueError(f"Catalogue response exceeds the limit for {name}")
    return data


def ssh_args(args, action):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9.-]{0,252}", args.host):
        raise ValueError("Use a camera IPv4 address or SSH hostname")
    cmd = ["ssh", "-o", "BatchMode=yes", "-o", "IdentitiesOnly=yes", "-o",
           "StrictHostKeyChecking=yes", "-o", "ConnectTimeout=8", "-o",
           "ServerAliveInterval=5", "-o", "ServerAliveCountMax=3", "-p", str(args.port)]
    if args.known_hosts:
        cmd.extend(["-o", f"UserKnownHostsFile={args.known_hosts}"])
    cmd.extend(["-i", str(args.identity), "root@" + args.host, "/bin/sh", CAMERA_SCRIPT, action])
    return cmd


def camera_command(args, action, payload=None):
    timeout = 180 if action == "receive" else 30
    try:
        subprocess.run(ssh_args(args, action), input=payload, check=True, timeout=timeout)
    except subprocess.TimeoutExpired as error:
        raise ValueError(f"Camera did not finish {action} within {timeout}s. "
                         "Reconnect and check OTA status before retrying.") from error
    except subprocess.CalledProcessError as error:
        if action == "reboot" and error.returncode == 255:
            raise ValueError("SSH closed before the reboot result was received. "
                             "Reconnect and check OTA status before retrying.") from error
        raise


def stage(args):
    index = json.loads(download(args.feed, "latest.json", 2048))
    seq = index["sequence"]
    if type(seq) is not int or not re.fullmatch(SEQUENCE, str(seq)):
        raise ValueError("Invalid catalogue sequence")
    prefix = f"releases/{seq}/"
    manifest = download(args.feed, prefix + "manifest", 1024)
    signed = download(args.feed, prefix + "signature", 384)
    if len(signed) != 384:
        raise ValueError("Incorrect signature size")
    with tempfile.TemporaryDirectory(prefix="nx1-ota-") as directory:
        root = Path(directory)
        (root / "manifest").write_bytes(manifest)
        (root / "signature").write_bytes(signed)
        signature(args.trust_key, root / "manifest", root / "signature")
    version, sequence, size, digest = parse_manifest(manifest)
    if sequence != seq or version != index.get("version"):
        raise ValueError("Catalogue pointer and signed manifest disagree")
    archive = download(args.feed, prefix + "payload.tar", size)
    if len(archive) != size or sha256(archive).hexdigest() != digest:
        raise ValueError("Catalogue payload failed its integrity check")
    camera_command(args, "receive", f"{len(manifest):04d}".encode() + signed + manifest + archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    subs = parser.add_subparsers(dest="action", required=True)
    p = subs.add_parser("publish")
    p.add_argument("--package", type=Path, required=True)
    p.add_argument("--feed", type=Path, required=True)
    p.add_argument("--sign-key", type=Path, required=True)
    p.add_argument("--sequence", type=int, required=True)
    p.add_argument("--expires", required=True)
    p = subs.add_parser("serve")
    p.add_argument("--feed", type=Path, required=True)
    p.add_argument("--port", type=int, default=8765)
    for action in ("stage", "status", "reboot", "confirm", "rollback"):
        p = subs.add_parser(action)
        p.add_argument("--host", required=True)
        p.add_argument("--port", type=int, default=2222)
        p.add_argument("--identity", type=Path, default=Path.home()/".ssh/nx1_lab_ed25519")
        p.add_argument("--known-hosts", type=Path)
        if action == "stage":
            p.add_argument("--feed", required=True)
            p.add_argument("--trust-key", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.action == "publish":
            publish(args)
        elif args.action == "serve":
            handler = functools.partial(SimpleHTTPRequestHandler, directory=args.feed)
            with ThreadingHTTPServer(("127.0.0.1", args.port), handler) as server:
                print(f"Serving catalogue on http://127.0.0.1:{server.server_port}", flush=True)
                server.serve_forever()
        elif args.action == "stage":
            stage(args)
        else:
            camera_command(args, args.action)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"OTA failed: {error}\n")


if __name__ == "__main__":
    main()
