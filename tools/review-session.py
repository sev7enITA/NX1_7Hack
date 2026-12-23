#!/usr/bin/env python3
"""Build an offline 7Hack session report from logs and JPEGs on a copied SD card."""

import argparse
import base64
from collections import Counter
from dataclasses import dataclass
from datetime import datetime
from html import escape
from pathlib import Path, PurePosixPath
import re
import shlex
import shutil
import subprocess


TRACE = re.compile(r"^\[(-?\d+) ms=(-?\d+)\] exit=(\d+) cmd=(.*)$", re.M)
SUPERRES = re.compile(r"^superres_sh_ok scale=(\S+) frames=(\d+) out=(.+?) dim=\S+ mb=\S+$", re.M)
SUPERRES_INPUT = re.compile(r"^superres_sh_input=(.+)$", re.M)
LUT = re.compile(r"^lut_develop_ok lut=(.+?) in=(.+?) out=(.+?)(?: kb=[\d?]*)?$", re.M)
LUT_INPUT = re.compile(r"^lut_develop_input=(.+)$", re.M)
STAGE = re.compile(r"^(?:superres_sh|lut_develop)_stage=([a-z_]+)$", re.M)
STAGE_LABELS = {
    "trigger": "Trigger wait interrupted",
    "capture": "Capturing JPEGs",
    "select": "Selecting source JPEGs",
    "merge": "Merging JPEGs",
    "preset": "Selecting a LUT preset",
    "source_write": "Writing the source JPEG",
    "develop": "Applying the LUT",
    "busy": "Another operation is in progress",
    "card": "Checking the SD card or free space",
    "countdown": "Waiting for the shutter delay",
    "inventory": "Reading files from the SD card",
    "write": "Waiting for the write to finish",
    "ambiguous": "Multiple shots detected",
    "incomplete": "Requested file set incomplete",
    "timeout": "Timed out",
    "cancelled": "Operation cancelled",
    "numbering": "Numbering panorama copies",
    "encode": "Encoding or writing the panorama JPEG",
}
GENERATED = re.compile(r"(?:LUT_|SR28|SR56|SR11|PAN_)\d+\.jpe?g", re.I)
CAMERA_SD = "/opt/storage/sdcard/"


@dataclass
class Operation:
    kind: str
    seconds: int
    duration_ms: int
    exit_code: int
    line: int
    requested: int | None = None
    used: int | None = None
    setting: str | None = None
    sources: tuple[str, ...] = ()
    output: str | None = None
    stage: str | None = None
    raw: str | None = None
    log: str = "trace.log"


def read_log(directory, name):
    path = (directory / name).resolve()
    if not path.is_relative_to(directory):
        raise ValueError(f"The log {name} points outside the selected folder.")
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return ""


def parse_trace(trace):
    headers = list(TRACE.finditer(trace))
    line = 1
    previous_start = 0
    for index, header in enumerate(headers):
        line += trace.count("\n", previous_start, header.start())
        previous_start = header.start()
        seconds, duration, exit_code, command = header.groups()
        try:
            words = shlex.split(command)
        except ValueError:
            continue
        if words and PurePosixPath(words[0]).name in ("sh", "ash"):
            words = words[1:]
        if not words:
            continue
        script, *args = words
        kind = PurePosixPath(script).name
        if kind not in ("superres.sh", "lut_develop.sh"):
            continue
        if kind == "lut_develop.sh" and args and args[0] in ("select", "preview"):
            continue

        end = headers[index + 1].start() if index + 1 < len(headers) else len(trace)
        body = trace[header.end():end]
        event = Operation(kind, int(seconds), int(duration), int(exit_code), line)
        if match := STAGE.search(body):
            event.stage = STAGE_LABELS.get(match[1])
        if kind == "superres.sh":
            if args and args[0] == "merge":
                args = args[1:]
            event.setting = f"{args[0] if args else '1.4'}×"
            requested = args[1] if len(args) > 1 and args[1] else "4"
            event.requested = int(requested) if re.fullmatch(r"[0-9]{1,5}", requested) else None
            event.sources = tuple(SUPERRES_INPUT.findall(body))
            if match := SUPERRES.search(body):
                scale, count, event.output = match.groups()
                event.setting, event.used = f"{scale}×", int(count)
        else:
            if args and args[0] == "develop":
                args = args[1:]
            event.setting = PurePosixPath(args[0]).name if args else None
            if match := LUT.search(body):
                preset, source, event.output = match.groups()
                event.setting = PurePosixPath(preset).name
                event.sources = (source,)
            elif match := LUT_INPUT.search(body):
                event.sources = (match[1],)
        yield event


def sd_jpeg(raw):
    if raw is None:
        return None
    path = PurePosixPath(raw.removeprefix(CAMERA_SD))
    if len(path.parts) > 1 and path.parts[0] == "DCIM" and ".." not in path.parts:
        if path.suffix.lower() in (".jpg", ".jpeg"):
            return path
    return None


def parse_tsv(text, fields):
    for line, row in enumerate(text.splitlines(), 1):
        values = row.split("\t")
        if len(values) == fields and re.fullmatch(r"[0-9]{1,14}", values[0]):
            yield line, values


def capture_events(text, panoramas=False):
    log = "panorama.tsv" if panoramas else "capture.tsv"
    for line, row in parse_tsv(text, 6 if panoramas else 8):
        if panoramas:
            stamp, preset, rc, phase, source, output = row
            kind = "panorama"
            setting = {"xpan": "65:24", "219": "21:9"}.get(preset, preset)
            source = (source,) if source else ()
            raw, ms = "", ""
        else:
            stamp, origin, fmt, rc, phase, ms, output, raw = row
            kind = {"remote": "remote", "physical": "physical"}.get(origin, "capture")
            setting = {"jpeg": "JPEG", "raw": "RAW", "pair": "JPEG+RAW", "auto": "JPEG or RAW"}.get(fmt)
            source = ()
        if not re.fullmatch(r"[0-9]{1,4}", rc):
            continue
        duration = int(ms) if re.fullmatch(r"[0-9]{1,8}", ms) else 0
        yield Operation(kind, int(stamp), duration, int(rc), line, setting=setting, sources=source,
                        output=output or None, stage=STAGE_LABELS.get(phase), raw=raw or None, log=log)


@dataclass
class JPEG:
    label: str
    status: str
    thumbnail: str = ""


def check_jpeg(root, recorded_path, ffmpeg):
    relative = sd_jpeg(recorded_path)
    if relative is None:
        return JPEG("Logged path", "JPEG path outside DCIM or unrecognized")
    path = root / relative
    try:
        if not path.resolve().is_relative_to(root):
            return JPEG(str(relative), "Path outside the SD card copy")
        if not path.is_file():
            return JPEG(str(relative), "JPEG missing from the SD card copy")
        with path.open("rb") as stream:
            if stream.read(2) != b"\xff\xd8":
                return JPEG(str(relative), "Missing JPEG header")
            stream.seek(-2, 2)
            if stream.read(2) != b"\xff\xd9":
                return JPEG(str(relative), "Missing JPEG end marker")
        decoded = subprocess.run(
            [ffmpeg, "-nostdin", "-v", "error", "-xerror", "-err_detect", "explode",
             "-f", "mjpeg", "-i", str(path), "-frames:v", "1", "-an",
             "-vf", "scale=480:480:force_original_aspect_ratio=decrease",
             "-c:v", "mjpeg", "-threads", "1", "-f", "image2pipe", "pipe:1"],
            capture_output=True, timeout=30, check=False,
        )
    except (OSError, RuntimeError, subprocess.TimeoutExpired):
        return JPEG(str(relative), "JPEG check failed")
    if decoded.returncode or not decoded.stdout or decoded.stderr:
        return JPEG(str(relative), "JPEG could not be decoded")
    return JPEG(str(relative), "Readable JPEG", base64.b64encode(decoded.stdout).decode("ascii"))


def outcome(event, result):
    if event.exit_code:
        return "issue", f"Command failed (exit {event.exit_code})"
    if result is None:
        return "unknown", "No output recorded in the log"
    if not result.thumbnail:
        return "issue", result.status
    if event.used is not None and event.requested is not None and event.used < event.requested:
        return "partial", "Partial merge"
    return "ok", "Readable JPEG output"


def camera_time(seconds):
    try:
        return datetime.fromtimestamp(seconds).astimezone().strftime("%d/%m/%Y %H:%M:%S %Z")
    except (OverflowError, OSError, ValueError):
        return f"Camera timestamp {seconds}"


def photo(image, role):
    preview = ""
    if image.thumbnail:
        preview = f'<img src="data:image/jpeg;base64,{image.thumbnail}" alt="" loading="lazy">'
    return (f'<figure>{preview}<figcaption><strong>{escape(role)}</strong>'
            f'<span>{escape(image.label)}</span><small>{escape(image.status)}</small>'
            '</figcaption></figure>')


def render_operation(event, jpeg):
    result = jpeg(event.output) if event.output else None
    images = [jpeg(path) for path in event.sources]
    code, status = outcome(event, result)
    name = {"superres.sh": "Super-Res", "panorama": "Panorama JPEG"}.get(event.kind, "LUT processing")
    setting = f" · {escape(event.setting)}" if event.setting else ""
    rows = [f'<p class="meta">Camera time {escape(camera_time(event.seconds))} · {event.duration_ms / 1000:g} s '
            f'· {escape(event.log)}, line {event.line}</p>']
    if event.requested is not None:
        used = "number of frames used unknown" if event.used is None else f"{event.used} frames used"
        rows.append(f"<p>{event.requested} frames requested · {used}</p>")
    if event.stage:
        rows.append(f'<p>Recorded stage · {escape(event.stage)}</p>')
    if images:
        photos = [photo(image, f"Source {index}") for index, image in enumerate(images, 1)]
        if event.used is not None and len(images) != event.used:
            rows.append(f"<p>The log identifies {len(images)} of the {event.used} reported frames.</p>")
    else:
        rows.append("<p>The log does not identify the source files.</p>")
        photos = []
    if result:
        photos.append(photo(result, "Result"))
    if photos:
        rows.append('<div class="photos">' + "".join(photos) + "</div>")
    return code, (f'<details open><summary><strong>{name}{setting}</strong>'
                  f'<span class="badge {code}">{escape(status)}</span></summary>'
                  f'<div class="body">{"".join(rows)}</div></details>')


def render_capture(event, root, jpeg):
    if event.kind == "panorama":
        return render_operation(event, jpeg)
    title = {"physical": "Single shot using the camera shutter", "remote": "Single remote shot"}.get(event.kind, "Single shot")
    paths = []
    failed = bool(event.exit_code)
    if event.output:
        image = jpeg(event.output)
        paths.append(photo(image, "JPEG"))
        failed |= not bool(image.thumbnail)
    if event.raw:
        path = PurePosixPath(event.raw)
        readable = False
        if path.parts[:1] == ("DCIM",) and ".." not in path.parts and path.suffix.lower() == ".srw":
            raw = root / path
            try:
                if raw.resolve().is_relative_to(root) and raw.is_file():
                    with raw.open("rb") as stream:
                        readable = stream.read(4) in (b"II*\0", b"MM\0*") and raw.stat().st_size >= 1024
            except OSError:
                pass
        paths.append(photo(JPEG(event.raw, "SRW present with a readable header" if readable
                                else "SRW missing or unreadable"), "RAW"))
        failed |= not readable
    code = "issue" if failed else "ok" if paths else "unknown"
    status = {"issue": "Incomplete capture or missing files", "ok": "Files verified",
              "unknown": "No files recorded"}[code]
    duration = f" · {event.duration_ms} ms from S2 to a stable file" if event.duration_ms else ""
    phase = f"<p>Recorded stage · {escape(event.stage)}</p>" if event.stage else ""
    setting = f" · {escape(event.setting)}" if event.setting else ""
    return code, (f'<details open><summary><strong>{title}{setting}</strong><span class="badge {code}">'
                  f'{status}</span></summary><div class="body"><p class="meta">{escape(camera_time(event.seconds))}'
                  f'{duration} · {event.log}, line {event.line}</p>{phase}'
                  f'<div class="photos">{"".join(paths)}</div></div></details>')


def render_benchmarks(text):
    rows = []
    for _, (stamp, mode, fmt, requested, phase, free, fs, ms, found, result) in parse_tsv(text, 10):
        label = "SD write" if mode == "write" else "Burst write after S2 release"
        detail = result if mode == "write" else f"{found}/{requested} frames · {fmt}"
        rows.append(f"<li>{label} · {escape(camera_time(int(stamp)))} · {escape(detail)} · "
                    f"{escape(ms or '—')} ms · {escape(fs)} · Free SD space {escape(free)} KiB · {escape(phase)}</li>")
    return "<section><h2>SD diagnostics</h2><ul>" + "".join(rows) + "</ul></section>" if rows else ""


def action_notes(actions):
    notes = []
    for index, line in enumerate(actions.splitlines(), 1):
        if re.search(r"(?:^superres\.sh |^exit=\d+ cmd=.*\b(?:superres|lut_develop)\.sh(?:\s|$))", line):
            # Standalone action messages have no operation ID or timestamp in older builds.
            notes.append(f"<li><small>Line {index}</small><br>{escape(line.replace(CAMERA_SD, ''))}</li>")
    if notes:
        return ('<details><summary><strong>Messages in actions.log</strong></summary>'
                '<div class="body"><p>The log does not link these lines to a specific operation.</p>'
                f'<ul>{"".join(notes)}</ul></div></details>')
    return ""


def render_report(root, log_dir, ffmpeg, title):
    cache = {}

    def jpeg(raw):
        key = sd_jpeg(raw) or raw
        if key not in cache:
            cache[key] = check_jpeg(root, raw, ffmpeg)
        return cache[key]

    events = list(parse_trace(read_log(log_dir, "trace.log")))
    events.extend(capture_events(read_log(log_dir, "capture.tsv")))
    events.extend(capture_events(read_log(log_dir, "panorama.tsv"), panoramas=True))
    events.sort(key=lambda event: event.seconds)
    cards = []
    counts = Counter()
    for event in reversed(events):
        if event.log == "trace.log":
            code, card = render_operation(event, jpeg)
        else:
            code, card = render_capture(event, root, jpeg)
        counts[code] += 1
        cards.append(card)

    known = {sd_jpeg(event.output) for event in events}
    output_dir = root / "DCIM" / "1017HACK"
    loose = []
    if output_dir.resolve().is_relative_to(root) and output_dir.is_dir():
        for path in sorted(output_dir.iterdir()):
            relative = path.relative_to(root)
            if GENERATED.fullmatch(path.name) and relative not in known:
                loose.append(photo(jpeg(str(relative)), "JPEGs without a matching log entry"))

    statistics = "".join(
        f'<div><dt>{label}</dt><dd>{counts[code]}</dd></div>' for code, label in (
            ("ok", "Readable outputs"), ("partial", "Partial merges"),
            ("issue", "Errors or missing JPEGs"), ("unknown", "Unrecorded outputs"),
        )
    )
    total = "1 logged operation" if len(events) == 1 else f"{len(events)} logged operations"
    operations = "".join(cards) or '<p>The copied logs contain no recorded operations.</p>'
    unlinked = (f'<section><h2>JPEGs without a matching log entry</h2><div class="photos">{"".join(loose)}</div></section>'
                if loose else "")
    notes = action_notes(read_log(log_dir, "actions.log"))
    benchmarks = render_benchmarks(read_log(log_dir, "sd-benchmark.tsv"))
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src data:; style-src 'unsafe-inline'">
<title>{escape(title)} · 7Hack</title>
<style>
  :root {{ color-scheme: dark; font: 16px/1.5 system-ui, sans-serif; background: #101719; color: #e7efec; }}
  main {{ max-width: 1050px; margin: auto; padding: 2rem clamp(1rem, 4vw, 3rem) 4rem; }}
  header {{ border-bottom: 1px solid #354646; padding-bottom: 1rem; }}
  h1 {{ font-size: clamp(2rem, 5vw, 3.2rem); line-height: 1.1; margin: .4rem 0 1rem; }}
  h2 {{ font-size: 1.35rem; margin-top: 2rem; }}
  header small, .meta, figcaption small, li small {{ color: #aac3be; }}
  dl, .photos {{ display: grid; grid-template-columns: repeat(auto-fit, minmax(min(12rem, 100%), 1fr)); gap: .75rem; }}
  dl > div, figure {{ background: #1b292b; padding: .8rem 1rem; border-radius: .6rem; margin: 0; }}
  dd {{ font-size: 1.5rem; font-weight: 650; margin: 0; }}
  details {{ border: 1px solid #354646; border-radius: .6rem; margin-bottom: .8rem; }}
  summary {{ padding: .8rem 1rem; cursor: pointer; }}
  summary:focus-visible {{ outline: 2px solid #9de5cf; outline-offset: 3px; }}
  .body {{ padding: 0 1rem 1rem; }}
  .badge {{ display: inline-block; font-size: .88rem; padding: .1rem .5rem; border-radius: .35rem; margin-left: .6rem; }}
  .ok {{ background: #233d35; color: #b7f0d7; }} .partial {{ background: #4a3b22; color: #ffe0a6; }}
  .issue {{ background: #502d2b; color: #ffd2c9; }} .unknown {{ background: #334446; color: #e2eef0; }}
  img {{ display: block; width: 100%; aspect-ratio: 4 / 3; object-fit: contain; }}
  figcaption, li {{ overflow-wrap: anywhere; }} figcaption span, figcaption small {{ display: block; }}
</style></head><body>
<main><header><small>Samsung NX1 · 7Hack</small><h1>{escape(title)}</h1>
<p>Super-Res and LUT processing · {total}</p>
<p>This report shows logged results and decodes JPEGs in the SD card copy. When the log identifies the files, use the previews to compare the sources with the output.</p>
</header><dl>{statistics}</dl>
<section><h2>Operations</h2>{operations}{notes}</section>{benchmarks}{unlinked}
</main></body></html>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sd_copy", type=Path, help="folder containing DCIM and 7hack/logs")
    parser.add_argument("--logs", type=Path, help="alternative folder containing trace.log and actions.log")
    parser.add_argument("--output", type=Path, default=Path("7hack-session.html"), help="new HTML file outside the SD card copy")
    parser.add_argument("--title", default="Session review", help="report title")
    args = parser.parse_args()
    root = args.sd_copy.resolve()
    log_dir = args.logs.resolve() if args.logs else root / "7hack" / "logs"
    output = args.output.resolve()
    if not root.is_dir():
        parser.error("the SD card copy must be a directory")
    if not args.logs and not log_dir.resolve().is_relative_to(root):
        parser.error("7hack/logs points outside the SD card copy")
    if args.logs and not log_dir.is_dir():
        parser.error("--logs must point to an existing directory")
    if output.is_relative_to(root) or (args.logs and output.is_relative_to(log_dir)):
        parser.error("save the report outside the input directories")
    if output.exists():
        parser.error("the output file already exists")
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        parser.error("ffmpeg must be on PATH to verify and display JPEGs")
    try:
        report = render_report(root, log_dir.resolve(), ffmpeg, args.title)
        with output.open("x", encoding="utf-8") as file:
            file.write(report)
    except (OSError, RuntimeError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    print(output)


if __name__ == "__main__":
    main()
