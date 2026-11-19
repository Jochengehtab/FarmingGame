# FarmingGame

Simple Farming game to learn SDL3

The main map distinguishes ocean, lakes and river channels. Ocean water shimmers with occasional small waves; short moving dashes show river direction.

After selecting a tile, choose **GO INTO** to control the character.

- Click a friendly figure to select it. Click the ground to move it or an enemy to attack. Right-click issues an order to the current selection. These controls work in the playable world and the strategy view.
- Move: **WASD** or **arrow keys**; use the virtual joystick on mobile.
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
