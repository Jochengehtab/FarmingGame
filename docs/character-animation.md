# Character pixel animations

The game loads original flower-folk sprites drawn on the native pixel grid.
The user confirmed ownership of `assets/character1_idle.png`.
Its exact visible pixels are retained in the hero's side idle pose and its
head and body are reused for the corresponding movement and attack poses.
The other directional poses are hand-plotted in `tools/character_art.py`.

| Character | Design |
| --- | --- |
| Main hero | Reference-style pink cap, opaque white face, bright leaf border, tan body and long black root limbs |
| Allied worker | Golden bud with a sprout and pickaxe |
| Blade | Scarlet sunpetal and sword |
| Shield | Blue bell and shield |
| Spark | Violet star and lantern staff |
| Guard | Thorn blossom with spear |
| Archer | Midnight blossom with bow |
| Enemy worker | Moss fungus with rake |
| Dark Marshal | Same reference-style silhouette, a small red mark on the cap and three pulsing black fractures |

Each land atlas uses five 64×64 directional rows with idle, six walking and six
attack frames. The main hero has a dedicated six-pose walking cycle with
connected root limbs, alternating planted boots and a 36-world-pixel cycle
distance matched to his compact stride. The hero, Blade, Shield and Spark also have six spin frames.
Each swimming atlas uses five 32×32 rows with a floating pose and six strokes.
The right-facing directions use the existing mirrored poses. The Dark Marshal's
fractures are an independent recorded layer rendered on land and in water.
The marshal raises both arms to summon three thorn vines at the target's marked
ground position. After 0.65 seconds the strike hits a target still in the area.
The hero can evade by stepping away or jumping. The seven readable effect
frames are drawn by `tools/draw_marshal_vines.py` and exported to
`assets/marshal_vines.png`. The attack also works in the strategy scene.

The 18 compressed SQLite projects in `art/characters/` retain the original
recorded drawing operations, snapshots, frames and animations. The former local
workspace is preserved in `art/legacy-workspace/`. The new pixelart MCP stores
its own JSON projects in `mcp/artwork/`. The game build copies only runtime
atlases and building sprites.

From the repository root, draw a fresh collection and record its Python drawing
operations with a new run suffix using
`uv run --with pillow python -B tools/draw_original_characters.py --run plant-v2 --sources /path/to/experiment`.
The recorded drawing archives can be exported using only Python:

```sh
python3 -B tools/export_original_characters.py
python3 -B tools/export_original_characters.py --check
```

The check validates the complete set of 924 poses, palette, timing clips, anchors,
crack alignment, distinct motion poses and exact packaged atlas pixels. The
first flower-style collections use a new source design based on the provided
visual style reference. Keep the provenance records for release review.

## Swimming and terrain

All nine characters have original 32×32 swimming sprites in
`assets/swim_sprites.png`. Their blooms and leaf collars use the new on-grid
head designs. The body and arm strokes are hand-plotted as separate poses.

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
