#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include "engine/input/virtual_joystick.h"
#include "engine/ui/button_skin.h"
#include "engine/ui/ui_manager.h"
#include "game/model/entities/player.h"
#include "game/view/strategy_atlas.h"

uint32_t g_glyphRectsDrawn = 0;
void checkWorldMovement(SDL_Renderer* renderer);
void checkTerrainHeights(SDL_Renderer* renderer);

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s: %s\n", message, SDL_GetError());
        std::exit(1);
    }
}

static SDL_Event finger(Uint32 type, SDL_FingerID id, float x, float y) {
    SDL_Event event{};
    event.type = type;
    event.tfinger.fingerID = id;
    event.tfinger.x = x / 640.0f;
    event.tfinger.y = y / 480.0f;
    return event;
}

static void checkWalkFrames(SDL_Renderer* renderer) {
    constexpr float pixelScale = 2.0f * SpriteSequence::unitSpriteScale;
    require(std::abs(SpriteSequence::unitWalkAdvance({-4.0f*pixelScale,0})-1.0f/6.0f)<0.0001f,
            "Side unit gait advances one frame per four native pixels");
    require(std::abs(SpriteSequence::unitWalkAdvance({3.0f*pixelScale,3.0f*pixelScale})-1.0f/6.0f)<0.0001f,
            "Diagonal unit gait advances one frame per three horizontal pixels");
    SDL_Surface* atlas = IMG_Load(getAssetPath("assets/roster_flower_1.png").c_str());
    constexpr int cell = SpriteSequence::cell;
    require(atlas != nullptr && atlas->w == cell * SpriteSequence::columns && atlas->h == cell * SpriteSequence::rowsPerUnit,
            "Hero atlas contains all walks, attacks and spin sequences");
    for (int direction = 0; direction < SpriteSequence::rowsPerUnit; ++direction) {
        const int first = direction == SpriteSequence::directions ? SpriteSequence::attackStart : 0;
        for (int frame = first; frame < SpriteSequence::columns; ++frame) {
            int opaque = 0;
            for (int y = 0; y < cell; ++y) {
                for (int x = 0; x < cell; ++x) {
                    Uint8 r, g, b, a;
                    require(SDL_ReadSurfacePixel(atlas, frame * cell + x, direction * cell + y, &r, &g, &b, &a),
                            "Read hero atlas pixel");
                    require(a == 0 || a == 255, "Pixel art has no partially transparent edges");
                    if (a == 0) continue;
                    ++opaque;
                    require(y < SpriteSequence::ground, "Hero pose is aligned to the ground");
                    require(!(r == 200 && g == 0 && b == 178) && !(r == 247 && g == 255 && b == 0),
                            "Hero atlas contains no legacy background or ground-marker colors");
                }
            }
            require(opaque > 100, "Each hero frame contains a figure");
        }
    }
    SDL_DestroySurface(atlas);

    CharacterAnimation animation(renderer);
    require(!animation.isFacingLeft(), "Hero initially faces right");
    for (int i = 0; i < 8; ++i) {
        animation.update(0.0625, 1, 0, CharacterAnimation::walkCycleDistance / 8.0f);
        require(animation.getFrameIndex() == 4 + (i + 1) % 8, "Walk frames follow distance in order and loop");
        require(!animation.isFacingLeft(), "Walking right keeps the original orientation");
    }
    animation.update(0.0625, -1, 0, 6);
    require(animation.isFacingLeft(), "Walking left mirrors the right-facing artwork");
    animation.update(0.0625, 0, 1, 6);
    require(animation.isFacingLeft(), "Vertical movement preserves the last horizontal heading");
    animation.update(1.0, 0, 0, 0);
    require(animation.getFrameIndex() < 4, "Stopping returns to a whole idle frame");

    CharacterAnimation slowerEntry(renderer);
    slowerEntry.setSwimming(true, true);
    slowerEntry.update(0.37, 0, 0, 0);
    require(slowerEntry.isEnteringWater(), "Water entry remains visible beyond its former duration");
    slowerEntry.update(0.12, 0, 0, 0);
    require(!slowerEntry.isEnteringWater(), "The slower water entry finishes after 0.48 seconds");

    CharacterAnimation shore(renderer);
    std::set<int> entryFrames;
    shore.setSwimming(true, true);
    for (int i = 0; i < 120; ++i) {
        shore.update(1.0 / 240.0, 0, 0, 0);
        entryFrames.insert(shore.getFrameIndex());
    }
    for (int frame = 24; frame <= 27; ++frame) require(entryFrames.contains(frame), "Every water-entry pose plays completely without movement input");
    std::set<int> exitFrames;
    shore.exitOntoLand();
    for (int i = 0; i < 80; ++i) {
        shore.update(1.0 / 240.0, 0, 0, 0);
        exitFrames.insert(shore.getFrameIndex());
    }
    for (int frame : {15, 30, 31, 0}) require(exitFrames.contains(frame), "Every upright shore-climb pose plays before returning to idle");

    CharacterAnimation fine(renderer), coarse(renderer);
    for (int i = 0; i < 4; ++i) fine.update(0.0625, 0.25f, 0, 1.5f);
    coarse.update(0.25, 1, 0, 6);
    require(fine.getFrameIndex() == coarse.getFrameIndex(), "Footstep cadence depends on actual distance, not input strength");
    coarse.setSwimming(true);
    const float swimPhases[] = {0.10f, 0.25f, 0.35f, 0.45f, 0.55f, 0.65f, 0.76f, 0.91f};
    float previous = 0;
    for (int i = 0; i < 8; ++i) {
        coarse.update(0.1, 1, 0, (swimPhases[i] - previous) * CharacterAnimation::swimCycleDistance);
        require(coarse.getFrameIndex() == 16 + i, "Swimming follows glide, catch, pull and recovery poses");
        previous = swimPhases[i];
    }
    coarse.jump();
    require(!coarse.isJumping(), "Swimming cannot start a jump");
    coarse.update(0.2, 0, 0, 0);
    require(coarse.getFrameIndex() == 16, "Stationary swimmer stops paddling");
    coarse.setSwimming(false);
    require(coarse.getFrameIndex() < 4, "Leaving water restores land animation");
    coarse.setSwimming(true, true);
    coarse.update(0.19, 1, 0, 3);
    require(coarse.getFrameIndex() == 25, "Entering water progressively submerges the stepping pose");
    coarse.update(0.12, 1, 0, 3);
    require(coarse.getFrameIndex() == 26, "Water entry advances without restarting");
    coarse.update(0.18, 0, 0, 0);
    require(coarse.getFrameIndex() == 16, "Entry settles into idle swimming even when movement stops");
    coarse.setSwimming(false, true);
    coarse.update(0.06, 1, 0, 3);
    require(coarse.getFrameIndex() == 28, "Exit shows its first whole pose");
    coarse.jump();
    require(!coarse.isJumping() && coarse.isLeavingWater(), "Jump cannot cut the climb animation short");
    coarse.update(0.07, 1, 0, 3);
    require(coarse.getFrameIndex() == 29, "Exit shows the rising stepping pose");
    coarse.update(0.07, 1, 0, 3);
    require(coarse.getFrameIndex() == 30, "Exit shows the standing-up pose before walking");
    coarse.update(0.07, 1, 0, 3);
    require(coarse.getFrameIndex() == 31, "Exit shows its last pose completely");
    coarse.update(0.06, 1, 0, 3);
    require(coarse.getFrameIndex() == 4, "Completed exit restarts walking at the matching contact pose");
    coarse.setSwimming(true);
    coarse.setSwimming(false, true);
    coarse.update(0.10, 1, 0, 4);
    coarse.setSwimming(true, true);
    coarse.update(0.10, -1, 0, 4);
    require(coarse.isLeavingWater() && coarse.getFrameIndex() == 30,
            "Reversing at the shore cannot interrupt the current climb");
    coarse.update(0.13, -1, 0, 4);
    require(coarse.isWaterTransitioning() && !coarse.isLeavingWater(),
            "A queued water entry starts after the exit has finished");
    coarse.update(0.52, 0, 0, 0);
    require(coarse.getFrameIndex() == 16, "Queued transition finishes smoothly after releasing movement");
}

static void checkImportedFigures(SDL_Renderer* renderer) {
    FigureAnimations::Library hero(renderer,true), camp(renderer,false);
    const SpriteSequence::Facing front{0,SDL_FLIP_NONE};
    const SDL_FPoint foot{160,160};
    SpriteSequence::Cell body{};
    require(!hero.drawIdle(renderer,0,front,foot,1,hero.idlePose(0,front,0),{255,255,255,255},1,&body)
            && !body.texture,"Warming the gesture sheet preserves the hero's standing pose and shadow");
    for (int role=0;role<9;++role) {
        const auto& library=role==0?hero:camp;
        double offset=0;
        for (int gesture=0;gesture<5;++gesture) {
            const auto& clip=FigureTiming::idle[role*25+gesture];
            require(library.idlePose(role,front,offset+2.99).index<0, "Rest for three seconds before each gesture");
            const auto pose=library.idlePose(role,front,offset+3.1);
            require(pose.index==gesture && library.drawIdle(renderer,role,front,foot,1,pose),
                    "Every imported idle gesture can be drawn");
            offset+=3.0+clip.duration/1000.0;
        }
        require(library.idlePose(role,front,offset+0.1).index<0 &&
                library.idlePose(role,front,offset+3.1).index==0, "Rest before repeating the first gesture");
        for (int variant=0;variant<(role==0 || role==8?5:3);++variant) {
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            SDL_RenderClear(renderer);
            require(library.drawAttack(renderer,role,variant,front,foot,1,0.5f),
                    "Every imported attack variant can be drawn");
            SDL_Surface* image=SDL_RenderReadPixels(renderer,nullptr);
            require(image!=nullptr,"Read imported attack artwork");
            int visible=0;
            for (int y=40;y<220;++y) for (int x=50;x<270;++x) {
                Uint8 r,g,b,a;
                require(SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a),"Read attack pixels");
                visible+=r!=0 || g!=0 || b!=0;
            }
            SDL_DestroySurface(image);
            require(visible>30,"Imported attack contains visible artwork");
        }
    }
}

static void checkAnimatedRest() {
    using namespace RosterSprites;
    const auto check=[](std::span<const Clip> clips, double rest) {
        const auto pose=[&](double t) { return idle(clips,t,IdleBase::LoopFirst); };
        double offset=0;
        for (int gesture=1;gesture<5;++gesture) {
            const auto early=pose(offset+0.01), later=pose(offset+0.5);
            require(early.index==0 && later.index==0 && later.phase>early.phase &&
                    pose(offset+rest-0.01).index==0, "Wings and engines keep moving throughout rest");
            offset+=rest;
            require(pose(offset+0.01).index==gesture, "Finish the base loop before changing gestures");
            offset+=clips[gesture].duration()/1000.0;
        }
        require(pose(offset+0.01).index==0, "Start the next cycle on the animated base");
    };
    check(std::span(bee.clips).first<5>(),3.84);
    check(std::span(dragonfly.clips).first<5>(),3.84);
    check(std::span(brummfels.clips).first<5>(),5.86);
}

static void checkHeadDetails() {
    const auto check=[](const auto& sheet) {
        for (const auto& clip : sheet.clips) {
            require(clip.headOffsets.size()==clip.ends.size(),"Every gesture frame locates the head detail");
            for (std::size_t i=0;i<clip.ends.size();++i) {
                const float phase=(clip.ends[i]-0.5f)/clip.duration();
                const auto [x,y]=clip.headOffsets[i];
                const auto a=FigureAnimations::headAnchor(clip,phase,{40,70},2,SDL_FLIP_NONE);
                const auto b=FigureAnimations::headAnchor(clip,phase,{40,70},2,SDL_FLIP_HORIZONTAL);
                require(a.x==40+2*x && b.x==40-2*x && a.y==70+2*y && a.y==b.y,
                        "The head anchor follows the mirrored pose");
            }
        }
    };
    check(RosterSprites::hero);
    check(RosterSprites::rose);
    check(RosterSprites::marshal);
    check(RosterSprites::eclipse);
}

static void checkFlowerHero(SDL_Renderer* renderer) {
    auto* land=FigureAnimations::load(renderer,"assets/roster_flower_1.png");
    auto* water=SwimSprites::load(renderer);
    require(land && water,"Load the plain flower hero on land and in water");
    FigureAnimations::Library gestures(renderer,true);
    const SpriteSequence::Facing facing{};
    const SDL_FPoint foot{102,118};
    constexpr float scale=2*CharacterAnimation::heroScale;
    const auto compare=[&](const CharacterAnimation& animation, const auto& draw) {
        SDL_SetRenderDrawColor(renderer,40,65,48,255);
        SDL_RenderClear(renderer);
        animation.render(renderer,70,60,2);
        const SDL_Rect region{40,24,124,112};
        auto* actual=SDL_RenderReadPixels(renderer,&region);
        SDL_SetRenderDrawColor(renderer,40,65,48,255);
        SDL_RenderClear(renderer);
        if (!animation.isSwimming()) CharacterAnimation::renderGroundShadow(renderer,foot,scale);
        draw();
        auto* expected=SDL_RenderReadPixels(renderer,&region);
        require(actual && expected,"Read flower hero and reference pose");
        for (int y=0;y<region.h;++y) for (int x=0;x<region.w;++x) {
            Uint8 r,g,b,a,rr,gg,bb,aa;
            require(SDL_ReadSurfacePixel(actual,x,y,&r,&g,&b,&a) &&
                    SDL_ReadSurfacePixel(expected,x,y,&rr,&gg,&bb,&aa) && r==rr && g==gg && b==bb,
                    "The flower hero uses the authored sprite without additional vegetation");
        }
        SDL_DestroySurface(expected);
        SDL_DestroySurface(actual);
    };
    CharacterAnimation hero(renderer);
    hero.update(0.5,0,0,0);
    compare(hero,[&]{ SpriteSequence::draw(renderer,land,SpriteSequence::flower(0,facing.row),foot,1,facing.flip); });
    hero.update(2.85,0,0,0);
    compare(hero,[&]{ gestures.drawIdle(renderer,0,facing,foot,1,gestures.idlePose(0,facing,3.35)); });
    hero.update(118.9,0,0,0);
    compare(hero,[&]{ gestures.drawIdle(renderer,0,facing,foot,1,gestures.idlePose(0,facing,122.25)); });
    for (int i=0;i<5;++i) {
        hero.playAttack(false,{1,0});
        hero.update(hero.attackDuration()/2,0,0,0);
        compare(hero,[&]{ gestures.drawAttack(renderer,0,i,facing,foot,1,0.5f); });
    }
    hero.setSwimming(true);
    hero.update(0.49,0,0,0);
    compare(hero,[&]{ SwimSprites::draw(renderer,water,0,0,facing,foot,1); });
    SDL_DestroyTexture(water);
    SDL_DestroyTexture(land);
}

static void checkJump(SDL_Renderer* renderer) {
    CharacterAnimation animation(renderer);
    require(!animation.isJumping(), "Starts grounded");
    animation.jump();
    animation.update(0.045, 0, 0, 0);
    require(animation.isJumping() && animation.getJumpHeight() == 0, "Anticipation stays on ground");
    animation.update(0.345, 0, 0, 0);
    require(std::abs(animation.getJumpHeight() - 48.0f) < 0.01f, "Jump reaches its apex");
    animation.jump();
    require(std::abs(animation.getJumpHeight() - 48.0f) < 0.01f, "No double jump or restart in mid-air");
    animation.update(0.20, 0, 0, 0);
    require(animation.getJumpHeight() > 0 && animation.getJumpHeight() < 48, "Falling returns toward ground");
    animation.update(0.15, 0, 0, 0);
    require(animation.isJumping() && animation.getJumpHeight() == 0, "Landing settles on ground");
    animation.update(0.10, 0, 0, 0);
    require(!animation.isJumping(), "Landing finishes");
    animation.jump();
    animation.update(10.0, 0, 0, 0);
    require(!animation.isJumping() && animation.getJumpHeight() == 0, "Long frames finish every jump phase");

    CharacterAnimation fine(renderer), coarse(renderer);
    fine.jump();
    coarse.jump();
    for (int i = 0; i < 39; ++i) fine.update(0.01, 0, 0, 0);
    coarse.update(0.39, 0, 0, 0);
    require(std::abs(fine.getJumpHeight() - coarse.getJumpHeight()) < 0.01f, "Jump is independent of frame rate");

    animation.diveIntoWater();
    require(animation.isDiving() && animation.getDiveDepth() == 0, "Water impact starts at the surface");
    animation.update(0.08, 0, 0, 0);
    require(animation.getDiveDepth() > 9 && animation.getDiveDepth() < 11, "The character sinks smoothly below the waterline");
    animation.update(0.12, 0, 0, 0);
    require(animation.getDiveDepth() == 20, "The impact briefly holds the character submerged");
    animation.update(0.22, 0, 0, 0);
    require(animation.getDiveDepth() > 9 && animation.getDiveDepth() < 11, "The character rises smoothly back to the surface");
    animation.update(0.17, 0, 0, 0);
    require(!animation.isDiving() && animation.getDiveDepth() == 0 && animation.getFrameIndex() == 16,
            "Resurfacing finishes in the normal resting swim pose");
    fine.diveIntoWater();
    coarse.diveIntoWater();
    for (int i = 0; i < 40; ++i) fine.update(0.01, 0, 0, 0);
    coarse.update(0.4, 0, 0, 0);
    require(std::abs(fine.getDiveDepth() - coarse.getDiveDepth()) < 0.001f,
            "Submerging and resurfacing are independent of frame rate");
}

static void checkMovement(SDL_Renderer* renderer) {
    Player player(renderer);
    player.handleJoystick(1, 1);
    require(player.update(0.5)==cue(Sound::Step),"Walking produces a footfall");
    const float dx = player.getX() - 100;
    const float dy = player.getY() - 100;
    require(std::abs(std::hypot(dx, dy) - 48) < 0.01f, "Diagonal movement keeps walking speed");
    require(player.isMoving(), "Walking is detected");
    player.jump();
    const float beforeJumpX = player.getX();
    player.handleJoystick(1, 0);
    require(player.update(0.2)==cue(Sound::Jump),"A jump replaces footsteps");
    require(player.isJumping() && player.getX() > beforeJumpX, "Player can move while jumping");
    const float beforeIdleX = player.getX();
    require(player.update(1.0)==cue(Sound::Land),"Emit a single landing even across a slow frame");
    require(!player.update(0.02),"Standing still does not play footsteps");
    require(!player.isMoving() && player.getX() == beforeIdleX, "Released input stops movement");
    require(!player.isJumping(), "Jump does not repeat without another press");
}

static void checkButtonSkin(SDL_Renderer* renderer, SDL_Surface* surface) {
    using namespace ButtonSkin;
    Pointer pointer;
    const SDL_FRect box{20,20,110,30};
    require(pointer.state(box)==Normal && pointer.state(box,true)==Selected,"Selection survives pointer leave");
    SDL_Event e{};
    e.type=SDL_EVENT_MOUSE_MOTION;
    e.motion.x=60;
    e.motion.y=30;
    pointer.update(e,640,480);
    require(pointer.state(box)==Hover && pointer.state(box,true,false)==Disabled,"Unavailable controls ignore hover");
    pointer.update(finger(SDL_EVENT_FINGER_DOWN,4,60,30),640,480);
    pointer.update(finger(SDL_EVENT_FINGER_UP,5,60,30),640,480);
    require(pointer.state(box)==Pressed,"Only the initiating touch owns feedback");
    pointer.update(finger(SDL_EVENT_FINGER_CANCELED,4,60,30),640,480);
    require(pointer.state(box)==Normal,"A canceled touch does not leave a hover");

    for (auto state : {Normal,Hover,Pressed,Selected,Disabled}) {
        const SDL_FRect small{.4f,1.3f,21,21}, wide{32.6f,.7f,467.3f,68};
        draw(renderer,small,state);
        draw(renderer,wide,state);
        SDL_RenderPresent(renderer);
        const auto color=[&](int x,int y) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(surface,x,y,&r,&g,&b,&a),"Read button sheet");
            return (r<<16)|(g<<8)|b;
        };
        constexpr int faces[]{0x15434a,0x196568,0x11353e,0x18534d,0x27374a};
        require(color(10,11)==faces[state] && color(260,34)==faces[state],
                "Icon buttons and wide actions draw the same state");
        for (int x=45;x<488;++x)
            require(color(x,4)==color(45,4),"Fractional layouts keep the upper rim continuous");
    }
}

static void checkTouchControls(SDL_Renderer* renderer) {
    VirtualJoystick joystick(80);
    joystick.updateLayout(640, 480);
    UIManager ui(renderer);
    int backs = 0;
    ui.addButton("GO BACK", [&] { ++backs; });
    auto event = finger(SDL_EVENT_FINGER_DOWN, 11, 120, 360);
    require(joystick.handleEvent(event, 640, 480), "First finger captures joystick");
    event = finger(SDL_EVENT_FINGER_MOTION, 11, 200, 360);
    require(joystick.handleEvent(event, 640, 480), "Joystick tracks its own finger");
    event = finger(SDL_EVENT_FINGER_DOWN, 22, 590, 400);
    require(!joystick.handleEvent(event, 640, 480), "Second finger is not captured by joystick");
    require(!ui.handleEvent(event, 640, 480), "Former jump-button area is no longer a button");
    event = finger(SDL_EVENT_FINGER_DOWN, 22, 590, 440);
    require(ui.handleEvent(event, 640, 480), "Back button captures touch before map dragging");
    event = finger(SDL_EVENT_FINGER_UP, 22, 590, 440);
    require(!joystick.handleEvent(event, 640, 480), "Second finger cannot release joystick");
    require(ui.handleEvent(event, 640, 480), "Button handles touch release");
    require(backs == 1, "Only the back button fires once");
    float x, y;
    joystick.getDirection(x, y);
    require(x > 0.99f && std::abs(y) < 0.01f, "Independent UI touch leaves walking input intact");
    event = finger(SDL_EVENT_FINGER_CANCELED, 11, 200, 360);
    require(joystick.handleEvent(event, 640, 480), "Canceled joystick touch releases movement");
    joystick.getDirection(x, y);
    require(x == 0 && y == 0, "No stuck movement after touch cancellation");

    event = finger(SDL_EVENT_FINGER_DOWN, 33, 590, 440);
    require(ui.handleEvent(event, 640, 480), "New touch can press back");
    event = finger(SDL_EVENT_FINGER_CANCELED, 33, 590, 440);
    require(ui.handleEvent(event, 640, 480) && backs == 1, "Canceled button press does not navigate");
    event = {};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.which = SDL_TOUCH_MOUSEID;
    event.button.x = 590;
    event.button.y = 400;
    require(!ui.handleEvent(event, 640, 480) && backs == 1, "Synthetic mouse events cannot duplicate touches");
    joystick.updateLayout(2400,1080);
    event=finger(SDL_EVENT_FINGER_DOWN,44,72,360);
    require(joystick.handleEvent(event,2400,1080),"Joystick scales to a wide phone");
    joystick.getDirection(x,y);
    require(x==0 && y==0,"Touching the scaled center keeps the joystick neutral");
    joystick.updateLayout(1080,2400);
    event.type=SDL_EVENT_FINGER_MOTION;
    require(!joystick.handleEvent(event,1080,2400),"Rotation releases an old joystick gesture");
}

static void checkCorruptionAnimation(SDL_Renderer* renderer) {
    StrategySprites::Atlas atlas(renderer, StrategyCampaign::DarkMarshal);
    StrategyCampaign::Entity marshal;
    marshal.kind = StrategyCampaign::DarkMarshal;
    marshal.enemy = true;
    const auto renderAt = [&](Uint64 phase) {
        constexpr Uint64 period = 2800;
        SDL_Delay(static_cast<Uint32>((phase + period - SDL_GetTicks() % period) % period));
        SDL_SetRenderDrawColor(renderer, 70, 90, 80, 255);
        SDL_RenderClear(renderer);
        atlas.draw(renderer, marshal, {160, 160}, 4.0f);
        atlas.draw(renderer, marshal, {350, 160}, 4.0f, {255,255,255,255},
                   {{0,1}, StrategySprites::UnitClip::SwimIdle, 0});
        SDL_Surface* image = SDL_RenderReadPixels(renderer, nullptr);
        require(image != nullptr, "Read dark hero corruption animation");
        return image;
    };
    SDL_Surface* hidden = renderAt(0);
    SDL_Surface* visible = renderAt(1400);
    for (int center : {160, 350}) {
        int changed = 0;
        for (int y = 24; y < 165; ++y) {
            for (int x = center - 70; x < center + 70; ++x) {
                Uint8 r1,g1,b1,a1,r2,g2,b2,a2;
                require(SDL_ReadSurfacePixel(hidden,x,y,&r1,&g1,&b1,&a1)
                        && SDL_ReadSurfacePixel(visible,x,y,&r2,&g2,&b2,&a2), "Read fracture pixels");
                if (r1 != r2 || g1 != g2 || b1 != b2) ++changed;
            }
        }
        require(changed > 10, "Dark hero fractures appear and disappear on land and in water");
    }
    SDL_DestroySurface(hidden);
    SDL_DestroySurface(visible);
}

static void renderPreview(SDL_Renderer* renderer, SDL_Surface* surface, const char* path) {
    SDL_SetRenderDrawColor(renderer, 40, 65, 48, 255);
    SDL_RenderClear(renderer);
    const char* names[] = {"IDLE", "WALK LEFT", "WALK RIGHT", "TAKEOFF", "RISING", "APEX", "FALLING", "LANDING"};
    const double times[] = {0, 0.0625, 0.3125, 0.045, 0.18, 0.39, 0.61, 0.76};
    for (int i = 0; i < 8; ++i) {
        CharacterAnimation animation(renderer);
        if (i >= 3) animation.jump();
        animation.update(times[i], i == 1 ? -1.0f : i == 2 ? 1.0f : 0.0f, 0,
                         (i == 1 || i == 2) ? static_cast<float>(times[i] * 96.0) : 0.0f);
        SDL_SetRenderDrawColor(renderer, 65, 102, 66, 255);
        SDL_FRect ground{static_cast<float>(i * 160 + 8), 212, 144, 4};
        SDL_RenderFillRect(renderer, &ground);
        animation.render(renderer, static_cast<float>(i * 160 + 16), 96, 4);
        SDL_SetRenderDrawColor(renderer, 225, 235, 218, 255);
        SDL_RenderDebugText(renderer, static_cast<float>(i * 160 + 12), 238, names[i]);
    }
    for (int i = 0; i < 8; ++i) {
        CharacterAnimation animation(renderer);
        animation.update(i * 0.0625, 1, 0, i == 0 ? 0.001f : i * 6.0f);
        SDL_SetRenderDrawColor(renderer, 65, 102, 66, 255);
        SDL_FRect ground{static_cast<float>(i * 160 + 8), 468, 144, 4};
        SDL_RenderFillRect(renderer, &ground);
        animation.render(renderer, static_cast<float>(i * 160 + 16), 352, 4);
        SDL_SetRenderDrawColor(renderer, 225, 235, 218, 255);
        char label[32];
        std::snprintf(label, sizeof(label), "WALK FRAME %d", i + 1);
        SDL_RenderDebugText(renderer, static_cast<float>(i * 160 + 12), 494, label);
    }
    SDL_RenderPresent(renderer);
    require(IMG_SavePNG(surface, path), "Save animation preview");
}

int main(int argc, char** argv) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    require(SDL_Init(SDL_INIT_VIDEO), "Initialize headless SDL");
    SDL_Surface* surface = SDL_CreateSurface(1280, 512, SDL_PIXELFORMAT_RGBA32);
    require(surface != nullptr, "Create test surface");
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
    require(renderer != nullptr, "Create software renderer");
    checkWalkFrames(renderer);
    checkHeadDetails();
    checkFlowerHero(renderer);
    checkImportedFigures(renderer);
    checkAnimatedRest();
    checkCorruptionAnimation(renderer);
    checkJump(renderer);
    checkMovement(renderer);
    checkWorldMovement(renderer);
    checkTerrainHeights(renderer);
    checkButtonSkin(renderer,surface);
    checkTouchControls(renderer);
    if (argc > 1) renderPreview(renderer, surface, argv[1]);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
    std::puts("Character jump, movement and simultaneous touch controls passed.");
}
