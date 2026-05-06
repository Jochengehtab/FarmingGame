#pragma once
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <string>

class Forest {
public:
    // Pass the renderer, file paths, and how long each frame should last (e.g., 0.25 seconds)
    Forest(SDL_Renderer *renderer, const std::string &filepath) {
        tex = IMG_LoadTexture(renderer, filepath.c_str());
        if (tex) {
            // Prevents blurring when scaling up
            SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        } else {
            SDL_Log("Failed to load %s: %s", filepath.c_str(), SDL_GetError());
        }
    }

    ~Forest() {
        SDL_DestroyTexture(tex);
    }

    // Call this in your render section
    void render(SDL_Renderer *renderer, const float x, const float y, const float scale = 1.0f) const {
        // 32x32 scaled up by your scale factor
        const SDL_FRect destRect = {
            x,
            y,
            32.0f * scale,
            32.0f * scale
        };

        // Render the current frame (nullptr means draw the whole 32x32 texture)
        SDL_RenderTexture(renderer, tex, nullptr, &destRect);
    }

private:
    SDL_Texture *tex;
};
