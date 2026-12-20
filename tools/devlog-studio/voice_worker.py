"""Inference in a separate Python environment. No network during generation."""
import json
import os
from pathlib import Path
import sys

import voice


def download(engine):
    if engine == "drama":
        os.environ["HF_HUB_DISABLE_XET"] = "1"
        os.environ["HF_HUB_ENABLE_HF_TRANSFER"] = "0"
        os.environ.setdefault("HF_HUB_DOWNLOAD_TIMEOUT", "120")
    from huggingface_hub import hf_hub_download, snapshot_download

    if engine == "drama":
        import drama
        snapshot_download(drama.MODEL_ID, revision=drama.MODEL_REVISION, local_dir=drama.MODEL,
                          allow_patterns=[*drama.MODEL_FILES, "README.md", ".src_sha"], max_workers=2)
        hf_hub_download(drama.REFERENCE_MODEL_ID, drama.PROJECTION, revision=drama.REFERENCE_MODEL_REVISION,
                        local_dir=drama.MODEL)
        hf_hub_download("fishaudio/drama-3", "LICENSE", local_dir=drama.MODEL)
    elif engine == "dia":
        for repo, revision, folder in (("nari-labs/Dia-1.6B-0626", voice.DIA_REVISION, "dia"),
                                       ("descript/dac_44khz", voice.DAC_REVISION, "dac")):
            snapshot_download(repo, revision=revision, local_dir=voice.RUNTIME / folder,
                              allow_patterns=["*.json", "*.safetensors", "README.md"])
    else:
        snapshot_download(voice.MODEL_ID, revision=voice.MODEL_REVISION, local_dir=voice.MODEL,
                          allow_patterns=["onnx/*_q4.onnx*", "*.json", "README.md"])
        hf_hub_download("onnx-community/chatterbox-ONNX", "default_voice.wav", revision=voice.REFERENCE_REVISION,
                        local_dir=voice.MODEL)


class Chatterbox:
    """Quantized ONNX graph pipeline based on the upstream model card."""

    def __init__(self):
        import numpy as np
        import onnxruntime as ort
        import soundfile as sf
        from tokenizers import Tokenizer

        self.np = np
        self.sf = sf
        self.tokenizer = Tokenizer.from_file(str(voice.MODEL / "tokenizer.json"))
        options = ort.SessionOptions()
        options.intra_op_num_threads = min(8, os.cpu_count() or 1)
        options.inter_op_num_threads = 1
        options.log_severity_level = 3
        def session(name):
            return ort.InferenceSession(str(voice.MODEL / "onnx" / f"{name}_q4.onnx"),
                                        sess_options=options, providers=["CPUExecutionProvider"])

        encoder = session("speech_encoder")
        self.embed = session("embed_tokens")
        self.language = session("language_model")
        self.decoder = session("conditional_decoder")
        reference, rate = sf.read(voice.MODEL / "default_voice.wav", dtype="float32")
        if reference.ndim == 2:
            reference = reference.mean(axis=1)
        if rate != 24000:
            reference = np.interp(np.arange(round(len(reference) * 24000 / rate)) * rate / 24000,
                                  np.arange(len(reference)), reference).astype(np.float32)
        self.condition, self.prompt, self.speaker, self.features = encoder.run(None, {"audio_values": reference[None, :]})

    def generate(self, text, seed, output, delivery="expressive"):
        np = self.np
        # The model's original English tokenizer and audio-token vocabulary.
        text = " ".join(text.split())
        if text[0].islower():
            text = text[0].upper() + text[1:]
        if text[-1] not in ".!?],-":
            text += "."
        ids = np.array([self.tokenizer.encode(text).ids], dtype=np.int64)
        rng = np.random.default_rng(seed)
        generated = np.array([[6561]], dtype=np.int64)
        embeds = self.embed.run(None, {"input_ids": ids})[0]
        embeds = np.concatenate((self.condition, embeds), axis=1)
        mask = np.ones(embeds.shape[:2], dtype=np.int64)
        positions = np.arange(embeds.shape[1], dtype=np.int64)[None, :]
        past = {entry.name: np.zeros((1, 16, 0, 64), dtype=np.float32)
                for entry in self.language.get_inputs() if "past_key_values" in entry.name}
        temperature = 0.65 if delivery == "natural" else 0.8
        for _ in range(1024):
            result = self.language.run(None, {"inputs_embeds": embeds, "attention_mask": mask,
                                               "position_ids": positions, **past})
            scores = result[0][0, -1].copy()
            scores[6561] = -np.inf
            previous = np.unique(generated)
            scores[previous] = np.where(scores[previous] < 0, scores[previous] * 1.2, scores[previous] / 1.2)
            best = np.argsort(scores)[-50:]
            weights = np.exp((scores[best] - scores[best].max()) / temperature)
            token = int(rng.choice(best, p=weights / weights.sum()))
            if token == 6562:
                break
            ids = np.array([[token]], dtype=np.int64)
            generated = np.concatenate((generated, ids), axis=1)
            past = dict(zip(past, result[1:]))
            positions = positions[:, -1:] + 1
            mask = np.concatenate((mask, np.ones((1, 1), dtype=np.int64)), axis=1)
            embeds = self.embed.run(None, {"input_ids": ids})[0]
        else:
            raise RuntimeError("Die Sprache hat das Modelllimit erreicht. Bitte den Sprechtext kürzen.")
        tokens = generated[:, 1:]
        if not tokens.size:
            raise RuntimeError("Das Stimmenmodell hat keinen Ton erzeugt. Bitte einen anderen Seed testen.")
        tokens = np.concatenate((self.prompt, tokens, np.full((1, 3), 4299, dtype=np.int64)), axis=1)
        audio = self.decoder.run(None, {"speech_tokens": tokens, "speaker_embeddings": self.speaker,
                                        "speaker_features": self.features})[0].squeeze()
        peak = np.max(np.abs(audio))
        if not np.isfinite(peak) or peak < 0.001:
            raise RuntimeError("Das Stimmenmodell hat keinen gültigen Ton erzeugt.")
        audio *= min(1.0, 0.9 / peak)
        self.sf.write(output, audio, 24000, subtype="PCM_16")


class Dia:
    def __init__(self):
        import torch
        from transformers import DacModel, DiaFeatureExtractor, DiaForConditionalGeneration, DiaProcessor, DiaTokenizer

        if not torch.cuda.is_available():
            raise RuntimeError("Dia benötigt eine NVIDIA-GPU mit CUDA. Chatterbox läuft auch auf der CPU.")
        self.torch = torch
        path = voice.RUNTIME / "dia"
        codec = DacModel.from_pretrained(voice.RUNTIME / "dac", local_files_only=True).to("cuda").eval()
        self.processor = DiaProcessor(DiaFeatureExtractor.from_pretrained(path, local_files_only=True),
                                      DiaTokenizer.from_pretrained(path, local_files_only=True), codec)
        self.model = DiaForConditionalGeneration.from_pretrained(path, local_files_only=True,
                                                                 dtype=torch.float16).to("cuda").eval()

    def generate(self, text, seed, output, delivery="expressive"):
        self.torch.manual_seed(seed)
        with self.torch.inference_mode():
            inputs = self.processor(text=[text], padding=True, return_tensors="pt").to("cuda")
            # Dia can continue a reaction as a conversation. A short
            # audio-token budget is enough for a single scream.
            scream = voice.standalone_scream(text)
            max_tokens = 350 if scream else 2800
            parameters = {"temperature": 1.15} if delivery == "natural" and not scream else {}
            tokens = self.model.generate(**inputs, max_new_tokens=max_tokens, **parameters)
            audio = self.processor.batch_decode(tokens)
            for index, signal in enumerate(audio):
                signal = signal.float()
                peak = signal.abs().max().item()
                if not self.torch.isfinite(signal).all() or peak < 0.001:
                    raise RuntimeError("Dia hat keinen gültigen Ton erzeugt. Bitte eine andere Stimmenvariante wählen.")
                # Preserve the waveform before converting it to PCM. Meme
                # clipping is applied later, deliberately, in the studio.
                audio[index] = signal * min(1.0, 0.9 / peak)
            self.processor.save_audio(audio, output)


if __name__ == "__main__":
    engine = sys.argv[2] if len(sys.argv) > 2 else "chatterbox"
    if sys.argv[1] == "--download":
        download(engine)
    else:
        os.environ["HF_HUB_OFFLINE"] = "1"
        os.environ["TRANSFORMERS_OFFLINE"] = "1"
        model = Dia() if engine == "dia" else Chatterbox()
        for job in json.loads(Path(sys.argv[1]).read_text(encoding="utf-8")):
            model.generate(job["text"], job["seed"], job["output"], job.get("delivery", "expressive"))
