# Character pixel animations

The game loads `assets/hero_sprites.png` and `assets/camp_unit_sprites.png`.
Each character uses one supplied PNG from `tools/sprite_sheets/`.

| Character | Source sheet |
| --- | --- |
| Main hero | `9.png` |
| Allied worker | `4.png` |
| Blade | `8.png` |
| Shield | `12.png` |
| Spark | `7.png` |
| Skeleton guard | `3.png` |
| Ranged skeleton | `2.png` |
| Enemy worker | `1.png` |
| Dark Marshal | `6.png` |

`tools/sprite_sheets/frames.json` locates the untouched original poses. The
importer removes background and ground markers and aligns the poses to the
feet in transparent 64×64 cells. The runtime draws them with nearest-neighbor
sampling.

Each of the five direction rows has the original idle and six walking frames,
followed by six attack frames. Diagonal and side frames are mirrored for
rightward movement. The ranged skeleton's sheet supplies four attack directions,
so the side attack also covers its adjacent front diagonal. The hero, Blade,
Shield and Spark have a sixth row with their six original spin frames.

With Pillow installed, run `python3 tools/import_sprite_sheets.py` to rebuild the
atlases. Add `--check` to compare the installed atlas pixels with the source
sheets. CTest checks the packaged hero sequences and renders the swimmer for
shore collision checks.

## Swimming and terrain

All nine characters have hand-drawn 32×32 swimming sprites in
`assets/swim_sprites.png`. Each has one floating pose and six strokes per
direction. The faces and helmets reuse pixels from each character's source
sheet, and the body and arm strokes use hand-plotted pixels in the same colors.
With Pillow installed, use `python3 -B tools/draw_swim_sprites.py` to export
the atlas and add `--check` to verify it.

Water routes slow heroes, allied units and enemies in the playable world and
the strategy scene. The hero's shore transitions switch between the original
ground poses and the swimming sprites. Dive depth clips the swimming pose
against the surface. Stationary swimmers hold a floating pose.

Crossing a shore triggers a 0.48-second entry or 0.32-second exit clip. A short
lead-in retains the previous pose, then the four transition phases play in order.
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

These examples were used as visual references for the hand-drawn frames and
renderer effects.
