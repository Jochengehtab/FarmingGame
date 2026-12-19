"""Git suggestions and deterministic gameplay video export."""
import copy
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import textwrap

ROOT = Path(__file__).resolve().parents[2]
FPS = 30
FORMATS = {"16x9": (960, 540), "9x16": (540, 960)}
SCENES = {
    "world": ("Weltkarte", "Ein Blick auf die Weltkarte", 5),
    "camp": ("Lager", "Das Lager und seine Bewohner", 5),
    "jump": ("Sprung", "Die Sprunganimation in Aktion", 4),
    "swim": ("Ufer und Schwimmen", "Vom Ufer ins Wasser", 5),
}
RULES = {
    "world": (r"world_(model|renderer|scene)|water_surface|tile_renderer",
              r"world map|terrain|river|water|wasser|landscape"),
    "camp": (r"iso_bases|strategy_(atlas|sprites|campaign)|skeleton_encounter|camp_|unit_sprites",
             r"camp|lager|building|combat|enemy|unit"),
    "jump": (r"character_animation|character_pose|character_pixels|player\.cpp",
             r"jump|sprung|landing|airborne"),
    "swim": (r"swim|water_particles", r"swim|shore|water entry|schwimm|ufer|diving"),
}


def new_project():
    return {"title": "FarmingGame – Devlog", "base": "HEAD^", "end": "HEAD",
            "last_export": "", "scenes": [
                {"id": key, "text": label[1], "seconds": label[2]}
                for key, label in SCENES.items()
            ]}


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args],
                                   stderr=subprocess.PIPE, encoding="utf-8", errors="replace")


def revision(ref):
    return git("rev-parse", "--verify", "--end-of-options", ref + "^{commit}").strip()


def suggestions(base, end):
    start, finish = revision(base), revision(end)
    paths = git("diff", "--name-only", "-z", start, finish).strip("\0").split("\0")
    matched = {}
    unmatched = []
    for path in filter(None, paths):
        if not path.startswith(("src/", "assets/", "tools/draw_", "tools/character_")):
            unmatched.append(path)
            continue
        commits = git("log", "--format=%h %s", start + ".." + finish, "--", path).strip()
        diff = git("diff", "--no-ext-diff", "--no-textconv", "-U0", start, finish, "--", path)
        changed = "\n".join(line[1:] for line in diff.splitlines()
                            if line.startswith(("+", "-")) and not line.startswith(("+++", "---")))
        found = False
        for key, (path_pattern, keywords) in RULES.items():
            direct = re.search(path_pattern, path, re.I)
            thematic = re.search(keywords, commits + "\n" + changed, re.I)
            if ((direct and key in ("world", "camp", "swim")) or
                    (direct and thematic) or
                    (key == "swim" and thematic and re.search(r"player|character|tile_scene|water", path))):
                found = True
                matched.setdefault(key, []).append(path + ("\n" + commits if commits else ""))
        if not found:
            unmatched.append(path)
    return [{"id": key, "text": SCENES[key][1], "seconds": SCENES[key][2],
             "evidence": "\n\n".join(evidence)} for key, evidence in matched.items()], unmatched


def default_build():
    candidates = [
        ROOT / "cmake-build-release/windows-native/Release/FarmingGame.exe",
        ROOT / "cmake-build-release/FarmingGame.exe",
        ROOT / "cmake-build-release/FarmingGame",
        ROOT / "build/FarmingGame",
        ROOT / "cmake-build-debug/FarmingGame",
    ]
    return str(next((path for path in candidates if path.is_file()), candidates[0]))


def save_project(path, project):
    path = Path(path)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent,
                                         delete=False) as file:
            temporary = Path(file.name)
            json.dump(project, file, ensure_ascii=False, indent=2)
            file.write("\n")
        os.replace(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def validate(project):
    if not isinstance(project["title"], str) or not project["title"].strip():
        raise ValueError("Bitte einen Titel eingeben.")
    if not project["scenes"]:
        raise ValueError("Bitte mindestens eine Szene hinzufügen.")
    for scene in project["scenes"]:
        if scene["id"] not in SCENES or not isinstance(scene["text"], str):
            raise ValueError("Ungültige Szene in der Projektdatei.")
        if not isinstance(scene["seconds"], int) or not 3 <= scene["seconds"] <= 30:
            raise ValueError("Szenendauer muss zwischen 3 und 30 Sekunden liegen.")


class Cancelled(Exception):
    pass


def run_process(args, cwd, cancel):
    if cancel.is_set():
        raise Cancelled()
    with tempfile.TemporaryFile() as log:
        process = subprocess.Popen([str(arg) for arg in args], cwd=cwd,
                                   stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        try:
            while process.poll() is None:
                if cancel.wait(0.1):
                    raise Cancelled()
            if process.returncode:
                log.seek(0)
                detail = log.read().decode("utf-8", errors="replace")[-2000:]
                raise RuntimeError(f"{Path(args[0]).name} (Code {process.returncode})\n{detail}")
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()


def find_font():
    windows = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
    for path in (windows / "arial.ttf", Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
                 Path("/System/Library/Fonts/Supplemental/Arial.ttf")):
        if path.is_file():
            return path
    raise RuntimeError("Schriftart Arial oder DejaVu Sans fehlt.")


def dependencies(build):
    build = Path(build).expanduser().resolve()
    if not build.is_file():
        raise ValueError("Spiel-EXE fehlt. Bitte den aktuellen Build erstellen und auswählen.")
    local_ffmpeg = Path(__file__).resolve().parent / "bin" / ("ffmpeg.exe" if os.name == "nt" else "ffmpeg")
    ffmpeg = str(local_ffmpeg) if local_ffmpeg.is_file() else shutil.which("ffmpeg")
    if not ffmpeg:
        raise ValueError("FFmpeg fehlt. Bitte in den Studio-Ordner bin legen oder zum PATH hinzufügen.")
    # A freshly built executable rejects an incomplete capture command immediately.
    # Older builds ignore the option and start their normal game loop.
    try:
        probe = subprocess.run([str(build), "--capture-scene"], cwd=build.parent,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               timeout=3, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    except subprocess.TimeoutExpired:
        raise ValueError("Der Spiel-Build unterstützt den Aufnahmemodus noch nicht. Bitte neu bauen.") from None
    if probe.returncode != 2:
        raise ValueError("Der Spiel-Build unterstützt den Aufnahmemodus nicht. Bitte neu bauen.")
    for flag, required in (("-filters", "drawtext"), ("-encoders", "libx264")):
        listing = subprocess.check_output([ffmpeg, "-hide_banner", flag],
                                          stderr=subprocess.STDOUT, text=True,
                                          creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        if not re.search(r"\b" + required + r"\b", listing):
            raise ValueError(f"FFmpeg unterstützt {required} nicht. Bitte einen vollständigen Build installieren.")
    return build, ffmpeg


def overlay(work, text, format_id, title=False):
    width, height = (dimension * 2 for dimension in FORMATS[format_id])
    size = 72 if title else 56
    max_lines = 5 if title else 4
    while True:
        columns = max(8, int(width * 0.82 / (size * 0.85)))
        lines = [line for paragraph in text.splitlines()
                 for line in (textwrap.wrap(paragraph, columns) or [""])]
        if len(lines) <= max_lines or size <= 24:
            break
        size -= 4
    if len(lines) > max_lines:
        raise ValueError("Der Text ist zu lang für die Einblendung.")

    # Draw individual lines at fixed intervals. Font line metrics vary between
    # FFmpeg builds and otherwise produce different spacing on Windows and Linux.
    line_height = int(size * 1.25)
    padding = 22
    block_height = len(lines) * line_height + 2 * padding
    top = (height - block_height) // 2 if title else height - height // 10 - block_height
    filters = []
    if not title and len(lines) > 1:
        box_width = int(width * 0.88)
        filters.append(f"drawbox=x={(width - box_width) // 2}:y={top}:"
                       f"w={box_width}:h={block_height}:color=0x131b28@0.85:t=fill")
    for index, line in enumerate(lines):
        if not line:
            continue
        filename = f"caption-{index}.txt"
        (work / filename).write_text(line, encoding="utf-8")
        y = top + padding + index * line_height
        draw = (f"drawtext=fontfile=font.ttf:textfile={filename}:expansion=none:"
                f"fontsize={size}:fontcolor=white:x=(w-tw)/2:y={y}+({line_height}-th)/2")
        if not title and len(lines) == 1:
            draw += ":box=1:boxcolor=0x131b28@0.85:boxborderw=22"
        filters.append(draw)
    return ",".join(filters)


def encode_clip(build, ffmpeg, work, scene, format_id, output, cancel):
    width, height = FORMATS[format_id]
    raw = work / "capture.rgba"
    frames = FPS * scene["seconds"]
    try:
        run_process([build, "--capture-scene", scene["id"], width, height, frames, raw],
                    build.parent, cancel)
        if raw.stat().st_size != width * height * 4 * frames:
            raise RuntimeError("Die Aufnahme enthält nicht alle erwarteten Bilder.")
        filters = [f"scale={width*2}:{height*2}:flags=neighbor"]
        if scene["text"].strip():
            filters.append(overlay(work, scene["text"], format_id))
        run_process([ffmpeg, "-y", "-f", "rawvideo", "-pixel_format", "rgba",
                     "-video_size", f"{width}x{height}", "-framerate", FPS, "-i", raw,
                     "-vf", ",".join(filters), *encoding(), output], work, cancel)
    finally:
        raw.unlink(missing_ok=True)


def encoding():
    return ["-an", "-c:v", "libx264", "-preset", "fast", "-crf", "19",
            "-pix_fmt", "yuv420p", "-r", str(FPS), "-movflags", "+faststart"]


def encode_title(ffmpeg, work, title, format_id, output, cancel):
    width, height = FORMATS[format_id]
    draw = overlay(work, title, format_id, title=True)
    run_process([ffmpeg, "-y", "-f", "lavfi", "-i",
                 f"color=c=0x131b28:s={width*2}x{height*2}:r={FPS}:d=2",
                 "-vf", draw, *encoding(), output], work, cancel)


def preview(build, scene, format_id, output, cancel):
    validate({"title": "Preview", "scenes": [scene]})
    build, ffmpeg = dependencies(build)
    with tempfile.TemporaryDirectory(prefix="devlog-preview-") as directory:
        work = Path(directory)
        shutil.copyfile(find_font(), work / "font.ttf")
        encode_clip(build, ffmpeg, work, scene, format_id, output, cancel)


def export(build, project, project_path, output_dir, cancel, progress):
    validate(project)
    build, ffmpeg = dependencies(build)
    end = revision(project["end"])
    output_dir = Path(output_dir).resolve()
    project_path = Path(project_path).resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    stem = project_path.stem
    destinations = [output_dir / f"{stem}-{fmt}.mp4" for fmt in FORMATS]
    with tempfile.TemporaryDirectory(prefix=".devlog-", dir=output_dir) as directory:
        work = Path(directory)
        shutil.copyfile(find_font(), work / "font.ttf")
        rendered = []
        total = len(FORMATS) * (len(project["scenes"]) + 1)
        done = 0
        for fmt in FORMATS:
            progress(done, total, f"{fmt} · Titel")
            encode_title(ffmpeg, work, project["title"], fmt, work / "clip-0.mp4", cancel)
            done += 1
            for index, scene in enumerate(project["scenes"], 1):
                progress(done, total, f"{fmt} · {SCENES[scene['id']][0]}")
                encode_clip(build, ffmpeg, work, scene, fmt, work / f"clip-{index}.mp4", cancel)
                done += 1
            (work / "clips.txt").write_text("".join(
                f"file clip-{i}.mp4\n" for i in range(len(project["scenes"]) + 1)), encoding="ascii")
            result = work / f"result-{fmt}.mp4"
            run_process([ffmpeg, "-y", "-f", "concat", "-safe", "0", "-i", "clips.txt",
                         "-c", "copy", "-movflags", "+faststart", result], work, cancel)
            rendered.append(result)
        if cancel.is_set():
            raise Cancelled()
        updated = copy.deepcopy(project)
        updated["last_export"] = end
        updated["base"] = end
        updated["end"] = "HEAD"
        # Both encodes finished. Roll back previous files if publication or project save fails.
        backups = []
        published = []
        try:
            for index, destination in enumerate(destinations):
                if destination.exists():
                    backup = work / f"backup-{index}.mp4"
                    os.replace(destination, backup)
                    backups.append((destination, backup))
            for source, destination in zip(rendered, destinations):
                os.replace(source, destination)
                published.append(destination)
            save_project(project_path, updated)
        except Exception:
            for destination in published:
                destination.unlink(missing_ok=True)
            for destination, backup in backups:
                os.replace(backup, destination)
            raise
    progress(total, total, "Export abgeschlossen")
    return updated, destinations
