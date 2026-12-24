#include "tile_scene.h"
#include "scene_factory.h"
#include <utility>

std::unique_ptr<Scene> makeTileScene(SDL_Renderer* renderer, SceneManager& scenes, const Selection& selection) {
    return std::make_unique<TileScene>(renderer, scenes, selection);
}

TileScene::TileScene(SDL_Renderer* r, SceneManager& sm, const Selection &selection)
    : renderer(r),
      sceneManager(sm),
      tileModel(selection),
      tileRenderer(renderer, tileModel),
      campArt(renderer),
      dummyEvent(),
      mouse(camera),
      ui(renderer),
      joystick(80.0f)
{
    ui.addButton("GO BACK", [this] {
        // Switch back to the overworld view
        if (!sceneManager.returnToPreviousAfterEvent())
            sceneManager.setScene(makeWorldScene(renderer, sceneManager));
    });
    attackButton = &ui.addButton("ATTACK", [this] { attack(); });
    secondaryButton = &ui.addButton("SPIN", [this] { secondaryAction(); });
    player = std::make_unique<Player>(renderer, &tileModel);
    const auto originalSpawn = player->getFootPosition();
    const auto startTile = TileModel::worldToTile(originalSpawn.x,originalSpawn.y);
    bool haveBases = startTile.x >= 12 && startTile.y >= 12 && bases.place(tileModel, originalSpawn);
    // Give the camps room to sit inside the map, including on narrow shores.
    for (int offset = 16; !haveBases && offset <= 96; offset += 8) {
        for (const auto p : {Point{offset,offset}, {offset,offset/2}, {offset/2,offset}}) {
            const auto candidate = TileModel::tileToWorld(p.x,p.y);
            if (!tileModel.fitsSurface(candidate,false) || !tileModel.canOccupy(candidate)) continue;
            if (bases.place(tileModel,candidate)) {
                player->setFootPosition(candidate);
                haveBases = true;
                break;
            }
        }
    }
    if (!haveBases) haveBases = bases.place(tileModel, originalSpawn);
    if (haveBases) {
        for (const auto& building : bases.buildings)
            tileModel.addStructureFootprint(building.foot, building.buildingHalfWidth());
        std::vector<SDL_FPoint> posts;
        for (const auto& ally : bases.allies) posts.push_back(ally.foot);
        const bool marshalNearStart = skeleton.spawn(tileModel, player->getFootPosition(), StrategyCampaign::DarkMarshal, posts);
        for (std::size_t i = 0; i < bases.enemyPosts.size(); ++i) {
            const auto kind = i == 0 && !marshalNearStart ? StrategyCampaign::DarkMarshal
                            : i == 1 ? StrategyCampaign::Archer
                            : i == 2 ? StrategyCampaign::Worker : StrategyCampaign::Guard;
            skeleton.addFighter(bases.enemyPosts[i], kind);
        }
        for (const auto& building : bases.buildings)
            if (building.enemy) skeleton.addBuilding(building.foot, building.kind, building.buildingHalfWidth());
    } else {
        skeleton.spawn(tileModel, player->getFootPosition(), StrategyCampaign::DarkMarshal);
    }
    allyOrders.resize(bases.allies.size());
    for (const auto& post : bases.allies) {
        const int hp = (StrategyCampaign::maxHealth(post.kind)+15)/16;
        defenders.push_back({post.foot,hp,hp});
    }
    if (bases.allies.size()==IsoBases::alliedRoles.size()) {
        for (int team=1; team<StrategyCampaign::squadCount; ++team) {
            for (int i=0; i<StrategyCampaign::squadSize; ++i) {
                const auto kind=StrategyCampaign::squadMember(team,i);
                const int hp=(StrategyCampaign::maxHealth(kind)+15)/16;
                reserves[team][i].defender={bases.allies[IsoBases::squadStart+i].foot,hp,hp};
            }
        }
        ui.addButton("NEXT TEAM", [this] { nextSquad(); });
    }
    int width = 640, height = 480;
    SDL_GetRenderOutputSize(renderer,&width,&height);
    const auto foot = player->getVisualFootPosition();
    camera.offsetX = width * 0.43f - foot.x;
    camera.offsetY = height * 0.55f - foot.y;
}

void TileScene::handleEvent(SDL_Event& event) {
    // Touches have their own controls; ignore SDL's duplicate mouse events here.
    if (((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
         && event.button.which == SDL_TOUCH_MOUSEID)
        || (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.which == SDL_TOUCH_MOUSEID)) return;

    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);

#if GAME_MOBILE
    joystick.updateLayout(static_cast<float>(winW), static_cast<float>(winH));

    // Swallow the event here: if true, we return early and bypass map drag actions
    if (joystick.handleEvent(event, static_cast<float>(winW), static_cast<float>(winH))) {
        return;
    }
#endif

    if (ui.handleEvent(event, winW, winH)) {
        return;
    }

    switch (event.type) {
        case SDL_EVENT_KEY_DOWN: {
            if (event.key.repeat) break;
            if (event.key.scancode == SDL_SCANCODE_T) nextSquad();
            if (event.key.scancode == SDL_SCANCODE_G) {
                for (std::size_t i=0;i<bases.allies.size();++i)
                    if (bases.allies[i].kind==StrategyCampaign::Brummfels && defenders[i].health>0)
                        selectUnit(i+1);
            }
            if (event.key.scancode == SDL_SCANCODE_J) attack();
            if (event.key.scancode == SDL_SCANCODE_K) secondaryAction();
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            mouse.calculateZoom(event);
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            if (const auto tap = mouse.handleTouch(event, static_cast<float>(winW), static_cast<float>(winH)))
                handleWorldClick({static_cast<float>(tap->screenX),static_cast<float>(tap->screenY)});
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            mouse.handleMouseDown(event);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            mouse.calculateMotionOffset(event);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (event.button.button == SDL_BUTTON_RIGHT)
                handleWorldClick({event.button.x,event.button.y},true);
            else if (const auto click = mouse.handleMouseRelease(event))
                handleWorldClick({static_cast<float>(click->screenX),static_cast<float>(click->screenY)});
            break;
        }
        default:
            break;
    }
}

SDL_FPoint TileScene::projectFoot(SDL_FPoint foot) {
    foot.y -= tileModel.getElevationAtWorld(foot.x,foot.y);
    return foot;
}

void TileScene::handleWorldClick(SDL_FPoint screen, bool forceOrder) {
    const SDL_FPoint click{(screen.x-camera.offsetX)/camera.zoom,(screen.y-camera.offsetY)/camera.zoom};
    const auto enemy = skeleton.targetAt(click.x,click.y,tileModel,&campArt);
    if (!forceOrder) {
        std::optional<std::size_t> own;
        float best = std::numeric_limits<float>::infinity(), depth = 0;
        const auto pick = [&](std::size_t index, SDL_FPoint foot, SDL_FRect box) {
            if (!SDL_PointInRectFloat(&click,&box)) return;
            const float gap = std::hypot(click.x-foot.x,click.y-(box.y+box.h*0.5f));
            if (gap < best) { best = gap; own = index; depth = foot.y; }
        };
        const auto hero = player->getVisualFootPosition();
        pick(0,hero,CharacterAnimation::heroBounds(hero,1));
        for (std::size_t i = 0; i < bases.allies.size(); ++i) {
            if (defenders[i].health <= 0) continue;
            const auto& ally = bases.allies[i];
            const auto foot = projectFoot(defenders[i].position);
            auto box = campArt.spriteBounds(ally.kind,false,foot,2.0f);
            box.h += 5.0f;
            pick(i+1,foot,box);
        }
        const auto* hostile = enemy ? &skeleton.fighters()[*enemy] : nullptr;
        if (own && (!hostile || hostile->isBuilding() || depth >= projectFoot(hostile->position).y)) {
            selectUnit(*own);
            return;
        }
    }

    const auto destination = enemy ? std::nullopt : std::optional{TileModel::clampWorldFoot(tileModel.groundAtProjection(click))};
    if (selectedUnit == 0) {
        skeleton.setTarget(enemy);
        heroDestination = destination;
    } else {
        auto& order = allyOrders[selectedUnit-1];
        order.enemy = enemy;
        order.destination = destination;
    }
}

void TileScene::selectUnit(std::size_t unit) {
    selectedUnit=unit;
    const bool golem=unit && bases.allies[unit-1].kind==StrategyCampaign::Brummfels;
    attackButton->setLabel(golem ? "STOMP" : "ATTACK");
    secondaryButton->setLabel(unit ? "HERO" : "SPIN");
}

void TileScene::attack() {
    if (selectedUnit) allyOrders[selectedUnit-1].manualAttack=true;
    else skeleton.requestStrike(false);
}

void TileScene::secondaryAction() {
    if (selectedUnit) selectUnit(0);
    else skeleton.requestStrike(true);
}

void TileScene::nextSquad() {
    if (bases.allies.size()!=IsoBases::alliedRoles.size()) return;
    const int next=(squad+1)%StrategyCampaign::squadCount;
    if (selectedUnit>IsoBases::squadStart) selectUnit(0);
    skeleton.withdrawSquad(IsoBases::squadStart);
    // Benched fighters keep their positions, wounds, orders and cooldowns.
    for (int i=0; i<StrategyCampaign::squadSize; ++i) {
        const auto slot=IsoBases::squadStart+i;
        reserves[squad][i]={defenders[slot],allyOrders[slot]};
        bases.allies[slot].kind=StrategyCampaign::squadMember(next,i);
        defenders[slot]=reserves[next][i].defender;
        allyOrders[slot]=reserves[next][i].order;
    }
    squad=next;
}

void TileScene::updateAllies(float elapsed) {
    using StrategySprites::UnitClip;
    for (std::size_t i = 0; i < bases.allies.size(); ++i) {
        auto& ally = defenders[i];
        if (ally.health <= 0) continue;
        auto& order = allyOrders[i];
        order.cooldown = std::max(0.0f,order.cooldown-elapsed);
        const float previousAttack = order.attackTime;
        order.attackTime = std::max(0.0f,order.attackTime-elapsed);
        auto next = ally.position;
        const auto kind=bases.allies[i].kind;
        const bool flying=StrategyCampaign::flying(kind);
        const bool golem=kind==StrategyCampaign::Brummfels;
        if (golem && order.attackVictim && StrategyCampaign::stompLands(previousAttack,order.attackTime)
            && skeleton.canStrike(*order.attackVictim,ally.position,tileModel))
            skeleton.strike(*order.attackVictim,4,tileModel);
        const bool wasSwimming = !flying && tileModel.isWaterAt(ally.position);
        const float reach=flying?76.0f:SkeletonEncounter::strikeRange;
        const float attackDuration=StrategyCampaign::attackDuration(kind);
        if (order.enemy && skeleton.fighters()[*order.enemy].health <= 0) order.enemy.reset();
        const bool manual=std::exchange(order.manualAttack,false) && !wasSwimming && order.cooldown==0;
        auto victim=order.enemy;
        if (victim && (wasSwimming || !skeleton.canStrike(*victim,ally.position,tileModel,reach,flying)))
            victim.reset();
        if (manual && !victim) {
            float nearest=std::numeric_limits<float>::max();
            for (std::size_t j=0;j<skeleton.fighters().size();++j) {
                if (!skeleton.canStrike(j,ally.position,tileModel,reach,flying)) continue;
                const auto p=skeleton.fighters()[j].position;
                const float distance=std::hypot(p.x-ally.position.x,p.y-ally.position.y);
                if (distance<nearest) { nearest=distance; victim=j; }
            }
        }
        if (manual || (victim && order.cooldown==0)) {
            order.attackVictim=victim;
            if (victim) {
                const auto target=skeleton.fighters()[*victim].position;
                order.motion.heading={target.x-ally.position.x,target.y-ally.position.y};
                order.attackTarget=target;
                if (!golem) skeleton.strike(*victim,1,tileModel);
            }
            order.attackVariant=(order.attackVariant+1)%StrategyCampaign::attackVariants(kind);
            ++order.attackCount;
            order.attackTime=attackDuration;
            order.cooldown=golem ? attackDuration+0.25f : std::max(attackDuration,flying ? 0.95f : 0.65f);
        } else if (order.enemy && !victim) {
            next=skeleton.approach(*order.enemy,ally.position,tileModel,true);
        } else if (order.destination) {
            next = SkeletonEncounter::movementWaypoint(tileModel,ally.position,*order.destination,true);
            if (std::hypot(next.x-ally.position.x,next.y-ally.position.y) < 2.0f) order.destination.reset();
        }
        const float dx = next.x-ally.position.x, dy = next.y-ally.position.y;
        const float gap = std::hypot(dx,dy);
        if (!wasSwimming && order.attackTime > 0) {
            order.motion.clip = UnitClip::Attack;
            order.motion.phase = 1.0f-order.attackTime/attackDuration;
            order.motion.attackVariant = order.attackVariant;
        } else if (gap > 0.01f) {
            const float speed = golem ? (wasSwimming ? 10.0f : 16.0f) : (wasSwimming ? 41.0f : 74.0f);
            const float fraction = std::min(1.0f,elapsed*speed/gap);
            const SDL_FPoint step{ally.position.x+dx*fraction,ally.position.y+dy*fraction};
            if (!tileModel.canOccupy(step)) {
                order.motion.clip = wasSwimming ? UnitClip::SwimIdle : UnitClip::Idle;
                order.destination.reset();
                continue;
            }
            ally.position = step;
            const bool swimming = !flying && tileModel.isWaterAt(ally.position);
            const float advance = swimming && !golem ? elapsed : StrategyCampaign::walkAdvance(kind,{dx*fraction,dy*fraction});
            order.walkPhase = std::fmod(order.walkPhase+advance,StrategyCampaign::walkCycle(kind));
            order.motion = {{dx,dy},swimming ? UnitClip::Swim : UnitClip::Walk,order.walkPhase};
        } else {
            order.motion.clip = wasSwimming ? UnitClip::SwimIdle : UnitClip::Idle;
            order.walkPhase = 0;
        }
    }
}

void TileScene::drawSelection(SDL_FPoint foot) {
    const float size = camera.zoom;
    const SDL_FRect marker{foot.x-17*size,foot.y-4*size,34*size,8*size};
    SDL_SetRenderDrawColor(renderer,250,210,100,255);
    SDL_RenderRect(renderer,&marker);
}

void TileScene::update(const double dt) {
    keyboard.update();
    if (captureScene.empty()) player->handleInput(keyboard);
    else player->handleJoystick(captureInput.x, captureInput.y);

#if GAME_MOBILE
    float joyX, joyY;
    joystick.getDirection(joyX, joyY);
    player->handleJoystick(joyX, joyY);
#endif

    if (player->hasMoveInput() || player->isJumping()) {
        skeleton.cancelTarget();
        heroDestination.reset();
    }
    if (heroDestination) {
        const auto foot = player->getFootPosition();
        const auto next = SkeletonEncounter::movementWaypoint(tileModel,foot,*heroDestination,true);
        if (std::hypot(next.x-foot.x,next.y-foot.y) < 2.0f) heroDestination.reset();
        else player->moveToward(next,dt);
    } else {
        skeleton.assist(*player, &tileModel);
    }
    player->update(dt);
    updateAllies(static_cast<float>(std::clamp(dt,0.0,0.25)));
    skeleton.update(dt,*player,tileModel,defenders);
    if (selectedUnit && defenders[selectedUnit - 1].health <= 0) selectUnit(0);
    tileRenderer.update(dt);
    campArt.update(static_cast<float>(std::clamp(dt,0.0,0.25)));

    // If dragging or pinching is active, unlock the camera follow constraints
    if (mouse.isDragging() || mouse.isPinching()) {
        freeCam = true;
    }

    // Re-lock camera back onto player as soon as player inputs movement
    if (player->isMoving()) {
        freeCam = false;
    }

    // Only enforce border constraints if we are not in manual Free Cam mode
    if (!freeCam) {
        int winW, winH;
        SDL_GetRenderOutputSize(renderer, &winW, &winH);

        // Get the player's active screen coordinates
        const auto visual = player->getVisualPosition();
        const float screenX = visual.x * camera.zoom + camera.offsetX;
        const float screenY = visual.y * camera.zoom + camera.offsetY;

        // Define the border boundary thresholds (10% of screen size)
        const float marginX = static_cast<float>(winW) * 0.10f;
        const float marginY = static_cast<float>(winH) * 0.10f;

        // Adjust camera offsets dynamically only when player hits boundaries
        if (screenX < marginX) {
            camera.offsetX += (marginX - screenX);
        } else if (screenX > static_cast<float>(winW) - marginX) {
            camera.offsetX -= (screenX - (static_cast<float>(winW) - marginX));
        }

        if (screenY < marginY) {
            camera.offsetY += (marginY - screenY);
        } else if (screenY > static_cast<float>(winH) - marginY) {
            camera.offsetY -= (screenY - (static_cast<float>(winH) - marginY));
        }
    }
}

bool TileScene::prepareCapture(std::string_view scene, int fps) {
    captureScene = scene;
    if (scene == "camp") {
        if (bases.buildings.empty()) return false;
        captureCenter = bases.buildings.front().foot;
        captureCenter.y -= tileModel.getElevationAtWorld(captureCenter.x, captureCenter.y);
        return true;
    }
    if (scene == "jump") {
        if (tileModel.fitsSurface(player->getFootPosition(), false)) return true;
        for (int y = 8; y < 128; y += 4)
            for (int x = 8; x < 128; x += 4) {
                const auto foot = TileModel::tileToWorld(x, y);
                if (tileModel.fitsSurface(foot, false) && player->setFootPosition(foot)) return true;
            }
        return false;
    }
    // Find a genuine bank with enough water for a visible entry and swim.
    Player probe(renderer, &tileModel);
    for (int y = 8; y < 256; y += 2) {
        for (int x = 8; x < 256; x += 2) {
            const auto dry = TileModel::tileToWorld(x, y);
            if (!tileModel.fitsSurface(dry, false) || !tileModel.canOccupy(dry)) continue;
            for (const auto offset : {Point{1,0}, {-1,0}, {0,1}, {0,-1}}) {
                const auto wet = TileModel::tileToWorld(x + offset.x, y + offset.y);
                if (!tileModel.isWaterAt(wet) || !probe.setFootPosition(dry)) continue;
                const float length = std::hypot(wet.x - dry.x, wet.y - dry.y);
                const SDL_FPoint direction{(wet.x - dry.x) / length, (wet.y - dry.y) / length};
                bool entered = false;
                for (int frame = 0; frame < 2 * fps; ++frame) {
                    probe.handleJoystick(direction.x, direction.y);
                    probe.update(1.0 / fps);
                    entered |= probe.isEnteringWater();
                }
                if (entered && probe.isSwimming() && !probe.isEnteringWater() && player->setFootPosition(dry)) {
                    captureDirection = direction;
                    return true;
                }
            }
        }
    }
    return false;
}

SDL_FPoint TileScene::captureFrame(int frame, int totalFrames, int fps) {
    captureInput = {};
    const int actionStart = fps * 2 / 5;
    if (captureScene == "jump" && frame == actionStart) player->jump();
    if (captureScene == "swim" && frame >= actionStart && frame < actionStart + 2 * fps)
        captureInput = captureDirection;
    const double dt = 1.0 / fps;
    update(dt);
    if (captureScene == "jump") {
        captureActionSeen |= player->isJumping();
        captureActionFinished |= captureActionSeen && !player->isJumping();
    } else if (captureScene == "swim") {
        captureActionSeen |= player->isEnteringWater();
        captureActionFinished |= captureActionSeen && player->isSwimming() && !player->isEnteringWater();
    }

    int width, height;
    SDL_GetRenderOutputSize(renderer, &width, &height);
    const bool camp = captureScene == "camp";
    if (!camp) {
        const auto foot = player->getVisualFootPosition();
        if (frame == 0) captureCenter = captureTarget = foot;
        // Two successive filters damp changes in both position and velocity.
        // The camera glides into motion and settles after the character stops.
        const float blend = 1.0f - static_cast<float>(std::exp(-dt / 0.12));
        captureTarget.x = std::lerp(captureTarget.x, foot.x, blend);
        captureTarget.y = std::lerp(captureTarget.y, foot.y, blend);
        captureCenter.x = std::lerp(captureCenter.x, captureTarget.x, blend);
        captureCenter.y = std::lerp(captureCenter.y, captureTarget.y, blend);
    }
    const float progress = static_cast<float>(frame) / std::max(1, totalFrames - 1);
    const float eased = progress * progress * (3.0f - 2.0f * progress);
    // An integral terrain pixel scale keeps cached ground and decorations
    // aligned even when the cache is regenerated during a camera pan.
    const float zoom = std::min(width - 2, height - 2) / (camp ? 440.0f : 250.0f);
    camera.zoom = std::max(0.5f, std::round(zoom * WaterSurface::worldPixelSize) / WaterSurface::worldPixelSize);
    camera.offsetX = width * 0.5f - captureCenter.x * camera.zoom + (camp ? (eased - 0.5f) * width * 0.12f : 0);
    camera.offsetY = height * 0.49f - captureCenter.y * camera.zoom;
    return camera.snapCaptureOffset();
}

bool TileScene::captureComplete() const {
    return captureScene == "camp" || captureActionFinished;
}

void TileScene::render(const double fps) {
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);
    tileRenderer.render(camera.zoom, camera.offsetX, camera.offsetY, winW, winH);
    struct Drawable {
        float depth;
        const IsoBases::Placement* placement;
        const SkeletonEncounter::Fighter* fighter;
        std::size_t ally = 0;
    };
    std::vector<Drawable> drawables;
    drawables.reserve(bases.buildings.size() + bases.allies.size() + skeleton.fighters().size() + 1);
    for (const auto& building : bases.buildings)
        if (!building.enemy) drawables.push_back({building.foot.y,&building,nullptr});
    for (std::size_t i = 0; i < bases.allies.size(); ++i) {
        if (defenders[i].health > 0)
            drawables.push_back({defenders[i].position.y,&bases.allies[i],nullptr,i+1});
    }
    for (const auto& fighter : skeleton.fighters())
        if (fighter.health > 0) drawables.push_back({fighter.position.y,nullptr,&fighter});
    drawables.push_back({player->getFootPosition().y,nullptr,nullptr});
    std::stable_sort(drawables.begin(),drawables.end(),[](const Drawable& a,const Drawable& b) {
        return a.depth < b.depth;
    });
    for (const auto& drawable : drawables) {
        if (drawable.placement) {
            const auto& placement = *drawable.placement;
            StrategyCampaign::Entity sprite;
            sprite.kind = placement.kind;
            sprite.enemy = placement.enemy;
            const auto p = drawable.ally ? defenders[drawable.ally-1].position : placement.foot;
            const SDL_FPoint foot{p.x * camera.zoom + camera.offsetX,
                (p.y - tileModel.getElevationAtWorld(p.x,p.y)) * camera.zoom + camera.offsetY};
            if (drawable.ally) {
                if (!tileModel.isWaterAt(p)) CharacterAnimation::renderGroundShadow(renderer,foot,2*camera.zoom);
                if (selectedUnit == drawable.ally) drawSelection(foot);
                const auto& ally = defenders[drawable.ally-1];
                const SDL_Color tint = ally.hitCooldown > 0.32f ? SDL_Color{255,171,171,255} : SDL_Color{255,255,255,255};
                sprite.id=static_cast<int>(drawable.ally);
                const auto& order=allyOrders[drawable.ally-1];
                auto motion=order.motion;
                motion.attackSeed=order.attackCount;
                if (StrategyCampaign::flying(sprite.kind) && motion.clip==StrategySprites::UnitClip::Attack
                    && order.attackVictim) {
                    const auto& enemy=skeleton.fighters()[*order.attackVictim];
                    const auto point=enemy.health>0 ? enemy.position : order.attackTarget;
                    const auto target=projectFoot(point);
                    const SDL_FPoint projected{target.x*camera.zoom+camera.offsetX,
                                               target.y*camera.zoom+camera.offsetY};
                    const auto box=campArt.spriteBounds(enemy.kind,true,projected,2*camera.zoom);
                    const float height=tileModel.isWaterAt(point)?12*camera.zoom:box.h*0.5f;
                    motion.attackTarget=SDL_FPoint{projected.x,projected.y-height};
                }
                campArt.draw(renderer,sprite,foot,2*camera.zoom,tint,motion);
                if (ally.health < ally.maxHealth) {
                    const auto box = campArt.spriteBounds(sprite.kind,false,foot,2*camera.zoom);
                    SkeletonEncounter::healthBar(renderer,foot.x,box.y,camera.zoom,ally.health,ally.maxHealth,{120,218,153,255});
                }
            } else {
                campArt.draw(renderer,sprite,foot,2*camera.zoom);
            }
        } else if (drawable.fighter) {
            const auto marked = selectedUnit ? allyOrders[selectedUnit-1].enemy : std::nullopt;
            skeleton.renderEnemy(*drawable.fighter,renderer,tileModel,campArt,camera.zoom,camera.offsetX,camera.offsetY,
                                 marked && &skeleton.fighters()[*marked] == drawable.fighter);
        } else {
            if (selectedUnit == 0 && captureScene.empty()) {
                const auto foot = player->getVisualFootPosition();
                drawSelection({foot.x*camera.zoom+camera.offsetX,foot.y*camera.zoom+camera.offsetY});
            }
            player->render(renderer,camera.zoom,camera.offsetX,camera.offsetY);
        }
    }
    skeleton.renderVineAttacks(renderer,tileModel,campArt,camera.zoom,camera.offsetX,camera.offsetY);
    skeleton.renderPlayerEffects(renderer,*player,camera.zoom,camera.offsetX,camera.offsetY);
#if GAME_MOBILE
    joystick.updateLayout(static_cast<float>(winW), static_cast<float>(winH));
    joystick.render(renderer);
#endif
    if (captureScene.empty()) {
        ui.render(fps);
        if (bases.allies.size()==IsoBases::alliedRoles.size()) {
            const auto* name = selectedUnit ? StrategyCampaign::name(bases.allies[selectedUnit-1].kind) : "BLUMENHELD";
            status.drawText(12,12,"TEAM "+std::to_string(squad+1)+" / "+std::to_string(StrategyCampaign::squadCount)+"   "+name);
        }
    }
}
