"""Compile capture adapters against immutable Git snapshots of the game."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile


DIRECTORY = Path(__file__).resolve().parent
ROOT = DIRECTORY.parents[1]
CACHE = DIRECTORY / "history-cache"
ADAPTER = DIRECTORY / "history-capture"


def archive(commit, run, cancel):
    folder = CACHE / commit
    source = folder / "source"
    if source.is_dir():
        return folder, source
    folder.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=folder) as directory:
        work = Path(directory)
        zipped = work / "source.zip"
        run(["git", "-C", ROOT, "archive", "--format=zip", f"--output={zipped}", commit], ROOT, cancel)
        extracted = work / "source"
        extracted.mkdir()
        with zipfile.ZipFile(zipped) as snapshot:
            snapshot.extractall(extracted)
        try:
            os.replace(extracted, source)
        except OSError:
            if not source.is_dir():
                raise
    return folder, source


def cmake_path():
    cmake = shutil.which("cmake")
    if cmake:
        return cmake
    candidate = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "CMake/bin/cmake.exe"
    if candidate.is_file():
        return str(candidate)
    raise ValueError("Für Git-Aufnahmen wird CMake benötigt.")


def build_options(current_build):
    for folder in Path(current_build).resolve().parents:
        cache = folder / "CMakeCache.txt"
        if not cache.is_file():
            continue
        values = {}
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            name, sep, value = line.partition("=")
            if sep:
                values[name.split(":", 1)[0]] = value
        options = []
        sdl_dir = folder / "_deps/sdl3-build"
        if (sdl_dir / "SDL3Config.cmake").is_file():
            options.append(f"-DSDL3_DIR={sdl_dir}")
        for dependency in ("SDL3", "SDL3_IMAGE"):
            path = values.get(f"FETCHCONTENT_SOURCE_DIR_{dependency}") or folder / "_deps" / f"{dependency.lower()}-src"
            if Path(path).is_dir():
                options.append(f"-DFETCHCONTENT_SOURCE_DIR_{dependency}={path}")
                if dependency == "SDL3_IMAGE":
                    options.append(f"-DSDL_IMAGE_INCLUDE={Path(path) / 'include'}")
        return options
    return []


def capture_build(current_build, commit, scene_id, run, cancel):
    folder, source = archive(commit, run, cancel)
    if not ((source / "map.h").is_file() or (source / "src/game/view/world_renderer.h").is_file()):
        raise ValueError(f"Git-Stand {commit[:7]} besitzt noch keine Weltkarte.")
    if scene_id == "terrain" and not (source / "src/game/view/tile_renderer.h").is_file():
        raise ValueError(f"Git-Stand {commit[:7]} besitzt noch keine isometrische Welt.")
    adapter = scene_id in ("world", "terrain")
    if not adapter:
        capture = source / "src/game/controller/capture.cpp"
        if not capture.is_file() or "--supports-smooth-capture" not in capture.read_text(encoding="utf-8"):
            raise ValueError(f"Git-Stand {commit[:7]} unterstützt diese Gameplay-Aufnahme noch nicht. "
                             "Für frühe Versionen stehen Weltkarte und Terrain zur Verfügung.")
    signature = hashlib.sha256()
    for file in sorted(ADAPTER.glob("*")):
        if file.is_file():
            signature.update(file.read_bytes())
    cache_name = f"adapter-{signature.hexdigest()[:10]}" if adapter else "game"
    target = "HistoryCapture" if adapter else "FarmingGame"
    # Commits from before the rename still produce a FarmingGame executable.
    names = (target,) if adapter else ("Das Kraftwerk", target)
    suffix = ".exe" if os.name == "nt" else ""

    def executables(root):
        return (directory / (name + suffix) for name in names for directory in (root / "Release", root))

    for cached in folder.glob(cache_name + "*"):
        if (cached / "ready").is_file():
            for candidate in executables(cached):
                if candidate.is_file():
                    return candidate
    cmake = cmake_path()
    options = build_options(current_build)
    # The adapter links the installed SDL library; native captures use their
    # own committed build scripts and the existing SDL source downloads.
    if adapter:
        options = [option for option in options if not option.startswith("-DFETCHCONTENT_")]
        options.append(f"-DHISTORY_SOURCE={source}")
    else:
        options = [option for option in options if not option.startswith("-DSDL_IMAGE_INCLUDE=")]
        options.append("-DBUILD_TESTING=OFF")
    # Separate build trees let two Studio windows export simultaneously.
    build = Path(tempfile.mkdtemp(prefix=cache_name + "-", dir=folder))
    try:
        run([cmake, "-S", ADAPTER if adapter else source, "-B", build,
             "-DCMAKE_BUILD_TYPE=Release", *options], ROOT, cancel)
        run([cmake, "--build", build, "--config", "Release", "--target", target, "--parallel", "4"], ROOT, cancel)
        for candidate in executables(build):
            if candidate.is_file():
                (build / "ready").write_text(commit, encoding="ascii")
                return candidate
        raise RuntimeError(f"Aufnahme-Build für {commit[:7]} fehlt nach dem Kompilieren.")
    except Exception:
        shutil.rmtree(build, ignore_errors=True)
        raise


def file_at(git, commit, *paths):
    for path in paths:
        try:
            return git("show", f"{commit}:{path}")
        except subprocess.CalledProcessError:
            continue
    return ""


def world_milestones(git, end):
    paths = ("map.h", "src/game/model/world_model.h", "src/game/model/tile_model.h", "src/game/view/world_renderer.h")
    revisions = git("log", "--first-parent", "--reverse", "--format=%H", end, "--", *paths).splitlines()
    milestones = {}
    for commit in revisions:
        world = file_at(git, commit, "map.h", "src/game/model/world_model.h", "src/game/model/map_model.h")
        tile = file_at(git, commit, "src/game/model/tile_model.h")
        renderer = file_at(git, commit, "src/game/view/world_renderer.h")
        if "normalizedOctave2D_01" in world:
            milestones.setdefault("noise", commit)
        if "generateChunk" in tile:
            milestones.setdefault("tiles", commit)
        if "WORLD_SEED" in tile and "selection.x" in tile:
            milestones.setdefault("seed", commit)
        if "generateWaterways" in world:
            milestones.setdefault("rivers", commit)
        if "LakeMotion" in renderer and "refreshWater" in renderer:
            milestones.setdefault("water", commit)
    return milestones
