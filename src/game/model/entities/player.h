#pragma once
#include <SDL3/SDL.h>
#include <vector>
#include <string>
#include "engine/input/keyboard.h"
#include "engine/view/idle_animation.h"

class Player {
public:
	explicit Player(SDL_Renderer* renderer);
	~Player() = default;

	void handleInput(const Keyboard& keyboard, double dt);
	void update(double dt);
	void render(SDL_Renderer* renderer, float zoom, float offsetX, float offsetY) const;
	void handleJoystick(float joyX, float joyY, double dt);

	float getX() const { return x; }
	float getY() const { return y; }

private:
	float x;
	float y;
	const float speed;
	IdleAnimation idleAnim;
};