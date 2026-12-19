"""Regression checks for social typography and generated audio."""
from pathlib import Path
import tempfile
import threading
import unittest
import wave

import studio


class StudioTests(unittest.TestCase):
    def test_social_word_wrap_and_timing(self):
        project = studio.new_project()
        scene = project["scenes"][1]
        scene["text"] = "Handgezeichnete Sprunganimation"
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            filters = studio.social_overlay(work, scene, "9x16", project, 1)
            parts = [path.read_text(encoding="utf-8") for path in sorted(work.glob("scene-*.txt"))]
            self.assertEqual(parts, scene["text"].split())
            self.assertFalse(list(work.glob("hook-*.txt")))
            self.assertFalse(list(work.glob("cta-*.txt")))
            self.assertTrue(any("lt(t,3.000)" in draw for draw in filters))

    def test_music_is_repeatable_and_exact_length(self):
        project = studio.new_project()
        project["scenes"] = project["scenes"][:1]
        project["scenes"][0]["seconds"] = 3
        project["music_seed"] = 123456
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "music.wav"
            cancel = threading.Event()
            self.assertTrue(studio.render_music(project, path, cancel))
            original = path.read_bytes()
            with wave.open(str(path), "rb") as audio:
                self.assertEqual(audio.getnchannels(), 2)
                self.assertEqual(audio.getframerate(), 48000)
                self.assertEqual(audio.getnframes(), 3 * 48000)
                self.assertNotEqual(audio.readframes(1000), bytes(4000))
            studio.render_music(project, path, cancel)
            self.assertEqual(original, path.read_bytes())
            project["music_seed"] += 1
            studio.render_music(project, path, cancel)
            self.assertNotEqual(original, path.read_bytes())

    def test_legacy_project_defaults(self):
        project = {"title": "Devlog", "scenes": [{"id": "world", "text": "Map", "seconds": 3}]}
        studio.validate(project)
        self.assertEqual(studio.video_duration(project), 5)
        self.assertFalse(studio.render_music(project, Path("unused.wav"), threading.Event()))


if __name__ == "__main__":
    unittest.main()
