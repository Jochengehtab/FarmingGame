# FarmingGame

Simple Farming game to learn SDL3

After selecting a tile, choose **GO INTO** to control the character.

- Move: **WASD** or **arrow keys**; use the virtual joystick on mobile.
- Jump on land: **Space**. You can keep moving during a jump.
- World edges and rocks block movement. Entering water automatically switches to slower swimming, with a short entry/exit animation.
- Water splashes appear while swimming and fade when you stop.
- Return to the world map: **GO BACK**.

Animation and touch-control checks: `ctest --test-dir build -C Release --output-on-failure`.
