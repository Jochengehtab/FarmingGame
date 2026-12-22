"""Fish Audio Drama 3 through the local llama.cpp TTS executable."""
import hashlib
from contextlib import contextmanager
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import urllib.error
import urllib.request
import zipfile


RUNTIME = Path(__file__).resolve().parent / "voice-runtime"
MODEL = RUNTIME / "drama-3-gguf"
TOOLS = RUNTIME / "drama-llama"
MODEL_ID = "ggml-org/drama-3-GGUF"
MODEL_REVISION = "b11e7887a6cca16f1aa06a2555ece8ad38dad37f"
MODEL_FILES = {"drama-3-Q4_K_M.gguf": 20556053760}
REFERENCE_MODEL_ID = "vladshup/drama3-apex-gguf"
REFERENCE_MODEL_REVISION = "3bcd4c21070c50ba8cf71384b9d5eb145af0651c"
PROJECTION = "mmproj-drama3-q8_0.gguf"
PROJECTION_SIZE = 2171976224
REFERENCES = {
    "michael": {"label": "Michael · tief", "path": MODEL / "male-reference.wav",
                "url": "https://cdn-uploads.huggingface.co/production/uploads/61b253b7ac5ecaae3d1efe0c/EPFciGtTU1YUXu8MAw7DX.wav",
                "sha": "8fc730c805bccf6f29a0696f287998f3475df5d84fe6b7b4f398783736c59c5c", "size": 487244},
    "eric": {"label": "Eric · jung und heller", "path": MODEL / "male-reference-eric.wav",
             "url": "https://cdn-uploads.huggingface.co/production/uploads/61b253b7ac5ecaae3d1efe0c/JhqPjbpMhraUv5nTSPpwD.wav",
             "sha": "da329de5785d45a8d9ec3cf573d6d573b322e0dfd53474eeac19521dcc2335f0", "size": 396044},
    "fenrir": {"label": "Fenrir · lebhaft", "path": MODEL / "male-reference-fenrir.wav",
               "url": "https://cdn-uploads.huggingface.co/production/uploads/61b253b7ac5ecaae3d1efe0c/c0R9caBdBiNjGUUalI_DQ.wav",
               "sha": "489a7418f3ba9376d0eada53e2ad03e40a24fe148d9361150ef61f9693aec918", "size": 420044},
    "streamer": {"label": "Streamer · echte Referenz", "path": MODEL / "male-reference-streamer.flac",
                 "url": "https://huggingface.co/datasets/alejandro-hp/AlephTTS-data/resolve/b81bae9c4d7fbfd0d5988e6a844af60bd50c7bc3/train/stream_0183.flac",
                 "sha": "63e1d724efa67273cc84f4b12f6d74abe345982a0266e06eef3103c5e19fa750", "size": 780964,
                 "text": "So the thing about this game is that it looks simple at first, but once you get into the later levels, it becomes this really deep strategy game where every decision matters."},
}
REFERENCE_TEXT = "Life is like a box of chocolates. You never know what you're gonna get."
DEFAULT_PROFILE = "streamer"
RELEASE = "b13549"
ARCHIVES = {
    f"llama-{RELEASE}-bin-win-cuda-12.4-x64.zip": "beed47fb4fd5e3ed33f53905e8ec192765303f6ac2d5b6b4e04c650534996d4d",
    "cudart-llama-bin-win-cuda-12.4-x64.zip": "8c79a9b226de4b3cacfd1f83d24f962d0773be79f1e7b75c6af4ded7e32ae1d6",
}
CUDA_DLLS = ("cudart64_12.dll", "cublas64_12.dll", "cublasLt64_12.dll")


def executable():
    name = "llama-tts.exe" if os.name == "nt" else "llama-tts"
    local = TOOLS / "bin" / name
    return local if local.is_file() else shutil.which(name)


def model_ready():
    return all((MODEL / name).is_file() and (MODEL / name).stat().st_size == size
               for name, size in {**MODEL_FILES, PROJECTION: PROJECTION_SIZE}.items())


def ready(profile=DEFAULT_PROFILE):
    ref = REFERENCES[profile]
    return bool(executable()) and model_ready() and ref["path"].is_file() and ref["path"].stat().st_size == ref["size"] and (
        os.name != "nt" or all((TOOLS / "bin" / name).is_file() for name in CUDA_DLLS))


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def download_archive(name):
    TOOLS.mkdir(parents=True, exist_ok=True)
    path = TOOLS / name
    if path.is_file() and sha256(path) == ARCHIVES[name]:
        return path
    # Resume partially downloaded release archives as well.
    offset = path.stat().st_size if path.is_file() else 0
    url = f"https://github.com/ggml-org/llama.cpp/releases/download/{RELEASE}/{name}"
    request = urllib.request.Request(url, headers={"Range": f"bytes={offset}-"} if offset else {})
    try:
        with urllib.request.urlopen(request, timeout=120) as response:
            append = offset and response.status == 206
            with path.open("ab" if append else "wb") as target:
                shutil.copyfileobj(response, target, 1024 * 1024)
    except urllib.error.HTTPError as error:
        if error.code == 416 and offset:
            path.unlink()
            return download_archive(name)
        raise
    if sha256(path) != ARCHIVES[name]:
        raise RuntimeError(f"Prüfsumme der llama.cpp-Datei stimmt nicht: {name}")
    return path


def extract_runtime(path):
    target = TOOLS / "bin"
    target.mkdir(exist_ok=True)
    with zipfile.ZipFile(path) as archive:
        for member in archive.infolist():
            filename = Path(member.filename).name
            if filename == "llama-tts.exe" or filename.lower().endswith(".dll") or filename.startswith("LICENSE"):
                with archive.open(member) as source, (target / filename).open("wb") as dest:
                    shutil.copyfileobj(source, dest)


def install_runtime(profile=None):
    MODEL.mkdir(parents=True, exist_ok=True)
    references = (REFERENCES[profile],) if profile else REFERENCES.values()
    for ref in references:
        path = ref["path"]
        if path.is_file() and sha256(path) == ref["sha"]:
            continue
        temporary = path.with_suffix(".tmp")
        with urllib.request.urlopen(ref["url"], timeout=60) as source, temporary.open("wb") as target:
            shutil.copyfileobj(source, target)
        if sha256(temporary) != ref["sha"]:
            raise RuntimeError("Die Prüfsumme der männlichen Referenzstimme stimmt nicht.")
        temporary.replace(path)
    if os.name != "nt":
        if not executable():
            raise RuntimeError("Bitte eine aktuelle llama.cpp-Version mit llama-tts und Drama-3-Unterstützung installieren.")
        return
    if not (TOOLS / "bin" / "llama-tts.exe").is_file():
        extract_runtime(download_archive(next(iter(ARCHIVES))))
    # Reuse the CUDA libraries already installed for Dia, if available.
    target = TOOLS / "bin"
    torch_lib = RUNTIME / "dia-venv" / "Lib" / "site-packages" / "torch" / "lib"
    for name in CUDA_DLLS:
        if not (target / name).is_file() and (torch_lib / name).is_file():
            try:
                os.link(torch_lib / name, target / name)
            except OSError:
                shutil.copyfile(torch_lib / name, target / name)
    if not all((target / name).is_file() for name in CUDA_DLLS):
        extract_runtime(download_archive("cudart-llama-bin-win-cuda-12.4-x64.zip"))
    subprocess.run([str(executable()), "--list-devices"], cwd=target, check=True,
                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))


@contextmanager
def generation_lock(cancel):
    """Avoid loading two copies of the large model simultaneously."""
    TOOLS.mkdir(parents=True, exist_ok=True)
    with (TOOLS / "generation.lock").open("a+b") as lock:
        if os.name == "nt":
            import msvcrt
            acquire = lambda: msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
            release = lambda: msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)
        else:
            import fcntl
            acquire = lambda: fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            release = lambda: fcntl.flock(lock, fcntl.LOCK_UN)
        while True:
            try:
                lock.seek(0)
                acquire()
                break
            except OSError:
                if cancel.wait(0.25):
                    raise InterruptedError("Drama-3-Generierung abgebrochen.")
        try:
            yield
        finally:
            lock.seek(0)
            release()


def arguments(text, seed, output, frames=1800, cpu_experts=33, profile=DEFAULT_PROFILE):
    # Keep most routed experts of the 35B MoE in system RAM. The attention
    # layers, remaining experts and audio codec can use a 12 GB NVIDIA GPU.
    return [executable(), "-m", MODEL / "drama-3-Q4_K_M.gguf",
            "-mm", MODEL / PROJECTION, "--tts-speaker-file", REFERENCES[profile]["path"],
            "--tts-speaker-text", REFERENCES[profile].get("text", REFERENCE_TEXT), "-p", text, "--seed", seed,
            "-ngl", "all", "--n-cpu-moe", cpu_experts, "-c", 2048, "-b", 128, "-ub", 128,
            "-t", min(12, os.cpu_count() or 1), "-n", frames, "--output", output]


def generate(text, seed, output, frames, run, cancel, profile=DEFAULT_PROFILE):
    for layers in (33, 36, 40):
        try:
            run(arguments(text, seed, output, frames, layers, profile), Path(executable()).resolve().parent, cancel)
            return
        except RuntimeError as error:
            if layers == 40 or not re.search(r"out of memory|failed to allocat|allocat.*failed|cudaMalloc", str(error), re.I):
                raise


if __name__ == "__main__":
    install_runtime(sys.argv[1] if len(sys.argv) > 1 else None)
