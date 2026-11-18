#pragma once

#include <array>
#include <span>

namespace StrategySprites {

// Hand-placed accents on the 2x raster. A stroke can paint any combination
// of the four finer pixels inside each cell of the original drawing.
enum Quarter : unsigned { TL=1, TR=2, BL=4, BR=8, Top=3, Left=5, Right=10, Bottom=12, Full=15 };

struct Accent {
    int x, y, length;
    char color;
    unsigned quarters;
};

inline constexpr Accent hallDetails[]{
    {14,1,3,'j',Top},{14,2,5,'u',Bottom},{13,5,1,'E',TL},
    {11,6,4,'j',Top},{9,7,5,'j',TL},{15,7,2,'u',Bottom},
    {7,8,3,'j',Top},{11,8,5,'u',Bottom},{18,8,1,'h',TL},
    {5,9,3,'j',TL},{8,9,4,'u',Bottom},{16,9,5,'u',Bottom},
    {4,10,3,'j',Top},{7,10,5,'u',Bottom},{13,10,2,'m',Top},{18,10,4,'h',TL},
    {3,11,5,'u',Bottom},{8,11,3,'h',TL},{17,11,6,'u',Bottom},{22,11,1,'F',TL},
    {2,12,10,'u',Bottom},{17,12,8,'u',Bottom},{4,13,5,'h',Top},{19,13,3,'F',Top},
    {5,15,7,'m',Top},{16,15,3,'s',Top},{6,16,1,'k',BR},{10,16,2,'k',Bottom},
    {7,17,3,'w',Bottom},{8,17,1,'t',Top},{9,17,1,'g',TR},{19,17,1,'t',TL},
    {5,18,7,'k',Bottom},{16,18,5,'k',Bottom},{5,19,1,'m',Left},{7,19,1,'m',Top},{10,19,1,'m',TR},
    {6,20,1,'k',Right},{9,20,2,'k',Bottom},{17,20,4,'s',Top},{16,21,5,'k',Bottom},
    {6,21,4,'k',Bottom},{12,21,1,'v',Left},{14,21,1,'q',Right},
    {12,22,1,'v',Left},{14,22,1,'g',TR},{17,22,1,'k',Right},{19,22,1,'s',Top},
    {5,23,6,'m',Top},{12,23,3,'q',Bottom},{17,23,5,'s',Top},{5,24,16,'k',Bottom}
};

inline constexpr Accent barracksDetails[]{
    {12,1,2,'j',Top},{12,2,3,'u',Bottom},{9,4,2,'j',Top},
    {7,5,4,'u',Bottom},{12,5,1,'h',TL},{5,6,5,'u',Bottom},{10,6,3,'h',TL},
    {3,7,4,'j',TL},{6,7,5,'u',Bottom},{12,7,4,'u',Bottom},
    {2,8,12,'u',Bottom},{4,10,7,'m',Top},{12,10,2,'s',Top},
    {5,11,2,'d',Left},{5,12,2,'I',TL},{5,13,2,'d',Right},
    {8,11,1,'v',Left},{10,11,1,'q',Right},{8,12,1,'g',TR},{8,13,2,'q',Bottom},
    {12,12,2,'u',Bottom},{14,12,1,'g',TL},
    {4,14,3,'k',Bottom},{12,14,3,'k',Bottom},{7,15,1,'v',Left},
    {9,15,1,'q',Right},{9,16,1,'g',TL},{7,17,4,'q',Bottom},
    {4,17,3,'m',Top},{12,17,3,'s',Top}
};

inline constexpr Accent mineDetails[]{
    {9,1,3,'m',Top},{7,2,3,'m',TL},{12,2,1,'j',BR},
    {6,3,4,'k',Bottom},{11,3,3,'m',TL},{4,4,1,'m',Top},{7,4,3,'k',Bottom},
    {12,4,4,'k',Bottom},{4,5,3,'k',Bottom},{12,5,1,'t',Full},{14,5,2,'s',Top},
    {6,6,4,'v',Top},{11,6,1,'t',TR},{14,6,3,'k',Bottom},{5,7,4,'q',Bottom},
    {4,8,1,'v',Top},{11,8,2,'g',Top},{15,8,3,'k',Bottom},{4,9,1,'v',Left},
    {5,10,1,'q',Right},{14,10,3,'s',Top},{3,11,2,'k',Bottom},{13,11,1,'v',Left},
    {4,12,1,'g',TR},{9,12,2,'q',Bottom},{14,12,4,'k',Bottom},
    {7,13,4,'v',Top},{9,14,2,'g',TR},{7,15,3,'d',Bottom},{11,15,1,'I',TL}
};

inline constexpr Accent towerDetails[]{
    {10,1,2,'j',Top},{10,2,3,'u',Bottom},{3,5,2,'m',Top},{7,5,2,'m',Top},{13,5,1,'m',Top},
    {3,7,5,'k',Bottom},{9,7,5,'d',Bottom},{2,8,6,'m',Top},{9,8,5,'s',Top},
    {3,9,10,'k',Bottom},{5,10,1,'k',Right},{9,10,3,'s',Top},
    {4,11,2,'k',Bottom},{7,11,1,'m',TR},{8,11,4,'k',Bottom},{7,12,1,'t',Top},
    {5,13,1,'m',Left},{8,13,3,'s',Top},{4,14,4,'k',Bottom},{8,14,4,'k',Bottom},
    {5,15,1,'k',Right},{10,15,2,'s',Top},{5,16,2,'m',TL},{8,16,4,'k',Bottom},
    {4,17,2,'k',Bottom},{7,17,1,'m',TR},{7,18,1,'v',Left},{7,19,1,'q',Right},
    {8,19,4,'k',Bottom},{7,20,1,'g',TL},{3,21,4,'m',Top},{9,21,4,'s',Top}
};

inline constexpr Accent depotDetails[]{
    {6,1,2,'v',Top},{4,2,3,'v',TL},{6,2,3,'q',Bottom},
    {2,3,3,'v',Top},{5,3,5,'q',Bottom},{8,3,2,'v',TL},
    {1,4,12,'q',Bottom},{3,4,1,'v',Left},{6,4,1,'v',Left},{10,4,1,'v',Left},
    {2,6,1,'v',Left},{6,6,1,'v',Top},{7,7,1,'t',TL},{10,6,1,'v',Left},
    {2,8,1,'q',Right},{6,9,1,'v',Top},{10,9,3,'v',Top},
    {5,10,3,'q',Bottom},{6,10,1,'g',TL},{12,10,1,'q',Right},
    {5,11,1,'v',Left},{11,11,1,'g',TL},{14,11,3,'v',Top},
    {10,12,2,'q',Bottom},{14,12,3,'q',Bottom},{15,12,1,'g',TL}
};

inline constexpr Accent workerDetails[]{
    {6,1,3,'t',Top},{5,2,5,'v',Top},{5,4,1,'m',TL},{7,5,1,'q',BR},
    {14,2,1,'m',Top},{15,2,1,'d',Bottom},{13,4,1,'v',Left},{11,6,1,'v',Left},
    {5,7,3,'u',Bottom},{3,8,3,'j',Top},{4,9,1,'t',TL},{5,9,1,'u',BR},
    {9,9,1,'v',Top},{4,11,4,'q',Bottom},{4,12,1,'v',TL},{7,12,1,'v',TL}
};

inline constexpr Accent bladeDetails[]{
    {5,1,2,'j',Top},{5,2,3,'u',Bottom},{6,2,1,'j',TL},{7,3,1,'m',TL},
    {4,4,4,'u',Bottom},{15,2,1,'m',TL},{14,3,1,'d',BR},{13,4,1,'d',BR},
    {12,5,1,'j',BL},{11,6,1,'I',Top},{4,6,3,'j',Top},{3,7,1,'m',TL},
    {6,7,1,'g',TR},{4,8,2,'u',Bottom},{5,9,1,'t',Top},
    {4,10,3,'u',Bottom},{3,11,1,'j',TL},{6,11,1,'j',TL}
};

inline constexpr Accent shieldDetails[]{
    {5,1,4,'m',Top},{5,2,5,'d',Bottom},{4,3,1,'I',TL},{8,3,1,'j',Top},
    {5,4,4,'d',Bottom},{8,5,1,'I',BR},{4,6,3,'j',Top},{4,7,3,'u',Bottom},
    {10,7,3,'t',Top},{8,8,1,'d',Left},{13,8,1,'I',Right},{11,8,1,'j',TL},
    {10,9,1,'j',TR},{12,9,1,'u',BR},{9,10,3,'t',Top},{11,11,1,'d',Bottom},
    {3,12,2,'I',Top},{8,12,2,'d',Bottom}
};

inline constexpr Accent sparkDetails[]{
    {7,0,1,'t',BL},{6,1,2,'m',Top},{5,3,2,'j',Top},{5,4,1,'c',BR},
    {12,3,1,'j',Full},{11,3,1,'m',TR},{12,4,1,'t',BR},{12,5,1,'g',Top},
    {6,5,1,'m',TL},{4,7,1,'c',TL},{6,7,1,'j',Top},
    {5,8,1,'u',Right},{3,9,1,'c',BL},{6,9,1,'m',TL},{8,9,1,'t',TL},
    {5,10,1,'t',Top},{12,10,1,'v',Left},{4,11,1,'c',Left},{6,12,2,'u',Bottom}
};

inline constexpr Accent guardDetails[]{
    {5,0,1,'m',TL},{14,0,1,'m',TR},{5,1,1,'n',Bottom},{14,1,1,'n',Bottom},
    {6,4,7,'d',Bottom},{8,4,2,'m',Top},{9,5,1,'c',Left},{10,5,1,'t',TL},
    {8,6,1,'n',BR},{9,6,1,'n',TR},{11,6,1,'m',Top},{6,7,1,'m',Top},
    {8,8,1,'j',Left},{11,8,1,'n',BR},{7,9,1,'n',Right},{9,9,2,'n',Bottom},
    {7,10,1,'m',Top},{9,10,1,'m',Top},{10,10,1,'n',BR},
    {20,6,1,'m',TL},{19,7,1,'d',BR},{18,8,1,'m',Left},{18,9,1,'d',Right},
    {17,10,1,'d',Right},{17,11,1,'m',Left},{15,12,1,'m',TL},{15,13,1,'t',Top},
    {5,11,3,'v',Top},{3,12,1,'t',TL},{11,12,1,'v',Top},{12,12,1,'t',BR},
    {2,13,1,'t',TL},{4,13,1,'q',Bottom},{7,13,1,'j',TL},{11,13,1,'t',TR},
    {7,14,2,'u',Bottom},{5,15,1,'n',Bottom},{7,15,1,'m',TL},{9,15,1,'n',Right},
    {5,16,1,'m',TL},{9,16,1,'n',Bottom},{7,17,1,'t',Top},
    {5,19,1,'I',TL},{11,19,1,'d',BR},{5,20,1,'n',Bottom},{13,20,1,'m',TR}
};

inline constexpr Accent archerDetails[]{
    {8,1,3,'j',TL},{7,2,4,'u',Bottom},{6,3,3,'j',TL},{10,3,2,'u',Right},
    {9,4,1,'m',Top},{10,4,1,'n',BR},{9,5,1,'t',Top},
    {8,6,1,'m',TL},{10,6,1,'n',BR},{8,7,1,'m',Top},
    {5,9,2,'j',Top},{4,10,3,'u',Bottom},{4,11,1,'j',TL},{6,11,1,'g',TR},
    {9,11,1,'n',BR},{13,11,1,'I',Top},{15,11,2,'t',Top},{20,11,1,'m',TR},
    {17,4,1,'v',Top},{16,5,1,'v',Left},{17,8,1,'v',Left},{16,12,1,'v',Left},
    {16,14,1,'v',TL},{17,15,1,'q',Bottom},{5,13,1,'m',Top},{8,13,1,'n',Bottom},
    {7,15,1,'t',TL},{6,16,2,'u',Bottom},{4,18,1,'m',Top},{9,18,1,'n',BR}
};

inline constexpr Accent boneWorkerDetails[]{
    {7,1,3,'t',Top},{6,2,2,'v',Top},{8,2,2,'t',Bottom},{8,2,1,'m',TR},
    {6,4,2,'m',Top},{9,4,1,'n',BR},{6,5,1,'m',TL},{8,6,1,'n',BR},
    {7,7,1,'m',Top},{6,8,3,'u',Bottom},{6,9,2,'v',Top},{7,10,1,'t',Top},
    {9,10,1,'m',Top},{5,11,1,'u',Bottom},{7,12,1,'n',Bottom},
    {18,3,1,'m',Top},{18,4,1,'d',Bottom},{16,6,1,'v',Left},{14,8,1,'v',Left},
    {12,10,1,'v',Left},{5,14,1,'m',Top},{9,15,1,'n',BR}
};

inline constexpr std::array<std::span<const Accent>, 11> accents{{
    hallDetails, barracksDetails, mineDetails, towerDetails, depotDetails, workerDetails,
    bladeDetails, shieldDetails, sparkDetails, guardDetails, archerDetails
}};

} // namespace StrategySprites
