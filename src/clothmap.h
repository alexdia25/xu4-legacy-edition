/*
 * XU4 - Procedural Ultima IV cloth map renderer
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Generates a stylized cloth map of Britannia directly from the 256x256
 * world terrain grid, independent of the active graphics module.
 */

#ifndef CLOTHMAP_H
#define CLOTHMAP_H

#include <stdint.h>
#include "image32.h"

enum ClothTerrain {
    CT_SEA = 0,
    CT_WATER,
    CT_SHALLOWS,
    CT_SWAMP,
    CT_GRASS,
    CT_BRUSH,
    CT_FOREST,
    CT_HILLS,
    CT_MOUNTAINS,
    CT_BRIDGE,
    CT_CITY,
    CT_CASTLE,
    CT_TOWN,
    CT_LCB,
    CT_SECRET
};

struct ClothMoongate {
    uint8_t phase;  // 0..7
    uint8_t x, y;
};

/*
 * Fill img (2048x2048 or any square power-of-two multiple of 256) with a
 * cloth-map rendering of the 256x256 world terrain grid.  Unmapped secrets
 * (Isle of the Avatar, Magincia, Buccaneer's Den, Cove, Vesper, shrines and
 * dungeons) are omitted; the seven cloth-map moongates (phases 0..6),
 * miniature castles, towns, bridges, title cartouche and compass rose are
 * drawn directly into the cloth texture.
 */
void clothMapRender(Image32* img, const uint8_t terrain[256 * 256],
                    const ClothMoongate* gates, int gateCount);

#endif
