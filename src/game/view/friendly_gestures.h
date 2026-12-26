#pragma once

#include <vector>
#include "engine/view/camera.h"
#include "engine/view/sprite_sequence.h"
#include "game/model/friendly_interaction.h"

// One shared clock drives both poses and the prop, in projected world coordinates.
struct FriendlyGestures {
    enum Pose { Rest, Dip, Bow, Low, Cradle, Offer, Toss, Out, Up, In, High, Salute };
    enum Prop { Apple, Light, Star, Spark, Gold, Teal, Heart };
    struct Figure {
        float facing = 0;
        Pose pose = Rest;
        SDL_FPoint flight{};
    };
    struct Mark {
        Prop prop;
        SDL_FPoint point;
        float size = 1;
    };
    std::array<Figure,FriendlyInteraction::count> figures{};
    std::vector<Mark> marks;

    void animate(const FriendlyInteraction::Pair& pair, SDL_FPoint a, SDL_FPoint b);
    void drawPerson(SDL_Renderer* renderer, SDL_Texture* texture, std::size_t slot,
                    SDL_FPoint foot, float zoom, SpriteSequence::Cell* body=nullptr) const;
    void drawProps(SDL_Renderer* renderer, SDL_Texture* texture, const Camera& camera) const;
};
