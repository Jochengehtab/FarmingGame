# Character pixel animations

The sprite atlas is drawn by `tools/draw_character_sprites.py` using the Python
standard library. It contains sixteen **native 32×32** frames in a 128×128 PNG,
with **18 opaque colors** from the original character and transparent empty pixels.
There is no image-generation service, image scaling, smoothing or antialiasing.

The editable pixel source is `tools/character_pixels.json`. Each letter represents
one pixel and refers to a fixed color swatch. The four idle pixel maps come from
the original `assets/character0_idle.png` through `character3_idle.png`; the small
color variations in those originals are consolidated into the fixed palette.
The original tilted pink hat, green brim, large white visor and coat shape remain.
Both idle arms are redrawn with the same material as walking and jumping arms.
Their outline is RGB (12,12,12), fill (24,24,24), and glove highlight (48,48,48).
The original right arm is erased first, preventing its brighter shading from
returning during idle. Old gray arm fragments reaching into rows 14–16
are removed too, so raised idle poses cannot leave a protruding second elbow. The left idle arm has a bent elbow and subtle wrist and
elbow motion over the breathing cycle.

The script draws the new limbs with integer pixel coordinates. Both arms have
separate, opposing swing poses and consistently dark gray limbs and gloves. The head
and upper coat retain their original pixels in every walking frame. Complete
poses are baked into the PNG before the game loads it; the renderer never pulls
body parts apart.

Regenerate the atlas, with no Python packages to install:

```sh
python3 tools/draw_character_sprites.py
```

Validate the checked-in file or write an optional enlarged nearest-neighbor preview:

```sh
python3 tools/draw_character_sprites.py --check
python3 tools/draw_character_sprites.py --preview /tmp/farming-reviewed-atlas.png
python3 tools/draw_character_sprites.py --frames-dir /tmp/farming-frame-review
```

The generator checks that every pose is connected, stays inside its cell, and
preserves the original head pixels. CTest also checks native resolution, the
limited palette, binary transparency and the original head silhouettes.

| Cells (zero-based, row-major) | Clip |
| --- | --- |
| 0–3 | Original idle poses with the second arm |
| 4–11 | Eight walking poses with opposing arm and leg movement |
| 12 | Anticipation, bent knees and planted feet |
| 13 | Rising, raised arms and tucked feet |
| 14 | Falling, extended legs |
| 15 | Landing, bent knees |

All frames face **right**; leftward travel mirrors a complete frame. During the
stance phase a planted foot moves back three source pixels per frame. At the
in-game 2× scale, that matches six world units of forward movement. A full cycle
covers 48 world units (half a second at 96 units/second). The game advances frames
by actual travel distance, keeping analog input and diagonal movement in sync.

## Frame review

`--frames-dir` exports every pose independently, both at native resolution and
at 8× on a neutral background. Review those frames in sequence before packing
them into a release: head shape, consistent arm material and glove highlights,
fixed shoulder locations, and both arms remaining visible. The generator checks
that each idle and walking glove retains the same dark highlight, as well as connectivity.
