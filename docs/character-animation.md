# Character pixel animations

The current artwork comes from the December 22 FarmingGame figure pack. Its
editable drawings and source sheets are in `art/pixelart/` and
`art/figure_pack/`. `python3 -B tools/export_pack_graphics.py` rebuilds the
new gesture, attack, special-effect and standalone dragonfly atlases.
`python3 -B tools/export_original_characters.py` rebuilds the nine land and swim
figures from the imported archives. The scout, electric bee and dragonfly are
selectable combat units. Both flying units use target-directed attacks, and
`python3 -B tools/draw_scout_combat.py` exports the scout's blade animation.

The following sections describe the original animation layout still used by
the runtime and its prior artwork.

The game loads the original flower-folk heroes and seven hand-drawn fantasy units.
The user confirmed ownership of `assets/character1_idle.png`.
Its exact visible pixels are retained in the hero's side idle pose and its
head and body are reused for the corresponding movement and attack poses.
The hero poses are hand-plotted in `tools/character_art.py`; the unit artwork
is hand-plotted in `tools/pixelart_unit_designs.py` and its skeletons and
key poses are defined in `tools/pixelart_unit_rig.py` through pixelart MCP.

| Character | Design |
| --- | --- |
| Main hero | Reference-style pink cap, opaque white face, bright leaf border, tan body and long black root limbs |
| Allied worker | Wide straw hat, teal work clothes and pickaxe |
| Blade | Scarlet crested helmet, plated coat and sword |
| Shield | Blue plate armor and gold-rimmed kite shield |
| Spark | Violet pointed hat, robe and luminous staff |
| Guard | Horned dark helmet, bone face and spear |
| Archer | Forest hood, bone face, diagonal leather sash and bow |
| Enemy worker | Rust mushroom cap, weathered work clothes and spade |
| Dark Marshal | Same reference-style silhouette, a small red mark on the cap and three pulsing black fractures |

Each land atlas uses five 64×64 directional rows with idle, six walking and six
attack frames. The main hero has a dedicated six-pose walking cycle with
connected root limbs, alternating planted boots and a 36-world-pixel cycle
distance matched to his compact stride. The hero, Blade, Shield and Spark also have six spin frames.
Each swimming atlas uses five 32×32 rows with a floating pose and six strokes.
The right-facing directions use the existing mirrored poses. The rigged side
and diagonal walks advance four and three native horizontal pixels per frame.
The game advances unit walk phases from actual world displacement at the
corresponding sprite scale. The Dark Marshal's
fractures are an independent recorded layer rendered on land and in water.
The marshal raises both arms to summon three thorn vines at the target's marked
ground position. After 0.65 seconds the strike hits a target still in the area.
The hero can evade by stepping away or jumping. The seven readable effect
frames are drawn by `tools/draw_marshal_vines.py` and exported to
`assets/marshal_vines.png`. The attack also works in the strategy scene.

## Editable pixelart projects

The editable MCP projects are versioned in `art/pixelart/`. Each unit has
a land and swim project with a pelvis, spine, neck, shoulder attachments
and a hand-drawn equipment layer. Land rigs have two arm and two leg
chains, boot grids, foot roll and a held prop pivot. Swimming rigs have
two submerged arm chains and a keyed floating torso.

The seven units use MCP gait planning for side and diagonal walks,
inverse kinematics and planted feet for front/rear steps, forward
kinematics for swung tools, hand-keyed swimming strokes and attack pose
plans. The enemy worker inherits the allied worker's side walk through
`retarget`, with its own artwork. The 718 exported unit frames are
reviewed with normal and skeleton sheets, motion trails and analysis.
All 178 unit clips pass joint-reach, foot-contact, grip and clipping checks.
A separate moving-scene review verifies the fourteen feet across their
stance phases. The remaining 206 hero poses and the Marshal's independent
corruption mask retain their exact pixels.
For each hero profile, disjoint palette pages are combined in a scene
because the upstream project palette is limited to 62 symbols. Select an
animation such as `idle_front` or `walk_left` on the main hero project.
The Marshal also has `cracked_*` clips for previewing the combined overlay.

The ordered drawing and animation calls are recorded in
`art/pixelart/recording.jsonl.gz`. The original hero recordings and the
previous collection are preserved in `art/characters/` (hero pair),
`art/legacy-workspace/` (local archives), and Git history.

The MCP installer points Codex at `art/pixelart/`. To redraw the unit
designs from their explicit Python drawing commands, use

```sh
uv run --with pillow python -B tools/draw_pixelart_characters.py --roles worker blade shield spark guard archer enemy_worker
```

After directly editing a character in MCP, review and package its current
project with the export-only option.

```sh
uv run --with pillow python -B tools/draw_pixelart_characters.py --export-only --roles blade
python3 -B tools/export_original_characters.py
python3 -B tools/export_original_characters.py --check
```

The Python packaging step preserves the runtime atlas layout and game
timing. It uses the reviewed native PNG frames and the 18 compressed SQLite
sources in `art/characters/`. The game build needs only Python's standard
library for its 924-pose source check. Local GIFs, contact sheets and offline
animation players are under `art/pixelart/exports/`; open `index.html` to
view the full collection. The per-clip offline players support the skeleton
overlay, and `reviews/` contains the analysis and motion-trail images.

The previous flower-folk artwork can also be regenerated independently
with `tools/draw_original_characters.py`, which defaults to the reference
workspace `art/character-draws/`.

## Swimming and terrain

All nine characters have original 32×32 swimming sprites in
`assets/swim_sprites.png`. Their head designs are shared with their corresponding land figures. The
rigged body and arm strokes follow hand-keyed swimming poses.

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
