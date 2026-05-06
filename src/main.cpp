#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstdint>
#include "engine/ui/ui_manager.h"
#include "engine/input/mouse.h"
#include "engine/input/keyboard.h"
#include "engine/view/camera.h"
#include "engine/view/forest.h"
#include "engine/view/idle_animation.h"
#include "game/view/world_renderer.h"
#include "game/model/tile_model.h"

int main([[maybe_unused]] int argc, [[maybe_unused]] char* argv[])  {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Event event;
    bool done = false;

    // Initialize SDL
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return -1;
    }

    std::vector<std::string> animPaths = {
        "assets/character0_idle.png",
        "assets/character1_idle.png",
        "assets/character2_idle.png",
        "assets/character3_idle.png"
    };

    // Create a window and renderer
    if (!SDL_CreateWindowAndRenderer("Country", 640, 480, SDL_WINDOW_FULLSCREEN, &window, &renderer)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    IdleAnimation playerIdle(renderer, animPaths, 0.25);
    Forest tree(renderer, "assets/forest.png");

    WorldModel worldModel;
    WorldRenderer worldView(renderer, worldModel);

    UIManager ui(renderer);

    bool hasZoomedIn = false;

    ui.addButton("Go into", [&hasZoomedIn]() {
        hasZoomedIn = true;
    });

    // Player State (Grid Coordinates)
    float playerX = 10.0f; // Start at tile X: 10
    float playerY = 10.0f; // Start at tile Y: 10
    const float playerSpeed = 5.0f; // Move 5 tiles per second;
    // High-resolution timing for FPS
    const Uint64 perfFreq = SDL_GetPerformanceFrequency();
    Uint64 prevCounter = SDL_GetPerformanceCounter();
    double accumTime = 0.0;
    int accumFrames = 0;
    double fpsDisplay = 0.0; // smoothed FPS shown in the overlay

    Camera camera;
    Mouse mouse(event, camera);
    Keyboard keyboard;

    while (!done) {
        // Get current window size (in case user resized)
        int winW, winH;
        SDL_GetRenderOutputSize(renderer, &winW, &winH);

        while (SDL_PollEvent(&event)) {
            // If the UI consumes the event (button clicked or hovered),
            // we 'continue' to skip the game world logic below.
            if (ui.handleEvent(event, winW, winH)) {
                continue;
            }

            switch (event.type) {
                case SDL_EVENT_KEY_DOWN: {
                    if (event.key.key == SDLK_ESCAPE) {
                        done = true;
                    }
                    break;
                }
                case SDL_EVENT_QUIT:
                    done = true;
                    break;
                case SDL_EVENT_MOUSE_WHEEL: {
                    mouse.calculateZoom();
                    break;
                }
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_CANCELED: {
                    mouse.handleTouch(static_cast<float>(winW), static_cast<float>(winH));
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                    mouse.handleMouseDown();
                    break;
                }
                case SDL_EVENT_MOUSE_MOTION: {
                    mouse.calculateMotionOffset();
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_UP: {
                    auto click = mouse.handleMouseRelease(perfFreq);
                    if (click.has_value()) {
                        const auto [x, y] = camera.screenToWorld(click->screenX, click->screenY);

                        worldModel.selectTile(x, y);
                        worldModel.interactAt(x, y);
                    }
                    break;
                }
                default:
                    break;
            }
        }

        const Uint64 now = SDL_GetPerformanceCounter();
        const double dt = static_cast<double>(now - prevCounter) / static_cast<double>(perfFreq);
        prevCounter = now;
        accumTime += dt;
        accumFrames += 1;
        if (accumTime >= 0.5) {
            fpsDisplay = static_cast<double>(accumFrames) / accumTime;
            accumTime = 0.0;
            accumFrames = 0;
        }

        // Update keyboard state
        keyboard.update();
        if (keyboard.isKeyPressed(SDL_SCANCODE_W)) { playerX -= playerSpeed * dt; playerY -= playerSpeed * dt; } // Up
        if (keyboard.isKeyPressed(SDL_SCANCODE_S)) { playerX += playerSpeed * dt; playerY += playerSpeed * dt; } // Down
        if (keyboard.isKeyPressed(SDL_SCANCODE_A)) { playerX -= playerSpeed * dt; playerY += playerSpeed * dt; } // Left
        if (keyboard.isKeyPressed(SDL_SCANCODE_D)) { playerX += playerSpeed * dt; playerY -= playerSpeed * dt; } // Right

        // Update animation
        playerIdle.update(dt);

        SDL_RenderClear(renderer);

        // 1. Draw the floor diamonds first
        worldView.render(camera.zoom, camera.offsetX, camera.offsetY, winW, winH);

        // --- ISOMETRIC DEPTH SORTING ---

        struct RenderEntity {
            float gridX, gridY;
            float sortValue; // We need a specific value to handle massive 4x4 blocks
            int type; // 0 = Player, 1 = 4x4 Forest

            bool operator<(const RenderEntity& other) const {
                return sortValue < other.sortValue;
            }
        };

        std::vector<RenderEntity> entities;

        // 1. Add Player (1x1 size, sorts based on exact location)
        entities.push_back({playerX, playerY, playerX + playerY, 0});

        // 2. Screen to map bounds (same as before)
        auto screenToMap = [&](float sx, float sy) {
            float worldX = (sx - camera.offsetX) / camera.zoom;
            float worldY = (sy - camera.offsetY) / camera.zoom;
            float tx = (worldX / (TileRenderer::TILE_WIDTH / 2.0f) + worldY / (TileRenderer::TILE_HEIGHT / 2.0f)) / 2.0f;
            float ty = (worldY / (TileRenderer::TILE_HEIGHT / 2.0f) - worldX / (TileRenderer::TILE_WIDTH / 2.0f)) / 2.0f;
            return std::make_pair(tx, ty);
        };

        auto tl = screenToMap(0, 0);
        auto tr = screenToMap(winW, 0);
        auto bl = screenToMap(0, winH);
        auto br = screenToMap(winW, winH);

        int minX = static_cast<int>(std::floor(std::min({tl.first, tr.first, bl.first, br.first})));
        int maxX = static_cast<int>(std::ceil(std::max({tl.first, tr.first, bl.first, br.first})));
        int minY = static_cast<int>(std::floor(std::min({tl.second, tr.second, bl.second, br.second})));
        int maxY = static_cast<int>(std::ceil(std::max({tl.second, tr.second, bl.second, br.second})));

        // Expand the bounds by 4 tiles! Otherwise, a 4x4 forest might pop out
        // of existence if the camera is looking at its bottom-right corner.
        int searchMinX = std::clamp(minX - 4, 0, TileModel::MAP_SIZE - 1);
        int searchMaxX = std::clamp(maxX + 4, 0, TileModel::MAP_SIZE - 1);
        int searchMinY = std::clamp(minY - 4, 0, TileModel::MAP_SIZE - 1);
        int searchMaxY = std::clamp(maxY + 4, 0, TileModel::MAP_SIZE - 1);

        for (int ty = searchMinY; ty <= searchMaxY; ++ty) {
            for (int tx = searchMinX; tx <= searchMaxX; ++tx) {
                // Check for 4x4 Forest
                if (worldModel.getTileModel().hasForestChunk(tx, ty)) {
                    // Anchor the giant sprite at the bottom-most tile of the 4x4 block (tx+3, ty+3)
                    float anchorX = static_cast<float>(tx) + 3.0f;
                    float anchorY = static_cast<float>(ty) + 3.0f;

                    // Sort value is also at the bottom so the player can walk behind it!
                    entities.push_back({anchorX, anchorY, anchorX + anchorY, 1});
                }
            }
        }

        std::sort(entities.begin(), entities.end());

        // 3. Draw sorted entities
        for (const auto& entity : entities) {
            float worldX = (entity.gridX - entity.gridY) * (TileRenderer::TILE_WIDTH / 2.0f);
            float worldY = (entity.gridX + entity.gridY) * (TileRenderer::TILE_HEIGHT / 2.0f);
            float screenX = (worldX * camera.zoom) + camera.offsetX;
            float screenY = (worldY * camera.zoom) + camera.offsetY;

            if (entity.type == 0) {
                // Player (1x1 Scale)
                float currentScale = 2.0f * camera.zoom;
                float drawX = screenX - (32.0f * currentScale / 2.0f);
                float drawY = screenY - (32.0f * currentScale);
                playerIdle.render(renderer, drawX, drawY, currentScale);
            } else if (entity.type == 1) {
                // Massive Forest (4x Scale!)
                // Multiplying by 4 perfectly sizes the 32x32 texture to cover 256 screen pixels
                float currentScale = 2.0f * camera.zoom * 4.0f;
                float drawX = screenX - (32.0f * currentScale / 2.0f);
                float drawY = screenY - (32.0f * currentScale);
                tree.render(renderer, drawX, drawY, currentScale); // Use your Forest instance here
            }
        }

        ui.render(fpsDisplay);
        SDL_RenderPresent(renderer);
    }

    // Clean up
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
