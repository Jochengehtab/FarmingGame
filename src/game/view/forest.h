#pragma once
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <string>

class Forest {
public:
    Forest(SDL_Renderer* renderer, const std::string &filepath) {
        texture = IMG_LoadTexture(renderer, filepath.c_str());
        if (texture) {
            // Prevent SDL from blurring when scaling up
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        } else {
            SDL_Log("Failed to load the forest texture %s: %s", filepath.c_str(), SDL_GetError());
        }
    }

    ~Forest() {
        SDL_DestroyTexture(texture);
    }

    void render(SDL_Renderer *renderer, const float x, const float y) const {
        const SDL_FRect destRect = {
            x, y, 32.0f, 32.0f
        };
        SDL_RenderTexture(renderer, texture, nullptr, &destRect);
    }
private:
    SDL_Texture *texture;
};