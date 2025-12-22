#pragma once

#include "country.h"
#include "map.h"

class Player {

public:
	explicit Player(Map& map) : map(map) {
		country = new Country(map, country1Rect, 1, 2500);
	}

	Country* country;

private:
	Map& map;
	SDL_Rect country1Rect{ 1, 1, 20, 20 };
};