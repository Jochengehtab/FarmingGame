#pragma once

#include "country.h"
#include "game/model/map_model.h"

class Player {
public:
	explicit Player(MapModel &map) : map(map) {
		country = new Country(map, country1Rect, 1, 2500);
	}

	Country *country;

private:
	MapModel &map;
	Rect country1Rect{1, 1, 20, 20};
};
