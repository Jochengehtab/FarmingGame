"""Capture real CLion LightEdit text and reveal it as a full-frame typing shot."""
import ctypes
from ctypes import wintypes
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import tempfile

import code_motion

CACHE = Path(__file__).resolve().parent / "history-cache" / "clion-typing"


def executable():
    if os.name != "nt" or importlib.util.find_spec("PIL") is None:
        return None
    configured = os.environ.get("CLION_PATH") or shutil.which("clion64.exe")
    if configured:
        return Path(configured)
    installs = (Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "JetBrains").glob("CLion*/bin/clion64.exe")
    return next(iter(sorted(installs, reverse=True)), None)


def capture(exe, rows, filename, cancel):
    from PIL import Image, ImageGrab

    key = hashlib.sha256(json.dumps([3, str(exe), rows, filename]).encode()).hexdigest()
    directory = CACHE / key
    directory.mkdir(parents=True, exist_ok=True)
    saved = directory / "editor.png"
    saved_header = directory / "header.png"
    if saved.is_file() and saved_header.is_file():
        with Image.open(saved) as image, Image.open(saved_header) as header:
            return image.convert("RGB"), header.convert("RGB")
    # Open an independent LightEdit document containing only the selected lines.
    # No keyboard events, clipboard data or existing project files are needed.
    source = directory / filename
    source.write_text("\n" + "\n".join(rows) + "\n", encoding="utf-8")
    user32 = ctypes.windll.user32
    hwnd = None

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def visit(window, _):
        nonlocal hwnd
        if user32.IsWindowVisible(window):
            title = ctypes.create_unicode_buffer(512)
            user32.GetWindowTextW(window, title, len(title))
            if source.name in title.value and directory.name in title.value:
                hwnd = window
        return True

    subprocess.Popen([str(exe), "-e", str(source)], stdin=subprocess.DEVNULL,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(120):
        hwnd = None
        user32.EnumWindows(visit, 0)
        if hwnd:
            break
        if cancel.wait(0.25):
            raise InterruptedError("Editoraufnahme abgebrochen.")
    if not hwnd:
        raise RuntimeError("CLion hat das separate LightEdit-Dokument nicht geöffnet.")
    dpi = user32.GetDpiForWindow(hwnd) / 96
    user32.SetWindowPos(hwnd, 0, 100, 30, round(950 * dpi), round(980 * dpi), 0x14)
    if cancel.wait(1.2):
        raise InterruptedError("Editoraufnahme abgebrochen.")
    # Check that the selected document is still visible before capturing it.
    selected = hwnd
    hwnd = None
    user32.EnumWindows(visit, 0)
    if hwnd != selected:
        raise RuntimeError("Das für die Aufnahme ausgewählte CLion-Dokument ist nicht mehr aktiv.")
    image = ImageGrab.grab(window=hwnd).convert("RGB")
    header = safe_header(image, dpi)
    editor = image.crop((0, round(68 * dpi), image.width, image.height - round(27 * dpi)))
    # Validate that the editor actually contains all expected lines before caching.
    layout(editor, rows)
    editor.save(saved)
    header.save(saved_header)
    return editor, header


def safe_header(image, dpi):
    """Keep actual CLion chrome and the scratch tab, without local paths."""
    from PIL import ImageDraw, ImageFont

    top = round(40 * dpi)
    bottom = round(68 * dpi)
    header = image.crop((0, 0, image.width, bottom))
    blank = header.crop((header.width - 15, 0, header.width - 14, bottom))
    # The window title contains the cache directory. Preserve only the logo
    # and menu, and the first tab of the isolated scratch document.
    gap = round(12 * dpi)
    tab_end = next((x for x in range(round(50 * dpi), header.width - gap)
                    if all(header.getpixel((column, y)) == blank.getpixel((0, y))
                           for column in range(x, x + gap) for y in range(top, bottom))), header.width)
    menu_end = round(75 * dpi)
    header.paste(blank.crop((0, 0, 1, top)).resize((header.width - menu_end, top)), (menu_end, 0))
    if tab_end < header.width:
        header.paste(blank.crop((0, top, 1, bottom)).resize((header.width - tab_end, bottom - top)),
                     (tab_end, top))
    font = ImageFont.truetype(str(Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts" / "segoeui.ttf"),
                              round(14 * dpi))
    ImageDraw.Draw(header).text((round(86 * dpi), top // 2), "CLion", font=font,
                                fill="#d0d4da", anchor="lm")
    return header


def layout(editor, rows):
    """Measure the rendered line positions and monospaced character advance."""
    pixel = editor.load()
    dpi = editor.width / 934
    gutter = round(48 * dpi)
    bands = []
    for y in range(editor.height):
        background = pixel[round(35 * dpi), y]
        if any(max(abs(a - b) for a, b in zip(pixel[x, y], background)) > 18
               for x in range(round(4 * dpi), round(30 * dpi))):
            if bands and y - bands[-1][1] <= round(5 * dpi):
                bands[-1][1] = y
            else:
                bands.append([y, y])
    if len(bands) < len(rows) + 1:
        raise RuntimeError("CLion zeigt nicht alle Quellcodezeilen im Aufnahmebereich.")
    centers = [(top + bottom) / 2 for top, bottom in bands[:len(rows) + 1]]
    line_height = round(statistics.median(b - a for a, b in zip(centers, centers[1:])))
    if not 12 * dpi <= line_height <= 40 * dpi:
        raise RuntimeError("CLion-Zeilenhöhe konnte nicht bestimmt werden.")
    first = round(centers[1] - line_height / 2)
    bounds = []
    advances = []
    origins = []
    for index, row in enumerate(rows):
        top = first + index * line_height
        bottom = top + line_height
        if not row.strip():
            continue
        ink = [x for x in range(gutter, editor.width - round(60 * dpi))
               if any(max(abs(a - b) for a, b in zip(pixel[x, y], pixel[editor.width - 30, y])) > 35
                      for y in range(top, bottom))]
        if not ink:
            raise RuntimeError("CLion-Quelltext konnte nicht im Editorbild erkannt werden.")
        advance = (ink[-1] - ink[0] + 1) / len(row.strip())
        advances.append(advance)
        origins.append(ink[0] - (len(row) - len(row.lstrip())) * advance)
        bounds.append(ink[-1] + 1)
    return first, line_height, round(statistics.median(origins)), statistics.median(advances), max(bounds)


def render(exe, excerpt, width, height, seconds, ffmpeg, work, run_process, cancel):
    from PIL import Image, ImageDraw

    # Keep code comfortably inside the portrait feed's right-side controls.
    rows = code_motion.display_rows(excerpt["text"], 40)
    editor, header = capture(exe, rows, Path(excerpt["path"]).name, cancel)
    first, line_height, origin, advance, right = layout(editor, rows)
    strip = editor.crop((0, first, editor.width, first + line_height * len(rows)))
    gutter = round(48 * editor.width / 934)
    # Extend the editor's empty background above and below the captured snippet.
    background = strip.getpixel((strip.width - 30, 0))
    canvas_width = max(round(right / 0.81), round(line_height * (20 if height > width else 29)),
                       round((strip.height + header.height + line_height * 5) * width / height))
    canvas_height = round(canvas_width * height / width)
    canvas = Image.new("RGB", (canvas_width, canvas_height), background)
    blank = editor.crop((0, editor.height - 2, min(editor.width, canvas_width), editor.height - 1))
    canvas.paste(blank.resize((blank.width, canvas_height)), (0, 0))
    header_top = round(canvas_height * (0.13 if height > width else 0.04))
    header_width = min(header.width, canvas_width)
    canvas.paste(header.crop((0, 0, header_width, header.height)), (0, header_top))
    if header_width < canvas_width:
        canvas.paste(header.crop((header.width - 1, 0, header.width, header.height)).resize(
            (canvas_width - header_width, header.height)), (header_width, header_top))
    top = max(round((canvas_height - strip.height) * 0.44), header_top + header.height + line_height)
    canvas.paste(strip.crop((0, 0, min(strip.width, canvas_width), strip.height)), (0, top))
    total = sum(len(row) + 1 for row in rows)
    frames = round(seconds * 30)
    typing = max(1, round(frames * 0.76))
    with tempfile.TemporaryDirectory(prefix="editor-frames-", dir=work) as directory:
        directory = Path(directory)
        for frame_index in range(frames):
            if cancel.is_set():
                raise InterruptedError("Editoraufnahme abgebrochen.")
            remaining = min(total, round(total * frame_index / typing))
            frame = canvas.copy()
            draw = ImageDraw.Draw(frame)
            for index, row in enumerate(rows):
                y = top + index * line_height
                if remaining <= len(row):
                    x = round(origin + max(0, remaining) * advance)
                    mask_x = x if remaining > 0 else gutter
                    draw.rectangle((mask_x, y, canvas_width, y + line_height - 1), fill=background)
                    if remaining >= 0:
                        draw.rectangle((x, y + 2, x + 1, y + line_height - 3), fill="#b9bbc2")
                    else:
                        # Line numbers appear with their corresponding new lines.
                        draw.rectangle((0, y, gutter - 2, y + line_height - 1), fill=strip.getpixel((0, 0)))
                remaining -= len(row) + 1
            frame.save(directory / f"frame-{frame_index:04d}.png", compress_level=1)
        output = work / "editor.mp4"
        run_process([ffmpeg, "-y", "-framerate", 30, "-i", directory / "frame-%04d.png",
                     "-vf", f"scale={width}:{height}:flags=lanczos,fps=60", "-an", "-c:v", "libx264",
                     "-preset", "fast", "-crf", 19, "-pix_fmt", "yuv420p", output], work, cancel)
    return output
