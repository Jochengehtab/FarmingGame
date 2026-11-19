#include "tile_scene.h"
#include "world_scene.h"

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
        sceneManager.setScene(std::make_unique<WorldScene>(renderer, sceneManager));
    });
    ui.addButton("ATTACK", [this] { skeleton.requestStrike(false); });
    ui.addButton("SPIN", [this] { skeleton.requestStrike(true); });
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
        const bool marshalNearStart = skeleton.spawn(tileModel, player->getFootPosition(), StrategyCampaign::DarkMarshal);
        for (std::size_t i = 0; i < bases.enemyPosts.size(); ++i) {
            const auto kind = i == 0 && !marshalNearStart ? StrategyCampaign::DarkMarshal
                            : i == 1 ? StrategyCampaign::Archer : StrategyCampaign::Guard;
            skeleton.addFighter(bases.enemyPosts[i], kind);
        }
        for (const auto& building : bases.buildings)
            if (building.enemy) skeleton.addBuilding(building.foot, building.kind, building.buildingHalfWidth());
    } else {
        skeleton.spawn(tileModel, player->getFootPosition(), StrategyCampaign::DarkMarshal);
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

    auto selectEnemy = [&](const ClickEvent& click) {
        skeleton.select((click.screenX - camera.offsetX) / camera.zoom,
                        (click.screenY - camera.offsetY) / camera.zoom, tileModel, &campArt);
    };
    switch (event.type) {
        case SDL_EVENT_KEY_DOWN: {
            if (!event.key.repeat && (event.key.scancode == SDL_SCANCODE_J || event.key.scancode == SDL_SCANCODE_K))
                skeleton.requestStrike(event.key.scancode == SDL_SCANCODE_K);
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
                selectEnemy(*tap);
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
            if (const auto click = mouse.handleMouseRelease(event, SDL_GetPerformanceFrequency()))
                selectEnemy(*click);
            break;
        }
        default:
            break;
    }
}

void TileScene::update(const double dt) {
    keyboard.update();
    player->handleInput(keyboard);

#if GAME_MOBILE
    float joyX, joyY;
    joystick.getDirection(joyX, joyY);
    player->handleJoystick(joyX, joyY);
#endif

    if (player->hasMoveInput() || player->isJumping()) skeleton.cancelTarget();
    skeleton.assist(*player, &tileModel);
    player->update(dt);
    skeleton.update(dt, *player, tileModel);
    tileRenderer.update(dt);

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

void TileScene::render(const double fps) {
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);
    tileRenderer.render(camera.zoom, camera.offsetX, camera.offsetY, winW, winH);
    struct Drawable {
        float depth;
        const IsoBases::Placement* placement;
        const SkeletonEncounter::Fighter* fighter;
    };
    std::vector<Drawable> drawables;
    drawables.reserve(bases.buildings.size() + bases.allies.size() + skeleton.fighters().size() + 1);
    for (const auto& building : bases.buildings)
        if (!building.enemy) drawables.push_back({building.foot.y,&building,nullptr});
    for (const auto& ally : bases.allies) drawables.push_back({ally.foot.y,&ally,nullptr});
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
            const auto p = placement.foot;
            const SDL_FPoint foot{p.x * camera.zoom + camera.offsetX,
                (p.y - tileModel.getElevationAtWorld(p.x,p.y)) * camera.zoom + camera.offsetY};
            if (!StrategyCampaign::structure(sprite.kind))
                CharacterAnimation::renderGroundShadow(renderer, foot, camera.zoom * 2.0f);
            campArt.draw(renderer,sprite,foot,camera.zoom * 2.0f);
        } else if (drawable.fighter) {
            skeleton.renderEnemy(*drawable.fighter,renderer,tileModel,campArt,camera.zoom,camera.offsetX,camera.offsetY);
        } else {
            player->render(renderer,camera.zoom,camera.offsetX,camera.offsetY);
        }
    }
    skeleton.renderPlayerEffects(renderer,*player,camera.zoom,camera.offsetX,camera.offsetY);
#if GAME_MOBILE
    joystick.updateLayout(static_cast<float>(winW), static_cast<float>(winH));
    joystick.render(renderer);
#endif
    ui.render(fps);
}
