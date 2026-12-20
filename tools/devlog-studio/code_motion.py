"""Animate excerpts from committed C++ files as a full-screen editor cutaway."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import textwrap

import motion_text


PATHS = {
    "world": ("src/game/model/world_model.h", "src/game/view/world_renderer.h", "map.h"),
    "terrain": ("src/game/model/tile_model.h", "src/game/model/tile_model.cpp", "src/game/view/tile_renderer.h",
                "src/game/view/tile_renderer.cpp"),
    "camp": ("src/game/controller/strategy_scene.cpp", "src/game/model/strategy_campaign.h", "src/game/model/iso_bases.h"),
    "jump": ("src/game/model/entities/player.cpp", "src/engine/view/character_animation.h"),
    "swim": ("src/game/model/entities/player.cpp", "src/game/view/water_surface.h", "src/engine/view/swim_sprites.h"),
}
KEYWORDS = set("auto bool break case char class const constexpr continue double else enum false float for if int long "
               "namespace nullptr private public return short static static_cast struct template true unsigned using "
               "void while".split())
TOKEN = re.compile(r'//.*|"(?:\\.|[^"\\])*"|\b\d+(?:\.\d+)?[fFuU]?\b|\b[A-Za-z_]\w*\b|[^\w\s]+|\s+')
COLORS = {"normal": "&H00DCE9F2&", "keyword": "&H00E6B9E0&", "number": "&H00A2DBA6&",
          "comment": "&H00969991&", "string": "&H0086C6ED&", "operator": "&H00CFBFA4&"}


def changed_files(git, commit):
    try:
        parent = git("rev-parse", "--verify", commit + "^1").strip()
    except subprocess.CalledProcessError:
        return git("diff-tree", "--root", "--no-commit-id", "-r", "--name-only", commit).splitlines(), None
    return git("diff", "--name-only", parent, commit).splitlines(), parent


def added_lines(git, commit, parent, path):
    if parent:
        diff = git("diff", "--no-ext-diff", "--no-textconv", "-U0", parent, commit, "--", path)
    else:
        diff = git("show", "--format=", "--root", "--no-ext-diff", "-U0", commit, "--", path)
    added = set()
    current = None
    for line in diff.splitlines():
        match = re.match(r"^@@ .* \+(\d+)(?:,\d+)? @@", line)
        if match:
            current = int(match.group(1))
        elif current is not None and line.startswith(("+", " ")):
            if line.startswith("+"):
                added.add(current)
            current += 1
    return added


def snippet(git, commit, scene):
    path = scene.get("code_path", "").strip()
    if not path:
        paths = PATHS[scene["id"]]
        commit = git("log", "--first-parent", "-1", "--format=%H", commit, "--", *paths).strip()
        if not commit:
            raise ValueError("Für diese Szene wurde noch keine passende C++-Änderung gefunden.")
        changed, parent = changed_files(git, commit)
        path = next((name for name in paths if name in changed), "")
        if not path:
            raise ValueError("Bitte eine C++-Datei für die Code-Animation auswählen.")
    else:
        _, parent = changed_files(git, commit)
    try:
        lines = git("show", f"{commit}:{path}").splitlines()
    except subprocess.CalledProcessError as error:
        raise ValueError(f"Die Code-Datei {path} fehlt in Git-Stand {commit[:7]}.") from error
    inserted = added_lines(git, commit, parent, path)
    anchor = scene.get("code_anchor", "").strip()
    if anchor:
        matches = [i for i, line in enumerate(lines) if anchor in line]
        start = next((i for i in matches if i + 1 in inserted), matches[0] if matches else -1)
        if start < 0:
            raise ValueError(f"Code-Suchtext in {path} bei {commit[:7]} nicht gefunden.")
    else:
        candidates = [i - 1 for i in sorted(inserted) if 0 < i <= len(lines)
                      and lines[i - 1].strip() and not lines[i - 1].lstrip().startswith(("//", "#", "/*", "}"))]
        if not candidates:
            raise ValueError(f"Keine hinzugefügten Code-Zeilen in {path} gefunden.")
        # Prefer changes with several consecutive executable lines.
        start = max(candidates, key=lambda i: sum(j + 1 in inserted and bool(lines[j].strip())
                                                  for j in range(i, min(i + 4, len(lines)))))
    excerpt = textwrap.dedent("\n".join(lines[start:start + scene.get("code_lines", 4)])).strip("\n")
    return {"commit": commit, "path": path, "line": start + 1, "text": excerpt}


def prepare_font(work):
    windows = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
    candidates = ((windows / "consola.ttf", "Consolas"),
                  (Path("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"), "DejaVu Sans Mono"),
                  (Path("/System/Library/Fonts/Menlo.ttc"), "Menlo"))
    for path, name in candidates:
        if path.is_file():
            fonts = work / "fonts"
            fonts.mkdir(exist_ok=True)
            shutil.copyfile(path, fonts / path.name)
            return name
    raise RuntimeError("Für die Code-Animation fehlt eine Monospace-Schrift (Consolas, DejaVu Sans Mono oder Menlo).")


def colored_prefix(line, count):
    parts = []
    for match in TOKEN.finditer(line):
        if match.start() >= count:
            break
        token = match.group()
        if token.startswith("//"):
            color = "comment"
        elif token.startswith('"'):
            color = "string"
        elif token[0].isdigit():
            color = "number"
        elif token in KEYWORDS:
            color = "keyword"
        elif not token[0].isalnum() and not token[0].isspace():
            color = "operator"
        else:
            color = "normal"
        prefix = token[:count - match.start()]
        parts.append(r"{\c" + COLORS[color] + "}" + motion_text.escape_text(prefix).replace(" ", r"\h"))
    return "".join(parts)


def display_rows(text, columns):
    rows = []
    for line in text.expandtabs(4).splitlines():
        if len(line) <= columns:
            rows.append(line)
        else:
            # Wrap at an operator, delimiter or space, avoiding broken names
            # such as selection.x and std::uint64_t wherever possible.
            while len(line) > columns:
                boundaries = [match.end() for match in re.finditer(r"\s+|[,;(]|<<|>>|\|=|=", line[:columns])
                              if match.end() > 8]
                boundary = boundaries[-1] if boundaries else columns
                rows.append(line[:boundary])
                line = "    " + line[boundary:]
            rows.append(line)
    return rows


def cutaway(seconds):
    start = round(min(1.0, seconds / 4) * 30) / 30
    end = round(min(start + 2.6, seconds - 0.5) * 30) / 30
    return start, end


def overlay(work, excerpt, width, height, seconds):
    font = prepare_font(work)
    portrait = height > width
    panel_width = int(width * (0.78 if portrait else 0.75))
    x = int(width * (0.07 if portrait else 0.12))
    size = 39 if portrait else 31
    row_height = int(size * 1.28)
    header_height = 54 if portrait else 46
    rows = display_rows(excerpt["text"], int((panel_width - 44) / (size * 0.49)))
    if not rows:
        return []
    visible_rows = min(7, max(3, len(rows)))
    panel_height = header_height + visible_rows * row_height + 24
    y = (height - panel_height) // 2
    start, end = cutaway(seconds)
    typing_end = start + (end - start) * 0.76
    steps = sum(len(row) + 1 for row in rows)
    per_character = (typing_end - start) / max(1, steps)
    events = []

    def event(layer, begin, end, tags, content):
        if motion_text.timestamp(begin) != motion_text.timestamp(end):
            events.append(f"Dialogue: {layer},{motion_text.timestamp(begin)},{motion_text.timestamp(end)},Editor,,0,0,0,,{{{tags}}}{content}")

    event(0, start, end, r"\an7\pos(0,0)\bord0\c&H001E1916&\p1",
          f"m 0 0 l {width} 0 l {width} {height} l 0 {height}")
    event(1, start, end, rf"\an7\pos({x + 20},{y + 10})\fs{int(size * 0.80)}\c&H0089C7FF&",
          motion_text.escape_text(Path(excerpt["path"]).name))
    elapsed = start
    row_tags = rf"\an7\pos({x + 20},{y + header_height})\fs{size}\q2"
    for index, row in enumerate(rows):
        completed = [colored_prefix(previous, len(previous)) for previous in rows[max(0, index - visible_rows + 1):index]]
        # A partial line gains characters at the original source position;
        # completed lines remain visible and eventually scroll out of view.
        for count in range(len(row) + 1):
            text = r"\N".join(completed + [colored_prefix(row, count) + r"{\c&H0089C7FF&}▌"])
            next_time = elapsed + per_character
            event(2, elapsed, next_time, row_tags, text)
            elapsed = next_time
    text = r"\N".join(colored_prefix(row, len(row)) for row in rows[-visible_rows:])
    event(2, typing_end, end, row_tags, text)
    ass = f"""[Script Info]
ScriptType: v4.00+
PlayResX: {width}
PlayResY: {height}
WrapStyle: 2
ScaledBorderAndShadow: yes

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Editor,{font},{size},&H00DCE9F2,&H00DCE9F2,&H001E1916,&H001E1916,0,0,0,0,100,100,0,0,1,0,0,7,0,0,0,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
"""
    (work / "code.ass").write_text(ass + "\n".join(events) + "\n", encoding="utf-8")
    return ["ass=filename=code.ass:fontsdir=fonts"]
