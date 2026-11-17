# Character pixel animations

The sprite atlas is drawn by `tools/draw_character_sprites.py` using the Python
standard library. It contains thirty-two **native 32×32** frames in a 128×256 PNG,
with **18 original character colors** and transparent empty pixels.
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
| 16–23 | Swimming: glide, catch, pull and recovery, with submerged legs |
| 24–27 | Enter water: progressively submerge the stepping pose |
| 28–31 | Leave water: rise and step back onto land |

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

## Swimming and terrain

Swimming retains the same hat, visor and dark arm material. The intact head leans
two pixels forward over the lowered coat, with one-pixel breathing motion. Legs
remain submerged. Eight poses distinguish extended glide, catch, sweep, pull and
recovery; the glide phases last longer than the pull. One stroke covers 48 world
units; a stationary swimmer holds its resting pose. The atlas contains no fixed
blue waterlines or glove highlights; water colors belong exclusively to the
separately animated particle effects.
Shadow rendering is disabled on water and during shore transitions.

Crossing a shore triggers a 0.48-second entry or 0.32-second exit clip. A short
lead-in retains the previous pose, then all four complete frames play in order.
Walking cadence pauses during the transition and resumes at the matching contact
pose afterwards. Exit movement eases from a slow climb to walking speed while
directional input stays active. Jumping cannot cancel the climb, and reversing
across the shoreline queues the next transition until the current one finishes.
The clip also finishes if input is released. Entering water while moving produces one
small splash; spawning or teleporting into water does not trigger an entry burst.

The player checks terrain at its foot point (sprite origin + 32,58), using the
same isometric projection as the rendered diamonds. Map edges keep a 0.22-tile
inset for the foot collider. Rocks block a small foot footprint; movement uses
steps of at most four world units and slides along obstacles. Both shallow and
deep water are traversable, at 52 rather than 96 world units per second. A jump
over water completes its landing before switching to swimming.

The bounded particle pool emits a surface ripple and small foam clusters per
eight world units of actual water movement. Droplet arcs accompany the catch and
pull; gliding leaves a quieter wake. Falling droplets settle into expanding,
flattened ripple arcs, carrying elapsed time across the impact. Ripples render
behind the swimmer; foam and droplets render in front of the waterline. Input
alone, blocked movement and standing in water do not emit new effects. Existing
effects remain in world space and expire in under a second.
The gameplay tests cover all four borders, rock collisions, both shore transitions,
slower swimming, and emission/expiry while moving or standing still.

### Online motion and effect references

- [Craftpix / Free Swimming Characters Animation](https://free-game-assets.itch.io/free-swimming-characters-animation-pixel-art): viewed the animated examples as a reference for extension, pull and recovery.
- [Saint11 / Water tutorial](https://saint11.art/blog/pixel-art-tutorials/): individually animated ripple chunks and foam informed the small surface shapes.
- [SLYNYRD / Pixelblog 10: Water in Motion](https://www.slynyrd.com/blog/2018/10/12/pixelblog-10-water-in-motion): oval-based surface movement informed the flattened expanding arcs.

These are visual references. All game frames and effects are drawn in the local
pixel script and renderer; no external sprite artwork was copied into the game.
