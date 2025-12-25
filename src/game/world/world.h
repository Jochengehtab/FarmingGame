#pragma once

#include "src/game/world/country.h"
#include "game/model/map_model.h"
#include "game/entities/player.h"
#include "engine/utils/helper.h"
#include "src/game/view/map_renderer.h"

struct Selection {
	bool active = false;
	int x = 0;
	int y = 0;
};

class World {
public:
	explicit World(SDL_Renderer *renderer)
		: renderer(renderer),
		  // 1. Initialize the View with the Renderer AND the Model
		  mapView(renderer, mapModel) {

		// 2. Player needs the Model (Logic), NOT the Renderer
		player = new Player(mapModel);
	}

	void render(const float zoom, const float offX, const float offY) const {
		mapView.render(zoom, offX, offY);

		// 2. Render Country Borders
		renderBorders(zoom, offX, offY);

		// 3. Render Selection (Updated logic)
		renderSelection(zoom, offX, offY);
	}

	void attack(int worldX, int worldY) {
		const uint16_t owner = mapModel.getOwner(worldX, worldY);
	}

	void checkForSpawnPoint() const {
		if (!mapModel.isSolid(selection.x, selection.y)) {
			return;
		}
		player->country->removeOldClaim();
		player->country->claim(selection.x, selection.y, 20, 20);
	}

	void setSelection(const int wx, const int wy) {
		selection.active = true;
		selection.x = wx;
		selection.y = wy;
	}

	void handleClick(const int screenX, const int screenY, const float zoom, const float offX, const float offY) {
		// Convert Screen Coordinates to World Coordinates
		const int worldX = static_cast<int>((static_cast<float>(screenX) - offX) / zoom);
		const int worldY = static_cast<int>((static_cast<float>(screenY) - offY) / zoom);

		if (inBounds(worldX, worldY)) {
			// Snap to grid
			const int sx = worldX / pixelSize * pixelSize;
			const int sy = worldY / pixelSize * pixelSize;

			// Execute Game Logic
			setSelection(sx, sy);
			checkForSpawnPoint();
			attack(worldX, worldY);
		}
	}

private:
	SDL_Renderer *renderer;
	MapModel mapModel;
	MapRenderer mapView;
	Selection selection;
	Player *player;

	void renderBorders(const float zoom, const float offX, const float offY) const {
		RenderCountryBorderOverlay(player->country, renderer, zoom, offX, offY);
	}

	void renderSelection(const float zoom, const float offX, const float offY) const {
		if (!selection.active) return;

		// Calculate the screen position of the selection
		const SDL_FRect sr = {
			offX + selection.x * zoom,
			offY + selection.y * zoom,
			pixelSize * zoom,
			pixelSize * zoom
		};

		// Determine thickness.
		// 'zoom' equals 1 pixel in map-coordinates.
		// We use std::max to ensure it never vanishes if zoomed extremely far out.
		const float thickness = std::max(1.0f, zoom);

		// Set Color (e.g., Bright White or Yellow for visibility)
		SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

		// Define 4 rectangles to create a "thick" border inside the selection area
		SDL_FRect borders[4];

		// Top
		borders[0] = {sr.x, sr.y, sr.w, thickness};
		// Bottom
		borders[1] = {sr.x, sr.y + sr.h - thickness, sr.w, thickness};
		// Left
		borders[2] = {sr.x, sr.y, thickness, sr.h};
		// Right
		borders[3] = {sr.x + sr.w - thickness, sr.y, thickness, sr.h};

		// Draw all 4 sides at once
		SDL_RenderFillRects(renderer, borders, 4);
	}
};
