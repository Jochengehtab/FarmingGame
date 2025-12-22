#pragma once

#include "map.h"
#include "country.h"
#include "helper.h"
#include "player.h"

struct Selection {
	bool active = false;
	int x = 0;
	int y = 0;
};

class World
{
public:
	explicit World(SDL_Renderer* renderer) : renderer(renderer), map(renderer) {
		player = new Player(map);
	}

	void render(const float zoom, const float offX, const float offY) const {
		const SDL_FRect vr = { offX, offY, MAP_WIDTH * zoom, MAP_HEIGHT * zoom };
		SDL_RenderTexture(renderer, map.getTexture(), nullptr, &vr);
		renderBorders(zoom, offX, offY);

		if (selection.active) {
			const SDL_FRect sr{
				offX + selection.x * zoom,
				offY + selection.y * zoom,
				pixelSize * zoom,
				pixelSize * zoom
			};

			DrawBorderRect(renderer, sr);
		}
	}

	void attack(int worldX, int worldY) {
		const uint8_t owner = map.getOwner(worldX, worldY);
	}

	void checkForSpawnPoint() const {
		if (!map.isSolid(selection.x, selection.y)) {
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

private:
	SDL_Renderer* renderer;
	Map map;
	Selection selection;
	Player* player;

	void renderBorders(const float zoom, const float offX, const float offY) const {
		RenderCountryBorderOverlay(player->country, renderer, zoom, offX, offY);
	}
};
