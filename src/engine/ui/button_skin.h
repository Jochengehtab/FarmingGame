#pragma once

#include <SDL3/SDL.h>
#include <optional>
#include <string>

namespace ButtonSkin {
// Rows in the Pixelart sheet, in order.
enum State { Normal, Hover, Pressed, Selected, Disabled };
inline constexpr SDL_Color ivory{255,248,213,255}, gold{255,206,100,255}, muted{170,184,199,255};

// Visual feedback only. Each scene still owns its gestures and activation rules.
struct Pointer {
    SDL_FPoint point{-1,-1};
    std::optional<SDL_FPoint> down;
    std::optional<SDL_FingerID> finger;

    void update(const SDL_Event& event, int width, int height);
    State state(SDL_FRect box, bool selected=false, bool enabled=true) const;
};

void draw(SDL_Renderer* renderer, SDL_FRect box, State state, float scale=0);
void label(SDL_Renderer* renderer, SDL_FRect box, const std::string& value, State state, int size);
}
