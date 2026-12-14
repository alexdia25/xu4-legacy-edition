/*
 * XU4 - World map viewer
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Draws all of world.map with the tiles of the current module, marks the
 * moongates with the moon phase characters of the module font, and places
 * the names written on the cloth map that came with Ultima IV, in runes or
 * in English.
 *
 * In play only the parts of Britannia the party has explored are shown;
 * the books show the whole cloth map without the party & moongates.
 */

#include <math.h>
#include <cstring>

#include "worldmap.h"
#include "clothmap.h"
#include "context.h"
#include "dungeon.h"
#include "config.h"
#include "event.h"
#include "gamepad.h"
#include "image.h"
#include "legacy.h"
#include "gpu.h"
#include "imagemgr.h"
#include "location.h"
#include "map.h"
#include "mapmgr.h"
#include "party.h"
#include "screen.h"
#include "settings.h"
#include "sound.h"
#include "textview.h"
#include "tileset.h"
#include "u4.h"
#include "xu4.h"

#define ATTR_COUNT  7
#define QUAD_ATTR   (6 * ATTR_COUNT)
#define MAP_DIM     256         // World map size in tiles.
#define FONT_RUNES  3           // Index in ScreenState::fontTable.
#define FONT_LATIN  1
#define LABEL_EM    7.0f        // Label font size in tiles of the whole map.
#define MOON_TILES  4.0f        // Size of the moongate signs in tiles of the
                                // whole map.
#define PARTY_TILES 6.0f        // Size of the party sign likewise.

enum MapRegions {
    REGION_FRAME,
    REGION_LABELS,
    REGION_MARKER,
    REGION_COUNT
};

static const int regionQuads[REGION_COUNT] = { 300, 2400, 16 };

// Rune font codes for the combined runes (see tools/rune-glyphs.py).
#define TH  "\x7f"
#define EE  "\x80"
#define EA  "\x82"

struct MapLabel {
    const char* runes;      // As spelled on the cloth map.
    const char* english;
    uint8_t x, y;           // Center in map tiles.
};

// Names and places of the cloth map (lines split as there).
static const MapLabel labels[] = {
    { TH "E D" EE "P FOREST", "The Deep Forest",     56,  36 },
    { "LOST RIVER",           "Lost River",          20,  71 },
    { TH "E\nHIGH\nSTEPES",   "The\nHigh\nSteppes", 109,  45 },
    { "LOST\nHOPE\nBAY",      "Lost\nHope\nBay",    144,  33 },
    { "LOCK LAKE",            "Lock Lake",          127,  78 },
    { "BLOODY\nPLAINS",       "Bloody\nPlains",     174,  59 },
    { "DAGGER\nISLE",         "Dagger\nIsle",       243,  52 },
    { "VERITY\nISLE",         "Verity\nIsle",       244, 103 },
    { "SERPENTS SPINE",       "Serpent's Spine",     79,  71 },
    { "BRITANNIA\nBAY",       "Britannia\nBay",      92, 122 },
    { "SPIRITWOOD",           "Spiritwood",          53, 134 },
    { "FENS\nOF " TH "E\nD" EA "D", "Fens\nof the\nDead", 113, 158 },
    { "VALORIAN\nISLE",       "Valorian\nIsle",      56, 219 },
    { "CAPE OF HEROES",       "Cape of Heroes",     111, 219 },
    { TH "E ISLE\nOF D" EE "DS", "The Isle\nof Deeds", 176, 245 },
    { TH "E LANDS\nOF\nBRITANNIA", "The Lands\nof\nBritannia", 167, 172 },
};

#define LABEL_COUNT (sizeof(labels) / sizeof(labels[0]))

static inline bool insideArea(const GuiArea* area, int x, int y)
{
    return (x >= area->x && x < area->x2 &&
            y >= area->y && y < area->y2);
}

static void setArea(GuiArea* area, float x, float y, float x2, float y2,
                    int wid)
{
    area->x  = (uint16_t) x;
    area->y  = (uint16_t) y;
    area->x2 = (uint16_t) x2;
    area->y2 = (uint16_t) y2;
    area->wid = wid;
}

/*
 * Return the location on the world map (the outermost location).
 */
static const Location* worldLocation()
{
    if (! c || ! c->location)
        return NULL;
    const Location* loc = c->location;
    while (loc->prev)
        loc = loc->prev;
    return loc->map->isWorldMap() ? loc : NULL;
}

/*
 * Return the town, castle, shrine or dungeon the party is in (the innermost
 * location which is not a fight), or NULL if it is out in Britannia.
 */
static const Location* hereLocation()
{
    if (! c || ! c->location)
        return NULL;
    const Location* loc = c->location;
    while (loc->prev && loc->map->type == Map::COMBAT)
        loc = loc->prev;
    switch (loc->map->type) {
        case Map::CITY:
        case Map::SHRINE:
        case Map::DUNGEON:
            return loc;
    }
    return NULL;
}

// The town by each moongate, in the order of the moon phases which open it.
static const char* gateTown[8][2] = {
    { "TO MOONGLOW",   "to Moonglow" },
    { "TO BRITAIN",    "to Britain" },
    { "TO JHELOM",  "to Jhelom" },
    { "TO YEW",        "to Yew" },
    { "TO MINOC",      "to Minoc" },
    { "TO TRINSIC",    "to Trinsic" },
    { "TO SKARA BRAE", "to Skara Brae" },
    { "TO MAGINCIA",   "to Magincia" }
};

/*
 * Make a texture of a character of the font.
 */
static uint32_t glyphTexture(const Image* charset, int chr)
{
    Image32 img;
    int cw = charset->width();
    uint32_t tex = 0;
    if (image32_allocPixels(&img, cw, CHAR_HEIGHT)) {
        memcpy(img.pixels, charset->pixelData() + chr * CHAR_HEIGHT * cw,
               cw * CHAR_HEIGHT * sizeof(uint32_t));
        tex = gpu_makeTexture(&img);
        image32_freePixels(&img);
    }
    return tex;
}

/*
 * Emit a rectangle outline (x, y, w, h) with lines of width t.
 */
static float* emitOutline(float* attr, const float* box, float t,
                          float colorIndex)
{
    float r[4];
    r[0] = box[0];          r[1] = box[1];
    r[2] = box[2];          r[3] = t;
    attr = gui_emitQuadCi(attr, r, colorIndex);
    r[1] = box[1] + box[3] - t;
    attr = gui_emitQuadCi(attr, r, colorIndex);
    r[1] = box[1] + t;      r[2] = t;
    r[3] = box[3] - 2.0f * t;
    attr = gui_emitQuadCi(attr, r, colorIndex);
    r[0] = box[0] + box[2] - t;
    return gui_emitQuadCi(attr, r, colorIndex);
}

/*
 * Halve the size of an image by averaging each 2x2 block of pixels.
 * Black pixels are left out of the average so that dithered tiles keep
 * their brightness when the map is zoomed out; a block is only black if
 * all its pixels are.
 */
static void halveImage(Image32* img)
{
    int w = (img->w > 1) ? img->w / 2 : 1;
    int h = (img->h > 1) ? img->h / 2 : 1;
    int sx = (img->w > 1) ? 4 : 0;
    int sy = (img->h > 1) ? img->w * 4 : 0;
    const uint8_t* src = (const uint8_t*) img->pixels;
    uint8_t* dst = (uint8_t*) img->pixels;
    int pitch = img->w * 4;

    for (int y = 0; y < h; ++y) {
        const uint8_t* s0 = src + (y * 2) * pitch;
        for (int x = 0; x < w; ++x, s0 += sx * 2) {
            const uint8_t* block[4] = { s0, s0 + sx, s0 + sy, s0 + sy + sx };
            int r = 0, g = 0, b = 0, n = 0;
            for (int i = 0; i < 4; ++i) {
                const uint8_t* c = block[i];
                if (c[3] < 128 || c[0] + c[1] + c[2] < 24)
                    continue;
                r += c[0];
                g += c[1];
                b += c[2];
                ++n;
            }
            if (n) {
                dst[0] = (r + n / 2) / n;
                dst[1] = (g + n / 2) / n;
                dst[2] = (b + n / 2) / n;
            } else
                dst[0] = dst[1] = dst[2] = 0;
            dst[3] = 255;
            dst += 4;
        }
    }
    img->w = w;
    img->h = h;
}

/*
 * Halve an image with standard 2x2 box averaging (preserving dark ink &
 * coastlines for the cloth map).
 */
static void halveImageAverage(Image32* img)
{
    int w = (img->w > 1) ? img->w / 2 : 1;
    int h = (img->h > 1) ? img->h / 2 : 1;
    int sx = (img->w > 1) ? 4 : 0;
    int sy = (img->h > 1) ? img->w * 4 : 0;
    const uint8_t* src = (const uint8_t*) img->pixels;
    uint8_t* dst = (uint8_t*) img->pixels;
    int pitch = img->w * 4;

    for (int y = 0; y < h; ++y) {
        const uint8_t* s0 = src + (y * 2) * pitch;
        for (int x = 0; x < w; ++x, s0 += sx * 2) {
            const uint8_t* p0 = s0;
            const uint8_t* p1 = s0 + sx;
            const uint8_t* p2 = s0 + sy;
            const uint8_t* p3 = s0 + sy + sx;
            dst[0] = (p0[0] + p1[0] + p2[0] + p3[0] + 2) >> 2;
            dst[1] = (p0[1] + p1[1] + p2[1] + p3[1] + 2) >> 2;
            dst[2] = (p0[2] + p1[2] + p2[2] + p3[2] + 2) >> 2;
            dst[3] = 255;
            dst += 4;
        }
    }
    img->w = w;
    img->h = h;
}

/*
 * Make a texture with mipmaps from an image.  The mipmaps are made here
 * rather than by the GPU to use halveImage.  The image is shrunk to 1x1.
 */
static uint32_t makeMipTexture(Image32* img)
{
    int levels = 1;
    for (int dim = (img->w > img->h) ? img->w : img->h; dim > 1; dim /= 2)
        ++levels;
    uint32_t tex = gpu_makeTextureMip(img, levels);
    for (int i = 1; i < levels; ++i) {
        halveImage(img);
        gpu_textureLevel(tex, i, img);
    }
    return tex;
}

static uint32_t makeClothMipTexture(Image32* img)
{
    int levels = 1;
    for (int dim = (img->w > img->h) ? img->w : img->h; dim > 1; dim /= 2)
        ++levels;
    uint32_t tex = gpu_makeTextureMip(img, levels, true);
    for (int i = 1; i < levels; ++i) {
        halveImageAverage(img);
        gpu_textureLevel(tex, i, img);
    }
    return tex;
}

static uint8_t classifyClothTile(const Tile* tile)
{
    if (! tile)
        return CT_SEA;
    const char* name = tile->nameStr();
    if (! name)
        return CT_SECRET;
    if (strcmp(name, "sea") == 0)          return CT_SEA;
    if (strcmp(name, "water") == 0)        return CT_WATER;
    if (strcmp(name, "shallows") == 0)     return CT_SHALLOWS;
    if (strcmp(name, "swamp") == 0)        return CT_SWAMP;
    if (strcmp(name, "grass") == 0)        return CT_GRASS;
    if (strcmp(name, "brush") == 0)        return CT_BRUSH;
    if (strcmp(name, "forest") == 0)       return CT_FOREST;
    if (strcmp(name, "hills") == 0)        return CT_HILLS;
    if (strcmp(name, "mountains") == 0)    return CT_MOUNTAINS;
    if (strcmp(name, "bridge") == 0 ||
        strcmp(name, "bridge_n") == 0 ||
        strcmp(name, "bridge_s") == 0)     return CT_BRIDGE;
    if (strcmp(name, "city") == 0)         return CT_CITY;
    if (strcmp(name, "castle") == 0)       return CT_CASTLE;
    if (strcmp(name, "town") == 0)         return CT_TOWN;
    if (strcmp(name, "lcb_west") == 0 ||
        strcmp(name, "lcb_entrance") == 0 ||
        strcmp(name, "lcb_east") == 0)     return CT_LCB;
    return CT_SECRET;
}

WorldMapView::WorldMapView()
{
    int rsize[REGION_COUNT];
    for (int i = 0; i < REGION_COUNT; ++i)
        rsize[i] = regionQuads[i] * QUAD_ATTR;
    work = gpu_allocWorkBuffer(rsize, REGION_COUNT);
    mapTex = partyTex = 0;
    focusX = focusY = -1;
    memset(moonTex, 0, sizeof(moonTex));
    buttonDown = WID_NONE;
    mouseX = mouseY = 0;
    english = false;
    cloth = false;
    wholeMap = false;
    padHelp = false;
    zoomLevel = zoomMax = 0;
    fitScale = scale = 1.0f;
    centerX = centerY = targetX = targetY = MAP_DIM * 0.5f;
    labelScale = 0.0f;
    here = NULL;
    showHere = false;
    mapW = mapH = MAP_DIM;
}

WorldMapView::~WorldMapView()
{
    freeTextures();
    gpu_freeWorkBuffer(work);
}

bool WorldMapView::explored(int x, int y) const
{
    return wholeMap || legacyWorldSeen(x, y);
}

/*
 * Draw the world map & the party tile into textures.
 */
bool WorldMapView::buildTextures()
{
    Map* world = xu4.config->map(MAP_WORLD);
    if (! world || ! world->tileset)
        return false;
    const Tileset* ts = world->tileset;
    int tw = ts->tileW;
    int th = ts->tileH;
    if (tw < 1 || th < 1)
        return false;

    mapW = mapH = MAP_DIM;
    if (showHere)
        return buildHereTexture(ts);

    // The Books map is the cloth map unless Tiles is chosen.
    cloth = wholeMap && ! xu4.settings->legacy.tileMap;
    if (cloth) {
        uint8_t terrain[MAP_DIM * MAP_DIM];
        for (int y = 0; y < MAP_DIM; ++y) {
            for (int x = 0; x < MAP_DIM; ++x) {
                const Tile* tile = ts->get(world->getTileFromData(Coords(x, y)));
                terrain[y * MAP_DIM + x] = classifyClothTile(tile);
            }
        }
        ClothMoongate gates[8];
        int gateCount = 0;
        for (int phase = 0; phase < 8; ++phase) {
            const Coords* gate = xu4.config->moongateCoords(phase);
            if (gate) {
                gates[gateCount].phase = (uint8_t) phase;
                gates[gateCount].x = (uint8_t) gate->x;
                gates[gateCount].y = (uint8_t) gate->y;
                ++gateCount;
            }
        }
        int dim = 2048;
        int maxDim = gpu_maxTextureSize();
        while (maxDim > 0 && dim > maxDim && dim > MAP_DIM)
            dim /= 2;
        Image32 img;
        if (! image32_allocPixels(&img, dim, dim))
            return false;
        clothMapRender(&img, terrain, gates, gateCount);
        mapTex = makeClothMipTexture(&img);
        image32_freePixels(&img);
        partyX = partyY = -1;
        return true;
    }

    Image32 img;
    if (! image32_allocPixels(&img, MAP_DIM * tw, MAP_DIM * th))
        return false;

    RGBA black;
    rgba_set(black, 0, 0, 0, 255);
    image32_fill(&img, &black);

    for (int y = 0; y < MAP_DIM; ++y) {
        for (int x = 0; x < MAP_DIM; ++x) {
            if (! explored(x, y))
                continue;
            const Tile* tile = ts->get(world->getTileFromData(Coords(x, y)));
            const Image* timg = tile ? tile->getImage() : NULL;
            if (timg)
                image32_blitRect(&img, x * tw, y * th, timg, 0, 0, tw, th, 0);
        }
    }

    int maxDim = gpu_maxTextureSize();
    while (maxDim > 0 && (img.w > maxDim || img.h > maxDim))
        halveImage(&img);

    mapTex = makeMipTexture(&img);
    image32_freePixels(&img);

    // The moongates are marked by the moon phase which opens each one, as
    // shown in the status bar.
    ImageInfo* cinfo = xu4.imageMgr->get(BKGD_CHARSET);
    if (cinfo && cinfo->image) {
        for (int phase = 0; phase < 8; ++phase) {
            int chr = phase ? MOON_CHAR + phase - 1 : MOON_CHAR + 7;
            moonTex[phase] = glyphTexture(cinfo->image, chr);
        }
    }

    // The party (on foot, horse, ship or balloon) or the avatar if the
    // party is in a town or dungeon.
    partyX = partyY = -1;
    const Location* loc = wholeMap ? NULL : worldLocation();
    if (loc) {
        partyX = loc->coords.x;
        partyY = loc->coords.y;

        const Tile* tile;
        if (loc == c->location)
            tile = ts->get(c->party->getTransport().id);
        else
            tile = ts->getByName(Tile::sym.avatar);
        const Image* timg = tile ? tile->getImage() : NULL;
        if (timg && image32_allocPixels(&img, tw, th)) {
            image32_blitRect(&img, 0, 0, timg, 0, 0, tw, th, 0);
            partyTex = makeMipTexture(&img);
            image32_freePixels(&img);
        }
    }
    return true;
}

/*
 * Draw the town or dungeon level the party is in, with the avatar on it.
 * Dungeons show only the cells seen, with hidden things as they look.
 */
bool WorldMapView::buildHereTexture(const Tileset* ts)
{
    const Map* map = here->map;
    const bool dungeon = (map->type == Map::DUNGEON);
    const Dungeon* dng = dungeon ? static_cast<const Dungeon*>(map) : NULL;
    const int z = dungeon ? here->coords.z : 0;
    int tw = ts->tileW;
    int th = ts->tileH;
    mapW = map->width;
    mapH = map->height;

    TileId wall = 0, corridor = 0, secret = 0;
    if (dungeon) {
        const Tile* t;
        if ((t = ts->getByName(Tile::sym.dungeonTiles[15])))
            wall = t->getId();
        if ((t = ts->getByName(Tile::sym.dungeonTiles[14])))
            secret = t->getId();
        if ((t = ts->getByName(Tile::sym.dungeonFloor)))
            corridor = t->getId();
    }

    Image32 img;
    if (! image32_allocPixels(&img, mapW * tw, mapH * th))
        return false;
    RGBA black;
    rgba_set(black, 0, 0, 0, 255);
    image32_fill(&img, &black);

    for (int y = 0; y < mapH; ++y) {
        for (int x = 0; x < mapW; ++x) {
            TileId id = map->getTileFromData(Coords(x, y, z));
            if (dungeon) {
                if (! legacyDungeonSeen(map->id, z, x, y))
                    continue;
                if (id == secret)
                    id = wall;
                else if (dng->tokenForTile(id) == DUNGEON_TRAP)
                    id = corridor;
            }
            const Tile* tile = ts->get(id);
            const Image* timg = tile ? tile->getImage() : NULL;
            if (timg)
                image32_blitRect(&img, x * tw, y * th, timg, 0, 0, tw, th, 0);
        }
    }
    mapTex = makeMipTexture(&img);
    image32_freePixels(&img);

    partyX = here->coords.x;
    partyY = here->coords.y;
    const Tile* tile = ts->getByName(Tile::sym.avatar);
    const Image* timg = tile ? tile->getImage() : NULL;
    if (timg && image32_allocPixels(&img, tw, th)) {
        image32_blitRect(&img, 0, 0, timg, 0, 0, tw, th, 0);
        partyTex = makeMipTexture(&img);
        image32_freePixels(&img);
    }
    return true;
}

/*
 * Switch between Britannia and the place the party is in.
 */
void WorldMapView::showPlace(bool local)
{
    if (local == showHere || (local && ! here))
        return;
    soundPlay(SOUND_UI_CLICK);
    freeTextures();
    showHere = local;
    if (! buildTextures()) {
        showHere = false;
        buildTextures();
    }
    layout();
    zoomLevel = 0;
    if (partyX >= 0) {
        zoomLevel = showHere ? 0 : ((zoomMax < 2) ? zoomMax : 2);
        targetX = partyX + 0.5f;
        targetY = partyY + 0.5f;
    } else
        targetX = targetY = MAP_DIM * 0.5f;
    scale = targetScale();
    clampCenter(scale, targetX, targetY);
    centerX = targetX;
    centerY = targetY;
    labelScale = 0.0f;
}

/*
 * The Books map: switch between the cloth map & the module's tiles.  The
 * choice is kept in the settings.
 */
void WorldMapView::switchStyle()
{
    if (! wholeMap || showHere)
        return;
    soundPlay(SOUND_UI_CLICK);
    xu4.settings->legacy.tileMap = cloth;
    xu4.settings->write();
    freeTextures();
    buildTextures();
    layout();
    zoomLevel = 0;
    scale = targetScale();
    targetX = targetY = MAP_DIM * 0.5f;
    clampCenter(scale, targetX, targetY);
    centerX = targetX;
    centerY = targetY;
    labelScale = 0.0f;
}

bool WorldMapView::keepsPadX() const
{
    return wholeMap && ! showHere;
}

void WorldMapView::freeTextures()
{
    if (mapTex) {
        gpu_freeTexture(mapTex);
        mapTex = 0;
    }
    if (partyTex) {
        gpu_freeTexture(partyTex);
        partyTex = 0;
    }
    for (int i = 0; i < 8; ++i) {
        if (moonTex[i]) {
            gpu_freeTexture(moonTex[i]);
            moonTex[i] = 0;
        }
    }
}

bool WorldMapView::present()
{
    // Map Opens Where You Are: in a town or dungeon, start on it.
    here = NULL;
    if (! wholeMap && focusX < 0 && xu4.settings->legacy.mapHere)
        here = hereLocation();
    showHere = (here != NULL);

    if (! page.begin() || ! buildTextures()) {
        freeTextures();
        return false;
    }
    buttonDown = WID_NONE;
    frame = 0;
    layout();

    // Start at the party position, or show the whole map.
    zoomLevel = 0;
    scale = fitScale;
    targetX = mapW * 0.5f;
    targetY = mapH * 0.5f;
    if (focusX >= 0) {
        // A place chosen in the journal.
        zoomLevel = (zoomMax < 2) ? zoomMax : 2;
        scale = targetScale();
        targetX = focusX + 0.5f;
        targetY = focusY + 0.5f;
        clampCenter(scale, targetX, targetY);
    } else if (! wholeMap && partyX >= 0 && ! showHere) {
        // Little may be explored yet, so start closer, on the party.
        zoomLevel = (zoomMax < 2) ? zoomMax : 2;
        scale = targetScale();
        targetX = partyX + 0.5f;
        targetY = partyY + 0.5f;
        clampCenter(scale, targetX, targetY);
    }
    centerX = targetX;
    centerY = targetY;
    labelScale = 0.0f;

    screenSetMouseCursor(MC_DEFAULT);
    screenShowMouseCursor(true);
    screenSetLayer(LAYER_TOP_MENU, renderMap, this);
    return true;
}

void WorldMapView::conclude()
{
    screenSetLayer(LAYER_TOP_MENU, NULL, NULL);
    freeTextures();
    page.release();
    if (! xu4.settings->mouseOptions.enabled)
        screenShowMouseCursor(false);
}

/*
 * Generate the frame, buttons & help line.
 */
/*
 * Draw the frame & buttons like the title menus, and place the map inside.
 * The page is drawn first and the map over it.
 */
void WorldMapView::layout()
{
    const ScreenState* ss = screenState();
    const int edge = 16;
    const int footY = page.height() - edge - 18;
    int W = page.width();
    int cw = page.cellWidth();
    float sx = float(ss->aspectW) / W;
    float sy = float(ss->aspectH) / page.height();

    page.clear();
    page.frame(0, 0, W, page.height(), 14);
    page.fill(edge + 4, footY - 6, W - 2 * edge - 8, 2, TextPage::BLUE);

    padHelp = gamepad_prompts();
    const char* help;
    if (showHere)
        help = padHelp ? "D-pad Pan  A,X Zoom  Y Britannia  B Back" :
                         "Arrows Pan  +,- Zoom  W Britannia  Esc Back";
    else if (here)
        help = padHelp ? "D-pad Pan  A,X Zoom  Y Runes  B Back" :
                         "Arrows +,- R Runes  W Here  Esc Back";
    else if (wholeMap)
        help = padHelp ? "D-pad  A Zoom  X Style  Y Runes  B Back" :
                         "Arrows +,- R Runes  T Style  Esc Back";
    else
        help = padHelp ? "D-pad Pan  A,X Zoom  Y Runes/English  B Back" :
                         "Arrows Pan  +,- Zoom  R Runes/English  Esc Back";
    page.text(edge + 8, footY + 3, help, TextPage::GREY);

    // Buttons at the bottom right (page pixels to GUI areas).
    static const char* label[6] = { "-", "+", NULL, NULL, NULL, "Back" };
    int wid[6] = { WI_ZOOM_OUT, WI_ZOOM_IN, WI_LANG, WI_PLACE, WI_STYLE,
                   WI_BACK };
    gbox[WI_LANG].x = gbox[WI_LANG].x2 = 0;
    gbox[WI_PLACE].x = gbox[WI_PLACE].x2 = 0;
    gbox[WI_STYLE].x = gbox[WI_STYLE].x2 = 0;
    int x = W - edge - 6;
    for (int i = 5; i >= 0; --i) {
        const char* text = label[i];
        if (wid[i] == WI_LANG) {
            if (showHere)
                continue;
            text = english ? "Runes" : "English";
        } else if (wid[i] == WI_PLACE) {
            if (! here)
                continue;
            text = showHere ? "World" : "Here";
        } else if (wid[i] == WI_STYLE) {
            if (! wholeMap || showHere)
                continue;
            text = cloth ? "Tiles" : "Cloth";
        }
        int w = (strlen(text) + 2) * cw;
        x -= w;
        page.fill(x, footY, w, 14, TextPage::DK_BLUE);
        page.text(x + cw, footY + 3, text, TextPage::WHITE);
        setArea(gbox + wid[i], x * sx, ss->aspectH - (footY + 14) * sy,
                (x + w) * sx, ss->aspectH - footY * sy, wid[i]);
        x -= cw;
    }

    setArea(gbox + WI_MAP, (edge + 2) * sx, ss->aspectH - (footY - 8) * sy,
            (W - edge - 2) * sx, ss->aspectH - (edge + 2) * sy, WI_MAP);

    const GuiArea* area = gbox + WI_MAP;
    float aw = area->x2 - area->x;
    float ah = area->y2 - area->y;
    float fw = aw / mapW;
    float fh = ah / mapH;
    fitScale = (fw < fh) ? fw : fh;

    // Zoom in by doubling until the tiles are about as big as in the game
    // view, or treat the cloth map as a document with bounded magnification.
    if (cloth) {
        zoomMax = 2;
    } else {
        float maxScale = ss->aspectH / 11.0f;
        zoomMax = 0;
        while (fitScale * (2 << zoomMax) <= maxScale * 1.2f)
            ++zoomMax;
    }

    gpu_endRegion(work, REGION_FRAME, gpu_beginRegion(work, REGION_FRAME));
}

/*
 * Return the screen rectangle (x, y, w, h) of the whole map.
 */
void WorldMapView::mapRect(float* rect) const
{
    const GuiArea* area = gbox + WI_MAP;
    float mid = (area->x + area->x2) * 0.5f;
    float top = (area->y + area->y2) * 0.5f;
    rect[2] = mapW * scale;
    rect[3] = mapH * scale;
    rect[0] = mid - centerX * scale;
    rect[1] = top + centerY * scale - rect[3];
}

/*
 * Return the screen size of the party or moongate signs.  They cover a few
 * tiles when the whole map is shown and shrink to fit a tile as the map is
 * zoomed in, so they stay on their spot.
 */
float WorldMapView::markSize(float tiles) const
{
    float size = tiles * fitScale;
    return (size < scale) ? scale : size;
}

/*
 * Return the screen rectangle (x, y, w, h) of a sign of the given size
 * centered on a map tile.
 */
void WorldMapView::markRect(int tx, int ty, float size, float* mrect) const
{
    float rect[4];
    mapRect(rect);
    mrect[0] = rect[0] + (tx + 0.5f) * scale - size * 0.5f;
    mrect[1] = rect[1] + (mapH - ty - 0.5f) * scale - size * 0.5f;
    mrect[2] = mrect[3] = size;
}

/*
 * Emit a single line of text curved along a quadratic Bezier (p0, p1, p2) in
 * screen space (Y up), rotating each character's quad to follow the tangent.
 */
static float* emitCurvedText(TxfDrawState* ds, float* attr, const char* text,
                             float p0x, float p0y, float p1x, float p1y,
                             float p2x, float p2y, float capH)
{
    int len = (int) strlen(text);
    if (len <= 0)
        return attr;
    float totalW = txf_emWidth(ds->tf, (const uint8_t*) text, len) * ds->psize;
    if (totalW <= 1.0f)
        return attr;

    // Approximate total arc length to keep glyph spacing uniform along the curve.
    float arcLen = 0.0f;
    float prevX = p0x, prevY = p0y;
    for (int s = 1; s <= 16; ++s) {
        float t = s / 16.0f;
        float it = 1.0f - t;
        float bx = it * it * p0x + 2.0f * it * t * p1x + t * t * p2x;
        float by = it * it * p0y + 2.0f * it * t * p1y + t * t * p2y;
        arcLen += hypotf(bx - prevX, by - prevY);
        prevX = bx;
        prevY = by;
    }

    float startFrac = 0.5f - 0.5f * (totalW / fmaxf(arcLen, totalW));
    float spanFrac  = totalW / fmaxf(arcLen, totalW);
    float curX = 0.0f;
    for (int i = 0; i < len; ++i) {
        uint8_t ch = (uint8_t) text[i];
        float cw = txf_emWidth(ds->tf, &ch, 1) * ds->psize;
        float t = startFrac + ((curX + cw * 0.5f) / totalW) * spanFrac;
        curX += cw;
        if (ch <= ' ')
            continue;
        float it = 1.0f - t;
        float bx = it * it * p0x + 2.0f * it * t * p1x + t * t * p2x;
        float by = it * it * p0y + 2.0f * it * t * p1y + t * t * p2y;
        float tx = 2.0f * it * (p1x - p0x) + 2.0f * t * (p2x - p1x);
        float ty = 2.0f * it * (p1y - p0y) + 2.0f * t * (p2y - p1y);
        float ang = atan2f(ty, tx);
        float ca = cosf(ang);
        float sa = sinf(ang);

        ds->x = ds->marginL = bx - cw * 0.5f;
        ds->y = by - capH * 0.5f;
        ds->prev = NULL;
        float* start = attr;
        attr = gui_emitText(ds, attr, (const char*) &ch, 1);
        for (float* v = start; v < attr; v += ATTR_COUNT) {
            float dx = v[0] - bx;
            float dy = v[1] - by;
            v[0] = bx + dx * ca - dy * sa;
            v[1] = by + dx * sa + dy * ca;
        }
    }
    return attr;
}

/*
 * Generate the place names & party marker for the current zoom & position.
 * In play, names keep one screen size so they cover less as you zoom in; on
 * the cloth map document, ink labels scale with the cloth itself.
 */
void WorldMapView::generateLabels()
{
    TxfDrawState ds;
    float rect[4];
    mapRect(rect);
    ds.fontTable = screenState()->fontTable;

    float* attr = gpu_beginRegion(work, REGION_LABELS);

    if (cloth && ! showHere) {
        struct ClothLabel {
            const char* runes;
            const char* english;
            float x, y;
            float sizeMul;
            float staggerX; // Per-line horizontal shift in tiles (for The High Stepes).
        };
        static const ClothLabel clothLabels[] = {
            { TH "E D" EE "P FOREST",        "The Deep Forest",        58.0f,  31.0f, 0.96f, 0.0f },
            { "LOST RIVER",                  "Lost River",             18.5f,  73.0f, 0.94f, 0.0f },
            { TH "E\nHIGH\nSTEPES",          "The\nHigh\nSteppes",    106.0f,  46.0f, 0.95f, 7.5f },
            { "LOST\nHOPE\nBAY",             "Lost\nHope\nBay",       144.0f,  31.5f, 0.94f, 0.0f },
            { "LOCK LAKE",                   "Lock Lake",             127.0f,  74.5f, 0.94f, 0.0f },
            { "BLOODY\nPLAINS",              "Bloody\nPlains",        174.0f,  59.0f, 0.96f, 0.0f },
            { "DAGGER\nISLE",                "Dagger\nIsle",          244.0f,  56.0f, 0.94f, 0.0f },
            { "VERITY\nISLE",                "Verity\nIsle",          244.0f, 102.0f, 0.94f, 0.0f },
            { "BRITANNIA\nBAY",              "Britannia\nBay",         95.0f, 121.5f, 0.94f, 0.0f },
            { "SPIRITWOOD",                  "Spiritwood",             53.0f, 134.5f, 0.94f, 0.0f },
            { "FENS\nOF " TH "E\nD" EA "D",  "Fens\nof the\nDead",    112.0f, 158.0f, 0.94f, 0.0f },
            { "VALORIAN\nISLE",              "Valorian\nIsle",         57.0f, 219.0f, 0.94f, 0.0f },
            { "CAPE OF HEROES",              "Cape of Heroes",        110.0f, 217.5f, 0.94f, 0.0f },
            { TH "E ISLE\nOF D" EE "DS",     "The Isle\nof Deeds",    173.0f, 244.0f, 0.94f, 0.0f },
            { TH "E LANDS\nOF\nBRITANNIA",   "The Lands\nof\nBritannia", 174.0f, 173.0f, 1.32f, 0.0f },
            // Compass rose cardinal letters (North carries the finial cross).
            { "W", "W", 156.0f, 213.0f, 0.96f, 0.0f },
            { "E", "E", 192.0f, 213.0f, 0.96f, 0.0f },
            { "S", "S", 174.0f, 230.5f, 0.96f, 0.0f },
        };

        float baseSize = LABEL_EM * scale;
        int fontIdx = english ? FONT_LATIN : FONT_RUNES;
        for (size_t n = 0; n < sizeof(clothLabels) / sizeof(clothLabels[0]); ++n) {
            const ClothLabel& lab = clothLabels[n];
            const char* text = english ? lab.english : lab.runes;
            float sizeMul = lab.sizeMul;
            if (! english && sizeMul > 1.2f)
                sizeMul = 1.50f;
            float psize = baseSize * sizeMul;
            float lineH = psize * (english ? 0.84f : 0.80f);
            float capH  = psize * (english ? 0.65f : 0.60f);
            txf_begin(&ds, fontIdx, psize, 0.0f, 0.0f);
            ds.colorIndex = COL_TX_BLACK;

            float cx = rect[0] + (lab.x + 0.5f) * scale;
            float cy = rect[1] + (mapH - lab.y - 0.5f) * scale;
            int lines = 1;
            for (const char* it = text; *it; ++it)
                if (*it == '\n')
                    ++lines;
            float y = cy + lines * lineH * 0.5f - lineH + (lineH - capH) * 0.5f;
            int lineIdx = 0;
            while (*text) {
                const char* end = strchr(text, '\n');
                int len = end ? end - text : strlen(text);
                float w = txf_emWidth(ds.tf, (const uint8_t*) text, len) * psize;
                float x = cx - w * 0.5f + lineIdx * lab.staggerX * scale;
                ds.x = ds.marginL = x;
                ds.y = y;
                ds.prev = NULL;
                attr = gui_emitText(&ds, attr, text, len);
                y -= lineH;
                ++lineIdx;
                text += len;
                if (*text)
                    ++text;
            }
        }

        // Serpent's Spine curves along the SW-to-NE mountain ridge.
        float spineSize = baseSize * 0.96f;
        float spineCapH = spineSize * (english ? 0.65f : 0.60f);
        txf_begin(&ds, fontIdx, spineSize, 0.0f, 0.0f);
        ds.colorIndex = COL_TX_BLACK;
        float p0x = rect[0] + (61.0f + 0.5f) * scale;
        float p0y = rect[1] + (mapH - 96.0f - 0.5f) * scale;
        float p1x = rect[0] + (73.0f + 0.5f) * scale;
        float p1y = rect[1] + (mapH - 72.0f - 0.5f) * scale;
        float p2x = rect[0] + (101.0f + 0.5f) * scale;
        float p2y = rect[1] + (mapH - 64.0f - 0.5f) * scale;
        attr = emitCurvedText(&ds, attr, english ? "Serpent's Spine" : "SERPENTS SPINE",
                              p0x, p0y, p1x, p1y, p2x, p2y, spineCapH);

        gpu_endRegion(work, REGION_LABELS, attr);
        attr = gpu_beginRegion(work, REGION_MARKER);
        gpu_endRegion(work, REGION_MARKER, attr);
        labelScale = scale;
        labelX = centerX;
        labelY = centerY;
        return;
    }

    float psize = LABEL_EM * fitScale;
    float maxSize = screenState()->aspectH * 0.08f;
    if (psize > maxSize)
        psize = maxSize;
    float lineH = psize * (english ? 0.8f : 0.75f);
    float capH  = psize * (english ? 0.65f : 0.6f);
    float shadow = psize * 0.05f + 1.0f;

    txf_begin(&ds, english ? FONT_LATIN : FONT_RUNES, psize, 0.0f, 0.0f);

    // Moongates Say Where: once zoomed in, a gate the party has gone
    // through names the town it led to last.
    MapLabel gateLabels[8];
    int gateCount = 0;
    if (! showHere && ! wholeMap && xu4.settings->legacy.gateNotes &&
        scale > fitScale * 1.5f) {
        for (int phase = 0; phase < 8; ++phase) {
            const Coords* gate = xu4.config->moongateCoords(phase);
            int led = legacyGateLed(phase);
            if (! gate || led < 0 || ! explored(gate->x, gate->y))
                continue;
            MapLabel& gl = gateLabels[gateCount++];
            gl.runes   = gateTown[led][0];
            gl.english = gateTown[led][1];
            gl.x = gate->x;
            gl.y = gate->y + 2;
        }
    }

    size_t labelTotal = showHere ? 0 : LABEL_COUNT + gateCount;
    for (size_t n = 0; n < labelTotal; ++n) {
        const MapLabel* lab = (n < LABEL_COUNT) ? labels + n
                                                : gateLabels + (n - LABEL_COUNT);
        if (! explored(lab->x, lab->y))
            continue;
        const char* text = english ? lab->english : lab->runes;
        float cx = rect[0] + (lab->x + 0.5f) * scale;
        float cy = rect[1] + (mapH - lab->y - 0.5f) * scale;

        int lines = 1;
        for (const char* it = text; *it; ++it)
            if (*it == '\n')
                ++lines;
        float y = cy + lines * lineH * 0.5f - lineH + (lineH - capH) * 0.5f;

        while (*text) {
            const char* end = strchr(text, '\n');
            int len = end ? end - text : strlen(text);
            float w = txf_emWidth(ds.tf, (const uint8_t*) text, len) * psize;
            float x = cx - w * 0.5f;

            for (int pass = 0; pass < 2; ++pass) {
                ds.x = ds.marginL = x + (pass ? 0.0f : shadow);
                ds.y = y - (pass ? 0.0f : shadow);
                ds.prev = NULL;
                ds.colorIndex = pass ? COL_WHITE : COL_TX_BLACK;
                attr = gui_emitText(&ds, attr, text, len);
            }
            y -= lineH;
            text += len;
            if (*text)
                ++text;
        }
    }

    // Heard-Of Places: the towns & dungeons the party has been to, or has
    // heard named, are labelled; one not yet seen is marked with a box.
    if (! showHere && ! wholeMap && xu4.settings->legacy.mapPlaces) {
        float ps = psize * 0.75f;
        float sh = ps * 0.05f + 1.0f;
        txf_begin(&ds, english ? FONT_LATIN : FONT_RUNES, ps, 0.0f, 0.0f);
        for (const LegacyMapPlace& mp : legacyMapPlaces()) {
            if (! mp.visited && ! mp.heard)
                continue;
            float cx = rect[0] + (mp.x + 0.5f) * scale;
            float cy = rect[1] + (mapH - mp.y - 0.5f) * scale;
            float mark = markSize(2.0f);

            if (! explored(mp.x, mp.y)) {
                float t = fitScale * 0.4f + 1.0f;
                float box[4];
                markRect(mp.x, mp.y, mark, box);
                attr = emitOutline(attr, box, t, COL_BLACK);
                box[0] += t * 0.5f;
                box[1] += t * 0.5f;
                box[2] -= t;
                box[3] -= t;
                attr = emitOutline(attr, box, t * 0.5f,
                                   mp.visited ? COL_WHITE : COL_LT_GRAY);
            }

            std::string name = mp.name;
            if (! english)
                for (char& ch : name)
                    ch = toupper((unsigned char) ch);
            int len = name.size();
            float w = txf_emWidth(ds.tf, (const uint8_t*) name.c_str(), len)
                      * ps;
            float x = cx - w * 0.5f;
            float y = cy - mark * 0.5f - ps * 0.75f;
            for (int pass = 0; pass < 2; ++pass) {
                ds.x = ds.marginL = x + (pass ? 0.0f : sh);
                ds.y = y - (pass ? 0.0f : sh);
                ds.prev = NULL;
                ds.colorIndex = pass ? (mp.visited ? COL_YELLOW : COL_LT_GRAY)
                                     : COL_TX_BLACK;
                attr = gui_emitText(&ds, attr, name.c_str(), len);
            }
        }
    }
    gpu_endRegion(work, REGION_LABELS, attr);

    // A blinking frame around the party.
    attr = gpu_beginRegion(work, REGION_MARKER);
    if (partyX >= 0) {
        float t = fitScale * 0.6f + 1.0f;
        float ps = showHere ? scale : markSize(PARTY_TILES);
        markRect(partyX, partyY, ps + 4.0f * t, rect);
        attr = emitOutline(attr, rect, t, COL_BLACK);
        rect[0] += t * 0.5f;
        rect[1] += t * 0.5f;
        rect[2] -= t;
        rect[3] -= t;
        attr = emitOutline(attr, rect, t * 0.5f, COL_YELLOW);
    }
    if (focusX >= 0) {
        // The place chosen in the journal, in white.
        float t = fitScale * 0.6f + 1.0f;
        markRect(focusX, focusY, markSize(PARTY_TILES) + 4.0f * t, rect);
        attr = emitOutline(attr, rect, t, COL_BLACK);
        rect[0] += t * 0.5f;
        rect[1] += t * 0.5f;
        rect[2] -= t;
        rect[3] -= t;
        attr = emitOutline(attr, rect, t * 0.5f, COL_WHITE);
    }
    gpu_endRegion(work, REGION_MARKER, attr);

    labelScale = scale;
    labelX = centerX;
    labelY = centerY;
}

void WorldMapView::renderMap(ScreenState* ss, void* data)
{
    WorldMapView* wm = (WorldMapView*) data;
    WorkBuffer* work = wm->work;
    if (wm->padHelp != gamepad_prompts())
        wm->layout();
    const GuiArea* area = wm->gbox + WI_MAP;
    float rect[4];

    // Animate zoom & scrolling.
    float ts = wm->targetScale();
    if (wm->scale != ts || wm->centerX != wm->targetX ||
        wm->centerY != wm->targetY) {
        wm->scale   += (ts - wm->scale) * 0.3f;
        wm->centerX += (wm->targetX - wm->centerX) * 0.3f;
        wm->centerY += (wm->targetY - wm->centerY) * 0.3f;
        if (fabsf(ts - wm->scale) < 0.01f &&
            fabsf(wm->targetX - wm->centerX) < 0.05f &&
            fabsf(wm->targetY - wm->centerY) < 0.05f) {
            wm->scale = ts;
            wm->centerX = wm->targetX;
            wm->centerY = wm->targetY;
        }
    }
    if (wm->labelScale != wm->scale || wm->labelX != wm->centerX ||
        wm->labelY != wm->centerY)
        wm->generateLabels();

    if (work->dirty)
        gpu_updateWorkBuffer(xu4.gpu, GPU_DLIST_GUI, work);

    wm->page.upload();
    wm->page.draw(ss);

    int box[4];
    box[0] = ss->aspectX + area->x;
    box[1] = ss->aspectY + area->y;
    box[2] = area->x2 - area->x;
    box[3] = area->y2 - area->y;
    gpu_setScissor(box);

    wm->mapRect(rect);
    gpu_drawImage(xu4.gpu, wm->mapTex, rect, ss->aspectW, ss->aspectH);

    float size = wm->markSize(MOON_TILES);
    float mrect[4];
    for (int phase = 0; phase < 8; ++phase) {
        const Coords* gate = xu4.config->moongateCoords(phase);
        if (gate && wm->moonTex[phase] && ! wm->wholeMap && ! wm->showHere &&
            wm->explored(gate->x, gate->y)) {
            wm->markRect(gate->x, gate->y, size, mrect);
            gpu_drawImage(xu4.gpu, wm->moonTex[phase], mrect,
                          ss->aspectW, ss->aspectH);
        }
    }

    if (wm->partyTex) {
        float ps = wm->showHere ? wm->scale : wm->markSize(PARTY_TILES);
        wm->markRect(wm->partyX, wm->partyY, ps, mrect);
        gpu_drawImage(xu4.gpu, wm->partyTex, mrect, ss->aspectW, ss->aspectH);
    }

    gpu_enableGui(xu4.gpu, WID_NONE, 0);
    if (((wm->frame++ / 10) & 3) != 3)
        gpu_drawTrisRegion(xu4.gpu, GPU_DLIST_GUI,
                           work->region + REGION_MARKER);
    gpu_drawTrisRegion(xu4.gpu, GPU_DLIST_GUI, work->region + REGION_LABELS);
    gpu_setScissor(NULL);
}

float WorldMapView::targetScale() const
{
    return fitScale * (1 << zoomLevel);
}

/*
 * Keep as much of the map in view as possible at scale s.
 */
void WorldMapView::clampCenter(float s, float& cx, float& cy) const
{
    const GuiArea* area = gbox + WI_MAP;
    float halfW = (area->x2 - area->x) * 0.5f / s;
    float halfH = (area->y2 - area->y) * 0.5f / s;
    float midX = mapW * 0.5f;
    float midY = mapH * 0.5f;

    if (halfW >= midX)
        cx = midX;
    else if (cx < halfW)
        cx = halfW;
    else if (cx > mapW - halfW)
        cx = mapW - halfW;

    if (halfH >= midY)
        cy = midY;
    else if (cy < halfH)
        cy = halfH;
    else if (cy > mapH - halfH)
        cy = mapH - halfH;
}

/*
 * Change the zoom level, keeping the map point under screen position px, py
 * in place.
 */
void WorldMapView::zoomTo(int level, float px, float py)
{
    if (level < 0)
        level = 0;
    if (level > zoomMax)
        level = zoomMax;
    if (level == zoomLevel)
        return;

    const GuiArea* area = gbox + WI_MAP;
    float mx = (area->x + area->x2) * 0.5f;
    float my = (area->y + area->y2) * 0.5f;
    float s = targetScale();
    float tx = targetX + (px - mx) / s;
    float ty = targetY - (py - my) / s;

    zoomLevel = level;
    s = targetScale();
    targetX = tx - (px - mx) / s;
    targetY = ty + (py - my) / s;
    clampCenter(s, targetX, targetY);
    soundPlay(SOUND_UI_TICK);
}

/*
 * Move the view by a fraction of its size.
 */
void WorldMapView::pan(float dx, float dy)
{
    const GuiArea* area = gbox + WI_MAP;
    float s = targetScale();
    targetX += dx * (area->x2 - area->x) / s;
    targetY += dy * (area->y2 - area->y) / s;
    clampCenter(s, targetX, targetY);
}

/*
 * Return true if the party tile is inside the view.
 */
bool WorldMapView::partyInView() const
{
    const GuiArea* area = gbox + WI_MAP;
    float s = targetScale();
    float halfW = (area->x2 - area->x) * 0.5f / s;
    float halfH = (area->y2 - area->y) * 0.5f / s;
    return fabsf(partyX + 0.5f - targetX) < halfW &&
           fabsf(partyY + 0.5f - targetY) < halfH;
}

bool WorldMapView::keyPressed(int key)
{
    const GuiArea* area = gbox + WI_MAP;
    float mx = (area->x + area->x2) * 0.5f;
    float my = (area->y + area->y2) * 0.5f;

    switch (key) {
        case U4_UP:
            pan(0.0f, -0.25f);
            return true;
        case U4_DOWN:
            pan(0.0f, 0.25f);
            return true;
        case U4_LEFT:
            pan(-0.25f, 0.0f);
            return true;
        case U4_RIGHT:
            pan(0.25f, 0.0f);
            return true;
        case '+':
        case '=':
        case U4_ENTER:
        case U4_PAD_R:
        {
            // Zoom in on the party when it is in view.
            bool onParty = (partyX >= 0 && partyInView());
            zoomTo(zoomLevel + 1, mx, my);
            if (onParty) {
                targetX = partyX + 0.5f;
                targetY = partyY + 0.5f;
                clampCenter(targetScale(), targetX, targetY);
            }
        }
            return true;
        case '-':
        case U4_SPACE:
        case U4_PAD_L:
            zoomTo(zoomLevel - 1, mx, my);
            return true;
        case U4_HOME:
            zoomTo(0, mx, my);
            return true;
        case 'w':
        case 'h':
            if (here)
                showPlace(! showHere);
            return true;
        case 't':
        case 'c':
        case U4_PAD_X:
            switchStyle();
            return true;
        case 'r':
        case 'e':
        case 'z':
        case U4_PAD_Y:
        case U4_TAB:
            if (showHere) {
                showPlace(false);
                return true;
            }
            soundPlay(SOUND_UI_CLICK);
            english = ! english;
            layout();
            labelScale = 0.0f;
            return true;
        case 'm':
        case U4_ESC:
            xu4.eventHandler->setControllerDone(true);
            return true;
    }
    return false;
}

bool WorldMapView::inputEvent(const InputEvent* ev)
{
    const ScreenState* ss = screenState();
    int x = ev->x - ss->aspectX;
    int y = (ss->displayH - ev->y) - ss->aspectY;
    int i;

    if (ev->type == IE_MOUSE_WHEEL) {
        // The wheel event holds the wheel motion, not the pointer position.
        x = mouseX;
        y = mouseY;
    } else {
        mouseX = x;
        mouseY = y;
    }

    switch (ev->type) {
        case IE_MOUSE_PRESS:
            buttonDown = WID_NONE;
            if (ev->n != CMOUSE_LEFT)
                break;
            for (i = 0; i < WI_COUNT; ++i) {
                if (insideArea(gbox + i, x, y))
                    buttonDown = i;
            }
            if (buttonDown == WI_MAP) {
                dragX = x;
                dragY = y;
                dragCX = targetX;
                dragCY = targetY;
                dragged = false;
            }
            break;

        case IE_MOUSE_MOVE:
            if (buttonDown == WI_MAP) {
                int dx = x - dragX;
                int dy = y - dragY;
                if (dragged || dx > 4 || dx < -4 || dy > 4 || dy < -4) {
                    float s = targetScale();
                    targetX = dragCX - dx / s;
                    targetY = dragCY + dy / s;
                    clampCenter(s, targetX, targetY);
                    centerX = targetX;
                    centerY = targetY;
                    dragged = true;
                }
            }
            break;

        case IE_MOUSE_RELEASE:
            if (ev->n == CMOUSE_LEFT && buttonDown != WID_NONE &&
                insideArea(gbox + buttonDown, x, y)) {
                switch (buttonDown) {
                    case WI_MAP:
                        // A tap zooms in there, or out from the closest view.
                        if (! dragged)
                            zoomTo((zoomLevel < zoomMax) ? zoomLevel + 1 : 0,
                                   x, y);
                        break;
                    case WI_ZOOM_OUT:
                        keyPressed('-');
                        break;
                    case WI_ZOOM_IN:
                        keyPressed('+');
                        break;
                    case WI_LANG:
                        keyPressed('r');
                        break;
                    case WI_PLACE:
                        keyPressed('w');
                        break;
                    case WI_STYLE:
                        keyPressed('t');
                        break;
                    case WI_BACK:
                        soundPlay(SOUND_UI_CLICK);
                        xu4.eventHandler->setControllerDone(true);
                        break;
                }
            }
            buttonDown = WID_NONE;
            break;

        case IE_MOUSE_WHEEL:
            if (insideArea(gbox + WI_MAP, x, y)) {
                if (ev->y > 0)
                    zoomTo(zoomLevel + 1, x, y);
                else if (ev->y < 0)
                    zoomTo(zoomLevel - 1, x, y);
            }
            break;
    }
    return true;
}

/*
 * Show the world map until it is closed.
 */
void worldMapShow(bool wholeMap)
{
    static WorldMapView* view = NULL;
    if (! view)
        view = new WorldMapView;
    // Without a game in progress there is nothing explored to show.
    view->wholeMap = wholeMap || ! worldLocation();
    view->focusX = view->focusY = -1;
    xu4.eventHandler->runController(view);
}

/*
 * Show the explored map centred on a place, which is marked.
 */
void worldMapShowPlace(int x, int y)
{
    static WorldMapView* view = NULL;
    if (! view)
        view = new WorldMapView;
    view->wholeMap = ! worldLocation();
    view->focusX = x;
    view->focusY = y;
    xu4.eventHandler->runController(view);
}
