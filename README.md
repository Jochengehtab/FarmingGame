# FarmingGame

Simple Farming game to learn SDL3

The main map distinguishes ocean, lakes and river channels. Ocean water shimmers with occasional small waves; short moving dashes show river direction.

On the world map, **TUTORIAL** starts a guided tour of a separate example village. Use the arrow keys to step through it, **Space** to pause or resume and **Esc** to return to the map. The tour leaves your saves untouched.

After selecting a tile, choose **GO INTO** to control the character.

- Open **HANDEL** to follow a merchant, pause a route or upgrade the village. The mill exchanges 6 ore for 4 grain and leaves 30 ore in reserve. The market unlocks the sawmill, the guild unlocks the forge, and the trading town sells tools automatically. Goods arrive when the merchant returns home.
- Choose **AUSBAU** and select a fighter, building, trading post or merchant. **AUFWERTEN** spends ore to reach level 2 or 3. Each new mine and tower upgrades separately. Replacement troops keep their training. Rival villages spend their own ore and can match your highest combat level.
- Each map saves its levels, stock, trade progress, routes, added mines and towers locally when you leave. Combat starts fresh on your next visit.
- Click a friendly figure to select it. Click the ground to move it or an enemy to attack. Right-click issues an order to the current selection. These controls work in the playable world and the strategy view. The scout, electric bee and dragonfly are regular combat units. Recruit them for 30 ore each at a barracks in the strategy view.
- Hold **WASD** to pan the isometric camera. Panning stops merchant tracking. Click **HEIMAT** to return to your village.
- Move the hero with the **arrow keys** or the virtual joystick on mobile.
- Jump on land: **Space**. You can keep moving during a jump. Landing in water creates a pixel splash crown, briefly submerges the character and then resurfaces into swimming.
- World edges and rocks block movement. Entering water automatically switches to slower swimming, with a short entry/exit animation.
- Water splashes appear while swimming and fade when you stop. Shore crossings resolve the full swimming body into water or both feet onto solid ground; the character and camera move smoothly through the entry/exit animation.
- Moving streaks show river currents. Release the movement controls to float slowly downstream and climb out automatically when you reach a walkable bank; lakes and coastal water stay calm.
- Local terrain has hills up to 24 world pixels high with smoothly shaded slopes and gently rising shores; rivers and lakes stay level.
- Return to the world map: **GO BACK**.

Animation and touch-control checks: `ctest --test-dir build -C Release --output-on-failure`.

For development, configure a fresh build directory with Ninja:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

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
