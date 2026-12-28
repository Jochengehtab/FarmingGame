# Das Kraftwerk

An isometric village strategy game built with SDL3.

The main map distinguishes ocean, lakes and river channels. Ocean water shimmers with occasional small waves; short moving dashes show river direction.

On the world map, **TUTORIAL** starts a guided tour of the tactical map, village controls, construction, trade, combat and story mode in a separate demo. Use the arrow keys to step through it, **Space** to pause or resume and **Esc** to return to the map. The tour leaves your saves untouched.

**Singleplayer** gives each named world its own village. **Storymode** has a separate regional map. During development, only the current world format is supported. Older saves stay on disk and are hidden from the world list. Toggle [Der vierte Schlag](docs/der-vierte-schlag.md) in the village menu. Click the book or press Enter to follow a clue. Use the arrow keys and Enter or tap an answer. Esc closes the dialogue. Progress saves with each village.

**Einstellungen** saves graphics, frame rate, audio levels and key bindings. Drag **Bildrate** from 30 to 500 FPS or to **MAX** for uncapped rendering. Double-click or double-tap a value to enter an exact frame rate or audio level (0–100%). Select a camera or village action and press a letter or digit. Occupied keys swap. **Standard** restores the defaults.

**Multiplayer** has three local test worlds and two-player LAN co-op. Choose **Welt ?ffnen**, then use **Direkt beitreten** on the second device with the host's private IPv4 address and TCP port 37241. The host approves the guest, runs the game and saves a separate co-op village. Both use the same camera, selection and resources. Both players need the same build. Guests see a scaled game stream and can hover, click, drag, zoom and use their own camera keys and village shortcuts. Use a trusted network. Esc disconnects the guest.

Choose a map tile and **Heimat** to play. Open **Dorfmenue** for barracks, construction, upgrades and trade. Choose **Uebersicht** (default key **M**) for the tactical map or **Weltkarte** to return to the world map.

- **K** opens the barracks for troop levels and replacement costs. **G** shows building health and upgrades. Hover over a building for **Info** or **Upgrade**.
- **B** opens construction. A builder hut costs 50 ore before discounts and supplies two workers. Select a worker, then click a damaged building to repair it or a tree to fell it. Trees block new buildings and tracks. Three axe hits clear a tree and add one wood if storage has room. Hut upgrades speed up both jobs.
- **J** opens trade routes. Follow merchants, pause a route or upgrade the market.
- Click a friendly unit or its eye marker behind a building. Drag to select a group. Gold rings and arrows mark selected troops. Click the ground to move. Right-click a hostile tower to attack it even when a guard overlaps it.
- Hold **WASD** to pan the isometric camera. Panning stops merchant tracking. Click **HEIMAT** to return to your village.
- Move the hero with the **arrow keys** or the virtual joystick on mobile.
- Jump on land: **Space**. You can keep moving during a jump. Landing in water creates a pixel splash crown, briefly submerges the character and then resurfaces into swimming.
- World edges and rocks block movement. Entering water automatically switches to slower swimming, with a short entry/exit animation.
- Water splashes appear while swimming and fade when you stop. Shore crossings resolve the full swimming body into water or both feet onto solid ground; the character and camera move smoothly through the entry/exit animation.
- Moving streaks show river currents. Release the movement controls to float slowly downstream and climb out automatically when you reach a walkable bank; lakes and coastal water stay calm.
- Local terrain has five terraces. Follow the stone steps to change levels or click a destination to take the stairs automatically.
- **Welt** returns to the world map. **Menue** returns to the title screen.

Animation and touch-control checks: `ctest --test-dir build -C Release --output-on-failure`.

For development, configure a fresh build directory with Ninja:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

For quick iterations, `cmake --build build --parallel --target FarmingGame` builds just the game. The executable is `Das Kraftwerk.exe` on Windows and `Das Kraftwerk` on Linux. Build all targets again before running CTest.

Release packaging can enable link-time optimization with `-DFARMINGGAME_RELEASE_LTO=ON`.

## Pixel-art MCP

Install the pinned [pixelart MCP](https://github.com/SeniorVibeEngineer01/mcp) with Node.js 20+ and npm.

```sh
python3 -B tools/setup_pixelart_mcp.py --test
```

The installer checks out the upstream repository in the local `mcp/` directory,
builds it and registers `pixelart` in Codex (including Windows Codex from WSL).
Open a new Codex session to use the tools. The editable game projects and exports live in
`art/pixelart/`. See the upstream README and BONES.md for drawing and animation.

The game includes seven new hand-drawn animated fantasy units and the two
original heroes. See [character animation](docs/character-animation.md) for
the editable projects, reviewed exports and Python atlas build.
