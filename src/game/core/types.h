#pragma once
#include "consts.h"

struct Rect {
    int x, y, w, h;
};

struct Point {
    int x, y;
};

struct Segment {
    int x0, y0, x1, y1;
};

struct Selection {
    bool active = false;
    int x = 0;
    int y = 0;
    Color selectionColor = {0, 0, 0, 0};
};

struct ClickEvent {
    int screenX, screenY;
    bool isTouch;
};