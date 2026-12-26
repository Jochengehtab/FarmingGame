#include "friendly_gestures.h"
#include <initializer_list>
#include <numbers>
#include "engine/view/character_animation.h"

namespace {
using Pose = FriendlyGestures::Pose;
struct Key {
    float start;
    Pose pose;
};

Pose at(float t, std::initializer_list<Key> keys) {
    auto pose=Pose::Rest;
    for (const auto& key : keys) {
        if (key.start>t) break;
        pose=key.pose;
    }
    return pose;
}

float scale(std::size_t slot) {
    return 2*(slot ? SpriteSequence::unitSpriteScale : CharacterAnimation::heroScale*CharacterAnimation::sourceScale);
}

// Offsets from the boot pivot to the object resting just above each open palm.
SDL_FPoint hand(SDL_FPoint foot, std::size_t slot, float facing, Pose pose) {
    SDL_FPoint offset{14.5f,17};
    if (pose==Pose::Cradle) offset={11,16};
    if (pose==Pose::Low) offset={12,12};
    if (pose==Pose::Toss) offset={15,22};
    if (pose==Pose::High) offset={15,25};
    return {foot.x+facing*offset.x*scale(slot),foot.y-offset.y*scale(slot)};
}

SDL_FPoint arc(SDL_FPoint a, SDL_FPoint b, float u, float lift) {
    return {std::lerp(a.x,b.x,u),std::lerp(a.y,b.y,u)-4*lift*u*(1-u)};
}
}

void FriendlyGestures::animate(const FriendlyInteraction::Pair& pair, SDL_FPoint a, SDL_FPoint b) {
    using Kind = FriendlyInteraction::Kind;
    figures={};
    marks.clear();
    auto& first=figures[pair.first];
    auto& second=figures[pair.second];
    const float sign=a.x<b.x ? 1.f : -1.f;
    first.facing=sign;
    second.facing=-sign;
    const float t=pair.seconds;
    const auto progress=[&](float start,float end) { return std::clamp((t-start)/(end-start),0.f,1.f); };
    const auto heart=[&](SDL_FPoint p,float u) {
        if (u>0 && u<1)
            marks.push_back({Heart,{p.x,p.y-13*u},std::min({1.15f,u*7,(1-u)*7})});
    };
    if (pair.kind==Kind::Greeting) {
        first.pose=at(t,{{.28f,Low},{.4f,Offer},{.52f,Toss},{.63f,Out},{.8f,Up},{.93f,In},
                         {1.1f,Up},{1.25f,Out},{1.42f,Up},{1.56f,In},{1.72f,Up},{1.9f,Toss},
                         {2.04f,Offer},{2.18f,Low},{2.3f,Rest},{2.76f,Dip},{2.92f,Bow},{3.1f,Dip},{3.28f,Rest}});
        second.pose=at(t,{{.76f,Dip},{.9f,Bow},{1.06f,Dip},{1.2f,Rest},{1.45f,Low},{1.6f,Offer},
                          {1.72f,Toss},{1.86f,Up},{2.02f,Salute},{2.63f,Up},{2.78f,Out},
                          {2.92f,Toss},{3.06f,Offer},{3.17f,Low},{3.32f,Rest}});
        return;
    }
    if (pair.kind==Kind::Apple) {
        first.pose=at(t,{{.22f,Dip},{.42f,Cradle},{.63f,Offer},{.94f,Low},{1.1f,Offer},
                         {1.2f,Toss},{1.33f,High},{1.56f,Toss},{1.76f,Offer},{1.94f,Low},
                         {2.1f,Rest},{2.65f,Dip},{2.82f,Bow},{3.02f,Dip},{3.16f,Rest}});
        second.pose=at(t,{{.55f,Dip},{.76f,Rest},{1.23f,Low},{1.44f,Offer},{2.1f,Low},
                          {2.3f,Offer},{2.46f,Toss},{2.6f,High},{2.99f,Toss},{3.14f,Offer},
                          {3.27f,Cradle},{3.48f,Rest}});
        if (t<.42f || t>=3.48f) return;
        SDL_FPoint apple;
        if (t<1.2f) apple=hand(a,pair.first,sign,first.pose);
        else if (t<2.02f) {
            apple=arc(hand(a,pair.first,sign,Toss),hand(b,pair.second,-sign,Offer),
                      progress(1.2f,2.02f),32);
        } else apple=hand(b,pair.second,-sign,second.pose);
        marks.push_back({Apple,apple,std::min(progress(.42f,.57f),1-progress(3.3f,3.48f))*1.12f});
        if (t>=2.02f && t<2.17f) marks.push_back({Spark,{apple.x-8*sign,apple.y-3}});
        if (t>2.56f && t<2.99f) {
            marks.push_back({Star,{apple.x-8*sign,apple.y-6},.8f});
            marks.push_back({Gold,{apple.x+6*sign,apple.y-9}});
        }
        return;
    }

    constexpr float pi=std::numbers::pi_v<float>;
    const float distance=std::abs(a.x-b.x);
    if (pair.kind==Kind::Firefly) {
        first.pose=at(t,{{.3f,Low},{.45f,Cradle},{.68f,Offer},{1.15f,Toss},{1.31f,High},
                         {1.69f,Toss},{1.85f,Offer},{2.05f,Low},{2.2f,Rest},{2.72f,Dip},
                         {2.88f,Bow},{3.09f,Dip},{3.26f,Rest}});
        const float u=progress(.51f,3.53f);
        const float approach=std::sin(pi*u);
        second.flight={-sign*std::min(12.f,distance*.15f)*approach,
                       approach*(9*std::sin(3*pi*u)-2)};
        const SDL_FPoint nose{b.x+second.flight.x-sign*15,b.y+second.flight.y-30};
        if (t>=.48f && t<2.26f) {
            const float v=progress(1.15f,2.26f);
            const auto start=hand(a,pair.first,sign,Toss);
            const auto trail=[&](float phase) {
                auto point=arc(start,nose,phase,31);
                // Swing past the fingertips instead of dropping straight through them.
                point.x+=sign*std::max(0.f,56-distance)*std::sin(pi*phase);
                return point;
            };
            const auto p=v==0 ? hand(a,pair.first,sign,first.pose) : trail(v);
            marks.push_back({Light,p,progress(.48f,.86f)*(1.08f+.17f*std::sin(16*t))});
            if (v>.08f) marks.push_back({Gold,trail(v-.08f)});
            if (v>.16f) marks.push_back({Teal,trail(v-.16f),.7f});
        }
        heart({nose.x,nose.y-9},progress(2.26f,3.35f));
        return;
    }

    // Mirror two rising arcs. Keep the native wing cycles playing and the ground positions fixed.
    const float u=progress(.16f,3.64f);
    const float lift=std::sin(pi*u);
    const float reach=std::clamp((distance-46)*.25f,0.f,18.f)*lift*lift;
    const float sweep=10*std::sin(4*pi*u)*lift;
    first.flight={sign*reach,sweep-9*lift};
    second.flight={-sign*reach,-sweep-9*lift};
    const SDL_FPoint centre{(a.x+b.x)*.5f,(a.y+b.y)*.5f-11};
    const float v=progress(.58f,2.17f);
    if (v>0 && v<1) {
        const float wobble=7*std::sin(2*pi*v);
        const SDL_FPoint left{a.x+first.flight.x+sign*16,a.y+first.flight.y-30};
        const SDL_FPoint right{b.x+second.flight.x-sign*16,b.y+second.flight.y-30};
        marks.push_back({Star,arc(left,centre,v,wobble),std::min(1.2f,v*6)});
        marks.push_back({Light,arc(right,centre,v,-wobble),std::min(1.f,v*5)});
    }
    heart(centre,progress(2.17f,3.36f));
}

void FriendlyGestures::drawPerson(SDL_Renderer* renderer, SDL_Texture* texture, std::size_t slot,
                                  SDL_FPoint foot, float zoom, SpriteSequence::Cell* body) const {
    const auto& figure=figures[slot];
    SpriteSequence::draw(renderer,texture,SpriteSequence::friendPose(figure.pose,static_cast<int>(slot)),foot,zoom,
                         figure.facing>0 ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE,0,body);
}

void FriendlyGestures::drawProps(SDL_Renderer* renderer, SDL_Texture* texture, const Camera& camera) const {
    for (const auto& mark : marks) {
        if (mark.size<=0) continue;
        const SDL_FPoint p{mark.point.x*camera.zoom+camera.offsetX,mark.point.y*camera.zoom+camera.offsetY};
        FigureAnimations::drawCell(renderer,texture,mark.prop,12,64,64,{32.5f,32.5f},p,
                                   camera.zoom*mark.size,SDL_FLIP_NONE,{255,255,255,255},5*64);
    }
}
