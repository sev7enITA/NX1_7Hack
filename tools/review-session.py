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
    "trigger": "Attesa del trigger interrotta",
    "capture": "Acquisizione dei JPEG",
    "select": "Selezione dei JPEG sorgente",
    "merge": "Fusione dei JPEG",
    "preset": "Scelta del preset LUT",
    "source_write": "Salvataggio del JPEG sorgente in corso",
    "develop": "Sviluppo con LUT",
    "busy": "Un'altra operazione è in corso",
    "card": "Controllo scheda SD o spazio disponibile",
    "countdown": "Attesa del ritardo di scatto",
    "inventory": "Lettura dei file sulla SD",
    "write": "Attesa della scrittura",
    "ambiguous": "Rilevati più scatti",
    "incomplete": "Formato richiesto incompleto",
    "timeout": "Tempo di attesa esaurito",
    "cancelled": "Operazione annullata",
    "numbering": "Numerazione delle copie panoramiche",
    "encode": "Codifica o scrittura del JPEG panoramico",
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
        raise ValueError(f"Il log {name} punta fuori dalla cartella indicata.")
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
            setting = {"jpeg": "JPEG", "raw": "RAW", "pair": "JPEG+RAW", "auto": "JPEG o RAW"}.get(fmt)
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
        return JPEG("Percorso nel log", "Percorso JPEG fuori da DCIM o non riconosciuto")
    path = root / relative
    try:
        if not path.resolve().is_relative_to(root):
            return JPEG(str(relative), "Percorso fuori dalla copia SD")
        if not path.is_file():
            return JPEG(str(relative), "JPEG assente dalla copia SD")
        with path.open("rb") as stream:
            if stream.read(2) != b"\xff\xd8":
                return JPEG(str(relative), "Intestazione JPEG mancante")
            stream.seek(-2, 2)
            if stream.read(2) != b"\xff\xd9":
                return JPEG(str(relative), "Terminatore JPEG mancante")
        decoded = subprocess.run(
            [ffmpeg, "-nostdin", "-v", "error", "-xerror", "-err_detect", "explode",
             "-f", "mjpeg", "-i", str(path), "-frames:v", "1", "-an",
             "-vf", "scale=480:480:force_original_aspect_ratio=decrease",
             "-c:v", "mjpeg", "-threads", "1", "-f", "image2pipe", "pipe:1"],
            capture_output=True, timeout=30, check=False,
        )
    except (OSError, RuntimeError, subprocess.TimeoutExpired):
        return JPEG(str(relative), "Verifica del JPEG non riuscita")
    if decoded.returncode or not decoded.stdout or decoded.stderr:
        return JPEG(str(relative), "JPEG non decodificabile")
    return JPEG(str(relative), "JPEG leggibile", base64.b64encode(decoded.stdout).decode("ascii"))


def outcome(event, result):
    if event.exit_code:
        return "issue", f"Comando terminato con errore (exit {event.exit_code})"
    if result is None:
        return "unknown", "Output non documentato dal log"
    if not result.thumbnail:
        return "issue", result.status
    if event.used is not None and event.requested is not None and event.used < event.requested:
        return "partial", "Fusione parziale"
    return "ok", "Output JPEG leggibile"


def camera_time(seconds):
    try:
        return datetime.fromtimestamp(seconds).astimezone().strftime("%d/%m/%Y %H:%M:%S %Z")
    except (OverflowError, OSError, ValueError):
        return f"Timestamp camera {seconds}"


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
    name = {"superres.sh": "Super-Res", "panorama": "Panorama JPEG"}.get(event.kind, "Sviluppo LUT")
    setting = f" · {escape(event.setting)}" if event.setting else ""
    rows = [f'<p class="meta">Ora camera {escape(camera_time(event.seconds))} · {event.duration_ms / 1000:g} s '
            f'· {escape(event.log)}, riga {event.line}</p>']
    if event.requested is not None:
        used = "numero di frame usati non documentato" if event.used is None else f"{event.used} frame usati"
        rows.append(f"<p>{event.requested} frame richiesti · {used}</p>")
    if event.stage:
        rows.append(f'<p>Fase registrata · {escape(event.stage)}</p>')
    if images:
        photos = [photo(image, f"Sorgente {index}") for index, image in enumerate(images, 1)]
        if event.used is not None and len(images) != event.used:
            rows.append(f"<p>Il log identifica {len(images)} dei {event.used} frame indicati.</p>")
    else:
        rows.append("<p>I file sorgente non sono identificati nel log.</p>")
        photos = []
    if result:
        photos.append(photo(result, "Risultato"))
    if photos:
        rows.append('<div class="photos">' + "".join(photos) + "</div>")
    return code, (f'<details open><summary><strong>{name}{setting}</strong>'
                  f'<span class="badge {code}">{escape(status)}</span></summary>'
                  f'<div class="body">{"".join(rows)}</div></details>')


def render_capture(event, root, jpeg):
    if event.kind == "panorama":
        return render_operation(event, jpeg)
    title = {"physical": "Scatto fisico singolo", "remote": "Scatto remoto singolo"}.get(event.kind, "Scatto singolo")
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
        paths.append(photo(JPEG(event.raw, "SRW presente, intestazione leggibile" if readable
                                else "SRW assente o non leggibile"), "RAW"))
        failed |= not readable
    code = "issue" if failed else "ok" if paths else "unknown"
    status = {"issue": "Scatto incompleto o file non disponibili", "ok": "File verificati",
              "unknown": "File non documentati"}[code]
    duration = f" · {event.duration_ms} ms da S2 a file stabile" if event.duration_ms else ""
    phase = f"<p>Fase registrata · {escape(event.stage)}</p>" if event.stage else ""
    setting = f" · {escape(event.setting)}" if event.setting else ""
    return code, (f'<details open><summary><strong>{title}{setting}</strong><span class="badge {code}">'
                  f'{status}</span></summary><div class="body"><p class="meta">{escape(camera_time(event.seconds))}'
                  f'{duration} · {event.log}, riga {event.line}</p>{phase}'
                  f'<div class="photos">{"".join(paths)}</div></div></details>')


def render_benchmarks(text):
    rows = []
    for _, (stamp, mode, fmt, requested, phase, free, fs, ms, found, result) in parse_tsv(text, 10):
        label = "Scrittura SD" if mode == "write" else "Salvataggio raffica dopo rilascio S2"
        detail = result if mode == "write" else f"{found}/{requested} fotogrammi · {fmt}"
        rows.append(f"<li>{label} · {escape(camera_time(int(stamp)))} · {escape(detail)} · "
                    f"{escape(ms or '—')} ms · {escape(fs)} · SD libera {escape(free)} KiB · {escape(phase)}</li>")
    return "<section><h2>Diagnostica SD</h2><ul>" + "".join(rows) + "</ul></section>" if rows else ""


def action_notes(actions):
    notes = []
    for index, line in enumerate(actions.splitlines(), 1):
        if re.search(r"(?:^superres\.sh |^exit=\d+ cmd=.*\b(?:superres|lut_develop)\.sh(?:\s|$))", line):
            # Standalone action messages have no operation ID or timestamp in older builds.
            notes.append(f"<li><small>Riga {index}</small><br>{escape(line.replace(CAMERA_SD, ''))}</li>")
    if notes:
        return ('<details><summary><strong>Segnalazioni in actions.log</strong></summary>'
                '<div class="body"><p>Il log non assegna queste righe a una singola operazione.</p>'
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
                loose.append(photo(jpeg(str(relative)), "JPEG senza traccia associata"))

    statistics = "".join(
        f'<div><dt>{label}</dt><dd>{counts[code]}</dd></div>' for code, label in (
            ("ok", "Output leggibili"), ("partial", "Fusioni parziali"),
            ("issue", "Errori o JPEG non disponibili"), ("unknown", "Output non documentati"),
        )
    )
    total = "1 operazione nel log" if len(events) == 1 else f"{len(events)} operazioni nel log"
    operations = "".join(cards) or '<p>Nessuna operazione registrata nella copia dei log.</p>'
    unlinked = (f'<section><h2>JPEG senza traccia associata</h2><div class="photos">{"".join(loose)}</div></section>'
                if loose else "")
    notes = action_notes(read_log(log_dir, "actions.log"))
    benchmarks = render_benchmarks(read_log(log_dir, "sd-benchmark.tsv"))
    return f"""<!doctype html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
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
<p>Super-Res e sviluppo LUT · {total}</p>
<p>Il report mostra gli esiti registrati e decodifica i JPEG presenti nella copia SD. Le anteprime permettono di confrontare i file sorgente e il risultato quando il log li identifica.</p>
</header><dl>{statistics}</dl>
<section><h2>Operazioni</h2>{operations}{notes}</section>{benchmarks}{unlinked}
</main></body></html>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sd_copy", type=Path, help="cartella con DCIM e 7hack/logs")
    parser.add_argument("--logs", type=Path, help="cartella alternativa con trace.log e actions.log")
    parser.add_argument("--output", type=Path, default=Path("7hack-session.html"), help="nuovo file HTML fuori dalla copia SD")
    parser.add_argument("--title", default="Rivedi sessione", help="titolo del report")
    args = parser.parse_args()
    root = args.sd_copy.resolve()
    log_dir = args.logs.resolve() if args.logs else root / "7hack" / "logs"
    output = args.output.resolve()
    if not root.is_dir():
        parser.error("la copia SD deve essere una cartella")
    if not args.logs and not log_dir.resolve().is_relative_to(root):
        parser.error("7hack/logs punta fuori dalla copia SD")
    if args.logs and not log_dir.is_dir():
        parser.error("--logs deve indicare una cartella esistente")
    if output.is_relative_to(root) or (args.logs and output.is_relative_to(log_dir)):
        parser.error("salva il report fuori dalle cartelle di input")
    if output.exists():
        parser.error("il file di output esiste già")
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        parser.error("serve ffmpeg nel PATH per verificare e mostrare i JPEG")
    try:
        report = render_report(root, log_dir.resolve(), ffmpeg, args.title)
        with output.open("x", encoding="utf-8") as file:
            file.write(report)
    except (OSError, RuntimeError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    print(output)


if __name__ == "__main__":
    main()
