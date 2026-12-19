import concurrent.futures
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

from PIL import Image
from pixel_art_mcp.exports import atlas, export_project, replay_states
from pixel_art_mcp.raster import render, new_frame
from pixel_art_mcp.store import Store


class EditorTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.store = Store(self.temp.name)
        self.store.create("figure", width=8, height=8)

    def draw(self, revision, request, operations):
        return self.store.draw("figure", "idle_front", "base", revision, request, "stroke", operations)

    def edit(self, revision, action, data=None):
        return self.store.edit("figure", revision, f"edit-{revision}", action, action, data or {})

    def test_atomic_retry_and_concurrent_write(self):
        good = {"op": "pixel", "color": "ink", "at": [2, 3]}
        with self.assertRaisesRegex(ValueError, "Operation 1"):
            self.draw(0, "bad", [good, {**good, "at": [-1, 0]}])
        self.assertEqual(self.store.state("figure")[0], 0)
        result = self.draw(0, "a", [good])
        self.assertEqual(result, self.draw(0, "a", [good]))
        with self.assertRaisesRegex(ValueError, "different"):
            self.draw(0, "a", [{**good, "at": [3, 3]}])
        def attempt(i):
            try:
                self.draw(1, str(i), [{**good, "at": [i, 1]}])
                return True
            except ValueError:
                return False
        with concurrent.futures.ThreadPoolExecutor(2) as pool:
            self.assertEqual(sum(pool.map(attempt, [4, 5])), 1)
        self.assertEqual(self.store.state("figure")[0], 2)

    def test_history_replay_undo_redo_and_branch(self):
        self.draw(0, "a", [{"op": "line", "color": "ink", "points": [[1, 1], [4, 4]]},
                           {"op": "pixel", "color": "red", "at": [2, 2]}])
        self.edit(1, "chapter")
        self.edit(2, "undo")
        self.assertIsNone(render(self.store.state("figure")[1], "idle_front").getbbox())
        self.edit(3, "redo")
        self.edit(4, "frame_add", {"name": "walk", "copy_from": "idle_front", "column": 1})
        self.edit(5, "undo")
        self.draw(6, "b", [{"op": "erase", "at": [2, 2]}])
        with self.assertRaisesRegex(ValueError, "Nothing"):
            self.edit(7, "redo")
        reopened = Store(self.temp.name)
        states = list((event, op, render(state, "idle_front").tobytes()) for event, op, state in replay_states(reopened.records("figure")))
        self.assertEqual(states[-1][2], render(reopened.state("figure")[1], "idle_front").tobytes())
        self.assertEqual([s[1] for s in states if s[0]["revision"] == 1], [0, 1])
        branch = self.store.fork("figure", 1, "variant")
        self.assertEqual(branch["forked_from"], {"project": "figure", "revision": 1})
        self.assertEqual(render(self.store.state("variant")[1], "idle_front").tobytes(), states[2][2])

    def test_package_and_replay(self):
        self.draw(0, "a", [{"op": "rect", "color": "red", "points": [[1, 1], [4, 4]]}])
        result = export_project(self.store, "figure", kind="package", options={"license_text": "Example terms"})
        with zipfile.ZipFile(Path(result["directory"]) / "release.zip") as archive:
            self.assertEqual(set(archive.namelist()), {"LICENSE.txt", "frames/idle_front.png", "manifest.json", "preview.png", "sprites.png"})
        options = dict(fps=5, seconds=2, size=(64, 64), labels=False)
        results = [export_project(self.store, "figure", kind="replay", options=options) for _ in range(2)]
        folders = [Path(result["directory"]) for result in results]
        images = sorted(folders[0].glob("frame-*.png"))
        self.assertEqual(len(images), 10)
        for path in images:
            self.assertEqual(path.read_bytes(), (folders[1] / path.name).read_bytes())
        manifest = json.loads((folders[0] / "timeline.json").read_text())
        self.assertEqual(manifest["frame_count"], 10)

    def test_profiles(self):
        for profile, columns, rows, size in [("land", 13, 6, 64), ("swim", 7, 5, 32)]:
            self.store.create(profile, profile=profile)
            state = self.store.state(profile)[1]
            with self.assertRaisesRegex(ValueError, "Missing"):
                atlas(state, True)
            state["frames"].clear()
            for row in range(5):
                for col in range(columns):
                    name = f"f{row}_{col}"
                    item = new_frame(state, name, row=row, column=col)
                    item["pixels"]["base"][0] = "ink"
                    state["frames"][name] = item
            image, meta = atlas(state, True)
            self.assertEqual(image.size, (columns*size, rows*size))
            self.assertEqual(len(meta), 5*columns)
            self.assertEqual(meta[-1]["rect"], [(columns-1)*size, 4*size, size, size])

    def test_import_and_draft(self):
        folder = Path(self.temp.name) / "imports"
        folder.mkdir()
        Image.new("RGBA", (8, 8), (1, 2, 3, 255)).save(folder / "reference.png")
        self.edit(0, "import", {"file": "reference.png", "frame": "idle_front", "layer": "base"})
        output = export_project(self.store, "figure", kind="package", options={"license_text": "Example"})
        self.assertTrue((Path(output["directory"]) / "draft.zip").exists())
        self.edit(1, "origin_update", {"index": 0, "permission": "own", "approved": True})
        self.assertEqual(render(self.store.state("figure")[1], "idle_front").getpixel((0, 0)), (1, 2, 3, 255))


if __name__ == "__main__":
    unittest.main()
