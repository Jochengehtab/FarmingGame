import asyncio
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

from PIL import Image
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

from pixel_art_mcp.animation import aligned_images, resolve_animation
from pixel_art_mcp.exports import export_project, replay_states
from pixel_art_mcp.raster import render
from pixel_art_mcp.store import Store


class AnimationTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.store = Store(self.temp.name)
        self.store.create("figure", width=8, height=8, anchor=[4, 7])
        self.store.draw("figure", "idle_front", "base", 0, "base", "body", [
            {"op": "rect", "color": "ink", "points": [[2, 2], [4, 5]]}])
        self.frames = [
            {"name": "step_a", "create": True, "copy_from": "idle_front", "duration_ms": 71,
             "drawings": [{"layer": "base", "operations": [
                 {"op": "translate", "region": [2, 2, 3, 4], "offset": [1, 0]},
                 {"op": "pixel", "color": "red", "at": [5, 6]}]}]},
            {"name": "step_b", "create": True, "copy_from": "step_a", "anchor": [5, 7],
             "drawings": [{"layer": "base", "operations": [
                 {"op": "erase_rect", "points": [[5, 5], [5, 6]]},
                 {"op": "pixel", "color": "white", "at": [2, 6]}]}]},
        ]

    def create_animation(self):
        result = self.store.animation_batch("figure", 1, "poses", "Walk poses", self.frames)
        self.assertEqual(result["frames"], ["step_a", "step_b"])
        self.assertEqual(result, self.store.animation_batch("figure", 1, "poses", "Walk poses", self.frames))
        self.store.edit("figure", 2, "clip", "clip_set", "Walk", {
            "name": "walk", "playback": "pingpong", "steps": [
                {"frame": "idle_front", "duration_ms": 100}, {"frame": "step_a"},
                {"frame": "step_b", "duration_ms": 123}]})

    def test_batch_is_atomic_and_history_replays_every_pose(self):
        invalid = [*self.frames, {"name": "bad", "create": True, "drawings": [{"layer": "base", "operations": [
            {"op": "translate", "region": [0, 0, 8, 8], "offset": [1, 0]}]}]}]
        with self.assertRaisesRegex(ValueError, "Frame edit 2"):
            self.store.animation_batch("figure", 1, "bad", "invalid", invalid)
        self.assertEqual(self.store.describe("figure")["revision"], 1)
        self.assertEqual(list(self.store.state("figure")[1]["frames"]), ["idle_front"])
        self.create_animation()
        reopened = Store(self.temp.name)
        last = None
        steps = []
        for event, operation, state in replay_states(reopened.records("figure")):
            last = state
            if event["kind"] == "animation_batch":
                steps.append(event["patches"][operation]["frame"])
        self.assertEqual(steps, ["step_a"]*3+["step_b"]*3)
        self.assertEqual(last, reopened.state("figure")[1])
        self.store.edit("figure", 3, "undo_clip", "undo", "Undo", {})
        self.store.edit("figure", 4, "undo_poses", "undo", "Undo", {})
        self.assertEqual(list(reopened.state("figure")[1]["frames"]), ["idle_front"])
        self.store.edit("figure", 5, "redo_poses", "redo", "Redo", {})
        self.store.edit("figure", 6, "redo_clip", "redo", "Redo", {})
        self.assertEqual(reopened.state("figure")[1], last)
        with self.assertRaisesRegex(ValueError, "used by animation"):
            self.store.edit("figure", 7, "remove", "frame_remove", "Remove", {"name": "step_a"})

    def test_timing_alignment_and_exports(self):
        self.create_animation()
        _, state = self.store.state("figure")
        timeline, playback = resolve_animation(state, "walk")
        self.assertEqual(playback, "pingpong")
        self.assertEqual([s["frame"] for s in timeline], ["idle_front", "step_a", "step_b", "step_a"])
        self.assertEqual([s["duration_ms"] for s in timeline], [100, 71, 123, 71])
        aligned, anchor = aligned_images(state, [s["frame"] for s in timeline])
        self.assertEqual(anchor, [5, 7])
        self.assertEqual(aligned["idle_front"].size, (9, 8))
        self.assertEqual(aligned["idle_front"].getpixel((3, 2)), render(state, "idle_front").getpixel((2, 2)))
        for kind, filename in (("apng", "animation.png"), ("gif", "animation.gif")):
            export = export_project(self.store, "figure", kind=kind, options={"clip": "walk", "scale": 1})
            with Image.open(Path(export["directory"]) / filename) as image:
                self.assertEqual(image.n_frames, 4)
                self.assertEqual(image.info["loop"], 0)
                for i, step in enumerate(timeline):
                    image.seek(i)
                    duration = step["duration_ms"] if kind == "apng" else round(step["duration_ms"]/10)*10
                    self.assertEqual(image.info["duration"], duration)
                    self.assertEqual(image.convert("RGBA").tobytes(), aligned[step["frame"]].tobytes())
        export = export_project(self.store, "figure", kind="package", options={"clip": "walk", "license_text": "Example"})
        with zipfile.ZipFile(Path(export["directory"]) / "release.zip") as archive:
            manifest = json.loads(archive.read("manifest.json"))
            self.assertEqual(manifest["animations"], {"walk": state["animations"]["walk"]})
            self.assertEqual(len(manifest["frames"]), 3)
        export = export_project(self.store, "figure", kind="replay", options={"clip": "walk", "follow_frames": True,
                                "fps": 10, "seconds": 3, "animation_seconds": 1, "size": [64, 64]})
        manifest = json.loads((Path(export["directory"]) / "timeline.json").read_text())
        self.assertEqual(manifest["frame_count"], 30)
        self.assertEqual({s["frame"] for s in manifest["clips"] if "frame" in s}, {"idle_front", "step_a", "step_b"})
        self.assertEqual(manifest["clips"][-1]["animation"], [s["frame"] for s in timeline])

    def test_legacy_project(self):
        # Old snapshots have no animations field. Opening and editing them must preserve the replay.
        with self.store.connection("figure") as db:
            for row in db.execute("SELECT revision,state FROM events").fetchall():
                state = json.loads(row["state"])
                del state["animations"]
                db.execute("UPDATE events SET state=? WHERE revision=?", (json.dumps(state), row["revision"]))
        self.assertEqual(self.store.describe("figure")["animations"], {})
        self.create_animation()
        for _, _, state in replay_states(self.store.records("figure")):
            last = state
        self.assertEqual(last, self.store.state("figure")[1])

    def test_mcp_animation_workflow(self):
        async def run():
            server = StdioServerParameters(command=sys.executable,
                                           args=["-m", "pixel_art_mcp.server", "--workspace", self.temp.name])
            async with stdio_client(server) as (read, write):
                async with ClientSession(read, write) as session:
                    await session.initialize()
                    tools = {tool.name for tool in (await session.list_tools()).tools}
                    self.assertIn("animation_batch", tools)
                    async def call(tool, **args):
                        result = await session.call_tool(tool, {"project": "figure", **args})
                        self.assertFalse(result.isError, result.content)
                        return result
                    batch = await call("animation_batch", expected_revision=1, request_id="mcp-poses",
                                       label="Poses", frames=self.frames)
                    self.assertEqual(batch.structuredContent["revision"], 2)
                    await call("animation_edit", expected_revision=2, request_id="mcp-clip", action="clip_set",
                               name="walk", steps=[{"frame": "step_a"}, {"frame": "step_b"}])
                    preview = await call("inspect", mode="animation", clip="walk")
                    self.assertTrue(any(item.type == "image" for item in preview.content))
                    report = json.loads(preview.content[0].text)
                    self.assertEqual(report["frames"], ["step_a", "step_b"])
                    history = await call("history_list", frame="step_b", include_pixels=True)
                    self.assertEqual(history.structuredContent["events"][0]["kind"], "animation_batch")
                    output = await call("export", kind="apng", clip="walk", scale=1)
                    path = Path(output.structuredContent["directory"]) / "animation.png"
                    self.assertTrue(path.is_file())
                    with Image.open(path) as image:
                        self.assertEqual(image.n_frames, 2)
        asyncio.run(run())


if __name__ == "__main__":
    unittest.main()
