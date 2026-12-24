// Pure dungeon line-of-sight rules for 8x8 wrapping dungeon levels.
// Shared by DungeonView (first-person culling and auto-map) and unit tests.
#pragma once

#include <cstdint>
#include "direction.h"

namespace dungeonsight {

// Matches DungeonToken values in dungeon.h without pulling in Map/Combat headers.
enum Token : uint8_t {
    Corridor   = 0x00,
    LadderUp   = 0x10,
    LadderDown = 0x20,
    LadderBoth = 0x30,
    Chest      = 0x40,
    CeilHole   = 0x50,
    FloorHole  = 0x60,
    MagicOrb   = 0x70,
    Trap       = 0x80,
    Fountain   = 0x90,
    Field      = 0xA0,
    Altar      = 0xB0,
    Door       = 0xC0,
    Room       = 0xD0,
    SecretDoor = 0xE0,
    Wall       = 0xF0
};

// Wall and doorway surfaces drawn along the sides of an open corridor in 3-D view.
inline bool isSideSurface(uint8_t tok) {
    return tok == Wall || tok == SecretDoor || tok == Door || tok == Room;
}

// Obstructions that fill the corridor view and stop forward line of sight.
inline bool blocksForwardSight(uint8_t tok) {
    return isSideSurface(tok) || tok == Field;
}

// Step forward/sideways from (x, y) on an 8x8 wrapping dungeon level.
inline void stepCell(int x, int y, Direction dir, int fwd, int side,
                     int& outX, int& outY) {
    switch (dir) {
    case DIR_WEST:  x -= fwd; y -= side; break;
    case DIR_NORTH: x += side; y -= fwd; break;
    case DIR_EAST:  x += fwd; y += side; break;
    case DIR_SOUTH: x -= side; y += fwd; break;
    default: break;
    }
    outX = x & 7;
    outY = y & 7;
}

struct SightResult {
    // Bit x of row y: cells whose remembered terrain is visible from this vantage.
    uint8_t seenMap[8]{};
    // Bit x of row y: center-line cells in direct sight (where live creatures show).
    uint8_t seenNow[8]{};

    bool hasMap(int x, int y) const { return (seenMap[y & 7] & (1u << (x & 7))) != 0; }
    bool hasNow(int x, int y) const { return (seenNow[y & 7] & (1u << (x & 7))) != 0; }
};

// Compute cells visible from (px, py) facing dir with torch light.
// tokenAt(x, y) returns the DungeonToken (high nibble 0x00..0xF0) at (x, y).
template <typename TokenFn>
SightResult computeSight(int px, int py, Direction dir, bool lit, TokenFn tokenAt) {
    SightResult out;
    if (!lit)
        return out;

    auto markMap = [&](int x, int y) { out.seenMap[y & 7] |= uint8_t(1u << (x & 7)); };
    auto markNow = [&](int x, int y) { out.seenNow[y & 7] |= uint8_t(1u << (x & 7)); };

    // First-person dungeon views draw walls and corridors out to distance 3.
    for (int fwd = 0; fwd <= 3; ++fwd) {
        int cx, cy;
        stepCell(px, py, dir, fwd, 0, cx, cy);
        uint8_t center = tokenAt(cx, cy);
        markMap(cx, cy);
        markNow(cx, cy);

        if (fwd == 0) {
            // Standing inside a doorway shows straight ahead through the frame,
            // never sideways through the door jambs.
            if (center == Door)
                continue;
            // Standing inside a secret door, wall, room, or field fills the view.
            if (blocksForwardSight(center))
                break;
        } else if (blocksForwardSight(center)) {
            // A wall, door, secret door, room, or field ahead fills the corridor
            // width and hides both its side neighbors and everything beyond it.
            break;
        }

        // In an open corridor cell, the 3-D view draws wall and doorway surfaces
        // lining the left and right, not interior contents of open side passages.
        for (int side = -1; side <= 1; side += 2) {
            int sx, sy;
            stepCell(px, py, dir, fwd, side, sx, sy);
            if (isSideSurface(tokenAt(sx, sy)))
                markMap(sx, sy);
        }
    }

    return out;
}

} // namespace dungeonsight
