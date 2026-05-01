#pragma once
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <vector>
#include <string>

class IdleAnimation {
public:
    // Pass the renderer, file paths, and how long each frame should last (e.g., 0.25 seconds)
    IdleAnimation(SDL_Renderer* renderer, const std::vector<std::string>& filepaths, const double frameDuration)
        : frameDuration(frameDuration) {
        
        for (const auto& path : filepaths) {
            SDL_Texture* tex = IMG_LoadTexture(renderer, path.c_str());
            if (tex) {
                // Prevents blurring when scaling up
                SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
                frames.push_back(tex);
            } else {
                SDL_Log("Failed to load %s: %s", path.c_str(), SDL_GetError());
            }
        }
    }

    ~IdleAnimation() {
        for (const auto tex : frames) {
            SDL_DestroyTexture(tex);
        }
    }

    // Call this every frame in your main loop
    void update(const double dt) {
        if (frames.empty()) return;
        
        currentTime += dt;
        if (currentTime >= frameDuration) {
            currentTime -= frameDuration;
            // Loop back to 0 after the 4th frame
            currentFrame = (currentFrame + 1) % frames.size(); 
        }
    }

    // Call this in your render section
    void render(SDL_Renderer* renderer, const float x, const float y, const float scale  = 1.0f) const {
        if (frames.empty()) return;

        // 32x32 scaled up by your scale factor
        const SDL_FRect destRect = {
            x, 
            y, 
            32.0f * scale, 
            32.0f * scale
        };

        // Render the current frame (nullptr means draw the whole 32x32 texture)
        SDL_RenderTexture(renderer, frames[currentFrame], nullptr, &destRect);
    }

private:
    std::vector<SDL_Texture*> frames;
    int currentFrame = 0;
    double currentTime = 0.0;
    double frameDuration = 0.25; // 4 frames per second
};