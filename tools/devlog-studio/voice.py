"""Local expressive voice settings and isolated inference runtimes."""
import ctypes
from contextlib import nullcontext
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import drama


DIRECTORY = Path(__file__).resolve().parent
RUNTIME = DIRECTORY / "voice-runtime"
MODEL = RUNTIME / "chatterbox"
PYTHON = RUNTIME / "venv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
WORKER = DIRECTORY / "voice_worker.py"
MODEL_ID = "ResembleAI/chatterbox-turbo-ONNX"
MODEL_REVISION = "d21799bd0354adb85e348b8a0442a8405110a2cf"
REFERENCE_REVISION = "3cab09af388d3f02bba43443fce88c1f4525ac43"
GRAPHS = ("speech_encoder", "embed_tokens", "language_model", "conditional_decoder")
REQUIREMENTS = ("onnxruntime==1.23.2", "tokenizers==0.22.1", "huggingface_hub[hf_xet]>=0.34,<1",
                "soundfile==0.13.1")
DIA_PYTHON = RUNTIME / "dia-venv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
DIA_REVISION = "ef2795fcc29c5abe6ffc91fd33808588b49bbc66"
DAC_REVISION = "c1bc521685adf9cfe247bc39a5ca58917eda1ac4"
ENGINES = {"chatterbox": "Chatterbox Turbo · CPU", "dia": "Dia 1.6B · NVIDIA GPU",
           "drama": "Fish Audio Drama 3 · GPU + RAM"}
DEFAULT_ENGINE = "drama"
DRAMA_VOICES = {key: ref["label"] for key, ref in drama.REFERENCES.items()}
DELIVERIES = {"natural": "Natürlich · spontaner Kommentar", "expressive": "Ausdrucksstark · Reaktionen"}
TAGS = {"Lachen": "[laugh]", "Kichern": "[chuckle]", "Überraschung": "[gasp]",
        "Seufzen": "[sigh]", "Stöhnen": "[groan]", "Husten": "[cough]",
        "Schniefen": "[sniff]", "Psst": "[shush]", "Räuspern": "[clear throat]"}
DIA_TAGS = {"[laugh]": "(laughs)", "[chuckle]": "(chuckle)", "[gasp]": "(gasps)",
            "[sigh]": "(sighs)", "[groan]": "(groans)", "[cough]": "(coughs)",
            "[sniff]": "(sniffs)", "[clear throat]": "(clears throat)", "[scream]": "(screams)"}
DRAMA_TAGS = {"[laugh]": "[laughs]", "[chuckle]": "[chuckles]", "[gasp]": "[gasps]",
              "[sigh]": "[sighs]", "[groan]": "[groans]", "[cough]": "[coughs]",
              "[sniff]": "[sniffs]", "[clear throat]": "[clears throat]", "[scream]": "[screams]"}
DRAMA_DIRECTIONS = {"Leise einatmen (Drama 3)": "[soft breath]",
                    "Kurze Denkpause (Drama 3)": "[short pause]"}
NATURAL_DIRECTION = "[speaking off the cuff to a friend, soft relaxed onset, varied conversational pace, small natural hesitations]"
SUGGESTIONS = {"swim": "Wait, I can swim now?!", "jump": "Up we go! [chuckle]",
               "camp": "Look at this little camp!", "world": "There's a whole world to explore!",
               "terrain": "Look how this terrain comes together!"}


def ready(engine=DEFAULT_ENGINE, profile=drama.DEFAULT_PROFILE):
    if engine == "drama":
        return drama.ready(profile)
    if engine == "dia":
        return (DIA_PYTHON.is_file() and (RUNTIME / "dia-ready").is_file() and
                all((RUNTIME / "dia" / f"model-0000{i}-of-00002.safetensors").is_file() for i in (1, 2)) and
                (RUNTIME / "dac/model.safetensors").is_file())
    return (PYTHON.is_file() and (RUNTIME / "ready").is_file() and
            (MODEL / "tokenizer.json").is_file() and (MODEL / "default_voice.wav").is_file() and
            all((MODEL / "onnx" / f"{name}_q4.onnx{suffix}").is_file()
                for name in GRAPHS for suffix in ("", "_data")))


def installing(engine):
    try:
        marker = RUNTIME / f"{engine}-install.pid"
        if engine == "drama" and not marker.exists() and not drama.model_ready():
            marker = RUNTIME / ("drama-3-reference-download.pid" if (drama.MODEL / "drama-3-Q4_K_M.gguf").is_file()
                                else "drama-3-gguf-download.pid")
        pid = int(marker.read_text(encoding="ascii"))
        if os.name == "nt":
            kernel = ctypes.windll.kernel32
            kernel.OpenProcess.restype = ctypes.c_void_p
            handle = kernel.OpenProcess(0x1000, False, pid)
            if not handle:
                return False
            try:
                code = ctypes.c_ulong()
                return bool(kernel.GetExitCodeProcess(ctypes.c_void_p(handle), ctypes.byref(code))) and code.value == 259
            finally:
                kernel.CloseHandle(ctypes.c_void_p(handle))
        os.kill(pid, 0)
        return True
    except (OSError, ValueError):
        return False


def install(engine, run, cancel, progress, profile=None):
    RUNTIME.mkdir(exist_ok=True)
    if installing(engine):
        raise ValueError("Dieses Stimmenmodell wird bereits installiert.")
    marker = RUNTIME / f"{engine}-install.pid"
    marker.write_text(str(os.getpid()), encoding="ascii")
    try:
        install_runtime(engine, run, cancel, progress, profile)
    finally:
        marker.unlink(missing_ok=True)


def install_runtime(engine, run, cancel, progress, profile=None):
    if engine == "drama":
        progress(0, 3, "Lokale llama.cpp-Laufzeit wird eingerichtet")
        run([sys.executable, Path(drama.__file__), *([profile] if profile else [])], DIRECTORY, cancel)
        if not drama.model_ready():
            python = DIA_PYTHON if DIA_PYTHON.is_file() else PYTHON
            if not python.is_file():
                run([sys.executable, "-m", "venv", python.parent.parent], DIRECTORY, cancel)
            run([python, "-m", "pip", "install", "huggingface_hub>=0.34,<1"], DIRECTORY, cancel)
            progress(1, 3, "Drama 3 und Referenz-Encoder werden heruntergeladen (22,7 GB)")
            run([python, WORKER, "--download", engine], DIRECTORY, cancel)
        progress(3, 3, "Lokale Stimme ist bereit")
        return
    python = DIA_PYTHON if engine == "dia" else PYTHON
    if not python.is_file():
        progress(0, 3, "Lokale Python-Umgebung wird eingerichtet")
        run([sys.executable, "-m", "venv", python.parent.parent], DIRECTORY, cancel)
    progress(1, 3, "Sprachlaufzeit wird installiert")
    if engine == "dia":
        run([python, "-m", "pip", "install", "transformers==4.57.6", "soundfile==0.13.1",
             "huggingface_hub[hf_xet]>=0.34,<1"], DIRECTORY, cancel)
    else:
        run([python, "-m", "pip", "install", *REQUIREMENTS], DIRECTORY, cancel)
    progress(2, 3, "Sprachmodell wird heruntergeladen (Dia ca. 6,8 GB)" if engine == "dia" else
             "Chatterbox-Modell wird heruntergeladen (ca. 730 MB)")
    run([python, WORKER, "--download", engine], DIRECTORY, cancel)
    if engine == "dia":
        progress(2, 3, "CUDA-Laufzeit für Dia wird installiert (ca. 3,3 GB)")
        run([python, "-m", "pip", "install", "torch==2.7.1", "--index-url",
             "https://download.pytorch.org/whl/cu128"], DIRECTORY, cancel)
    marker, revision = ("dia-ready", DIA_REVISION) if engine == "dia" else ("ready", MODEL_REVISION)
    (RUNTIME / marker).write_text(revision, encoding="ascii")
    progress(3, 3, "Lokale Stimme ist bereit")


def script(text, engine="chatterbox", delivery="expressive"):
    text = text.strip()
    if re.fullmatch(r"(?:h[aei]+[\s,!.?]*){2,}", text, flags=re.I):
        text = "[chuckle]" if text.lower().startswith("he") else "[laugh]"
    elif vowel_duration(text):
        letters = text.rstrip("!?.")
        text = letters[0].upper() + letters[0].lower() * (len(letters) - 2) + "h!"
    if engine == "dia":
        for tag, replacement in DIA_TAGS.items():
            text = text.replace(tag, replacement)
        if text and not text.startswith(("[S1]", "[S2]")):
            text = "[S1] " + text
    elif engine == "drama":
        for tag, replacement in DRAMA_TAGS.items():
            text = text.replace(tag, replacement)
        text = re.sub(r"<\|speaker:\d+\|>\s*", "", text).strip()
        if text:
            spoken = re.sub(r"\[[^\]]+\]", "", text).strip(" .!?")
            sound_tags = tuple(DRAMA_TAGS.values()) + tuple(DRAMA_DIRECTIONS.values())
            if (delivery == "natural" and spoken and not vowel_duration(spoken) and
                    (not text.startswith("[") or text.startswith(sound_tags))):
                text = NATURAL_DIRECTION + " " + text
            text = "<|speaker:0|> " + text
    return text


def vowel_duration(text):
    letters = text.strip().rstrip("!?.")
    if len(letters) >= 5 and re.fullmatch(r"([aeiou])\1*h*", letters, flags=re.I):
        return min(8.0, len(letters) * 0.22)
    return 0


def standalone_scream(text):
    return bool(re.fullmatch(r"(?:(?:\[S[12]\]|<\|speaker:\d+\|>)\s*)?(?:\[screams?\]|\(screams\))[!?.]*", text.strip(), flags=re.I))


def delivery(project):
    return project.get("voice_delivery", "natural")


def drama_voice(project):
    return project.get("drama_voice", drama.DEFAULT_PROFILE)


def validate(project):
    engine = project.get("voice_engine", DEFAULT_ENGINE)
    if not isinstance(project.get("voice_enabled", False), bool) or engine not in ENGINES:
        raise ValueError("Ungültige Voiceover-Einstellung.")
    if not isinstance(project.get("voice_continuous", False), bool):
        raise ValueError("Ungültige Einstellung für den durchgehenden Kommentar.")
    if delivery(project) not in DELIVERIES:
        raise ValueError("Unbekannter Sprechstil.")
    if drama_voice(project) not in DRAMA_VOICES:
        raise ValueError("Unbekannte Drama-3-Stimme.")
    seed = project.get("voice_seed", 42)
    if type(seed) is not int or not 0 <= seed < 2**32:
        raise ValueError("Der Stimmen-Seed muss zwischen 0 und 4294967295 liegen.")
    for scene in project["scenes"]:
        text = scene.get("voice", "")
        if not isinstance(text, str) or len(text) > 400:
            raise ValueError("Sprechtexte dürfen höchstens 400 Zeichen enthalten.")
        hold = scene.get("voice_hold", 0)
        if type(hold) not in (int, float) or not 0 <= hold <= 30:
            raise ValueError("Die gewünschte Sprechdauer muss zwischen 0 und 30 Sekunden liegen.")
        meme = scene.get("voice_meme", 0)
        if type(meme) is not int or not 0 <= meme <= 100:
            raise ValueError("Die Meme-Übersteuerung muss zwischen 0 und 100 Prozent liegen.")
    if project.get("voice_continuous") and engine in ("dia", "drama"):
        text = " ".join(scene.get("voice", "").strip() for scene in project["scenes"])
        if len(script(text, engine, delivery(project)).encode("utf-8")) > 1024:
            raise ValueError("Der durchgehende Kommentar überschreitet das Textlimit. Bitte kürzen oder szenenweises Voiceover wählen.")


def generate(scenes, seed, engine, work, run, cancel, delivery="expressive", profile=drama.DEFAULT_PROFILE):
    """Generate missing WAVs in one inference process; cache identical requests."""
    if not ready(engine, profile):
        raise ValueError("Bitte im Reiter Voiceover zuerst das gewählte Stimmenmodell installieren.")
    cache = RUNTIME / "cache"
    cache.mkdir(exist_ok=True)
    jobs = {}
    outputs = {}
    for index, scene in scenes:
        text = script(scene.get("voice", ""), engine,
                      "expressive" if scene.get("voice_meme", 0) else delivery)
        if not text:
            continue
        if engine == "chatterbox" and ("[scream]" in text or "(screams)" in text):
            raise ValueError("Bitte für Schreie Dia oder Drama 3 auswählen.")
        if engine == "dia" and "[shush]" in text:
            raise ValueError("Psst wird von Chatterbox unterstützt.")
        revision = {"dia": DIA_REVISION, "drama": drama.MODEL_REVISION}.get(engine, MODEL_REVISION)
        version = {"dia": 5, "drama": [drama.RELEASE, drama.REFERENCE_MODEL_REVISION,
                                      drama.REFERENCES[profile]["sha"]]}.get(engine, 2)
        parameters = [revision, version, seed, text]
        if delivery == "natural":
            parameters.append(delivery)
        key = hashlib.sha256(json.dumps(parameters, ensure_ascii=False).encode()).hexdigest()
        path = cache / f"{key}.wav"
        outputs[index] = path
        if not path.is_file() and key not in jobs:
            jobs[key] = {"text": text, "seed": seed, "delivery": delivery, "output": str(work / f"{key}.wav")}
    with drama.generation_lock(cancel) if engine == "drama" and jobs else nullcontext():
        jobs = {key: job for key, job in jobs.items() if not (cache / f"{key}.wav").is_file()}
        if engine == "drama":
            for job in jobs.values():
                frames = 150 if standalone_scream(job["text"]) else 1800
                drama.generate(job["text"], job["seed"], job["output"], frames, run, cancel, profile)
        elif jobs:
            request = work / "voice-jobs.json"
            request.write_text(json.dumps(list(jobs.values()), ensure_ascii=False), encoding="utf-8")
            run([DIA_PYTHON if engine == "dia" else PYTHON, WORKER, request, engine], DIRECTORY, cancel)
        for key, job in jobs.items():
            destination = cache / f"{key}.wav"
            if destination.is_file():
                continue
            with tempfile.NamedTemporaryFile(dir=cache, delete=False) as file:
                temporary = Path(file.name)
            try:
                shutil.copyfile(job["output"], temporary)
                try:
                    os.replace(temporary, destination)
                except PermissionError:
                    if not destination.is_file():
                        raise
            finally:
                temporary.unlink(missing_ok=True)
    return outputs
