/*
 * XU4 - World map viewer
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WORLDMAP_H
#define WORLDMAP_H

#include "controller.h"
#include "gui.h"
#include "textpage.h"

class Location;
class Tileset;
struct ScreenState;
struct WorkBuffer;

/*
 * Shows the whole of Britannia drawn with the tiles of the current module,
 * like the cloth map which came with the game.
 */
class WorldMapView : public Controller {
public:
    WorldMapView();
    ~WorldMapView();

    /* controller functions */
    virtual bool present();
    virtual void conclude();
    virtual bool keyPressed(int key);
    virtual bool inputEvent(const InputEvent*);
    virtual bool keepsPadX() const;

    int focusX, focusY;         // A place to show & mark, or -1.
    bool wholeMap;              // All of the map without the party & gates
                                // (the cloth map of the books), not only
                                // what the party has explored.

    enum Widgets {
        WI_MAP,
        WI_ZOOM_OUT,
        WI_ZOOM_IN,
        WI_LANG,
        WI_PLACE,
        WI_STYLE,
        WI_BACK,
        WI_COUNT
    };

private:
    GuiArea gbox[ WI_COUNT ];
    TextPage page;
    WorkBuffer* work;
    uint32_t mapTex;            // The whole world (256 x 256 tiles).
    uint32_t partyTex;          // The party tile.
    uint32_t moonTex[8];        // Moon phase characters.
    int partyX, partyY;         // Party map position, or -1 if unknown.
    const Location* here;       // The town or dungeon the party is in (Map
                                // Opens Where You Are), or NULL.
    bool showHere;              // here is shown, not Britannia.
    bool cloth;                 // The whole map is drawn as the cloth map.
    int mapW, mapH;             // Size of the map shown in tiles.
    int buttonDown;
    uint32_t frame;             // Frames drawn, for blinking.
    int dragX, dragY;           // Where the map was pressed.
    int mouseX, mouseY;         // Last pointer position.
    float dragCX, dragCY;       // View center when the map was pressed.
    bool dragged;
    bool english;               // Show the labels in English, not runes.
    bool padHelp;               // Footer names gamepad buttons.
    int zoomLevel;
    int zoomMax;
    float fitScale;             // Pixels per tile with the whole map in view.
    float scale;                // Current pixels per tile (animated).
    float centerX, centerY;     // Map tile at the view center (animated).
    float targetX, targetY;
    float labelScale;           // scale & center when labels were made.
    float labelX, labelY;

    bool explored(int x, int y) const;
    bool buildHereTexture(const Tileset* ts);
    void showPlace(bool local);
    void switchStyle();
    bool buildTextures();
    void freeTextures();
    void layout();
    void generateLabels();
    float targetScale() const;
    void clampCenter(float s, float& cx, float& cy) const;
    void zoomTo(int level, float px, float py);
    void pan(float dx, float dy);
    bool partyInView() const;
    void mapRect(float* rect) const;
    float markSize(float tiles) const;
    void markRect(int tx, int ty, float size, float* mrect) const;

    static void renderMap(ScreenState* ss, void* data);
};

void worldMapShow(bool wholeMap = false);
void worldMapShowPlace(int x, int y);

#endif
