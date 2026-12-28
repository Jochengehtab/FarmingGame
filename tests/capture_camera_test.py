"""Check that the camp pan translates a static terrain patch without raster wobble."""
import math
from pathlib import Path
import subprocess
import sys
import tempfile

WIDTH, HEIGHT, FPS = 648, 360, 60
FRAMES = 3 * FPS
ROW_BYTES = WIDTH * 4
FRAME_BYTES = ROW_BYTES * HEIGHT


def main():
    game = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as directory:
        raw = Path(directory) / "camp.rgba"
        subprocess.run([game, "--capture-scene", "camp", str(WIDTH), str(HEIGHT),
                        str(FRAMES), raw, str(FPS)], cwd=game.parent, check=True)
        assert raw.stat().st_size == FRAMES * FRAME_BYTES
        with raw.open("rb") as stream:
            reference = stream.read(FRAME_BYTES)
            # Width + two overscan pixels is 650, so the first horizontal
            # camera offset is integral. This patch is outside the combat area.
            for frame in range(1, FRAMES):
                progress = frame / (FRAMES - 1)
                shift = (WIDTH + 2) * 0.12 * progress ** 2 * (3 - 2 * progress)
                whole = math.floor(shift)
                fraction = round((shift - whole) * 256)
                stream.seek(frame * FRAME_BYTES)
                actual = stream.read(FRAME_BYTES)
                total_error = samples = 0
                # The ground between the two patches of wind-blown plants is static.
                for y in range(32, 114, 4):
                    # Follow the same ground as the camera moves. A fixed screen
                    # rectangle would pick up the mage approaching from the left.
                    for x in range(430, 550, 2):
                        source = y * ROW_BYTES + x * 4
                        target = y * ROW_BYTES + (x + whole) * 4
                        for channel in range(3):
                            expected = (reference[source + channel] * (256 - fraction)
                                        + reference[source + channel - 4] * fraction + 128) >> 8
                            total_error += abs(actual[target + channel] - expected)
                            samples += 1
                assert total_error / samples < 0.25, f"Camera raster shifted unevenly at frame {frame}"


if __name__ == "__main__":
    main()
