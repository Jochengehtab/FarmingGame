#pragma once

#include <memory>
#include "scene.h"

class SceneManager;
struct Selection;

std::unique_ptr<Scene> makeWorldScene(SDL_Renderer* renderer, SceneManager& scenes);
std::unique_ptr<Scene> makeTileScene(SDL_Renderer* renderer, SceneManager& scenes, const Selection& selection);
