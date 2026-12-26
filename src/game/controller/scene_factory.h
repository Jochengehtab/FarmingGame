#pragma once

#include <memory>
#include "scene.h"

class SceneManager;

std::unique_ptr<Scene> makeStoryScene(SDL_Renderer* renderer, SceneManager& scenes);
std::unique_ptr<Scene> makeWorldScene(SDL_Renderer* renderer, SceneManager& scenes);
