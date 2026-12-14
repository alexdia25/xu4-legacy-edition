/*
 * game.cpp
 */

#include <cstring>
#include <filesystem>
#include "game.h"

extern uint32_t getTicks();
#include "discourse.h"
#include "docreader.h"

#include "camp.h"
#include "cheat.h"
#include "city.h"
#include "combat.h"
#include "config.h"
#include "debug.h"
#include "dungeon.h"
#include "death.h"
#include "debug.h"
#include "error.h"
#include "image32.h"
#include "gpu.h"
#include "gui.h"
#include "intro.h"
#include "item.h"
#include "imagemgr.h"
#include "legacy.h"
#include "location.h"
#include "mapmgr.h"
#include "portal.h"
#include "progress_bar.h"
#include "savegame.h"
#include "steam.h"
#include "screen.h"
#include "settings.h"
#include "spell.h"
#include "stats.h"
#include "textview.h"
#include "tileset.h"
#include "u4.h"
#include "utils.h"
#include "weapon.h"
#include "worldmap.h"
#include "xu4.h"

/*-----------------*/
/* Functions BEGIN */

/* spell functions */
static void mixReagents();
static bool mixReagentsForSpellU4(int spell);
static bool mixReagentsForSpellU5(int spell);
//static void mixReagentsSuper();
static void newOrder();
static void gameSpellCastSfx(int spell, int caster, int subject, int spellMp);
static void gameSpellCastVoc(int spell, int caster, int subject, int spellMp);

/* conversation functions */
static bool talkAt(const Coords &coords, int distance);
static Person* talkablePersonAt(City* city, const Coords &coords, int distance);
static bool canTalkNearby();

/* action functions */
static bool attackAt(const Coords &coords);
static bool destroyAt(const Coords &coords);
static bool getChestTrapHandler(int player);
static bool jimmyAt(const Coords &coords);
static bool openAt(const Coords &coords);
static void wearArmor(int player = -1);
static void exitTransport();
static void ztatsFor(int player = -1);

/* creature functions */
static void gameFixupObjects(Map *map, const SaveGameMonsterRecord* table);
static void gameCreatureAttack(Creature *obj);

/* Functions END */
/*---------------*/

Context *c = NULL;

static const MouseArea mouseAreas[] = {
    {3, {{  8,  8}, {  8, 184}, {96, 96}}, MC_WEST,  {U4_ENTER, 0, U4_LEFT}},
    {3, {{  8,  8}, {184,   8}, {96, 96}}, MC_NORTH, {U4_ENTER, 0, U4_UP}},
    {3, {{184,  8}, {184, 184}, {96, 96}}, MC_EAST,  {U4_ENTER, 0, U4_RIGHT}},
    {3, {{  8,184}, {184, 184}, {96, 96}}, MC_SOUTH, {U4_ENTER, 0, U4_DOWN}},
    {0, {{0,0}, {0,0}, {0,0}}, MC_DEFAULT, {0,0}}
};

GameController::GameController() : TurnController(1),
    mapArea(BORDER_WIDTH, BORDER_HEIGHT, VIEWPORT_W, VIEWPORT_H),
    cutScene(false),
    borderAttr(NULL),
    borderAttrLen(0)
{
    listenerId = gs_listen(1<<SENDER_LOCATION | 1<<SENDER_PARTY,
                           gameNotice, this);

    // Vendor scripts are shared by all cities.
    discourse_load(&vendorDisc, "vendors");

    // Custom castle dialogue will be loaded on demand.
    discourse_init(&castleDisc);
}

GameController::~GameController() {
    // The notify bus outlives the game when it is restarted.
    gs_unplug(listenerId);

    discourse_free(&vendorDisc);
    discourse_free(&castleDisc);

    free(borderAttr);

    delete c;
    c = NULL;
}

bool GameController::present() {
    xu4.screenImage->fill(Image::black);

    if (c == NULL || (xu4.intro && xu4.intro->hasInitiatedNewGame()))
        return initContext();   // Loads current savegame

    // Inits screen stuff without renewing game
    initScreenWithoutReloadingState();
    mapArea.reinit();
    return true;
}

void GameController::conclude() {
    if (borderAttr)
        screenSetLayer(LAYER_HUD, NULL, NULL);
    mapArea.clear();
    xu4.eventHandler->popMouseAreaSet();
    screenSetMouseCursor(MC_DEFAULT);
}

static float* emitMenuIcon(float* attr);

/*
 * Show the borders (and the menu icon when the mouse is enabled).
 */
void GameController::setHud()
{
    float* attr = gpu_beginTris(xu4.gpu, GPU_DLIST_HUD);
    if (attr) {
        memcpy(attr, borderAttr, borderAttrLen * sizeof(float));
        attr += borderAttrLen;
        if (xu4.settings->mouseOptions.enabled)
            attr = emitMenuIcon(attr);
        gpu_endTris(xu4.gpu, GPU_DLIST_HUD, attr);
    }
    screenSetLayer(LAYER_HUD, renderHud, this);
}

/*
 * Draw the borders on the screen image when there is no HUD draw list.
 * If all is false only the corner with the menu icon is drawn.
 */
static int borderTintShown = 0;     // Frame Colour By Place key shown.

/*
 * The colour multiplying the brightness of the frame's blue for a key.
 */
static void tintColour(int key, int& tr, int& tg, int& tb)
{
    tr = tg = tb = 255;
    if (key == 1) {
        tr = 235; tg = 180; tb = 50;    // Shrine gold.
    } else if (key >= 2) {
        int v = 170 - (key - 2) * 12;   // Dungeon grey, darker each level.
        tr = tg = v;
        tb = v + 10;
    }
}

/*
 * Tint the blue of part of the screen as the frame is (for the bar over
 * the party panel, which is drawn with the font).
 */
void gameTintFrameRect(int x, int y, int w, int h)
{
    int key = borderTintShown;
    Image* dst = xu4.screenImage;
    if (! key || ! dst || ! xu4.settings->legacy.frameTint)
        return;
    int tr, tg, tb;
    tintColour(key, tr, tg, tb);
    if (x + w > dst->w) w = dst->w - x;
    if (y + h > dst->h) h = dst->h - y;
    for (int j = y; j < y + h; ++j) {
        RGBA* q = (RGBA*) dst->pixels + j * dst->w + x;
        for (int i = 0; i < w; ++i, ++q) {
            if (q->b > q->r + 40 && q->b > q->g + 40) {
                int b = q->b;
                q->r = b * tr / 255;
                q->g = b * tg / 255;
                q->b = b * tb / 255;
            }
        }
    }
}

void GameController::drawBorderImage(bool all)
{
    ImageInfo* info = xu4.imageMgr->get(BKGD_BORDERS);
    if (all)
        info->image->draw(0, 0);
    else
        info->image->drawSubRect(0, 0, 0, 0, 8, 8);
    if (xu4.settings->mouseOptions.enabled) {
        xu4.screenImage->fillRect(0, 0, 8, 8, 0, 0, 0);
        for (int y = 1; y < 7; y += 2)
            xu4.screenImage->fillRect(1, y, 6, 1, 255, 255, 255);
    }
}

/*
 * Show the borders and map again after something else (the in-game
 * configuration menus) has used the screen.
 */
void GameController::redrawScreen()
{
    if (borderAttr)
        setHud();
    else
        drawBorderImage(false);
    mapArea.reinit();
    gameUpdateScreen();
}

void GameController::renderHud(ScreenState* ss, void* data)
{
    //GameController* gc = (GameController*) data;

    gpu_drawGui(xu4.gpu, GPU_DLIST_HUD, WID_NONE, 0);
}

/*
 * Add the menu icon, three bars in the top left corner of the border,
 * which opens the xu4 menu when tapped (see gameTapCommand).
 */
#define MENU_ICON_TAP   16      // Size of the tap area in screen pixels.

static float* emitMenuIcon(float* attr)
{
    const ScreenState* ss = screenState();
    float sx = ss->aspectW / float(U4_SCREEN_W);
    float sy = ss->aspectH / float(U4_SCREEN_H);
    float rect[4];
    rect[0] = 0.0f;
    rect[1] = sy * (U4_SCREEN_H - 8);
    rect[2] = sx * 8;
    rect[3] = sy * 8;
    attr = gui_emitQuadCi(attr, rect, COL_BLACK);
    for (int y = 1; y < 7; y += 2) {
        rect[0] = sx;
        rect[1] = sy * (U4_SCREEN_H - y - 1);
        rect[2] = sx * 6;
        rect[3] = sy;
        attr = gui_emitQuadCi(attr, rect, COL_WHITE);
    }
    return attr;
}

void GameController::initScreenWithoutReloadingState()
{
    musicPlayLocale();

    free(borderAttr);
    borderAttr = xu4.config->newDrawList(BKGD_BORDERS, &borderAttrLen);
    if (borderAttr)
        setHud();
    else
        drawBorderImage(true);
    borderTintShown = 0;    // The frame is plain again.

    c->stats->update(); /* draw the party stats */

    screenShowCursor();
    screenMessage("Press Alt-h for help\n");
    screenPrompt();

    xu4.eventHandler->pushMouseAreaSet(mouseAreas);

    xu4.eventHandler->setScreenUpdate(&gameUpdateScreen);
}


class MonstersSav {
public:
    MonstersSav() {
        table = new SaveGameMonsterRecord[MONSTERTABLE_SIZE];
    }
    ~MonstersSav() {
        delete[] table;
    }
    SaveGameMonsterRecord* table;
};

/**
 * Loads the saved game (if not already loaded) and create global game context.
 *
 * Return true if loading is successful.
 */
/*
 * Graphics & music modules chosen during play are loaded without leaving the
 * game.  The graphics modules only add images to the rules of their base
 * module, so the images, font & music are swapped in place, anywhere, once
 * the game menu is closed (see gameApplyGraphics).
 *
 * Other modules restart the game: it is saved, everything is restarted with
 * the new modules, the save is loaded again and then the player's own save
 * files are put back.  Towns & combat cannot be saved, so there the switch
 * waits until the party is back on the world map or in a dungeon.
 */
#define SWITCH_DIR  "module-switch/"

static bool moduleSwitchPending = false;
static bool moduleSwitchRestore = false;
static bool graphicsSwapPending = false;

static bool moduleSwitchReady() {
    return xu4.stage == StagePlay && c && c->location &&
           (c->location->context & CTX_CAN_SAVE_GAME) &&
           ! c->party->isDead();
}

static void moduleSwitchNow() {
    std::string user = xu4.settings->getUserPath();
    std::string keep = user + SWITCH_DIR;

    moduleSwitchPending = false;
    legacyCopySaveFiles(user, keep);

    // Not a save the player made, so leave the save history alone.
    bool autosave = xu4.settings->legacy.autosave;
    xu4.settings->legacy.autosave = false;
    int saved = gameSave(user.c_str());
    xu4.settings->legacy.autosave = autosave;
    if (! saved) {
        legacyCopySaveFiles(keep, user);
        return;
    }

    moduleSwitchRestore = true;
    legacyReloadPending = true;
    xu4.gameReset = 1;
    xu4.eventHandler->quitGame();
}

static void moduleSwitchDone() {
    if (moduleSwitchRestore) {
        moduleSwitchRestore = false;
        std::string user = xu4.settings->getUserPath();
        legacyCopySaveFiles(user + SWITCH_DIR, user);
        std::error_code ec;
        std::filesystem::remove_all(
                std::filesystem::u8path(user + SWITCH_DIR), ec);
    }
}

/*
 * Restart with the modules named in the settings (see moduleSwitchNow).
 */
static void moduleSwitchRestart() {
    if (moduleSwitchReady())
        moduleSwitchNow();
    else
        moduleSwitchPending = true;
}

/*
 * Load the modules named in the settings.  With reloadData the game data is
 * looked for again, which needs a restart (Android's added files).
 */
void gameSwitchModules(bool reloadData) {
    if (reloadData || xu4.stage != StagePlay || ! c || ! c->location) {
        graphicsSwapPending = false;
        moduleSwitchRestart();
        return;
    }
    // Done once the game menu, and whatever else is shown over the game,
    // is closed.
    graphicsSwapPending = true;
    moduleSwitchPending = false;
}

/*
 * Swap in the graphics & music chosen with gameSwitchModules(), if the game
 * is back to play (not in the game menu or a cut scene).  Modules that are
 * not just graphics restart the game instead.
 */
void gameApplyGraphics() {
    GameController* game = xu4.game;
    if (! graphicsSwapPending || xu4.stage != StagePlay || ! game || ! c ||
        game->cutScene || (xu4.intro && xu4.intro->gameMenuOpen()))
        return;
    graphicsSwapPending = false;

    const Settings* settings = xu4.settings;
    musicStop();
    if (! xu4.config->changeGraphics(settings->game, settings->soundtrack)) {
        musicPlayLocale();
        moduleSwitchRestart();
        return;
    }

    screenReloadGraphics();
    TextView::reloadFont();
    if (xu4.intro)
        xu4.intro->graphicsChanged();
    screenEraseMapArea();   // The new tiles may cover less of it.
    game->redrawScreen();
    musicPlayLocale();
}

/*
 * Return true if new graphics are loaded once the game menu is closed.
 */
bool gameGraphicsWaiting() {
    return graphicsSwapPending;
}

/*
 * Return true if new modules wait for the party to be back outside.
 */
bool gameModuleSwitchWaiting() {
    return moduleSwitchPending;
}

bool GameController::initContext() {
    const Settings& settings = *xu4.settings;

    ProgressBar pb((320/2) - (200/2), (200/2), 200, 10, 0, 4);
    pb.setBorderColor(240, 240, 240);
    pb.setBorderWidth(1);
    pb.setColor(0, 0, 128);

    screenTextAt(13, 11, "%s", "Loading Game...");

    /* load in the save game (if not done by intro) */
    if (! xu4.saveGame) {
        if (! saveGameLoad()) {
            moduleSwitchDone();
            xu4.stage = StageIntro;     // Go back to intro.
            return false;
        }
    }
    ++pb;

    /* initialize the global game context */
    delete c;
    c = new Context;
    c->saveGame = xu4.saveGame;

    /* initialize conversation and game state variables */
    c->line = TEXT_AREA_H - 1;
    c->col = 0;
    c->stats = new StatsArea();
    c->moonPhase = 0;
    c->windDirection = DIR_NORTH;
    c->windCounter = 0;
    c->windLock = false;
    c->hawkwindHack = false;
    c->horseSpeed = 0;
    c->opacity = 1;
    c->lastCommandTime = c->commandTimer = 0;
    c->lastShip = NULL;

    /* initialize our party */
    c->party = new Party(c->saveGame);

    /* set the map to the world map by default */
    setMap(xu4.config->map(MAP_WORLD), 0, NULL);
    c->location->map->clearObjects();

    ++pb;

    /* initialize our start location */
    Map *map = xu4.config->restoreMap(MapId(c->saveGame->location));

    /* if our map is not the world map, then load our map */
    if (map->type != Map::WORLD)
        setMap(map, 1, NULL);
    else
        /* initialize the moons (must be done from the world map) */
        initMoons();


    /**
     * Translate info from the savegame to something we can use
     */
    if (c->location->prev) {
        c->location->coords = Coords(c->saveGame->x, c->saveGame->y, c->saveGame->dnglevel);
        c->location->prev->coords = Coords(c->saveGame->dngx, c->saveGame->dngy);
    }
    else
        c->location->coords = Coords(c->saveGame->x, c->saveGame->y, (int)c->saveGame->dnglevel);

    c->saveGame->orientation = (Direction)(c->saveGame->orientation + DIR_WEST);

    /**
     * Fix the coordinates if they're out of bounds.  This happens every
     * time on the world map because (z == -1) is no longer valid.
     * To maintain compatibility with u4dos, this value gets translated
     * when the game is saved and loaded
     */
    map->putInBounds(c->location->coords);

    ++pb;

    /* load in talkwords.sav (SMS style conversations) */
    {
    FILE* fp = fopen((settings.getUserPath() + TALKWORDS_SAV).c_str(), "r");
    if (fp) {
        talkWordsLoad(fp);
        fclose(fp);
    } else
        talkWordsClear();
    }
    legacyDungeonLoad();

    /* load in monsters.sav */
    {
    MonstersSav mons;
    FILE* fp = fopen((settings.getUserPath() + MONSTERS_SAV).c_str(), "rb");
    if (fp) {
        saveGameMonstersRead(mons.table, fp);
        fclose(fp);
        gameFixupObjects(map, mons.table);
    }

    /* we have previous creature information as well, load it! */
    if (c->location->prev) {
        fp = fopen((settings.getUserPath() + OUTMONST_SAV).c_str(), "rb");
        if (fp) {
            saveGameMonstersRead(mons.table, fp);
            fclose(fp);
            gameFixupObjects(c->location->prev->map, mons.table);
        }
    }
    }

    uniqueSpellSounds = soundDuration(SOUND_SPELL_A) > 0;
    spellCastCallback = xu4.config->voiceParts(VOICE_SPELL) ?
                        gameSpellCastVoc : gameSpellCastSfx;
    itemSetDestroyAllCreaturesCallback(&gameDestroyAllCreatures);

    ++pb;

    c->stats->resetReagentsMenu();

    // When using the borderAttr draw list we need to ensure the ProgressBar
    // & Loading text are erased.
    xu4.screenImage->fill(Image::black);

    initScreenWithoutReloadingState();
    moduleSwitchDone();
    return true;
}

/**
 * Saves the game state into party.sav and monsters.sav.
 * For dungeons dngmap.sav & outmonst.sav are also created.
 */
/*
 * Write the save files as <name>.tmp, check them, then put them in place,
 * so that a save which fails leaves the one before it as it was.
 */
static const char* const gameSaveFiles[] = {
    PARTY_SAV, TALKWORDS_SAV, MONSTERS_SAV, DNGMAP_SAV, OUTMONST_SAV
};
#define GAME_SAVE_FILES (sizeof(gameSaveFiles) / sizeof(char*))

static bool closeSaveFile(FILE* fp) {
    bool ok = (fflush(fp) == 0) && ! ferror(fp);
    if (fclose(fp) != 0)
        ok = false;
    return ok;
}

int gameSave(const char* userPath) {
    FILE *fp;
    string sbuf(userPath);
    size_t userPathLen = sbuf.size();
    const char* basename = PARTY_SAV;
    const Location* loc = c->location;
    const Map* map = loc->map;
    SaveGame save = *c->saveGame;
    MonstersSav mons;
    bool written[GAME_SAVE_FILES] = { false };
    size_t i;

#define SAVE_PATH(FN, EXT) \
    (sbuf.erase(userPathLen, string::npos), sbuf.append(FN), \
     sbuf.append(EXT), sbuf.c_str())

#define openSaveFile(N) \
    basename = gameSaveFiles[N]; \
    fp = fopen(SAVE_PATH(basename, ".tmp"), "wb"); \
    if (!fp) \
        goto open_error; \
    written[N] = true;

#define closeSave() \
    if (! closeSaveFile(fp)) \
        goto close_error;

    /*************************************************/
    /* Make sure the savegame struct is accurate now */

    if (loc->prev) {
        save.x = loc->coords.x;
        save.y = loc->coords.y;
        save.dnglevel = loc->coords.z;
        save.dngx = loc->prev->coords.x;
        save.dngy = loc->prev->coords.y;
    } else {
        save.x = loc->coords.x;
        save.y = loc->coords.y;
        save.dnglevel = loc->coords.z;
        save.dngx = c->saveGame->dngx;
        save.dngy = c->saveGame->dngy;
    }
    save.location = map->id;
    save.orientation = (Direction)(c->saveGame->orientation - DIR_WEST);

    /* Done making sure the savegame struct is accurate */
    /****************************************************/


    openSaveFile(0);    // PARTY_SAV
    if (! save.write(fp))
        goto write_error;
    closeSave();


    openSaveFile(1);    // TALKWORDS_SAV
    if (! talkWordsSave(fp))
        goto write_error;
    closeSave();


    openSaveFile(2);    // MONSTERS_SAV
    if (map->type == Map::DUNGEON)
        map->fillMonsterTableDungeon(mons.table);
    else
        map->fillMonsterTable(mons.table);
    if (! saveGameMonstersWrite(mons.table, fp))
        goto write_error;
    closeSave();


    /**
     * Write dngmap.sav & outmonst.sav
     */
    if (loc->context & CTX_DUNGEON) {
        openSaveFile(3);    // DNGMAP_SAV
        const uint8_t* data = static_cast<Dungeon*>((Map*) map)->fillRawMap();
        size_t dataLen = map->width * map->height * map->levels;
        if (fwrite(data, 1, dataLen, fp) != dataLen)
            goto write_error;
        closeSave();


        openSaveFile(4);    // OUTMONST_SAV
        loc->prev->map->fillMonsterTable(mons.table);
        if (! saveGameMonstersWrite(mons.table, fp))
            goto write_error;
        closeSave();
    }

    // Read the party back before anything is replaced.
    {
        basename = PARTY_SAV;
        fp = fopen(SAVE_PATH(PARTY_SAV, ".tmp"), "rb");
        if (! fp)
            goto open_error;
        SaveGame check;
        int ok = check.read(fp);
        fclose(fp);
        if (! ok || check.members != save.members ||
            check.moves != save.moves ||
            strcmp(check.players[0].name, save.players[0].name) != 0)
            goto check_error;
    }

    for (i = 0; i < GAME_SAVE_FILES; ++i) {
        if (! written[i])
            continue;
        string tmp = SAVE_PATH(gameSaveFiles[i], ".tmp");
        string dst = SAVE_PATH(gameSaveFiles[i], "");
        remove(dst.c_str());
        if (rename(tmp.c_str(), dst.c_str()) != 0) {
            basename = gameSaveFiles[i];
            goto check_error;
        }
        written[i] = false;
    }

    if (! legacyDungeonWrite(userPath)) {
        basename = "dngseen.sav";
        goto check_error;
    }

    // Steam Cloud Saves: the Steam release's DOS game gets the save too.
    if (xu4.settings->legacy.steamSaves && steamGameFilesUsed() &&
        ! steamSavesExport(userPath, (loc->context & CTX_DUNGEON) != 0))
        screenMessage("%cNot copied to Steam!%c\n", FG_YELLOW, FG_WHITE);

    if (xu4.settings->legacy.autosave)
        legacySaveDone(userPath);   // Keep a copy in the save history.
    return 1;

write_error:
    fclose(fp);
close_error:
check_error:
open_error:
    for (i = 0; i < GAME_SAVE_FILES; ++i) {
        if (written[i])
            remove(SAVE_PATH(gameSaveFiles[i], ".tmp"));
    }
    screenMessage("%cNot saved!%c (%s)\n", FG_YELLOW, FG_WHITE, basename);
    return 0;
#undef SAVE_PATH
#undef openSaveFile
#undef closeSave
}

/**
 * Sets the view mode.
 */
void gameSetViewMode(ViewMode newMode) {
    switch (newMode) {
        case VIEW_GEM:
        case VIEW_CUTSCENE:
        case VIEW_CUTSCENE_MAP:
            xu4.game->cutScene = true;
            break;
        default:
            xu4.game->cutScene = false;
            break;
    }

    c->location->viewMode = newMode;
}

/*
 * Frame Colour By Place: the blue of the border is tinted gold at a shrine
 * and grey in a dungeon, darker on each level down.  Returns the tint key
 * for where the party is (0 for the plain frame).
 */
static int borderTintKey()
{
    if (! xu4.settings->legacy.frameTint || ! c || ! c->location)
        return 0;
    const Location* loc = c->location;
    while (loc->prev && loc->map->type == Map::COMBAT)
        loc = loc->prev;
    switch (loc->map->type) {
        case Map::SHRINE:
            return 1;
        case Map::DUNGEON:
            return 2 + (loc->coords.z & 7);
    }
    return 0;
}

/*
 * Redraw the border frame tinted for the current place if it changed (or
 * always if force is true).
 */
void GameController::updateBorderTint(bool force)
{
    if (borderAttr)
        return;
    int key = borderTintKey();
    if (key == borderTintShown && ! force)
        return;
    borderTintShown = key;

    ImageInfo* info = xu4.imageMgr->get(BKGD_BORDERS);
    Image* dst = xu4.screenImage;
    if (! info || ! info->image || ! dst ||
        info->image->w != dst->w || info->image->h != dst->h)
        return;

    int tr, tg, tb;
    tintColour(key, tr, tg, tb);

    const RGBA* src = (const RGBA*) info->image->pixelData();
    RGBA* out = (RGBA*) dst->pixels;
    const int w = dst->w;
    const int skip = xu4.settings->mouseOptions.enabled ? 8 : 0;
    for (int y = 0; y < dst->h; ++y) {
        for (int x = 0; x < w; ++x) {
            const RGBA& p = src[y * w + x];
            if (p.r == 0 && p.g == 0 && p.b == 0)
                continue;       // Inside the frame.
            if (x < skip && y < skip)
                continue;       // The menu icon.
            RGBA& q = out[y * w + x];
            q = p;
            if (key && p.b > p.r + 40 && p.b > p.g + 40) {
                q.r = p.b * tr / 255;
                q.g = p.b * tg / 255;
                q.b = p.b * tb / 255;
            }
        }
    }

    // Things drawn over the frame.
    screenUpdateMoons();
    screenUpdateWind();
    c->stats->update();
}

void gameUpdateScreen() {
    if (xu4.game)
        xu4.game->updateBorderTint(false);
    switch (c->location->viewMode) {
    case VIEW_NORMAL:
    case VIEW_CUTSCENE_MAP:
        screenUpdate(&xu4.game->mapArea, true, false);
        break;
    case VIEW_GEM:
        screenGemUpdate();
        break;
    case VIEW_DUNGEON:
        screenUpdate(&xu4.game->mapArea, true, false);
        break;
    case VIEW_CUTSCENE: /* the screen updates will be handled elsewhere */
        break;
    case VIEW_MIXTURES: /* still testing */
        break;
    default:
        ASSERT(0, "invalid view mode: %d", c->location->viewMode);
    }
}

void GameController::setMap(Map *map, bool saveLocation, const Portal *portal, TurnController *turnCompleter) {
    EventHandler::sceneBreak();
    if (map->type == Map::CITY || map->type == Map::DUNGEON)
        legacyPlaceVisited(map->id);
    int viewMode;
    LocationContext context;
    int activePlayer = c->party->getActivePlayer();
    Coords coords;

    if (!turnCompleter)
        turnCompleter = this;

    if (portal)
        coords = portal->start;
    else
        coords = Coords(map->width / 2, map->height / 2);

    /* If we don't want to save the location, then just return to the previous location,
       as there may still be ones in the stack we want to keep */
    if (!saveLocation)
        exitToParentMap();

    switch (map->type) {
    case Map::WORLD:
        context = CTX_WORLDMAP;
        viewMode = VIEW_NORMAL;
        break;
    case Map::DUNGEON:
        context = CTX_DUNGEON;
        viewMode = VIEW_DUNGEON;
        if (portal)
            c->saveGame->orientation = DIR_EAST;
        screenMakeDungeonView();
        break;
    case Map::COMBAT:
        context = CTX_COMBAT;
        viewMode = VIEW_NORMAL;
        activePlayer = -1; /* different active player for combat, defaults to 'None' */
        break;
    case Map::SHRINE:
        context = CTX_SHRINE;
        viewMode = VIEW_NORMAL;
        break;
    case Map::CITY:
    default:
        context = CTX_CITY;
        viewMode = VIEW_NORMAL;
        break;
    }
    c->location = new Location(coords, map, viewMode, context, turnCompleter, c->location);
    c->party->setActivePlayer(activePlayer);

    if (isCity(map)) {
        City *city = dynamic_cast<City*>(map);
        city->addPeople();
    }

    gameStampCommandTime();     // Restart turn Pass timer.
}

/**
 * Exits the current map and location and returns to its parent location
 * This restores all relevant information from the previous location,
 * such as the map, map position, etc. (such as exiting a city)
 */
int GameController::exitToParentMap() {
    EventHandler::sceneBreak();
    Location* loc = c->location;
    if (loc && loc->prev) {
        Map* currentMap = loc->map;
        Map* prevMap = loc->prev->map;

        // Create the balloon for Hythloth
        if (currentMap->id == MAP_HYTHLOTH)
            createBalloon(prevMap);

        // free map info only if previous location was on a different map
        if (prevMap != currentMap) {
            currentMap->annotations.clear();
            currentMap->clearObjects();

            // Dungeons reset on exit.
            if (isDungeon(currentMap))
                static_cast<Dungeon *>(currentMap)->unloadRooms();

            /* quench the torch of we're on the world map */
            if (prevMap->isWorldMap())
                c->party->quenchTorch();
        }

        locationFree(&c->location);
        gameStampCommandTime();     // Restart turn Pass timer.

        // Autosave on coming out of a place onto the world map.
        if (prevMap != currentMap && prevMap->isWorldMap() &&
            currentMap->type != Map::COMBAT)
            legacyAutosave();
        if (moduleSwitchPending && moduleSwitchReady())
            moduleSwitchNow();
        return 1;
    }
    return 0;
}

static void gameKillParty() {
    for (int i = 0; i < c->party->size(); i++) {
        PartyMember* pc = c->party->member(i);
        pc->setHp(0);
        pc->setStatus(STAT_DEAD);
    }
    deathStart(5);
}

/**
 * Return true if the party perishes at sea without a vessel.
 */
static void gameCheckDrowning() {
    if (collisionOverride)
        return;

    const Location* loc = c->location;
    if (c->transportContext == TRANSPORT_FOOT &&
          loc->map->tileTypeAt(loc->coords, WITHOUT_OBJECTS)->isSailable() &&
        ! loc->map->tileTypeAt(loc->coords, WITH_GROUND_OBJECTS)->isShip() &&
        ! loc->map->getValidMoves(loc->coords, c->party->getTransport()))
    {
        screenMessage("\nTrapped at sea without thy ship, thou dost drown!\n\n");
        gameKillParty();
    }
}

/**
 * Terminates a game turn.  This performs the post-turn housekeeping
 * tasks like adjusting the party's food, incrementing the number of
 * moves, etc.
 */
void GameController::finishTurn() {
    gameStampCommandTime();

    while (xu4.stage == StagePlay) {
        Map* map = c->location->map;

        /* adjust food and moves */
        c->party->endTurn();

        /* count down the aura, if there is one */
        c->aura.passTurn();

        gameCheckDrowning();

        screenUpdate(&this->mapArea, true, false);
        screenWait(1);

        /* Creatures cannot spawn, move or attack while the avatar is on the balloon */
        if (!c->party->isFlying()) {

            // apply effects from tile avatar is standing on
            c->party->applyEffect(ALL_PLAYERS, map, map->tileTypeAt(c->location->coords, WITH_GROUND_OBJECTS)->getEffect());

            // Move creatures and see if something is attacking the avatar
            Creature* attacker = map->moveObjects(c->location->coords);

            // Something's attacking!  Start combat!
            if (attacker && ! c->party->isDead()) {
                gameCreatureAttack(attacker);
                return;
            }

            // cleanup old creatures and spawn new ones
            creatureCleanup();
            checkRandomCreatures();
            checkBridgeTrolls();
        }

        /* update map annotations */
        map->annotations.passTurn();

        if (!c->party->isImmobilized())
            break;

        if (c->party->isDead()) {
            deathStart(0);
            return;
        } else {
            screenMessage("Zzzzzz\n");
            EventHandler::wait_msecs(166);  // Four video frames at 24 fps.
        }
    }

    if (c->location->context == CTX_DUNGEON) {
        Dungeon *dungeon = dynamic_cast<Dungeon *>(c->location->map);
        if (! c->party->burnTorch())
            screenMessage("It's Dark!\n");

        /* handle dungeon traps */
        if (dungeon->currentToken() == DUNGEON_TRAP) {
            dungeonHandleTrap((TrapType)dungeon->currentSubToken());
            // a little kludgey to have a second test for this
            // right here.  But without it you can survive an
            // extra turn after party death and do some things
            // that could cause a crash, like Hole up and Camp.
            if (c->party->isDead()) {
              deathStart(0);
              return;
            }
        }
    }


    if (moduleSwitchPending && moduleSwitchReady()) {
        moduleSwitchNow();
        return;
    }
    gameApplyGraphics();

    /* draw a prompt */
    screenPrompt();
}

/**
 * Show an attack flash at x, y on the current map.
 * This is used for 'being hit' or 'being missed'
 * by weapons, cannon fire, spells, etc.
 */
void GameController::flashTile(const Coords &coords, MapTile tile, int frames) {
#ifdef GPU_RENDER
    int fx = xu4.game->mapArea.showEffect(coords, tile.id);
#else
    Map* map = c->location->map;
    map->annotations.add(coords, tile, true);
    screenTileUpdate(&xu4.game->mapArea, coords);
    screenUploadToGPU();
#endif

    EventHandler::wait_msecs(frames * 1000 /
                             xu4.settings->screenAnimationFramesPerSecond);

#ifdef GPU_RENDER
    xu4.game->mapArea.removeEffect(fx);
#else
    map->annotations.remove(coords, tile);
    screenTileUpdate(&xu4.game->mapArea, coords);
#endif
}

void GameController::flashTile(const Coords &coords, Symbol tilename, int timeFactor) {
    const Tile *tile = Tileset::findTileByName(tilename);
    ASSERT(tile, "no tile named '%s' found in tileset", xu4.config->symbolName(tilename));
    flashTile(coords, MapTile(tile->getId()), timeFactor);
}

void GameController::gameNotice(int sender, void* eventData, void* user) {
    if (sender == SENDER_LOCATION)
    {
        MoveEvent* ev = (MoveEvent*) eventData;
        switch (ev->location->map->type) {
        case Map::DUNGEON:
            ((GameController*) user)->avatarMovedInDungeon(*ev);
            break;

        case Map::COMBAT:
            // FIXME: let the combat controller handle it
            dynamic_cast<CombatController *>(xu4.eventHandler->getController())->movePartyMember(*ev);
            break;

        default:
            ((GameController*) user)->avatarMoved(*ev);
            break;
        }
    }
    else if (sender == SENDER_PARTY)
    {
        // Provide feedback to user after a party event happens.
        PartyEvent* ev = (PartyEvent*) eventData;
        switch (ev->type) {
        case PartyEvent::LOST_EIGHTH:
            // inform a player he has lost zero or more eighths of avatarhood.
            screenMessage("\n %cThou hast lost\n  an eighth!%c\n",
                          FG_YELLOW, FG_WHITE);
            break;

        case PartyEvent::ADVANCED_LEVEL:
            screenMessage("\n%c%s\nThou art now Level %d%c\n", FG_YELLOW,
                    ev->player->getName(),
                    ev->player->getRealLevel(), FG_WHITE);
            if (! musicJingle(MUSIC_LEVEL_UP))
                gameSpellEffect('r', -1, SOUND_MAGIC); // Same as resurrect spell
            break;

        case PartyEvent::STARVING:
        {
            int pcMask = 0;

            screenMessage("\n%cStarving!!!%c\n", FG_YELLOW, FG_WHITE);
            soundPlay(SOUND_NPC_STRUCK);

            // 2 damage to each party member for starving!  The Mild
            // starvation rule stops at half hit points, None does no harm.
            uint8_t rule = xu4.settings->legacy.starvation;
            for (int i = 0; rule != Starve_None && i < c->saveGame->members; i++) {
                int damage = 2;
                if (rule == Starve_Mild) {
                    const SaveGamePlayerRecord& pr = c->saveGame->players[i];
                    int floor = pr.hpMax / 2;
                    if (pr.hp - damage < floor)
                        damage = pr.hp - floor;
                    if (damage <= 0)
                        continue;
                }
                if (c->party->member(i)->applyDamage(c->location->map, damage))
                    pcMask |= 1 << i;
            }

            if (pcMask)
                c->stats->flashPlayers(pcMask);
        }
            break;

        default:
            break;
        }
    }
}

static void gameSpellCastSfx(int spell, int caster, int subject, int spellMp) {
    /* recalculate spell speed - based on 5/sec */
    const float MP_OF_LARGEST_SPELL = 45;
    int time = int(10000.0 / xu4.settings->spellEffectSpeed  *
                   spellMp / MP_OF_LARGEST_SPELL);
    soundPlay(SOUND_PREMAGIC_MANA_JUMBLE, time);
    EventHandler::wait_msecs(time);

    gameSpellEffect(spell, subject, SOUND_MAGIC);
}

static void gameSpellCastVoc(int spell, int caster, int subject, int spellMp) {
    PartyMember* pc = c->party->member(caster);
    const int spellCount = 26;
    int s0 = spell - 'a';
    if(s0 < spellCount) {
        if (pc->getSex() == SEX_MALE)
            s0 += spellCount;
        soundSpeakLine(VOICE_SPELL, s0, true);
    }

    gameSpellEffect(spell, subject, SOUND_MAGIC);
}

void gameSpellEffect(int spell, int player, Sound sound) {

    int playLimit, time;

    if (sound == SOUND_MAGIC && xu4.game->uniqueSpellSounds) {
        sound = Sound(SOUND_SPELL_A + spell - 'a');
        time = soundDuration(sound);
        playLimit = -1;
    } else {
        time = xu4.settings->spellEffectSpeed * 800 /
               xu4.settings->gameCyclesPerSecond;
        playLimit = time;
    }
    soundPlay(sound, playLimit);

    if (player >= 0)
        c->stats->highlightPlayer(player);

    // Invert the screen while the sound plays (Effects Don't Stop Play:
    // only briefly, the sound playing on).
    if (xu4.settings->legacy.quickFx && time > 150)
        time = 150;
    gameUpdateScreen();
    xu4.game->mapArea.highlight(0, 0, xu4.game->mapArea.width,
                                    xu4.game->mapArea.height);
    EventHandler::wait_msecs(time);
    xu4.game->mapArea.unhighlight();

    if (player >= 0)
        c->stats->highlightPlayer(-1);

    if (spell == 't') {     // Tremor
        gameUpdateScreen();
        soundPlay(SOUND_RUMBLE);
        screenShake(8);
    }
}

static int8_t lastSpell[8] = {-1, -1, -1, -1, -1, -1, -1, -1};

/*
 * The spell a party member cast last in this session, or -1.
 */
int gameLastSpell(int member) {
    return (member >= 0 && member < 8) ? lastSpell[member] : -1;
}

void gameCastSpell(unsigned int spell, int caster, int param) {
    SpellCastError spellError;
    const char* msg;

    if (caster >= 0 && caster < 8)
        lastSpell[caster] = spell;

    if (! spellCast(spell, caster, param, &spellError, true)) {
        msg = spellGetErrorMessage(spell, spellError);
        if (msg)
            screenMessage(msg);
    }
}

void gameBadCommand() {
    soundPlay(SOUND_ERROR);
    screenMessage("%cBad command%c\n", FG_GREY, FG_WHITE);
}

/*
 * Guess from the character's surroundings etc, what action is wanted.
 */
static int smartEnterKey() {
    int key = U4_ENTER;

    /* Attempt to guess based on the character's surroundings etc, what
       action they want */

    /* Do they want to board something? */
    if (c->transportContext == TRANSPORT_FOOT) {
        const Object* obj =
                    c->location->map->objectAt(c->location->coords);
        if (obj) {
            const Tile* tile = obj->tile.getTileType();
            if (tile->isShip() ||
                tile->isHorse() ||
                tile->isBalloon())
            key = 'b';
        }
    }
    /* Klimb/Descend Balloon */
    else if (c->transportContext == TRANSPORT_BALLOON) {
        if (c->party->isFlying())
            key = 'd';
        else {
            key = 'k';
        }
    }
    /* X-it transport */
    else key = 'x';

    /* Klimb? */
    if ((c->location->map->portalAt(c->location->coords, ACTION_KLIMB) != NULL))
        key = 'k';
    /* Descend? */
    else if ((c->location->map->portalAt(c->location->coords, ACTION_DESCEND) != NULL))
        key = 'd';

    if (c->location->context == CTX_DUNGEON) {
        Dungeon *dungeon = static_cast<Dungeon *>(c->location->map);
        bool up = dungeon->ladderUpAt(c->location->coords);
        bool down = dungeon->ladderDownAt(c->location->coords);
        if (up && down) {
            key = 'k'; // This is consistent with the previous code. Ideally, I would have a UI here as well.
        } else if (up) {
            key = 'k';
        } else {
            key = 'd';
        }
    }

    /* Enter? */
    if (c->location->map->portalAt(c->location->coords, ACTION_ENTER) != NULL)
        key = 'e';

    /* Get Chest? */
    if (!c->party->isFlying()) {
        const Tile* tile;
        tile = c->location->map->tileTypeAt(c->location->coords, WITH_GROUND_OBJECTS);
        if (tile->isChest())
            key = 'g';
    }

    /* None of these? Default to search */
    return (key == U4_ENTER) ? 's' : key;
}

/*
 * Quit from the SMS style action menu, so a gamepad alone can end the game.
 */
static void smsQuitMenu() {
    const char* items[3];
    int n = 0;
    bool canSave = (c->location->context & CTX_CAN_SAVE_GAME) != 0;
    if (canSave)
        items[n++] = "Save and Quit";
    items[n++] = "Quit, no Save";
    items[n++] = "Cancel";

    // Without a save the cursor starts on Cancel.
    int pick = EventHandler::chooseItem(items, n, canSave ? 0 : n - 1);
    if (pick < 0 || pick == n - 1)
        return;
    if (canSave && pick == 0) {
        screenMessage("Saving...\n%d moves\n", c->saveGame->moves);
        gameSave(xu4.settings->getUserPath().c_str());
    }
    musicFadeOut(500);
    xu4.eventHandler->quitGame();
}

/*
 * The SMS style action menu.  The guessed action comes first, followed by
 * the other commands which make sense here.  Talk is moved to the top when
 * someone is in reach, unless the guess is a real one for this spot (Klimb,
 * Enter, a chest...).  View Map, Save Game & Quit Game come last.  Returns the command key,
 * or -1 if the menu was cancelled.
 */
#define QUIT_KEY    -2
#define MAP_KEY     -3
#define HEAL_KEY    -4
#define JOURNAL_KEY -5
#define LIGHT_KEY   -6
#define OPEN_KEY    -7
#define CAST_DONE_KEY 0x1f   // A command already done; just end the turn.

/*
 * Show the quest journal in the document reader.
 */
/*
 * Show a book of the document reader, or the book last read if book is -1.
 */
static DocReader* docReader() {
    static DocReader* reader = NULL;
    if (! reader)
        reader = new DocReader;
    return reader;
}

void gameShowBook(int book) {
    DocReader* reader = docReader();
    if (book >= 0)
        reader->showBook(book);
    xu4.eventHandler->runController(reader);
}

/*
 * Show the entry of the Book of Mystic Wisdom for a spell or reagent.
 */
void gameShowWisdom(const char* name) {
    DocReader* reader = docReader();
    reader->showEntry(DOC_WISDOM, name);
    xu4.eventHandler->runController(reader);
}

void gameShowJournal() {
    gameShowBook(DocReader::BOOK_JOURNAL);
}

/*
 * Cast the spell picked by the heal shortcut.  Returns ' ' so that the
 * turn ends (as a Pass that prints nothing).
 */
static void moveMessage(const char* fmt, const char* dir,
                        const char* follow);

static int castHealShortcut(int spell, int caster, int subject) {
    screenMessage("Cast Spell!\n%s: %s\n%s on %s\n",
                  c->saveGame->players[caster].name, spellGetName(spell),
                  spellGetName(spell), c->saveGame->players[subject].name);
    gameCastSpell(spell, caster, subject);
    return CAST_DONE_KEY;
}

// Experience On Ztats: the action menu's keys & the view to go back to.
static const int* actionMenuKeys;
static StatsView actionMenuView;

static void actionMenuHighlight(int sel) {
    StatsView want = (actionMenuKeys[sel] == 'z') ? STATS_EXPERIENCE
                                                  : actionMenuView;
    if (c->stats->getView() != want)
        c->stats->setView(want);
}

static int smsActionMenu() {
    struct Action {
        int key;
        const char* name;
    };
    static const Action actions[] = {
        {'t', "Talk"},      {'s', "Search"},    {'g', "Get Chest"},
        {'o', "Open Door"}, {'j', "Jimmy Lock"},{'c', "Cast Spell"},
        {'u', "Use Item"},  {'r', "Ready"},     {'w', "Wear"},
        {'a', "Attack"},    {'f', "Fire"},      {'b', "Board"},
        {'x', "Exit Craft"},{'k', "Klimb"},     {'d', "Descend"},
        {'e', "Enter"},     {'i', "Ignite"},    {'p', "Peer at Gem"},
        {'l', "Locate"},    {'h', "Hole Up"},   {'m', "Mix Reagents"},
        {'n', "New Order"}, {'y', "Yell"},      {'z', "Ztats"},
        {MAP_KEY, "View Map"},      {JOURNAL_KEY, "Journal"},
        {'q', "Save Game"}, {QUIT_KEY, "Quit Game"}
    };
    const int count = sizeof(actions) / sizeof(Action);
    const SaveGame* sg = c->saveGame;
    LocationContext ctx = c->location->context;
    bool dungeon = (ctx == CTX_DUNGEON);
    bool foot = (c->transportContext == TRANSPORT_FOOT);
    int guess = smartEnterKey();
    bool ladderUp = false, ladderDown = false;
    if (dungeon) {
        Dungeon* dng = static_cast<Dungeon *>(c->location->map);
        ladderUp = dng->ladderUpAt(c->location->coords);
        ladderDown = dng->ladderDownAt(c->location->coords);
        if ((guess == 'k' && ! ladderUp) || (guess == 'd' && ! ladderDown))
            guess = 's';
    }
    // Talk goes first when it reaches someone and the guess is only the
    // fallback (Search on foot, Exit Craft when riding).
    int second = 0;
    if (! dungeon && canTalkNearby()) {
        if (guess == 's' || guess == 'x') {
            second = guess;
            guess = 't';
        } else
            second = 't';
    }
    const char* items[count + 4];
    int keys[count + 4];
    int n = 0;

    const LegacyOptions& lo = xu4.settings->legacy;

    // Light In The Dark: in a dark dungeon, a torch or the Light spell
    // comes first.
    const int SP_LIGHT = 'l' - 'a';
    int lightCaster = -1;
    if (lo.lightFirst && dungeon && sg->torchduration == 0) {
        if (sg->torches > 0) {
            if (guess != 'i') {
                if (second == 0)
                    second = guess;
                guess = 'i';
            }
        } else if (sg->mixtures[SP_LIGHT] > 0) {
            int need = spellGetRequiredMP(SP_LIGHT);
            for (int i = 0; i < c->party->size(); ++i) {
                PartyMember* pm = c->party->member(i);
                if (! pm->isDisabled() && pm->getMp() >= need &&
                    (lightCaster < 0 ||
                     pm->getMp() > c->party->member(lightCaster)->getMp()))
                    lightCaster = i;
            }
            if (lightCaster >= 0) {
                items[n] = "Cast Light";
                keys[n++] = LIGHT_KEY;
            }
        }
    }

    // Counts In Action Menu: how many torches, gems & keys are left.
    char torchName[24], gemName[24], keyName[24];
    // (The list is 14 characters wide.)
    snprintf(torchName, sizeof(torchName), "Ignite x%d", sg->torches);
    snprintf(gemName, sizeof(gemName), "Peer at Gem x%d", sg->gems);
    snprintf(keyName, sizeof(keyName), "Jimmy Lock x%d", sg->keys);

    // Heal In Action Menu: a heal or cure for whoever needs it most.
    int healSpell, healCaster, healSubject;
    char healName[24];
    if (xu4.settings->legacy.healShortcut &&
        legacyHealShortcut(&healSpell, &healCaster, &healSubject, -1)) {
        snprintf(healName, sizeof(healName), "Cast %s",
                 spellGetName(healSpell));
        items[n] = healName;
        keys[n++] = HEAL_KEY;
    }

    for (int pass = 0; pass < 3; ++pass) {
        for (int i = 0; i < count; ++i) {
            int k = actions[i].key;
            if (pass == 0) {
                if (k != guess)
                    continue;
            } else if (pass == 1) {
                if (k != second)
                    continue;
            } else {
                if (k == guess || k == second)
                    continue;
                bool show;
                switch (k) {
                case 't': case 'o': case 'j': case 'a':
                    show = ! dungeon;
                    break;
                case 'g':
                    show = false;   // Only offered when standing on a chest.
                    break;
                case 'f':
                    show = (c->transportContext == TRANSPORT_SHIP);
                    break;
                case 'b':
                    show = foot && ! dungeon;
                    break;
                case 'x':
                    show = ! foot;
                    break;
                case 'k':
                    show = ladderUp || c->transportContext == TRANSPORT_BALLOON;
                    break;
                case 'd':
                    show = ladderDown || c->transportContext == TRANSPORT_BALLOON;
                    break;
                case 'e':
                    show = false;   // Only offered at an entrance.
                    break;
                case 'i':
                    show = dungeon;
                    break;
                case 'p':
                    show = (sg->gems > 0);
                    break;
                case 'l':
                    show = (sg->sextants > 0) && ! dungeon;
                    break;
                case 'n':
                    show = (c->party->size() > 1);
                    break;
                case 'y':
                    show = (c->transportContext == TRANSPORT_HORSE);
                    break;
                case 'q':
                    show = (ctx & CTX_CAN_SAVE_GAME) != 0;
                    break;
                default:
                    show = true;
                    break;
                }
                if (! show)
                    continue;
            }
            const char* name = actions[i].name;
            if (k == 'd' && c->transportContext == TRANSPORT_BALLOON)
                name = "Land";
            else if (k == 'k' && c->transportContext == TRANSPORT_BALLOON)
                name = "Ascend";
            else if (k == 'g' && lo.nameSteal &&
                     c->location->map->type == Map::CITY)
                name = "Steal Chest";   // Taking it costs virtue.
            else if (lo.menuCounts) {
                if (k == 'i')
                    name = torchName;
                else if (k == 'p')
                    name = gemName;
                else if (k == 'j')
                    name = keyName;
            }
            items[n] = name;
            keys[n] = k;
            ++n;
        }
    }

    // Spell Shortcuts: Cast Open after Get Chest, by whoever has the most
    // mana for it.
    const int SP_OPEN = 'o' - 'a';
    int openCaster = -1;
    if (lo.spellShortcuts) {
        for (int i = 0; i < n; ++i) {
            if (keys[i] != 'g')
                continue;
            openCaster = legacyBestCaster(SP_OPEN, -1);
            if (openCaster >= 0) {
                for (int j = n; j > i + 1; --j) {
                    items[j] = items[j - 1];
                    keys[j] = keys[j - 1];
                }
                items[i + 1] = "Cast Open";
                keys[i + 1] = OPEN_KEY;
                ++n;
            }
            break;
        }
    }

    int pick;
    if (lo.xpOnZtats) {
        actionMenuKeys = keys;
        actionMenuView = c->stats->getView();
        if (actionMenuView == STATS_EXPERIENCE)
            actionMenuView = STATS_PARTY_OVERVIEW;
        pick = EventHandler::chooseItem(items, n, 0, 8, NULL,
                                        actionMenuHighlight);
        c->stats->setView(actionMenuView);
    } else
        pick = EventHandler::chooseItem(items, n);
    if (pick < 0)
        return -1;
    if (keys[pick] == QUIT_KEY) {
        smsQuitMenu();
        return -1;
    }
    if (keys[pick] == MAP_KEY) {
        worldMapShow();
        return -1;
    }
    if (keys[pick] == JOURNAL_KEY) {
        gameShowJournal();
        return -1;
    }
    if (keys[pick] == HEAL_KEY)
        return castHealShortcut(healSpell, healCaster, healSubject);
    if (keys[pick] == OPEN_KEY) {
        screenMessage("Cast Spell!\n%s: %s\n",
                      c->saveGame->players[openCaster].name,
                      spellGetName(SP_OPEN));
        gameCastSpell(SP_OPEN, openCaster, 0);
        return CAST_DONE_KEY;
    }
    if (keys[pick] == LIGHT_KEY) {
        screenMessage("Cast Spell!\n%s: %s\n",
                      c->saveGame->players[lightCaster].name,
                      spellGetName(SP_LIGHT));
        gameCastSpell(SP_LIGHT, lightCaster, 0);
        return CAST_DONE_KEY;
    }
    return keys[pick];
}

/**
 * The main key handler for the game.  Interpretes each key as a
 * command - 'a' for attack, 't' for talk, etc.
 */
bool GameController::keyPressed(int key) {
    Settings& settings = *xu4.settings;
    bool valid = true;
    int endTurn = 1;

    EventHandler::smsMenus();   // Notice a gamepad being used.

    // Note prompts backed out of, for the Cancel Spends No Turn option.
    EventHandler::cancelArmed = true;
    int cancels = EventHandler::cancelCount;

    // The action menu: gamepad A, a tap on the party, or Tab when
    // Enter is the smart Enter key (otherwise Enter, with console menus).
    bool smartEnter = settings.enhancements &&
                      settings.enhancementsOptions.smartEnterKey;
    if (key == U4_ACTIONS || (key == U4_TAB && smartEnter) ||
        (key == U4_ENTER && ! smartEnter && EventHandler::smsMenus())) {
        key = smsActionMenu();
        if (key < 0)
            return true;
    }
    /* Translate context-sensitive action key into a useful command */
    else if ((key == U4_ENTER && smartEnter) || key == U4_SMART)
        key = smartEnterKey();

    if ((c->location->context & CTX_DUNGEON) && strchr("abefjlotxy", key))
        screenMessage("%cNot here!%c\n", FG_GREY, FG_WHITE);
    else
        switch (key) {

        case U4_UP:
        case U4_DOWN:
        case U4_LEFT:
        case U4_RIGHT:
            {
                /* move the avatar */
                StringId previous_map = c->location->map->fname;
                MoveResult retval = c->location->move(keyToDirection(key), true);

                /* horse doubles speed (make sure we're on the same map as the previous move first) */
                if (retval & (MOVE_SUCCEEDED | MOVE_SLOWED) &&
                    c->transportContext == TRANSPORT_HORSE &&
                    c->horseSpeed == HORSE_GALLOP) {
                    gameUpdateScreen(); /* to give it a smooth look of movement */
                    if (previous_map == c->location->map->fname) {
                        EventHandler::wait_msecs(166);
                        c->location->move(keyToDirection(key), false);
                    }
                }
                if (c->horseSpeed == HORSE_GALLOP_INTERRUPT)
                    c->horseSpeed = HORSE_GALLOP;

                endTurn = (retval & MOVE_END_TURN); /* let the movement handler decide to end the turn */
            }

            break;

        case U4_FKEY:
        case U4_FKEY+1:
        case U4_FKEY+2:
        case U4_FKEY+3:
        case U4_FKEY+4:
        case U4_FKEY+5:
        case U4_FKEY+6:
        case U4_FKEY+7:
            /* teleport to dungeon entrances! */
            if (settings.debug && (c->location->context & CTX_WORLDMAP) && (c->transportContext & TRANSPORT_FOOT_OR_HORSE))
            {
                int portal = 16 + (key - U4_FKEY); /* find dungeon portal */
                c->location->coords = c->location->map->portals[portal]->coords;
            }
            else valid = false;
            break;

        case U4_FKEY+8:
#if 1
            if (settings.debug && (c->location->context & CTX_WORLDMAP)) {
                setMap(xu4.config->map(MAP_DECEIT), 1, NULL);
                c->location->coords = Coords(1, 0, 7);
                c->saveGame->orientation = DIR_SOUTH;
            }
            else valid = false;
#else
            screenShake(8);
#endif
            break;

        case U4_FKEY+9:
            if (settings.debug && (c->location->context & CTX_WORLDMAP)) {
                setMap(xu4.config->map(MAP_DESPISE), 1, NULL);
                c->location->coords = Coords(3, 2, 7);
                c->saveGame->orientation = DIR_SOUTH;
            }
            else valid = false;
            break;

        case U4_FKEY+10:
            if (settings.debug && (c->location->context & CTX_WORLDMAP)) {
                setMap(xu4.config->map(MAP_DESTARD), 1, NULL);
                c->location->coords = Coords(7, 6, 7);
                c->saveGame->orientation = DIR_SOUTH;
            }
            else valid = false;
            break;

        case U4_FKEY+11:
            if (settings.debug) {
                screenMessage("Torch: %d\n", c->party->getTorchDuration());
                screenPrompt();
            }
            else valid = false;
            break;

        case 3:                     /* ctrl-C */
            if (settings.debug) {
                screenMessage("Cmd (h = help):");
                CheatMenuController cheatMenuController(this);
                xu4.eventHandler->pushController(&cheatMenuController);
                cheatMenuController.waitFor();
            }
            else valid = false;
            break;

        case 4:                     /* ctrl-D */
            if (settings.debug) {
                destroy();
            }
            else valid = false;
            break;

        case 8:                     /* ctrl-H */
            if (settings.debug) {
                /* Help! send me to Lord British (who conveniently is right around where you are)! */
                screenMessage("Help!\n");

                // Avoid having a horse stuck in the castle.
                if (c->transportContext == TRANSPORT_HORSE)
                    exitTransport();

                screenPrompt();
                setMap(xu4.config->map(MAP_CASTLE_LB2), 1, NULL);
                Coords& pos = c->location->coords;
                pos.x = 19;
                pos.y = 8;
                pos.z = 0;
            }
            else valid = false;
            break;

        case 22:                    /* ctrl-V */
            {
                if (settings.debug && c->location->context == CTX_DUNGEON) {
                    screenMessage("3-D view %s\n", screenToggle3DDungeonView() ? "on" : "off");
                    endTurn = 0;
                }
                else valid = false;
            }
            break;

        case ' ':
            moveMessage("%s", "Pass", NULL);
            break;

        case CAST_DONE_KEY:
            break;

        case '+':
        case '-':
        case U4_KEYPAD_ENTER:
            {
                int old_cycles = settings.gameCyclesPerSecond;
                if (key == '+' && ++settings.gameCyclesPerSecond > MAX_CYCLES_PER_SECOND)
                    settings.gameCyclesPerSecond = MAX_CYCLES_PER_SECOND;
                else if (key == '-' && --settings.gameCyclesPerSecond == 0)
                    settings.gameCyclesPerSecond = 1;
                else if (key == U4_KEYPAD_ENTER)
                    settings.gameCyclesPerSecond = DEFAULT_CYCLES_PER_SECOND;

                if (old_cycles != settings.gameCyclesPerSecond) {
                    xu4.eventHandler->setTimerInterval(1000 /
                                                settings.gameCyclesPerSecond);

                    if (settings.gameCyclesPerSecond == DEFAULT_CYCLES_PER_SECOND)
                        screenMessage("Speed: Normal\n");
                    else if (key == '+')
                        screenMessage("Speed Up (%d)\n", settings.gameCyclesPerSecond);
                    else screenMessage("Speed Down (%d)\n", settings.gameCyclesPerSecond);
                }
                else if (settings.gameCyclesPerSecond == DEFAULT_CYCLES_PER_SECOND)
                    screenMessage("Speed: Normal\n");
            }

            endTurn = false;
            break;

        /* handle music volume adjustments */
        case ',':
            // decrease the volume if possible
            screenMessage("Music: %d%s\n", musicVolumeDec(), "%");
            endTurn = false;
            break;
        case '.':
            // increase the volume if possible
            screenMessage("Music: %d%s\n", musicVolumeInc(), "%");
            endTurn = false;
            break;

        /* handle sound volume adjustments */
        case '<':
            // decrease the volume if possible
            screenMessage("Sound: %d%s\n", soundVolumeDec(), "%");
            soundPlay(SOUND_FLEE);
            endTurn = false;
            break;
        case '>':
            // increase the volume if possible
            screenMessage("Sound: %d%s\n", soundVolumeInc(), "%");
            soundPlay(SOUND_FLEE);
            endTurn = false;
            break;

        case 'a':
            attack();
            break;

        case 'b':
            board();
            break;

        case 'c':
            castSpell();
            break;

        case 'd':
            if (!usePortalAt(c->location, c->location->coords, ACTION_DESCEND)) {
                if (c->transportContext == TRANSPORT_BALLOON) {
                    screenMessage("Land Balloon\n");
                    if (!c->party->isFlying())
                        screenMessage("%cAlready Landed!%c\n", FG_GREY, FG_WHITE);
                    else if (c->location->map->tileTypeAt(c->location->coords, WITH_OBJECTS)->canLandBalloon()) {
                        c->saveGame->balloonstate = 0;
                        c->opacity = 1;
                    }
                    else screenMessage("%cNot Here!%c\n", FG_GREY, FG_WHITE);
                }
                else screenMessage("%cDescend what?%c\n", FG_GREY, FG_WHITE);
            }
            break;

        case 'e':
            if (!usePortalAt(c->location, c->location->coords, ACTION_ENTER)) {
                if (!c->location->map->portalAt(c->location->coords, ACTION_ENTER))
                    screenMessage("%cEnter what?%c\n", FG_GREY, FG_WHITE);
            }
            else endTurn = 0; /* entering a portal doesn't end the turn */
            break;

        case 'f':
            fire();
            break;

        case 'g':
            getChest();
            break;

        case 'h':
            // FIXME: The entire resting scene should not be run inside the
            // key handler.
            holeUp();
            break;

        case 'i':
            screenMessage("Ignite torch!\n");
            if (c->location->context == CTX_DUNGEON) {
                if (!c->party->lightTorch())
                    screenMessage("%cNone left!%c\n", FG_GREY, FG_WHITE);
            }
            else screenMessage("%cNot here!%c\n", FG_GREY, FG_WHITE);
            break;

        case 'j':
            jimmy();
            break;

        case 'k':
            if (!usePortalAt(c->location, c->location->coords, ACTION_KLIMB)) {
                if (c->transportContext == TRANSPORT_BALLOON) {
                    c->saveGame->balloonstate = 1;
                    c->opacity = 0;
                    screenMessage("Klimb altitude\n");
                } else
                    screenMessage("%cKlimb what?%c\n", FG_GREY, FG_WHITE);
            }
            break;

        case 'l':
            /* can't use sextant in dungeon or in combat */
            if (c->location->context & ~(CTX_DUNGEON | CTX_COMBAT)) {
                if (c->saveGame->sextants >= 1)
                    screenMessage("Locate position\nwith sextant\n Latitude: %c'%c\"\nLongitude: %c'%c\"\n",
                                  c->location->coords.y / 16 + 'A', c->location->coords.y % 16 + 'A',
                                  c->location->coords.x / 16 + 'A', c->location->coords.x % 16 + 'A');
                else
                    screenMessage("%cLocate position with what?%c\n", FG_GREY, FG_WHITE);
            }
            else screenMessage("%cNot here!%c\n", FG_GREY, FG_WHITE);
            break;

        case 'm':
            mixReagents();
            break;

        case 'n':
            newOrder();
            break;

        case 'o':
            opendoor();
            break;

        case 'p':
            peer();
            break;

        case 'q':
            screenMessage("Quit & Save...\n%d moves\n", c->saveGame->moves);
            if (c->location->context & CTX_CAN_SAVE_GAME) {
                gameSave(xu4.settings->getUserPath().c_str());
                screenMessage("Press Alt-x to quit\n");
            }
            else screenMessage("%cNot here!%c\n", FG_GREY, FG_WHITE);

            break;

        case 'r':
            readyWeapon();
            break;

        case 's':
            if (c->location->context == CTX_DUNGEON)
                dungeonSearch();
            else if (c->party->isFlying())
                screenMessage("Searching...\n%cDrift only!%c\n", FG_GREY, FG_WHITE);
            else {
                screenMessage("Searching...\n");

                const ItemLocation *item = itemAtLocation(c->location->map, c->location->coords);
                if (item) {
                    if (*item->isItemInInventory != NULL && (*item->isItemInInventory)(item->data))
                        screenMessage("%cNothing Here!%c\n", FG_GREY, FG_WHITE);
                    else {
                        if (item->name)
                            screenMessage("You find...\n%s!\n", item->name);
                        (*item->putItemInInventory)(item->data);
                    }
                } else
                    screenMessage("%cNothing Here!%c\n", FG_GREY, FG_WHITE);
            }

            break;

        case 't':
            talk();
            break;

        case 'u': {
            screenMessage("Use which item:\n");
            if (settings.enhancements) {
                /* a little xu4 enhancement: show items in inventory when prompted for an item to use */
                c->stats->setView(STATS_ITEMS);
            }
            itemUse(itemReadName());
            if (settings.enhancements)
                c->stats->setView(STATS_PARTY_OVERVIEW);
            break;
        }

        case 'v':
            if (musicToggle())
                screenMessage("Volume On!\n");
            else
                screenMessage("Volume Off!\n");
            endTurn = false;
            break;

        case 'w':
            wearArmor();
            break;

        case 'x':
            exitTransport();
            break;

        case 'y':
            screenMessage("Yell ");
            if (c->transportContext == TRANSPORT_HORSE) {
                if (c->horseSpeed == 0) {
                    screenMessage("Giddyup!\n");
                    c->horseSpeed = HORSE_GALLOP;
                } else {
                    screenMessage("Whoa!\n");
                    c->horseSpeed = 0;
                }
            } else
                screenMessage("%cWhat?%c\n", FG_GREY, FG_WHITE);
            break;

        case 'z':
            ztatsFor();
            break;

        case 'c' + U4_ALT:
            if (settings.debug && c->location->map->isWorldMap()) {
                /* first teleport to the abyss */
                c->location->coords.x = 0xe9;
                c->location->coords.y = 0xe9;
                setMap(xu4.config->map(MAP_ABYSS), 1, NULL);
                /* then to the final altar */
                c->location->coords.x = 7;
                c->location->coords.y = 7;
                c->location->coords.z = 7;
            }
            break;

        case 'h' + U4_ALT: {

            screenMessage("Key Reference:\n"
                          "Arrow Keys: Move\n"
                          "a: Attack\n"
                          "b: Board\n"
                          "c: Cast Spell\n"
                          "d: Descend\n"
                          "e: Enter\n"
                          "f: Fire Cannons\n"
                          "g: Get Chest\n"
                          "h: Hole up\n"
                          "i: Ignite torch\n"
                          "(more)");

            EventHandler::waitAnyKey();

            screenMessage("\n"
                          "j: Jimmy lock\n"
                          "k: Klimb\n"
                          "l: Locate\n"
                          "m: Mix reagents\n"
                          "n: New Order\n"
                          "o: Open door\n"
                          "p: Peer at Gem\n"
                          "q: Quit & Save\n"
                          "r: Ready weapon\n"
                          "s: Search\n"
                          "t: Talk\n"
                          "(more)");

            EventHandler::waitAnyKey();

            screenMessage("\n"
                          "u: Use Item\n"
                          "v: Volume On/Off\n"
                          "w: Wear armour\n"
                          "x: eXit\n"
                          "y: Yell\n"
                          "z: Ztats\n"
                          "Space: Pass\n"
                          ",: - Music Vol\n"
                          ".: + Music Vol\n"
                          "<: - Sound Vol\n"
                          ">: + Sound Vol\n"
                          "(more)");

            EventHandler::waitAnyKey();

            screenMessage("\n"
                          "Alt-Q: Main Menu\n"
                          "Alt-J: Journal\n"
                          "Alt-V: Version\n"
                          "Alt-X: Quit\n"
                          "\n"
                          "\n"
                          "\n"
                          "\n"
                          "\n"
                          "\n"
                          "\n"
                          );
            screenPrompt();
            break;
        }

        case 'q' + U4_ALT:
            {
                // TODO - implement loop in main() and let quit fall back to there
                // Quit to the main menu
                endTurn = false;

                screenMessage("Quit to menu?");
                char choice = EventHandler::readChoice("yn \n\033");
                if (choice != 'y') {
                    screenMessage("\n");
                    break;
                }

                xu4.eventHandler->setScreenUpdate(NULL);

                // Fade out the music and hide the cursor
                // before returning to the menu.
                musicFadeOut(1000);
                screenHideCursor();

                xu4.stage = StageIntro;
                xu4.eventHandler->setControllerDone();
            }
            break;

        case 'v' + U4_ALT:
            screenMessage("XU4 %s\n", VERSION);
            endTurn = false;
            break;

        case 'j' + U4_ALT:
            gameShowJournal();
            endTurn = false;
            break;

        // Turn sound effects on/off
        case 's' + U4_ALT:
            // FIXME: there's probably a more intuitive key combination for this
            settings.soundVol = !settings.soundVol;
            screenMessage("Sound FX %s!\n", settings.soundVol ? "on" : "off");
            endTurn = false;
            break;

        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
            if (settings.enhancements && settings.enhancementsOptions.activePlayer)
                gameSetActivePlayer(key - '1');
            else
                gameBadCommand();

            endTurn = 0;
            break;

        default:
            valid = false;
            break;
        }

    EventHandler::cancelArmed = false;
    if (valid && endTurn && settings.legacy.freeCancel &&
        EventHandler::cancelCount != cancels) {
        screenMessage("%cCancelled%c\n", FG_GREY, FG_WHITE);
        endTurn = 0;
    }

    if (valid && endTurn) {
        if (xu4.eventHandler->getController() == xu4.game)
            c->location->turnCompleter->finishTurn();
    }
    else if (!endTurn) {
        /* if our turn did not end, then manually redraw the text prompt */
        screenPrompt();
    }

    return valid || EventHandler::defaultKeyHandler(key);
}

/*
 * Turn a tap on the map at screen pixel x,y into a key: the direction from
 * the party (or the current fighter in combat) toward the tap, or
 * U4_ACTIONS (U4_SMART on Android & web outside combat) when the party
 * itself is tapped.  In the dungeon the directions are
 * forward, back and turn.  Returns 0 if x,y is not on the map or its
 * border.
 */
int gameTapKey(int x, int y) {
    // The border around the map counts as well, so that a fighter on the
    // edge of a combat map can be moved off it to flee.
    x -= BORDER_WIDTH;
    y -= BORDER_HEIGHT;
    if (x < -BORDER_WIDTH || y < -BORDER_HEIGHT ||
        x >= VIEWPORT_W * TILE_WIDTH + BORDER_WIDTH ||
        y >= VIEWPORT_H * TILE_HEIGHT + BORDER_HEIGHT)
        return 0;

    // Large maps are centered on the party; small ones (combat) are not.
    int ox = VIEWPORT_W / 2;
    int oy = VIEWPORT_H / 2;
    const Location* loc = c ? c->location : NULL;
    if (loc && (loc->context & CTX_COMBAT) &&
        loc->map->width <= VIEWPORT_W && loc->map->height <= VIEWPORT_H) {
        const PartyMember* pm =
            static_cast<CombatController*>(loc->turnCompleter)
                ->getCurrentPlayer();
        if (pm) {
            ox = pm->coords.x;
            oy = pm->coords.y;
        }
    }

    // Tile column & row, rounding down for the border (negative x, y).
    int dx = (x + TILE_WIDTH) / TILE_WIDTH - 1 - ox;
    int dy = (y + TILE_HEIGHT) / TILE_HEIGHT - 1 - oy;
    if (dx == 0 && dy == 0) {
#if defined(ANDROID) || defined(__EMSCRIPTEN__)
        // On a touch screen the party does the obvious thing, like the
        // smart Enter key (the message area opens the action menu).
        if (! (loc && (loc->context & CTX_COMBAT)))
            return U4_SMART;
#endif
        return U4_ACTIONS;
    }
    if (abs(dx) > abs(dy))
        return (dx < 0) ? U4_LEFT : U4_RIGHT;
    return (dy < 0) ? U4_UP : U4_DOWN;
}

/*
 * Handle a pointer event for the map views (exploring and combat).
 * Tapping the map moves toward the tap, and holding it down keeps moving
 * (dragging steers).  Tapping the party, or the message area, opens the
 * action menu; tapping the party list shows the Ztats.  The menu icon in
 * the top left corner opens the xu4 menu.
 * Returns the command key for a tap, or 0.
 */
static bool tapRepeats(int key) {
    // In combat each fighter gets one move.
    if (keyToDirection(key) == DIR_NONE ||
        (c->location->context & CTX_COMBAT))
        return false;
    // Don't keep turning around in the dungeon.
    if ((c->location->map->flags & FIRST_PERSON) &&
        (key == U4_LEFT || key == U4_RIGHT))
        return false;
    return true;
}

int gameTapCommand(Controller* con, const InputEvent* ev) {
    EventHandler* eh = xu4.eventHandler;
    int x, y, key;

    switch (ev->type) {
    case IE_MOUSE_RELEASE:
        eh->setPointerRepeat(con, 0);
        break;

    case IE_MOUSE_MOVE:
        if (eh->pointerHeld(con)) {
            EventHandler::pointerPos(ev, &x, &y);
            key = gameTapKey(x, y);
            if (tapRepeats(key))
                eh->setPointerRepeat(con, key, 0);
        }
        break;

    case IE_MOUSE_PRESS:
        if (! EventHandler::pointerTap(ev, &x, &y))
            break;
        if (x < MENU_ICON_TAP && y < MENU_ICON_TAP) {
            xu4_selectGame();
            break;
        }
        key = gameTapKey(x, y);
        if (key) {
            if (tapRepeats(key))
                eh->setPointerRepeat(con, key);
            return key;
        }
        if (x >= TEXT_AREA_X * CHAR_WIDTH) {
            if (y >= TEXT_AREA_Y * CHAR_HEIGHT)
                return U4_ACTIONS;
            if (y >= STATS_AREA_Y * CHAR_HEIGHT &&
                y < (STATS_AREA_Y + STATS_AREA_HEIGHT) * CHAR_HEIGHT)
                return 'z';
        }
        break;
    }
    return 0;
}

bool GameController::inputEvent(const InputEvent* ev) {
    if (! xu4.settings->mouseOptions.enabled)
        return false;

    if (ev->type == IE_MOUSE_MOVE) {
        // The arrow cursors show which way a click moves.
        const MouseArea* area = xu4.eventHandler->mouseAreaForPoint(ev->x, ev->y);
        screenSetMouseCursor(area ? area->cursor : MC_DEFAULT);
    }
    int key = gameTapCommand(this, ev);
    if (key && keyPressed(key))
        gameUpdateScreen();
    return true;
}

const char* gameGetInput(int maxlen) {
    screenShowCursor();
    return EventHandler::readString(maxlen, NULL);
}

/*
 * Console style (SMS) pickers used in place of typed letters and numbers.
 */

static int spellPickIndex[SPELL_MAX];

// Show the spell under the cursor in the party panel.
static void showSpellPanel(int n) {
    c->stats->showSpell(spellPickIndex[n]);
}

// Open the Book of Mystic Wisdom at a spell picked from the list.
static void showSpellWisdom(int n) {
    gameShowWisdom(spellGetName(spellPickIndex[n]));
}

/*
 * Pick a spell.  If mixed is true then only spells with mixtures are listed.
 * With Spell Info on, '?' (or R) opens the Book of Mystic Wisdom at the
 * spell.  Returns the spell index, or -1 if cancelled or there are none.
 */
static int smsChooseSpell(bool mixed, int caster = -1) {
    const char* names[SPELL_MAX];
    int* index = spellPickIndex;
    int count = 0;
    // Spell Card Extras: the spells the caster has the mana for come first.
    int order[SPELL_MAX];
    int orderCount = 0;
    bool castableFirst = caster >= 0 && xu4.settings->legacy.spellExtras;
    for (int pass = 0; pass < (castableFirst ? 2 : 1); ++pass) {
        for (int i = 0; i < SPELL_MAX; ++i) {
            if (castableFirst) {
                bool enough = c->saveGame->players[caster].mp >=
                              spellGetRequiredMP(i);
                if (enough != (pass == 0))
                    continue;
            }
            order[orderCount++] = i;
        }
    }
    for (int oi = 0; oi < orderCount; ++oi) {
        int i = order[oi];
        if (mixed && c->saveGame->mixtures[i] < 1)
            continue;
        names[count] = spellGetName(i);
        if (xu4.settings->legacy.spellInfo) {
            // Spell Info: the cost beside each name.
            static char label[SPELL_MAX][20];
            snprintf(label[count], sizeof(label[0]), "%-11.11s%3d",
                     spellGetName(i), spellGetRequiredMP(i));
            names[count] = label[count];
        }
        index[count++] = i;
    }
    if (count == 0) {
        screenMessage("%cNone Mixed!%c\n", FG_GREY, FG_WHITE);
        return -1;
    }
    bool info = xu4.settings->legacy.spellInfo;
    StatsView before = c->stats->getView();
    int n = EventHandler::chooseItem(names, count, 0, 8,
                info ? showSpellWisdom : NULL, info ? showSpellPanel : NULL);
    if (info)
        c->stats->setView(before);
    return (n < 0) ? -1 : index[n];
}

// Pick an owned weapon (or hands).  Returns the weapon index or -1.
static int smsChooseWeapon() {
    const char* names[WEAP_MAX];
    int index[WEAP_MAX];
    int count = 0;
    for (int i = 0; i < WEAP_MAX; ++i) {
        const Weapon* w = xu4.config->weapon(i);
        if (w && (i == WEAP_HANDS || c->saveGame->weapons[i] > 0)) {
            names[count] = w->getName();
            index[count++] = i;
        }
    }
    int n = EventHandler::chooseItem(names, count);
    return (n < 0) ? -1 : index[n];
}

// Pick an owned armour (or skin).  Returns the armour index or -1.
static int smsChooseArmor() {
    const char* names[ARMR_MAX];
    int index[ARMR_MAX];
    int count = 0;
    for (int i = 0; i < ARMR_MAX; ++i) {
        const Armor* a = xu4.config->armor(i);
        if (a && (i == ARMR_NONE || c->saveGame->armor[i] > 0)) {
            names[count] = a->getName();
            index[count++] = i;
        }
    }
    int n = EventHandler::chooseItem(names, count);
    return (n < 0) ? -1 : index[n];
}

/*
 * Pick from a list, returning the matching character of keys,
 * or Escape if cancelled.
 */
static int smsChooseKey(const char* const* items, const char* keys) {
    int n = EventHandler::chooseItem(items, strlen(keys));
    return (n < 0) ? U4_ESC : keys[n];
}

int gameGetPlayer(bool canBeDisabled, bool canBeActivePlayer) {
    int player;
    if (c->saveGame->members <= 1)
    {
        player = 0;
    }
    else
    {
        if (canBeActivePlayer && (c->party->getActivePlayer() >= 0))
        {
            player = c->party->getActivePlayer();
        }
        else
        {
            player = EventHandler::choosePlayer();
            if (player >= 0 && ! EventHandler::smsMenus())
                c->col--;   // Will display the name in place of the number
        }

        if (player == -1)
        {
            screenMessage("None\n");
            return -1;
        }
    }

    if ((player >= 0) && (player < 8))
    {
        // Write player's name after prompt
        screenMessage("%s\n", c->saveGame->players[player].name);
    }

    if (!canBeDisabled && c->party->member(player)->isDisabled())
    {
        screenMessage("%cDisabled!%c\n", FG_GREY, FG_WHITE);
        return -1;
    }

    ASSERT(player < c->party->size(), "player %d, but only %d members\n", player, c->party->size());
    return player;
}

Direction gameGetDirection() {

    screenMessage("Dir?");

    Direction dir = EventHandler::readDir();

    screenMessage("\b\b\b\b");

    if (dir == DIR_NONE) {
        screenMessage("    \n");
        return dir;
    }
    else {
        screenMessage("%s\n", getDirectionName(dir));
        return dir;
    }
}

bool gameSpellMixHowMany(int spell, int num, Ingredients *ingredients) {
    int i;

    EventHandler::cancelArmed = false;  // Something is done.

    /* entered 0 mixtures, don't mix anything! */
    if (num == 0) {
        screenMessage("\nNone mixed!\n");
        ingredients->revert();
        return false;
    }

    /* if they ask for more than will give them 99, only use what they need */
    if (num > 99 - c->saveGame->mixtures[spell]) {
        num = 99 - c->saveGame->mixtures[spell];
        screenMessage("\n%cOnly need %d!%c\n", FG_GREY, num, FG_WHITE);
    }

    screenMessage("\nMixing %d...\n", num);

    /* see if there's enough reagents to make number of mixtures requested */
    if (!ingredients->checkMultiple(num)) {
        screenMessage("\n%cYou don't have enough reagents to mix %d spells!%c\n", FG_GREY, num, FG_WHITE);
        ingredients->revert();
        return false;
    }

    screenMessage("\nYou mix the Reagents, and...\n");
    if (spellMix(spell, ingredients)) {
        screenMessage("Success!\n\n");
        /* mix the extra spells */
        ingredients->multiply(num);
        for (i = 0; i < num-1; i++)
            spellMix(spell, ingredients);
    } else {
        soundPlay(SOUND_FIZZLE);
        screenMessage("It Fizzles!\n\n");
    }

    return true;
}

bool ZtatsController::keyPressed(int key) {
    switch (key) {
    case U4_UP:
    case U4_LEFT:
        c->stats->prevItem();
        return true;
    case U4_DOWN:
    case U4_RIGHT:
        c->stats->nextItem();
        return true;
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
        if (c->saveGame->members >= key - '0')
            c->stats->setView(StatsView(STATS_CHAR1 + key - '1'));
        return true;
    case '0':
        c->stats->setView(StatsView(STATS_WEAPONS));
        return true;
    case U4_ESC:
    case U4_SPACE:
    case U4_ENTER:
        c->stats->setView(StatsView(STATS_PARTY_OVERVIEW));
        doneWaiting();
        return true;
    default:
        return EventHandler::defaultKeyHandler(key);
    }
}

/*
 * Tap the stats to see the next page, or anywhere else to close them.
 */
bool ZtatsController::inputEvent(const InputEvent* ev) {
    int x, y;
    if (EventHandler::pointerTap(ev, &x, &y)) {
        if (x >= STATS_AREA_X * CHAR_WIDTH &&
            y < (STATS_AREA_Y + STATS_AREA_HEIGHT + 1) * CHAR_HEIGHT)
            keyPressed(U4_DOWN);
        else
            keyPressed(U4_ESC);
    }
    return true;
}

void destroy() {
    screenMessage("Destroy Object\nDir: ");

    Direction dir = gameGetDirection();

    if (dir == DIR_NONE)
        return;

    vector<Coords> path = gameGetDirectionalActionPath(MASK_DIR(dir), MASK_DIR_ALL, c->location->coords,
                                                       1, 1, NULL, true);
    for (vector<Coords>::iterator i = path.begin(); i != path.end(); i++) {
        if (destroyAt(*i))
            return;
    }

    screenMessage("%cNothing there!%c\n", FG_GREY, FG_WHITE);
}

static bool destroyAt(const Coords &coords) {
    Object *obj = c->location->map->objectAt(coords);

    if (obj) {
        if (isCreature(obj)) {
            Creature *c = dynamic_cast<Creature*>(obj);
            screenMessage("%s Destroyed!\n", c->getName());
        }
        else {
            const Tile* tile = obj->tile.getTileType();
            screenMessage("%s Destroyed!\n", tile->nameStr());
        }

        c->location->map->removeObject(obj);
        screenPrompt();

        return true;
    }

    return false;
}

void attack() {
    screenMessage("Attack: ");

    if (c->party->isFlying()) {
        screenMessage("\n%cDrift only!%c\n", FG_GREY, FG_WHITE);
        return;
    }

    Direction dir = gameGetDirection();

    if (dir == DIR_NONE)
        return;

    vector<Coords> path = gameGetDirectionalActionPath(MASK_DIR(dir), MASK_DIR_ALL, c->location->coords,
                                                                       1, 1, NULL, true);
    for (vector<Coords>::iterator i = path.begin(); i != path.end(); i++) {
        if (attackAt(*i))
            return;
    }

    screenMessage("%cNothing to Attack!%c\n", FG_GREY, FG_WHITE);
}

static const Tile* battleGround(const Map* map, const Coords& coord) {
    const Tile* ground = map->tileTypeAt(coord, WITH_GROUND_OBJECTS);

    // TODO: CHEST: Make a user option to not make chests change
    //       battlefield map.

    if (! ground->isChest()) {
        ground = map->tileTypeAt(coord, WITHOUT_OBJECTS);
        const Object* under = map->objectAt(coord);
        if (under) {
            const Tile* tile = under->tile.getTileType();
            if (tile->isShip())
                ground = tile;
        }
    }
    return ground;
}

/**
 * Attempts to attack a creature at map coordinates x,y.  If no
 * creature is present at that point, zero is returned.
 */
static bool attackAt(const Coords &coords) {
    const Tile *ground;
    Creature *m;
    Map* map = c->location->map;

    m = dynamic_cast<Creature*>(map->objectAt(coords));
    /* nothing attackable: move on to next tile */
    if (m == NULL || !m->isAttackable())
        return false;

    /* attack successful */
    ground = battleGround(map, c->location->coords);

    /* You're attacking a townsperson!  Alert the guards! */
    if ((m->objType == Object::PERSON) &&
        (m->movement != MOVEMENT_ATTACK_AVATAR))
        map->alertGuards();

    /* not good karma to be killing the innocent.  Bad avatar! */
    if (m->isGood() || /* attacking a good creature */
        /* attacking a docile (although possibly evil) person in town */
        ((m->objType == Object::PERSON) &&
         (m->movement != MOVEMENT_ATTACK_AVATAR)))
        c->party->adjustKarma(KA_ATTACKED_GOOD);

    CombatController::engage(xu4.game->combatMapForTile(ground, m), m);
    return true;
}

void board() {
    if (c->transportContext != TRANSPORT_FOOT) {
        screenMessage("Board: %cCan't!%c\n", FG_GREY, FG_WHITE);
        return;
    }

    Object *obj = c->location->map->objectAt(c->location->coords);
    if (!obj) {
        screenMessage("%cBoard What?%c\n", FG_GREY, FG_WHITE);
        return;
    }

    const Tile *tile = obj->tile.getTileType();
    if (tile->isShip()) {
        screenMessage("Board Frigate!\n");
        if (c->lastShip != obj)
            c->party->setShipHull(50);
    }
    else if (tile->isHorse())
        screenMessage("Mount Horse!\n");
    else if (tile->isBalloon())
        screenMessage("Board Balloon!\n");
    else {
        screenMessage("%cBoard What?%c\n", FG_GREY, FG_WHITE);
        return;
    }

    c->party->setTransport(obj->tile);
    c->location->map->removeObject(obj);
    musicPlayLocale();      // A music module may have a sailing tune.
}


/*
 * Who? Picks Likely One: start a console Who? list on the member a
 * command most likely wants.  kind is a spell letter ('h' heal, 'c' cure,
 * 'r' resurrect, 'a' awaken), 'M' for the caster with the most mana or
 * 'D' for the nimblest (opening a chest).
 */
static void pickLikely(int kind) {
    if (! xu4.settings->legacy.smartWho)
        return;
    int best = -1, bestScore = 0;
    for (int i = 0; i < c->party->size(); ++i) {
        PartyMember* m = c->party->member(i);
        StatusType st = m->getStatus();
        int score = 0;
        switch (kind) {
        case 'h':
            if (st != STAT_DEAD && m->getHp() < m->getMaxHp())
                score = 1 + (m->getMaxHp() - m->getHp()) * 1000 /
                            (m->getMaxHp() ? m->getMaxHp() : 1);
            break;
        case 'c': score = (st == STAT_POISONED); break;
        case 'r': score = (st == STAT_DEAD); break;
        case 'a': score = (st == STAT_SLEEPING); break;
        case 'M': if (! m->isDisabled()) score = 1 + m->getMp(); break;
        case 'D': if (! m->isDisabled()) score = 1 + m->getDex(); break;
        }
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }
    if (best >= 0)
        EventHandler::pickStart = best;
}

void castSpell(int player) {
    if (player == -1) {
        screenMessage("Cast Spell!\nPlayer: ");
        // Spell Card Extras: each member's mana beside their name.
        EventHandler::pickShowsMana = xu4.settings->legacy.spellExtras;
        pickLikely('M');
        player = gameGetPlayer(false, true);
        EventHandler::pickShowsMana = false;
    }
    if (player == -1)
        return;

    // get the spell to cast
    c->stats->setView(STATS_MIXTURES);
    screenMessage("Spell: ");
    int spell = EventHandler::smsMenus() ? smsChooseSpell(true, player)
                : EventHandler::readAlphaAction('z', "Spell: ");
    if (spell == -1)
        return;

    castSpellAs(player, spell);
}

/*
 * Cast a spell already chosen: ask for its target or direction and cast it.
 */
void castSpellAs(int player, int spell) {
    screenMessage("%s!\n", spellGetName(spell)); //Prints spell name at prompt
    if (xu4.settings->legacy.spellInfo)
        screenMessage("%c%dmp %s%c\n", FG_GREY, spellGetRequiredMP(spell),
                      legacySpellEffect(spell), FG_WHITE);

    c->stats->setView(STATS_PARTY_OVERVIEW);

    // if we can't really cast this spell, skip the extra parameters
    if (spellCheckPrerequisites(spell, player) != CASTERR_NOERROR) {
        gameCastSpell(spell, player, 0);
        return;
    }

    // Get the final parameters for the spell
    switch (spellGetParamType(spell)) {
    case Spell::PARAM_NONE:
        gameCastSpell(spell, player, 0);
        break;
    case Spell::PARAM_PHASE: {
        screenMessage("To Phase: ");
        int choice;
        if (EventHandler::smsMenus()) {
            static const char* phases[8] = {
                "Moonglow", "Britain", "Jhelom", "Yew",
                "Minoc", "Trinsic", "Skara Brae", "Magincia"
            };
            choice = smsChooseKey(phases, "12345678");
        } else
            choice = EventHandler::readChoice("12345678 \033\n");
        if (choice < '1' || choice > '8')
            screenMessage("None\n");
        else {
            screenMessage("\n");
            gameCastSpell(spell, player, choice - '1');
        }
        break;
    }
    case Spell::PARAM_PLAYER: {
        screenMessage("Who: ");
        pickLikely('a' + spell);
        int subject = gameGetPlayer(true, false);
        if (subject != -1)
            gameCastSpell(spell, player, subject);
        break;
    }
    case Spell::PARAM_DIR:
        if (c->location->context == CTX_DUNGEON)
            gameCastSpell(spell, player, c->saveGame->orientation);
        else {
            screenMessage("Dir: ");
            Direction dir = gameGetDirection();
            if (dir != DIR_NONE)
                gameCastSpell(spell, player, (int) dir);
        }
        break;
    case Spell::PARAM_TYPEDIR: {
        screenMessage("Energy type? ");
        EnergyFieldType fieldType = ENERGYFIELD_NONE;
        char key;
        if (EventHandler::smsMenus()) {
            static const char* fields[4] = {
                "Fire", "Lightning", "Poison", "Sleep"
            };
            key = smsChooseKey(fields, "flps");
        } else
            key = EventHandler::readChoice("flps \033\n\r");
        switch(key) {
        case 'f': fieldType = ENERGYFIELD_FIRE; break;
        case 'l': fieldType = ENERGYFIELD_LIGHTNING; break;
        case 'p': fieldType = ENERGYFIELD_POISON; break;
        case 's': fieldType = ENERGYFIELD_SLEEP; break;
        default: break;
        }

        if (fieldType != ENERGYFIELD_NONE) {
            screenMessage("\n");

            Direction dir;
            if (c->location->context == CTX_DUNGEON)
                dir = (Direction)c->saveGame->orientation;
            else {
                screenMessage("Dir: ");
                dir = gameGetDirection();
            }

            if (dir != DIR_NONE) {

                /* Need to pack both dir and fieldType into param */
                int param = fieldType << 4;
                param |= (int) dir;

                gameCastSpell(spell, player, param);
            }
        }
        else if (xu4.settings->legacy.cancelMana) {
            // Cancel Keeps Mana: backing out costs nothing.
            screenMessage("\n");
            EventHandler::noteCancel();
        }
        else {
            /* Invalid input here = spell failure */
            screenMessage("Failed!\n");

            /*
             * Confirmed both mixture loss and mp loss in this situation in the
             * original Ultima IV (at least, in the Amiga version.)
             */
            //c->saveGame->mixtures[castSpell]--;
            c->party->member(player)->adjustMp(-spellGetRequiredMP(spell));
        }
        break;
    }
    case Spell::PARAM_FROMDIR: {
        screenMessage("From Dir: ");
        Direction dir = gameGetDirection();
        if (dir != DIR_NONE)
            gameCastSpell(spell, player, (int) dir);
        break;
    }
    }
}

void fire() {
    if (c->transportContext != TRANSPORT_SHIP) {
        screenMessage("%cFire What?%c\n", FG_GREY, FG_WHITE);
        return;
    }

    screenMessage("Fire Cannon!\nDir: ");
    Direction dir = gameGetDirection();
    if (dir == DIR_NONE)
        return;

    // can only fire broadsides
    int broadsidesDirs = dirGetBroadsidesDirs(c->party->getDirection());
    if (! DIR_IN_MASK(dir, broadsidesDirs)) {
        soundPlay(SOUND_BLOCKED);
        screenMessage("%cBroadsides Only!%c\n", FG_GREY, FG_WHITE);
        return;
    }

    soundPlay(SOUND_CANNON);

    // nothing (not even mountains!) can block cannonballs
    vector<Coords> path = gameGetDirectionalActionPath(MASK_DIR(dir), broadsidesDirs, c->location->coords,
                                                       1, 3, NULL, false);
    for (vector<Coords>::iterator i = path.begin(); i != path.end(); i++) {
        if (fireAt(*i, true))
            return;
    }
}

static void hitPartyAtRange(const Coords& coords, int hitFrames) {
    /* FIXME: In u4dos this graphic remains on screen if the player's
       ship is sunk. */
    GameController::flashTile(coords, Tile::sym.hitFlash, hitFrames);

    if (c->transportContext == TRANSPORT_SHIP)
        gameDamageShip(-1, 10);
    else
        gameDamageParty(10, 25); /* party gets hurt between 10-25 damage */
}

bool fireAt(const Coords &coords, bool originAvatar) {
    bool validObject = false;
    bool hitsAvatar = false;
    bool objectHit = false;

    Object *obj = NULL;


    MapTile tile(c->location->map->tileset->getByName(Tile::sym.missFlash)->getId());
    GameController::flashTile(coords, tile, 1);

    obj = c->location->map->objectAt(coords);
    Creature *m = dynamic_cast<Creature*>(obj);

    if (obj && obj->objType == Object::CREATURE && m->isAttackable())
        validObject = true;
    /* See if it's an object to be destroyed (the avatar cannot destroy the balloon) */
    else if (obj && (obj->objType == Object::UNKNOWN) &&
             ! (obj->tile.getTileType()->isBalloon() && originAvatar))
        validObject = true;

    /* Does the cannon hit the avatar? */
    if (coords == c->location->coords) {
        validObject = true;
        hitsAvatar = true;
    }

    if (validObject) {
        /* always displays as a 'hit' though the object may not be destroyed */

        /* Is is a pirate ship firing at US? */
        if (hitsAvatar) {
            hitPartyAtRange(coords, 4);
        }
        /* inanimate objects get destroyed instantly, while creatures get a chance */
        else if (obj->objType == Object::UNKNOWN) {
            GameController::flashTile(coords, Tile::sym.hitFlash, 4);
            c->location->map->removeObject(obj);
        }

        /* only the avatar can hurt other creatures with cannon fire */
        else if (originAvatar) {
            soundPlay(SOUND_NPC_STRUCK);
            GameController::flashTile(coords, Tile::sym.hitFlash, 4);
            if (xu4_random(4) == 0) /* reverse-engineered from u4dos */
                c->location->map->removeObject(obj);
        }

        objectHit = true;
    }

    return objectHit;
}

/**
 * Get the chest at the current x,y of the current context for player 'player'
 */
void getChest(int player)
{
    screenMessage("Get Chest!\n");

    if (c->party->isFlying())
    {
        screenMessage("%cDrift only!%c\n", FG_GREY, FG_WHITE);
        return;
    }

    // first check to see if a chest exists at the current location
    // if one exists, prompt the player for the opener, if necessary
    Coords coords;
    Location* loc = c->location;
    loc->getCurrentPosition(&coords);
    const Tile *tile = loc->map->tileTypeAt(coords, WITH_GROUND_OBJECTS);

    /* get the object for the chest, if it is indeed an object */
    Object *obj = loc->map->objectAt(coords);
    if (obj && ! obj->tile.getTileType()->isChest())
        obj = NULL;

    if (tile->isChest() || obj)
    {
        // if a spell was cast to open this chest,
        // player will equal -2, otherwise player
        // will default to -1 or the defult character
        // number if one was earlier specified
        if (player == -1)
        {
            screenMessage("Who opens? ");
            pickLikely('D');
            player = gameGetPlayer(false, true);
        }
        if (player == -1)
            return;

        if (obj) {
            //printf( "KR getChest obj\n" );
            loc->map->removeObject(obj);
        } else {
            //printf( "KR getChest tile\n" );
            loc->map->setTileAt(coords, loc->getReplacementTile(coords, tile));
        }

        // see if the chest is trapped and handle it
        getChestTrapHandler(player);

        screenMessage("The Chest Holds: %d Gold\n", c->party->getChest());

        screenPrompt();

        if (isCity(loc->map) && obj == NULL)
            c->party->adjustKarma(KA_STOLE_CHEST);
    }
    else
    {
        screenMessage("%cNot Here!%c\n", FG_GREY, FG_WHITE);
    }
}

/**
 * Called by getChest() to handle possible traps on chests
 **/
static bool getChestTrapHandler(int player) {
    TileEffect trapType;
    int randNum = xu4_random(4);

    /* Do we use u4dos's way of trap-determination, or the original intended way? */
    int passTest = (xu4.settings->enhancements && xu4.settings->enhancementsOptions.c64chestTraps) ?
        (xu4_random(2) == 0) : /* xu4-enhanced */
        ((randNum & 1) == 0); /* u4dos original way (only allows even numbers through, so only acid and poison show) */

    /* Chest is trapped! 50/50 chance */
    if (passTest)
    {
        /* Figure out which trap the chest has */
        switch(randNum & xu4_random(4)) {
        case 0: trapType = EFFECT_FIRE; break;   /* acid trap (56% chance - 9/16) */
        case 1: trapType = EFFECT_SLEEP; break;  /* sleep trap (19% chance - 3/16) */
        case 2: trapType = EFFECT_POISON; break; /* poison trap (19% chance - 3/16) */
        case 3: trapType = EFFECT_LAVA; break;   /* bomb trap (6% chance - 1/16) */
        default: trapType = EFFECT_FIRE; break;
        }

        /* apply the effects from the trap */
        if (trapType == EFFECT_FIRE)
            screenMessage("%cAcid%c Trap!\n", FG_RED, FG_WHITE);
        else if (trapType == EFFECT_POISON)
            screenMessage("%cPoison%c Trap!\n", FG_GREEN, FG_WHITE);
        else if (trapType == EFFECT_SLEEP)
            screenMessage("%cSleep%c Trap!\n", FG_PURPLE, FG_WHITE);
        else if (trapType == EFFECT_LAVA)
            screenMessage("%cBomb%c Trap!\n", FG_RED, FG_WHITE);

        // player is < 0 during the 'O'pen spell (immune to traps)
        //
        // if the chest was opened by a PC, see if the trap was
        // evaded by testing the PC's dex
        //
        if ((player >= 0) &&
            (c->saveGame->players[player].dex + 25 < xu4_random(100)))
        {
            c->party->applyEffect(
                        (trapType == EFFECT_LAVA) ? ALL_PLAYERS : player,
                        c->location->map, trapType);
        } else {
            soundPlay(SOUND_EVADE);
            screenMessage("Evaded!\n");
        }

        return true;
    }

    return false;
}

void holeUp() {
    screenMessage("Hole up & Camp!\n");

    if (!(c->location->context & (CTX_WORLDMAP | CTX_DUNGEON))) {
        screenMessage("%cNot here!%c\n", FG_GREY, FG_WHITE);
        return;
    }

    if (c->transportContext != TRANSPORT_FOOT) {
        screenMessage("%cOnly on foot!%c\n", FG_GREY, FG_WHITE);
        return;
    }

    CombatController *cc = new CampController();
    cc->beginCombat();
}

/**
 * Initializes the moon state according to the savegame file. This method of
 * initializing the moons (rather than just setting them directly) is necessary
 * to make sure trammel and felucca stay in sync
 */
void GameController::initMoons()
{
    SaveGame* saveGame = c->saveGame;
    int trammelphase = saveGame->trammelphase,
        feluccaphase = saveGame->feluccaphase;

    saveGame->trammelphase = saveGame->feluccaphase = 0;
    c->moonPhase = 0;

    while ((saveGame->trammelphase != trammelphase) ||
           (saveGame->feluccaphase != feluccaphase))
        updateMoons(false);
}

//#define REPORT_GATES
#ifdef REPORT_GATES
static char gateState[9] = "        ";
#define GATE_STATE(C,I) gateState[I] = C;
#else
#define GATE_STATE(C,I)
#endif

/**
 * Updates the phases of the moons and shows
 * the visual moongates on the map, if desired
 */
void GameController::updateMoons(bool showmoongates)
{
    int realMoonPhase,
        oldTrammel,
        trammel,
        trammelSubphase;
    const Coords *gate;

    if (c->location->map->isWorldMap()) {
        oldTrammel = c->saveGame->trammelphase;

        if (++c->moonPhase >= MOON_PHASES * MOON_SECONDS_PER_PHASE * 4)
            c->moonPhase = 0;

        trammelSubphase = c->moonPhase % (MOON_SECONDS_PER_PHASE * 4 * 3);
        realMoonPhase = (c->moonPhase / (4 * MOON_SECONDS_PER_PHASE));

        trammel = realMoonPhase / 3;
        if (trammel > 7)
            trammel = 7;
        c->saveGame->trammelphase = trammel;
        c->saveGame->feluccaphase = realMoonPhase % 8;

#ifdef REPORT_GATES
        printf("moons %d,%d tsub:%2d real:%2d [%s]\n",
               c->saveGame->trammelphase,
               c->saveGame->feluccaphase,
               trammelSubphase, realMoonPhase, gateState);
#endif

        if (showmoongates)
        {
            AnnotationList* annot = &c->location->map->annotations;
            const UltimaSaveIds* usaveIds = xu4.config->usaveIds();

            /* update the moongates if trammel changed */
            if (trammelSubphase == 0) {
                GATE_STATE(' ', oldTrammel)
                GATE_STATE('.', trammel)
                gate = xu4.config->moongateCoords(oldTrammel);
                if (gate)
                    annot->remove(*gate, usaveIds->moduleId(0x40));
                gate = xu4.config->moongateCoords(trammel);
                if (gate)
                    annot->add(*gate, usaveIds->moduleId(0x40));
            }
            else if (trammelSubphase == 1) {
                GATE_STATE('^', trammel)
                gate = xu4.config->moongateCoords(trammel);
                if (gate) {
                    annot->remove(*gate, usaveIds->moduleId(0x40));
                    annot->add(*gate, usaveIds->moduleId(0x41));
                }
            }
            else if (trammelSubphase == 2) {
                gate = xu4.config->moongateCoords(trammel);
                if (gate) {
                    annot->remove(*gate, usaveIds->moduleId(0x41));
                    annot->add(*gate, usaveIds->moduleId(0x42));
                }
            }
            else if (trammelSubphase == 3) {
                GATE_STATE('O', trammel)
                gate = xu4.config->moongateCoords(trammel);
                if (gate) {
                    annot->remove(*gate, usaveIds->moduleId(0x42));
                    annot->add(*gate, usaveIds->moduleId(0x43));
                }
            }
            else if ((trammelSubphase > 3) && (trammelSubphase < (MOON_SECONDS_PER_PHASE * 4 * 3) - 3)) {
                gate = xu4.config->moongateCoords(trammel);
                if (gate) {
                    annot->remove(*gate, usaveIds->moduleId(0x43));
                    annot->add(*gate, usaveIds->moduleId(0x43));
                }
            }
            else if (trammelSubphase == (MOON_SECONDS_PER_PHASE * 4 * 3) - 3) {
                GATE_STATE('v', trammel)
                gate = xu4.config->moongateCoords(trammel);
                if (gate) {
                    annot->remove(*gate, usaveIds->moduleId(0x43));
                    annot->add(*gate, usaveIds->moduleId(0x42));
                }
            }
            else if (trammelSubphase == (MOON_SECONDS_PER_PHASE * 4 * 3) - 2) {
                gate = xu4.config->moongateCoords(trammel);
                if (gate) {
                    annot->remove(*gate, usaveIds->moduleId(0x42));
                    annot->add(*gate, usaveIds->moduleId(0x41));
                }
            }
            else if (trammelSubphase == (MOON_SECONDS_PER_PHASE * 4 * 3) - 1) {
                GATE_STATE('.', trammel)
                gate = xu4.config->moongateCoords(trammel);
                if (gate) {
                    annot->remove(*gate, usaveIds->moduleId(0x41));
                    annot->add(*gate, usaveIds->moduleId(0x40));
                }
            }
        }
    }
}

/*
 * Print the message for a move.  With the Fold Repeated Moves option the
 * same move made again replaces the previous line with "North (x2)" and so
 * on, as long as nothing but the prompt was printed in between.
 */
/*
 * Fold Repeated Moves: a step (or a pass) that prints what the one before
 * it printed is counted on the lines already there - "North (x6)" with
 * "Blocked! (x6)" under it - instead of being printed again.
 */
static bool moveFollowPrinted;

static void foldLine(char prompt, const char* text, int count, int color) {
    char buf[40];
    int width = TEXT_AREA_W - (prompt ? 1 : 0);
    char suffix[12] = "";
    if (count > 1)
        snprintf(suffix, sizeof(suffix), " (x%d)", count);
    // A line too long for the count keeps its words; the move line above
    // it carries the count.
    if (strlen(text) + strlen(suffix) > (size_t) width)
        suffix[0] = '\0';
    snprintf(buf, sizeof(buf), "%s%s", text, suffix);
    // Pad to the width so a longer line folded over is cleared.
    int pad = width - (int) strlen(buf);
    if (pad < 0)
        pad = 0;
    if (prompt) {
        if (color)
            screenMessage("%c%c%s%*s%c\n", prompt, color, buf, pad, "", FG_WHITE);
        else
            screenMessage("%c%s%*s\n", prompt, buf, pad, "");
    } else {
        if (color)
            screenMessage("%c%s%*s%c\n", color, buf, pad, "", FG_WHITE);
        else
            screenMessage("%s%*s\n", buf, pad, "");
    }
}

static void moveMessage(const char* fmt, const char* dir,
                        const char* follow) {
    static char lastKey[64];
    static uint32_t lastSerial;
    static int count, lastLines;
    char text[24];
    char key[64];

    snprintf(text, sizeof(text), fmt, dir);
    snprintf(key, sizeof(key), "%s\n%s", text, follow ? follow : "");
    // A long reason ("Blocked by water!") wraps onto a second line.
    int followLen = follow ? (int) strlen(follow) : 0;
    int lines = 1 + (followLen ? (followLen > TEXT_AREA_W ? 2 : 1) : 0);
    bool fits = followLen <= 2 * TEXT_AREA_W;
    // The prompt may not be printed yet when keys come quickly (a held
    // key, Smooth Motion): then nothing at all was printed since.
    bool onlyPrompt =
        (c->col == 1 && screenMessageSerial() == lastSerial + 1) ||
        (c->col == 0 && screenMessageSerial() == lastSerial);
    if (xu4.settings->legacy.foldMoves && fits && c->line >= lastLines &&
        onlyPrompt && strcmp(key, lastKey) == 0) {
        ++count;
        c->line -= lastLines;
        c->col = 0;
        foldLine(CHARSET_PROMPT, text, count, 0);
    } else {
        count = 1;
        strcpy(lastKey, key);
        screenMessage("%s\n", text);
    }
    if (follow) {
        foldLine(0, follow, count, FG_GREY);
        moveFollowPrinted = true;
    }
    lastLines = lines;
    lastSerial = screenMessageSerial();
}

/*
 * Act on what blocks the party: talk to a townsperson (also across a shop
 * counter), attack a hostile creature, open or unlock a door.
 * Returns true if something was done.
 */
static bool bumpAction(Direction dir, bool act = true) {
    Map* map = c->location->map;
    Coords pos = c->location->coords;
    map_move(pos, dir, map);

    City* city = static_cast<City*>(map);
    if (isCity(city)) {
        vector<Coords> path =
            gameGetDirectionalActionPath(MASK_DIR(dir), MASK_DIR_ALL,
                                         c->location->coords, 1, 2,
                                         &Tile::canTalkOverTile, true);
        int dist = 1;
        for (vector<Coords>::iterator i = path.begin(); i != path.end(); i++) {
            if (talkablePersonAt(city, *i, dist)) {
                if (! act)
                    return true;
                screenMessage("Talk\n");
                talkAt(*i, dist);
                return true;
            }
            ++dist;
        }
    }

    Creature* m = dynamic_cast<Creature*>(map->objectAt(pos));
    if (m && m->isAttackable() && ! m->isGood() &&
        (m->objType != Object::PERSON ||
         m->movement == MOVEMENT_ATTACK_AVATAR)) {
        if (! act)
            return true;
        screenMessage("Attack\n");
        return attackAt(pos);
    }

    const Tile* tile = map->tileTypeAt(pos, WITH_OBJECTS);
    if (tile->isDoor()) {
        if (! act)
            return true;
        screenMessage("Open\n");
        return openAt(pos);
    }
    if (tile->isLockedDoor()) {
        if (! act)
            return true;
        screenMessage("Jimmy\n");
        return jimmyAt(pos);
    }
    return false;
}

/**
 * Handles feedback after avatar moved during normal 3rd-person view.
 */
/*
 * Say What Blocks: "Blocked by water!" in place of "Blocked!".  Hidden
 * things (secret doors) read as the wall they look like.
 */
static const char* blockedMessage(Direction dir) {
    if (! xu4.settings->legacy.blockReason)
        return "Blocked!";
    Coords ahead = c->location->coords;
    map_move(ahead, dir, c->location->map);
    const Object* obj = c->location->map->objectAt(ahead);
    if (obj && obj->objType == Object::PERSON)
        return "Blocked by someone!";

    static std::string msg;
    std::string what;
    if (obj && obj->objType == Object::CREATURE) {
        what = static_cast<const Creature*>(obj)->getName();
    } else {
        const Tile* tile = c->location->map->tileTypeAt(ahead, WITHOUT_OBJECTS);
        std::string name = tile->nameStr() ? tile->nameStr() : "";
        static const struct { const char* prefix; const char* text; } names[] = {
            {"sea", "water"}, {"water", "water"}, {"shallows", "water"},
            {"mountains", "mountains"}, {"stone_wall", "a wall"},
            {"brick_wall", "a wall"}, {"secret_door", "a wall"},
            {"solid", "a wall"}, {"black", "a wall"}, {"lcb_", "a wall"},
            {"column", "a column"}, {"window", "a window"},
            {"rocks", "rocks"}, {"lava", "lava"}, {"ship", "the ship"},
            {"altar", "an altar"}, {"ankh", "an ankh"}, {"campfire", "a fire"},
            {"space", "a counter"}, {"poison_field", "a poison field"},
            {"energy_field", "an energy field"}, {"fire_field", "a fire field"},
            {"sleep_field", "a sleep field"}
        };
        for (const auto& n : names) {
            if (name.compare(0, strlen(n.prefix), n.prefix) == 0) {
                what = n.text;
                break;
            }
        }
        if (what.empty()) {
            if (name.size() < 3)
                what = "a sign";
            else {
                what = name;
                for (char& ch : what)
                    if (ch == '_')
                        ch = ' ';
            }
        }
    }
    msg = "Blocked by " + what + "!";
    return msg.c_str();
}

void GameController::avatarMoved(MoveEvent &event) {
    // What will be said under the step, so the two can be folded.
    const char* follow = NULL;
    moveFollowPrinted = false;
    if (event.userEvent) {
        if (event.result & MOVE_BLOCKED) {
            Coords ahead = c->location->coords;
            map_move(ahead, event.dir, c->location->map);
            const Tile* tile =
                c->location->map->tileTypeAt(ahead, WITH_OBJECTS);
            bool acts =
                (xu4.settings->shortcutCommands &&
                 (tile->isDoor() || tile->isLockedDoor())) ||
                (xu4.settings->legacy.bumpToAct &&
                 (c->transportContext & TRANSPORT_FOOT_OR_HORSE) &&
                 bumpAction(event.dir, false));
            if (! acts)
                follow = blockedMessage(event.dir);
        } else if ((event.result & MOVE_SLOWED) &&
                   (c->transportContext & TRANSPORT_FOOT_OR_HORSE))
            follow = "Slow progress!";

        // is filterMoveMessages even used?  it doesn't look like the option is hooked up in the configuration menu
        if (!xu4.settings->filterMoveMessages) {
            switch (c->transportContext) {
                case TRANSPORT_FOOT:
                case TRANSPORT_HORSE:
                    moveMessage("%s", getDirectionName(event.dir), follow);
                    break;
                case TRANSPORT_SHIP:
                    if (event.result & MOVE_TURNED)
                        screenMessage("Turn %s!\n", getDirectionName(event.dir));
                    else if (event.result & MOVE_SLOWED)
                        screenMessage("%cSlow progress!%c\n", FG_GREY, FG_WHITE);
                    else
                        moveMessage("Sail %s!", getDirectionName(event.dir),
                                    follow);
                    break;
                case TRANSPORT_BALLOON:
                    screenMessage("%cDrift Only!%c\n", FG_GREY, FG_WHITE);
                    break;
                default:
                    ASSERT(0, "bad transportContext %d in avatarMoved()", c->transportContext);
            }
        }

horse_moved:
        /* movement was blocked */
        if (event.result & MOVE_BLOCKED) {

            /* if shortcuts are enabled, try them! */
            if (xu4.settings->shortcutCommands) {
                Coords new_coords = c->location->coords;
                const Tile* tile;

                map_move(new_coords, event.dir, c->location->map);
                tile = c->location->map->tileTypeAt(new_coords, WITH_OBJECTS);

                if (tile->isDoor()) {
                    openAt(new_coords);
                    event.result = (MoveResult)(MOVE_SUCCEEDED | MOVE_END_TURN);
                } else if (tile->isLockedDoor()) {
                    jimmyAt(new_coords);
                    event.result = (MoveResult)(MOVE_SUCCEEDED | MOVE_END_TURN);
                } /*else if (mapPersonAt(c->location->map, new_coords) != NULL) {
                    talkAtCoord(newx, newy, 1, NULL);
                    event.result = MOVE_SUCCEEDED | MOVE_END_TURN;
                    }*/
            }

            /* Walk Into To Act: do what would be typed next */
            if ((event.result & MOVE_BLOCKED) &&
                xu4.settings->legacy.bumpToAct &&
                (c->transportContext & TRANSPORT_FOOT_OR_HORSE) &&
                bumpAction(event.dir))
                event.result = (MoveResult)(MOVE_SUCCEEDED | MOVE_END_TURN);

            /* if we're still blocked */
            if ((event.result & MOVE_BLOCKED) && !xu4.settings->filterMoveMessages) {
                soundPlay(SOUND_BLOCKED);
                if (! moveFollowPrinted)
                    screenMessage("%c%s%c\n", FG_GREY,
                                  blockedMessage(event.dir), FG_WHITE);
            }
        }
        else if (c->transportContext == TRANSPORT_FOOT ||
                 c->transportContext == TRANSPORT_HORSE) {
            /* movement was slowed */
            if (event.result & MOVE_SLOWED) {
                soundPlay(SOUND_WALK_SLOWED);
                if (! moveFollowPrinted)
                    screenMessage("%cSlow progress!%c\n", FG_GREY, FG_WHITE);
            }
            else {
                soundPlay(SOUND_WALK_NORMAL);
            }
        }
    } else {
        /* Emit the sound & result message for the horse second gallop move,
         * which is not a userEvent.  It probably should be to avoid this
         * extra check.  That would require another flag to suppress the move
         * message or the move message needs to be done prior to calling
         * avatarMoved.
         */
        if (c->transportContext == TRANSPORT_HORSE)
            goto horse_moved;
    }

    /* exited map */
    if (event.result & MOVE_EXIT_TO_PARENT) {
        screenMessage("%cLeaving...%c\n", FG_GREY, FG_WHITE);
        exitToParentMap();
        musicPlayLocale();
    }

    /* things that happen while not on board the balloon */
    if (c->transportContext & ~TRANSPORT_BALLOON)
        checkSpecialCreatures(event.dir);
    /* things that happen while on foot or horseback */
    if ((c->transportContext & TRANSPORT_FOOT_OR_HORSE) &&
        !(event.result & (MOVE_SLOWED|MOVE_BLOCKED))) {
        if (checkMoongates())
            event.result = (MoveResult)(MOVE_MAP_CHANGE | MOVE_END_TURN);
    }

    // Step Onto To Use (with Walk Into To Act): a chest or ladder stepped
    // onto offers to be opened or climbed.
    if (event.userEvent && xu4.settings->legacy.bumpToAct &&
        xu4.settings->legacy.stepOnto &&
        (c->transportContext & TRANSPORT_FOOT_OR_HORSE) &&
        !(event.result & (MOVE_BLOCKED | MOVE_MAP_CHANGE |
                          MOVE_EXIT_TO_PARENT)) &&
        stepOntoAction())
        event.result = (MoveResult)(event.result | MOVE_MAP_CHANGE);
}

/*
 * Offer to open a chest or climb a ladder the party stands on.  Returns
 * true if the map changed.
 */
bool GameController::stepOntoAction()
{
    static const char* const labels[] = { "Yes", "No", NULL, NULL };
    Location* loc = c->location;
    const Coords& co = loc->coords;
    int action = 0;
    const char* ask = NULL;

    if (loc->map->tileTypeAt(co, WITH_GROUND_OBJECTS)->isChest())
        ask = "Open the chest? ";
    else if (loc->map->portalAt(co, ACTION_KLIMB)) {
        action = ACTION_KLIMB;
        ask = "Klimb the ladder? ";
    } else if (loc->map->portalAt(co, ACTION_DESCEND)) {
        action = ACTION_DESCEND;
        ask = "Descend the ladder? ";
    }
    if (! ask)
        return false;

    screenMessage("%s", ask);
    int ch = EventHandler::readChoice("yn \033", labels);
    if (ch != 'y') {
        screenMessage("\n");
        return false;
    }
    screenMessage("\n");
    if (! action) {
        getChest();
        return false;
    }
    Map* before = loc->map;
    usePortalAt(loc, co, (PortalTriggerAction) action);
    return c->location->map != before;
}

/**
 * Handles feedback after moving the avatar in the 3-d dungeon view.
 */
void GameController::avatarMovedInDungeon(MoveEvent &event) {
    Dungeon *dungeon = dynamic_cast<Dungeon *>(c->location->map);
    Direction orientation = (Direction) c->saveGame->orientation;
    Direction realDir = dirNormalize(orientation, event.dir);

    if (!xu4.settings->filterMoveMessages) {
        if (event.userEvent) {
            const char* msg;
            if (event.result & MOVE_TURNED) {
                msg = (dirRotateCCW(orientation) == realDir) ? "Turn Left"
                                                             : "Turn Right";
            } else {
                /* show 'Advance' or 'Retreat' in dungeons */
                msg = (realDir == orientation) ? "Advance" : "Retreat";
            }
            moveMessage("%s", msg, NULL);
        }

        if (event.result & MOVE_BLOCKED) {
            soundPlay(SOUND_BLOCKED);
            screenMessage("%cBlocked!%c\n", FG_GREY, FG_WHITE);
        }
    }

    /* if we're exiting the map, do this */
    if (event.result & MOVE_EXIT_TO_PARENT) {
        screenMessage("%cLeaving...%c\n", FG_GREY, FG_WHITE);
        exitToParentMap();
        musicPlayLocale();
        return;
    }

    if (event.result & (MOVE_SUCCEEDED | MOVE_TURNED))
        screenDetectDungeonTraps();

    if (event.result & MOVE_SUCCEEDED) {
        /* check to see if we're entering a dungeon room */
        if (dungeon->currentToken() == DUNGEON_ROOM) {
            int room = (int)dungeon->currentSubToken(); /* get room number */

            /**
             * recalculate room for the abyss -- there are 16 rooms for every 2 levels,
             * each room marked with 0xD* where (* == room number 0-15).
             * for levels 1 and 2, there are 16 rooms, levels 3 and 4 there are 16 rooms, etc.
             */
            if (c->location->map->id == MAP_ABYSS)
                room = (0x10 * (c->location->coords.z/2)) + room;

            /* set the map room and start combat! */
            Dungeon *dng = dynamic_cast<Dungeon*>(c->location->map);
            CombatController::engageDungeon(dng, room, dirReverse(realDir));
        }
    }
}

void jimmy() {
    screenMessage("Jimmy: ");
    Direction dir = gameGetDirection();

    if (dir == DIR_NONE)
        return;

    vector<Coords> path = gameGetDirectionalActionPath(MASK_DIR(dir), MASK_DIR_ALL, c->location->coords,
                                                                       1, 1, NULL, true);
    for (vector<Coords>::iterator i = path.begin(); i != path.end(); i++) {
        if (jimmyAt(*i))
            return;
    }

    screenMessage("%cJimmy what?%c\n", FG_GREY, FG_WHITE);
}

/**
 * Attempts to jimmy a locked door at map coordinates x,y.  The locked
 * door is replaced by a permanent annotation of an unlocked door
 * tile.
 */
static bool jimmyAt(const Coords &coords) {
    Map* map = c->location->map;
    const Tile* tile = map->tileTypeAt(coords, WITH_OBJECTS);

    if (! tile->isLockedDoor())
        return false;

    if (c->saveGame->keys) {
        const Tile *door = map->tileset->getByName(Tile::sym.door);
        ASSERT(door, "no door tile found in tileset");
        c->saveGame->keys--;
        map->annotations.add(coords, door->getId());
        screenMessage("\nUnlocked!\n");
    } else
        screenMessage("%cNo keys left!%c\n", FG_GREY, FG_WHITE);

    return true;
}

void opendoor() {
    ///  XXX: Pressing "o" should close any open door.

    screenMessage("Open: ");

    if (c->party->isFlying()) {
        screenMessage("%cNot Here!%c\n", FG_GREY, FG_WHITE);
        return;
    }

    Direction dir = gameGetDirection();

    if (dir == DIR_NONE)
        return;

    vector<Coords> path = gameGetDirectionalActionPath(MASK_DIR(dir), MASK_DIR_ALL, c->location->coords,
                                                       1, 1, NULL, true);
    for (vector<Coords>::iterator i = path.begin(); i != path.end(); i++) {
        if (openAt(*i))
            return;
    }

    screenMessage("%cNot Here!%c\n", FG_GREY, FG_WHITE);
}

/**
 * Attempts to open a door at map coordinates x,y.  The door is
 * replaced by a temporary annotation of a floor tile for 4 turns.
 */
static bool openAt(const Coords &coords) {
    const Tile *tile = c->location->map->tileTypeAt(coords, WITH_OBJECTS);

    if (!tile->isDoor() &&
        !tile->isLockedDoor())
        return false;

    if (tile->isLockedDoor()) {
        screenMessage("%cCan't!%c\n", FG_GREY, FG_WHITE);
        return true;
    }

    const Tile *floor = c->location->map->tileset->getByName(Tile::sym.brickFloor);
    ASSERT(floor, "no floor tile found in tileset");
    Annotation* ann =
        c->location->map->annotations.add(coords, floor->getId(), false, true);
    ann->ttl = 4;

    screenMessage("\nOpened!\n");

    return true;
}

/**
 * Readies a weapon for a player.  Prompts for the player and/or the
 * weapon if not provided.
 */
void readyWeapon(int player) {

    // get the player if not provided
    if (player == -1) {
        screenMessage("Ready a weapon for: ");
        player = gameGetPlayer(true, false);
        if (player == -1)
            return;
    }

    // get the weapon to use
    c->stats->setView(STATS_WEAPONS);
    screenMessage("Weapon: ");
    int weapon = EventHandler::smsMenus() ? smsChooseWeapon()
        : EventHandler::readAlphaAction(WEAP_MAX + 'a' - 1, "Weapon: ");
    c->stats->setView(STATS_PARTY_OVERVIEW);
    if (weapon == -1)
        return;

    PartyMember *p = c->party->member(player);
    const Weapon *w = xu4.config->weapon(weapon);


    if (!w) {
        screenMessage("\n");
        return;
    }
    switch (p->setWeapon(w)) {
    case EQUIP_SUCCEEDED:
        screenMessage("%s\n", w->getName());
        break;
    case EQUIP_NONE_LEFT:
        screenMessage("%cNone left!%c\n", FG_GREY, FG_WHITE);
        break;
    case EQUIP_CLASS_RESTRICTED: {
        string indef_article;

        switch(tolower(w->getName()[0])) {
        case 'a': case 'e': case 'i':
        case 'o': case 'u': case 'y':
            indef_article = "an"; break;
        default:
            indef_article = "a"; break;
        }

        screenMessage("\n%cA %s may NOT use %s %s%c\n", FG_GREY, getClassName(p->getClass()),
                      indef_article.c_str(), w->getName(), FG_WHITE);
        break;
    }
    }
}

void talk() {
    screenMessage("Talk: ");

    if (c->party->isFlying()) {
        screenMessage("%cDrift only!%c\n", FG_GREY, FG_WHITE);
        return;
    }

    Direction dir = gameGetDirection();
    if (dir == DIR_NONE)
        return;

    vector<Coords> path =
        gameGetDirectionalActionPath(MASK_DIR(dir), MASK_DIR_ALL,
                                     c->location->coords, 1, 2,
                                     &Tile::canTalkOverTile, true);
    int dist = 1;
    for (vector<Coords>::iterator i = path.begin(); i != path.end(); i++) {
        if (talkAt(*i, dist++))
            return;
    }

    screenMessage("Funny, no response!\n");
}

/**
 * Mixes reagents.  Prompts for a spell, then which reagents to
 * include in the mix.
 */
static void mixReagents() {

    /*  uncomment this line to activate new spell mixing code */
    //   return mixReagentsSuper();
    bool done = false;

    while (!done) {
        screenMessage("Mix reagents\n");

        // Verify that there are reagents remaining in the inventory
        bool found = false;
        for (int i=0; i < 8; i++)
        {
            if (c->saveGame->reagents[i] > 0)
            {
                found = true;
                break;
            }
        }
        if (!found)
        {
            screenMessage("%cNone Left!%c", FG_GREY, FG_WHITE);
            done = true;
        }
        else
        {
            screenMessage("For Spell: ");
            c->stats->setView(STATS_MIXTURES);

            int spell;
            if (EventHandler::smsMenus()) {
                spell = smsChooseSpell(false);
                if (spell < 0)
                    break;
            } else {
                int choice = EventHandler::readChoice("abcdefghijklmnopqrstuvwxyz \033\n\r");
                if (choice == ' ' || choice == '\033' || choice == '\n' || choice == '\r')
                    break;
                spell = choice - 'a';
                screenMessage("\b");
            }
            screenMessage("%s\n", spellGetName(spell));

            // ensure the mixtures for the spell isn't already maxed out
            if (c->saveGame->mixtures[spell] == 99) {
                screenMessage("\n%cYou cannot mix any more of that spell!%c\n", FG_GREY, FG_WHITE);
                break;
            }

            // Quick Mixing: a recipe the party has mixed before can be
            // made again by the number wanted.
            if (EventHandler::smsMenus() && xu4.settings->legacy.quickMix) {
                char key[8];
                snprintf(key, sizeof(key), "!mix%c", 'a' + spell);
                int mask = getSpell(spell)->components;
                int most = 99 - c->saveGame->mixtures[spell];
                for (int r = 0; r < REAG_MAX; ++r) {
                    if ((mask & (1 << r)) && c->saveGame->reagents[r] < most)
                        most = c->saveGame->reagents[r];
                }
                if (talkNote(key) && most > 0) {
                    static const char* how[2] = { "By Recipe", "Pick Reagents" };
                    int h = EventHandler::chooseItem(how, 2);
                    if (h < 0)
                        break;
                    if (h == 0) {
                        screenMessage("How many? ");
                        int n = EventHandler::chooseNumber(most);
                        screenMessage("\n");
                        for (int i = 0; i < n; ++i) {
                            Ingredients ingredients;
                            for (int r = 0; r < REAG_MAX; ++r) {
                                if (mask & (1 << r))
                                    ingredients.addReagent((Reagent) r);
                            }
                            spellMix(spell, &ingredients);
                        }
                        if (n > 0)
                            screenMessage("You mix %d %s.\nSuccess!\n\n", n,
                                          spellGetName(spell));
                        continue;
                    }
                }
            }

            // Reset the reagent spell mix menu by removing
            // the menu highlight from the current item, and
            // hiding reagents that you don't have
            c->stats->resetReagentsMenu();

            c->stats->setView(MIX_REAGENTS);
            // The Ultima V style reagent menu is used with the console
            // menus as it needs no letter keys.
            if ((xu4.settings->enhancements && xu4.settings->enhancementsOptions.u5spellMixing) ||
                EventHandler::smsMenus())
                done = mixReagentsForSpellU5(spell);
            else
                done = mixReagentsForSpellU4(spell);
        }
    }

    c->stats->setView(STATS_PARTY_OVERVIEW);
    screenMessage("\n\n");
}

/**
 * Prompts for spell reagents to mix in the traditional Ultima IV
 * style.
 */
static bool mixReagentsForSpellU4(int spell) {
    Ingredients ingredients;

    screenMessage("Reagent: ");

    while (xu4.stage == StagePlay) {
        // The console menus list the reagents and a choice to finish.
        static const char* labels[12] = { NULL };
        if (! labels[0]) {
            for (int i = 0; i < REAG_MAX; ++i)
                labels[i] = getReagentName((Reagent) i);
            labels[9] = "Mix";      // '\r'
        }
        int choice = EventHandler::readChoice("abcdefgh\n\r \033", labels);

        // done selecting reagents? mix it up and prompt to mix
        // another spell
        if (choice == '\n' || choice == '\r' || choice == ' ') {
            screenMessage("\n\nYou mix the Reagents, and...\n");

            if (spellMix(spell, &ingredients))
                screenMessage("Success!\n\n");
            else {
                soundPlay(SOUND_FIZZLE);
                screenMessage("It Fizzles!\n\n");
            }

            return false;
        }

        // escape: put ingredients back and quit mixing
        if (choice == '\033') {
            ingredients.revert();
            return true;
        }

        if (! ingredients.addReagent((Reagent)(choice - 'a')))
            screenMessage("\n%cNone Left!%c\n", FG_GREY, FG_WHITE);
        screenMessage("Reagent: ");
    }

    return true;
}

/**
 * Prompts for spell reagents to mix with an Ultima V-like menu.
 */
static bool mixReagentsForSpellU5(int spell) {
    Ingredients ingredients;

    screenHideCursor();

    c->stats->getReagentsMenu()->reset(); // reset the menu, highlighting the first item
    ReagentsMenuController getReagentsController(c->stats->getReagentsMenu(), &ingredients, c->stats->getMainArea());
    xu4.eventHandler->pushController(&getReagentsController);
    getReagentsController.waitFor();

    c->stats->getMainArea()->hideCursor();
    screenShowCursor();

    screenMessage("How many? ");

    int howmany = EventHandler::readInt(2);
    gameSpellMixHowMany(spell, howmany, &ingredients);

    return true;
}

/**
 * Exchanges the position of two players in the party.  Prompts the
 * user for the player numbers.
 */
static void newOrder() {
    screenMessage("New Order!\nExchange # ");

    int player1 = gameGetPlayer(true, false);

    if (player1 == -1)
        return;

    if (player1 == 0) {
        screenMessage("%s, You must lead!\n", c->party->member(0)->getName());
        return;
    }

    screenMessage("    with # ");

    int player2 = gameGetPlayer(true, false);

    if (player2 == -1)
        return;

    if (player2 == 0) {
        screenMessage("%s, You must lead!\n", c->party->member(0)->getName());
        return;
    }

    if (player1 == player2) {
        screenMessage("%cWhat?%c\n", FG_GREY, FG_WHITE);
        return;
    }

    c->party->swapPlayers(player1, player2);
}

/**
 * Peers at a city from A-P (Lycaeum telescope) and functions like a gem
 */
bool gamePeerCity(int city, void *data) {
    Map *peerMap;

    peerMap = xu4.config->map((MapId)(city+1));

    if (peerMap != NULL) {
        xu4.game->setMap(peerMap, 1, NULL);
        gameSetViewMode(VIEW_GEM);
        screenHideCursor();

        EventHandler::readChoice("\015 \033");

        xu4.game->exitToParentMap();
        screenShowCursor();
        gameSetViewMode(VIEW_NORMAL);
        return true;
    }
    return false;
}

/**
 * Peers at a gem
 */
void peer(bool useGem) {

    if (useGem) {
        if (c->saveGame->gems <= 0) {
            screenMessage("%cPeer at What?%c\n", FG_GREY, FG_WHITE);
            return;
        }

        c->saveGame->gems--;
        screenMessage("Peer at a Gem!\n");
    }

    screenHideCursor();
    gameSetViewMode(VIEW_GEM);

    EventHandler::readChoice("\015 \033");

    screenShowCursor();
    gameSetViewMode(VIEW_NORMAL);
}


/*
 * Fix Town Data Mistakes: the DOS SERPENT.ULT gives the two gate guards of
 * Serpent's Hold Sentri's dialogue (0), so the gate guard's own dialogue (1)
 * is never heard.  The SMS version gives them the gate guard's talk.  With
 * the option off they say Sentri's lines, as in DOS.
 */
static void fixTownTalk(const City* city, Person* p) {
    const Coords& pos = p->getStart();
    if (pos.y == 25 && (pos.x == 13 || pos.x == 17) &&
        strcmp(xu4.config->confString(city->tlk_fname), "serpent.tlk") == 0 &&
        city->disc.convCount > 1) {
        uint16_t want = xu4.settings->legacy.townFixes ? 1 : 0;
        if (p->discourseId() <= 1 && p->discourseId() != want)
            p->setDiscourseId(want);
    }
}
/**
 * Begins a conversation with the NPC at map coordinates x,y.  If no
 * NPC is present at that point, zero is returned.
 */
/*
 * Return the person in a city who would answer Talk at the given coords,
 * or NULL.
 */
static Person* talkablePersonAt(City* city, const Coords &coords,
                                int distance) {
    Person* speaker = city->personAt(coords);
    if (! speaker)
        return NULL;

    if (speaker->isVendor() || speaker->getNpcType() >= NPC_LORD_BRITISH)
        return speaker;

    /* Prevent talking to ghosts & skeletons over the counter in Magincia.
       In the DOS version ghosts on a counter space also ignore the player,
       but will speak when they are inside walls. */
    if (speaker->isUndead() && distance > 1)
        return NULL;

    /* No response from alerted guards... does any monster both
       attack and talk besides Nate the Snake? */
    if (speaker->movement == MOVEMENT_ATTACK_AVATAR &&
        speaker->getId() != PYTHON_ID)
        return NULL;

    return speaker;
}

/*
 * Return true if Talk in some direction would reach someone.
 */
static bool canTalkNearby() {
    City* city = static_cast<City*>(c->location->map);
    if (! isCity(city) || c->party->isFlying())
        return false;

    for (int dir = DIR_WEST; dir <= DIR_SOUTH; ++dir) {
        vector<Coords> path =
            gameGetDirectionalActionPath(MASK_DIR(dir), MASK_DIR_ALL,
                                         c->location->coords, 1, 2,
                                         &Tile::canTalkOverTile, true);
        int dist = 1;
        for (vector<Coords>::iterator i = path.begin(); i != path.end(); i++) {
            if (talkablePersonAt(city, *i, dist++))
                return true;
        }
    }
    return false;
}

static bool talkAt(const Coords &coords, int distance) {
    /* can't have any conversations outside of town */
    City* city = static_cast<City*>(c->location->map);
    if (! isCity(city)) {
        screenMessage("Funny, no response!\n");
        return true;
    }

    /* make sure we have someone we can talk with */
    Person* speaker = talkablePersonAt(city, coords, distance);
    if (! speaker)
        return false;

    PersonNpcType npcType = speaker->getNpcType();
    if (speaker->isVendor()) {
        return discourse_run(&xu4.game->vendorDisc,
                             npcType - NPC_VENDOR_WEAPONS, speaker);
    }

    if (npcType >= NPC_LORD_BRITISH) {
        Discourse* dis = &xu4.game->castleDisc;
        if (! dis->convCount)
            discourse_load(dis, "castle");
        return discourse_run(dis, npcType - NPC_LORD_BRITISH, speaker);
    }

    fixTownTalk(city, speaker);
    return discourse_run(&city->disc, speaker->discourseId(), speaker);
}

/**
 * Changes a player's armor.  Prompts for the player and/or the armor
 * type if not provided.
 */
static void wearArmor(int player) {

    // get the player if not provided
    if (player == -1) {
        screenMessage("Wear Armour\nfor: ");
        player = gameGetPlayer(true, false);
        if (player == -1)
            return;
    }

    c->stats->setView(STATS_ARMOR);
    screenMessage("Armour: ");
    int armor = EventHandler::smsMenus() ? smsChooseArmor()
        : EventHandler::readAlphaAction(ARMR_MAX + 'a' - 1, "Armour: ");
    c->stats->setView(STATS_PARTY_OVERVIEW);
    if (armor == -1)
        return;

    const Armor *a = xu4.config->armor(armor);
    PartyMember *p = c->party->member(player);

    if (!a) {
        screenMessage("\n");
        return;
    }
    switch (p->setArmor(a)) {
    case EQUIP_SUCCEEDED:
        screenMessage("%s\n", a->getName());
        break;
    case EQUIP_NONE_LEFT:
        screenMessage("%cNone left!%c\n", FG_GREY, FG_WHITE);
        break;
    case EQUIP_CLASS_RESTRICTED:
        screenMessage("\n%cA %s may NOT use %s%c\n", FG_GREY, getClassName(p->getClass()), a->getName(), FG_WHITE);
        break;
    }
}

static void exitTransport()
{
    if ((c->transportContext != TRANSPORT_FOOT) && !c->party->isFlying()) {
        Object *obj = c->location->map->addObject(c->party->getTransport(), c->party->getTransport(), c->location->coords);
        if (c->transportContext == TRANSPORT_SHIP)
            c->lastShip = obj;

        const Tile *avatar = c->location->map->tileset->getByName(Tile::sym.avatar);
        ASSERT(avatar, "no avatar tile found in tileset");
        c->party->setTransport(avatar->getId());
        c->horseSpeed = 0;
        screenMessage("X-it\n");
        musicPlayLocale();
    } else
        screenMessage("%cX-it What?%c\n", FG_GREY, FG_WHITE);
}

/**
 * Called when the player selects a party member for ztats
 */
static void ztatsFor(int player) {
    // get the player if not provided
    if (player == -1) {
        screenMessage("Ztats for: ");
        player = gameGetPlayer(true, false);
        if (player == -1)
            return;
    }

    // Reset the reagent spell mix menu by removing
    // the menu highlight from the current item, and
    // hiding reagents that you don't have
    c->stats->resetReagentsMenu();

    c->stats->setView(StatsView(STATS_CHAR1 + player));
    ZtatsController ctrl;
    xu4.eventHandler->pushController(&ctrl);
    ctrl.waitFor();
}

/**
 * This function is called every quarter second.
 */
void GameController::timerFired() {
    if (cutScene) {
        screenCycle();
        screenUploadToGPU();
    } else {
        if (++c->windCounter >= MOON_SECONDS_PER_PHASE * 4) {
            if (xu4_random(4) == 1 && !c->windLock)
                c->windDirection = dirRandomDir(MASK_DIR_ALL);
            c->windCounter = 0;
        }

        /* balloon moves about 4 times per second */
        if ((c->transportContext == TRANSPORT_BALLOON) &&
            c->party->isFlying()) {
            c->location->move(dirReverse((Direction) c->windDirection), false);
        }

        // Moon Speed: Slow, Slower & Slowest move the moons on every 2nd,
        // 4th or 8th tick; Fast, Faster & Fastest move them 2, 3 or 4
        // steps each tick.
        static unsigned moonTick = 0;
        int speed = xu4.settings->legacy.moonSpeed;
        if (speed < MoonSpeed_Normal) {
            int skip = 1 << (MoonSpeed_Normal - speed);
            if (++moonTick % skip == 0)
                updateMoons(true);
        } else {
            for (int n = speed - MoonSpeed_Normal; n >= 0; --n)
                updateMoons(true);
        }
        screenCycle();
        gameUpdateScreen();

        /*
         * force pass if no commands within last 20 seconds
         */
        Controller *controller = xu4.eventHandler->getController();
        if (controller && controller->isCombatController() &&
            static_cast<CombatController*>(controller)->autoCombatTurn()) {
            // Auto Combat took the turn.
        } else if (dynamic_cast<TurnController *>(controller)) {
            c->commandTimer += 1000 / xu4.settings->gameCyclesPerSecond;
            uint8_t timer = xu4.settings->legacy.turnTimer;
            // Idle Fights Pause: a fight left alone for a minute stops
            // passing turns until a key, button or tap comes.
            static bool idleNoted = false;
            bool idle = controller->isCombatController() &&
                        xu4.settings->legacy.idlePause &&
                        getTicks() - EventHandler::lastInputTime > 60000;
            if (! idle)
                idleNoted = false;
            else if (! idleNoted &&
                     gameTimeSinceLastCommand() > (timer == TurnTimer_Slow ? 60 : 20)) {
                idleNoted = true;
                screenMessage("%cWaiting for thee.%c\n", FG_GREY, FG_WHITE);
                screenPrompt();
            }
            if (timer != TurnTimer_Off && ! idle &&
                gameTimeSinceLastCommand() > (timer == TurnTimer_Slow ? 60 : 20)) {
                /* pass the turn, and redraw the text area prompt */
                controller->keyPressed(U4_SPACE);
            }
        }
    }
}

/**
 * Checks for valid conditions and handles
 * special creatures guarding the entrance to the
 * abyss and to the shrine of spirituality
 */
void GameController::checkSpecialCreatures(Direction dir) {
    int i;
    static const struct {
        int x, y;
        Direction dir;
    } pirateInfo[] = {
        { 224, 220, DIR_EAST }, /* N'M" O'A" */
        { 224, 228, DIR_EAST }, /* O'E" O'A" */
        { 226, 220, DIR_EAST }, /* O'E" O'C" */
        { 227, 228, DIR_EAST }, /* O'E" O'D" */
        { 228, 227, DIR_SOUTH }, /* O'D" O'E" */
        { 229, 225, DIR_SOUTH }, /* O'B" O'F" */
        { 229, 223, DIR_NORTH }, /* N'P" O'F" */
        { 228, 222, DIR_NORTH } /* N'O" O'E" */
    };
    const Coords& coords = c->location->coords;

    /*
     * if heading east into pirates cove (O'A" N'N"), generate pirate
     * ships
     */
    if (dir == DIR_EAST &&
        coords.x == 0xdd &&
        coords.y == 0xe0) {
        Object *obj;
        for (i = 0; i < 8; i++) {
            obj = c->location->map->addCreature(xu4.config->creature(PIRATE_ID), Coords(pirateInfo[i].x, pirateInfo[i].y));
            obj->setDirection(pirateInfo[i].dir);
        }
    }

    /*
     * if heading south towards the shrine of humility, generate
     * daemons unless horn has been blown
     */
    if (dir == DIR_SOUTH &&
        coords.x >= 229 && coords.x < 234 &&
        coords.y >= 212 && coords.y < 217 &&
        c->aura.getType() != Aura::HORN) {
        for (i = 0; i < 8; i++)
            c->location->map->addCreature(xu4.config->creature(DAEMON_ID),
                                          Coords(231, coords.y + 1, coords.z));
    }
}

static bool activeMoongateAt(int trammel, int felucca, const Coords& src,
                             Coords& dest) {
    const Coords* mc = xu4.config->moongateCoords(trammel);
    if (mc && (src == *mc)) {
        mc = xu4.config->moongateCoords(felucca);
        if (mc) {
            dest = *mc;
            return true;
        }
    }
    return false;
}

/**
 * Checks for and handles when the avatar steps on a moongate
 */
bool GameController::checkMoongates() {
    Coords dest;

    if (! activeMoongateAt(c->saveGame->trammelphase,
                           c->saveGame->feluccaphase,
                           c->location->coords, dest))
        return false;

    EventHandler::sceneBreak();
    legacyGateUsed(c->saveGame->trammelphase, c->saveGame->feluccaphase);

    // Default spell effect (screen inversion without 'spell' sound effects)
    gameSpellEffect(-1, -1, SOUND_MOONGATE);

    if (c->location->coords != dest) {
        c->location->coords = dest;
        gameSpellEffect(-1, -1, SOUND_MOONGATE); // Again, after arriving
    }

    // Entry to shrine of Spirituality
    if (c->saveGame->trammelphase == 4 &&
        c->saveGame->feluccaphase == 4 &&
        c->party->canEnterShrine(VIRT_SPIRITUALITY)) {
        Shrine* shrine = static_cast<Shrine*>(xu4.config->map(MAP_SHRINE_SPIRITUALITY));
        setMap(shrine, 1, NULL);
        musicPlayLocale();
        shrine->enter();
    }

    return true;
}

/**
 * Fixes objects initially loaded by saveGameMonstersRead,
 * and alters movement behavior accordingly to match the creature
 */
static void gameFixupObjects(Map *map, const SaveGameMonsterRecord* table) {
    int i;
    const SaveGameMonsterRecord *it;
    Object* obj;
    MapTile tile, oldTile;
    const UltimaSaveIds* usaveIds = xu4.config->usaveIds();
    int creatureLimit = (map->type == Map::DUNGEON) ? MONSTERTABLE_SIZE
                                          : MONSTERTABLE_CREATURES_SIZE;

    // NOTE: In dungeons it->tile is zero for unused entries and there can
    // be more than MONSTERTABLE_CREATURES_SIZE monsters.

    /* add stuff from the monster table to the map */
    for (i = 0; i < MONSTERTABLE_SIZE; i++) {
        it = table + i;
        if (it->prevTile != 0) {
            Coords coords(it->x, it->y);

            // tile values stored in monsters.sav hardcoded to index into base tilemap
            oldTile = usaveIds->moduleId(it->prevTile);
            if (map->type == Map::DUNGEON) {
                coords.z = it->level;
                tile = oldTile;
            } else
                tile = usaveIds->moduleId(it->tile);

            if (i < creatureLimit) {
                const Creature *creature = Creature::getByTile(tile);
                /* make sure we really have a creature */
                if (creature) {
                    obj = map->addCreature(creature, coords);

                    // Preserve animation & previous state to keep round-trip
                    // load > save > load identical.

                    obj->tile = tile;
                    obj->prevTile = oldTile;
                    obj->prevCoords.x = it->prevx;
                    obj->prevCoords.y = it->prevy;
                } else {
                    fprintf(stderr, "Error: A non-creature object was found in the creature section of the monster table. (Tile: %s)\n", tile.getTileType()->nameStr());
                    obj = map->addObject(tile, oldTile, coords);
                }
            } else {
                obj = map->addObject(tile, oldTile, coords);
            }

            obj->prevCoords.x = it->prevx;
            obj->prevCoords.y = it->prevy;
        }
    }
}

/**
 * Handles what happens when a creature attacks you
 */
static void gameCreatureAttack(Creature *m) {
    const Tile *ground;

    screenMessage("\nAttacked by %s\n", m->getName());

    ground = battleGround(c->location->map, c->location->coords);

    CombatController::engage(xu4.game->combatMapForTile(ground, m), m);
}

/**
 * Performs a ranged attack for the creature at x,y on the world map
 */
bool creatureRangeAttack(const Coords &coords, Creature *m) {
//    int attackdelay = MAX_BATTLE_SPEED - settings.battleSpeed;

    // Figure out what the ranged attack should look like
    Symbol tname = Tile::sym.hitFlash;
    if (m && m->getWorldrangedtile())
        tname = m->getWorldrangedtile();
    MapTile tile(c->location->map->tileset->getByName(tname)->getId());

    GameController::flashTile(coords, tile, 1);

    // See if the attack hits the avatar
    Object *obj = c->location->map->objectAt(coords);
    m = dynamic_cast<Creature*>(obj);

    // Does the attack hit the avatar?
    if (coords == c->location->coords) {
        hitPartyAtRange(coords, 3);
        return true;
    }
    // Destroy objects that were hit
    else if (obj) {
        if ((obj->objType == Object::CREATURE && m->isAttackable()) ||
            obj->objType == Object::UNKNOWN) {

            GameController::flashTile(coords, tile, 3);
            c->location->map->removeObject(obj);

            return true;
        }
    }
    return false;
}

/**
 * Gets the path of coordinates for an action.  Each tile in the
 * direction specified by dirmask, between the minimum and maximum
 * distances given, is included in the path, until blockedPredicate
 * fails.  If a tile is blocked, that tile is included in the path
 * only if includeBlocked is true.
 */
vector<Coords> gameGetDirectionalActionPath(int dirmask, int validDirections,
        const Coords &origin, int minDistance, int maxDistance,
        bool (*blockedPredicate)(const Tile *tile), bool includeBlocked) {
    vector<Coords> path;
    Direction dirx = DIR_NONE,
              diry = DIR_NONE;

    /* Figure out which direction the action is going */
    if (DIR_IN_MASK(DIR_WEST, dirmask))
        dirx = DIR_WEST;
    else if (DIR_IN_MASK(DIR_EAST, dirmask))
        dirx = DIR_EAST;
    if (DIR_IN_MASK(DIR_NORTH, dirmask))
        diry = DIR_NORTH;
    else if (DIR_IN_MASK(DIR_SOUTH, dirmask))
        diry = DIR_SOUTH;

    /*
     * try every tile in the given direction, up to the given range.
     * Stop when the the range is exceeded, or the action is blocked.
     */

    Map* map = c->location->map;
    Coords t_c(origin);
    if ((dirx <= 0 || DIR_IN_MASK(dirx, validDirections)) &&
        (diry <= 0 || DIR_IN_MASK(diry, validDirections))) {
        for (int distance = 0; distance <= maxDistance;
             distance++, map_move(t_c, dirx, map),
                 map_move(t_c, diry, map)) {

            if (distance >= minDistance) {
                /* make sure our action isn't taking us off the map */
                if (MAP_IS_OOB(map, t_c))
                    break;

                const Tile *tile = map->tileTypeAt(t_c, WITH_GROUND_OBJECTS);

                /* should we see if the action is blocked before trying it? */
                if (!includeBlocked && blockedPredicate &&
                    !(*(blockedPredicate))(tile))
                    break;

                path.push_back(t_c);

                /* see if the action was blocked only if it did not succeed */
                if (includeBlocked && blockedPredicate &&
                    !(*(blockedPredicate))(tile))
                    break;
            }
        }
    }

    return path;
}

/**
 * Deals an amount of damage between 'minDamage' and 'maxDamage'
 * to each party member, with a 50% chance for each member to
 * avoid the damage.  If (minDamage == -1) or (minDamage >= maxDamage),
 * deals 'maxDamage' damage to each member.
 */
void gameDamageParty(int minDamage, int maxDamage) {
    int i;
    int damage;

    for (i = 0; i < c->party->size(); i++) {
        if (xu4_random(2) == 0) {
            soundPlay(SOUND_PARTY_STRUCK);
            damage = ((minDamage >= 0) && (minDamage < maxDamage)) ?
                xu4_random((maxDamage + 1) - minDamage) + minDamage :
                maxDamage;
            c->party->member(i)->applyDamage(c->location->map, damage);
            c->stats->highlightPlayer(i);
            EventHandler::wait_msecs(83);
        }
    }

    screenShake(1);

    // Un-highlight the last player
    c->stats->highlightPlayer(-1);
}

/**
 * Deals an amount of damage between 'minDamage' and 'maxDamage'
 * to the ship.  If (minDamage == -1) or (minDamage >= maxDamage),
 * deals 'maxDamage' damage to the ship.
 *
 * Return true if the ship sinks and the party perishes.
 */
bool gameDamageShip(int minDamage, int maxDamage) {
    if (c->transportContext == TRANSPORT_SHIP) {
        soundPlay(SOUND_PARTY_STRUCK);
        c->stats->flashPlayers(-1);
        screenShake(1);

        int damage = ((minDamage >= 0) && (minDamage < maxDamage)) ?
            xu4_random((maxDamage + 1) - minDamage) + minDamage :
            maxDamage;

        if (c->party->damageShip(damage)) {
            screenMessage("\nThy ship sinks!\n\n");
            gameKillParty();
            return true;
        }
    }
    return false;
}

/**
 * Sets (or unsets) the active player
 */
void gameSetActivePlayer(int player) {
    Party* party = c->party;

    if (player == -1) {
        party->setActivePlayer(-1);
        screenMessage("Set Active Player: None!\n");
    }
    else if (player < party->size()) {
        screenMessage("Set Active Player: %s!\n",
                      party->member(player)->getName());
        if (party->member(player)->isDisabled())
            screenMessage("Disabled!\n");
        else
            party->setActivePlayer(player);
    }
}

/**
 * Removes creatures from the current map if they are too far away from the avatar
 */
void GameController::creatureCleanup() {
    ObjectDeque::iterator i;
    Map *map = c->location->map;

    for (i = map->objects.begin(); i != map->objects.end();) {
        const Object *obj = *i;
        const Coords& o_coords = obj->coords;

        if ((obj->objType == Object::CREATURE) &&
            (o_coords.z == c->location->coords.z) &&
            map_distance(o_coords, c->location->coords, c->location->map) > MAX_CREATURE_DISTANCE) {

            /* delete the object and remove it from the map */
            i = map->removeObject(i);
        }
        else i++;
    }
}

/**
 * Checks creature conditions and spawns new creatures if necessary
 */
void GameController::checkRandomCreatures() {
    const Location* loc = c->location;
    int canSpawnHere = loc->map->isWorldMap() || loc->context & CTX_DUNGEON;
    int spawnDivisor = loc->context & CTX_DUNGEON ? (32 - (loc->coords.z << 2)) : 32;

    /* If there are too many creatures already,
       or we're not on the world map, don't worry about it! */
    if (!canSpawnHere ||
        loc->map->getNumberOfCreatures() >= MAX_CREATURES_ON_MAP ||
        xu4_random(spawnDivisor) != 0)
        return;

    gameSpawnCreature(NULL);
}

/**
 * Handles trolls under bridges
 */
void GameController::checkBridgeTrolls() {
    Map* map = c->location->map;

    // TODO: CHEST: Make a user option to not make chests block bridge trolls
    if (! map->isWorldMap() ||
        map->tileTypeAt(c->location->coords, WITH_OBJECTS)->name != Tile::sym.bridge ||
        xu4_random(8) != 0)
        return;

    screenMessage("\nBridge Trolls!\n");

    Creature *m = map->addCreature(xu4.config->creature(TROLL_ID),
                                   c->location->coords);
    CombatController::engage(MapId(MAP_BRIDGE_CON), m);
}

/**
 * Spawns a creature (m) just offscreen of the avatar.
 * If (m==NULL) then it finds its own creature to spawn and spawns it.
 */
bool gameSpawnCreature(const Creature *m) {
    int t, i;
    const Creature *creature;
    Coords coords = c->location->coords;

    if (c->location->context & CTX_DUNGEON) {
        /* FIXME: for some reason dungeon monsters aren't spawning correctly */

        bool found = false;
        Coords new_coords;

        for (i = 0; i < 0x20; i++) {
            new_coords = Coords(xu4_random(c->location->map->width), xu4_random(c->location->map->height), coords.z);
            const Tile *tile = c->location->map->tileTypeAt(new_coords, WITH_OBJECTS);
            if (tile->isCreatureWalkable()) {
                found = true;
                break;
            }
        }

        if (!found)
            return false;

        coords = new_coords;
    }
    else {
        int dx = 0,
            dy = 0;
        bool ok = false;
        int tries = 0;
        static const int MAX_TRIES = 10;

        while (!ok && (tries < MAX_TRIES)) {
            dx = 7;
            dy = xu4_random(7);

            if (xu4_random(2))
                dx = -dx;
            if (xu4_random(2))
                dy = -dy;
            if (xu4_random(2)) {
                t = dx;
                dx = dy;
                dy = t;
            }

            /* make sure we can spawn the creature there */
            if (m) {
                Coords new_coords = coords;
                map_move(new_coords, dx, dy, c->location->map);

                const Tile *tile = c->location->map->tileTypeAt(new_coords, WITHOUT_OBJECTS);
                if ((m->sails() && tile->isSailable()) ||
                    (m->swims() && tile->isSwimable()) ||
                    (m->walks() && tile->isCreatureWalkable()) ||
                    (m->flies() && tile->isFlyable()))
                    ok = true;
                else tries++;
            }
            else ok = true;
        }

        if (ok)
            map_move(coords, dx, dy, c->location->map);
    }

    /* can't spawn creatures on top of the player */
    if (coords == c->location->coords)
        return false;

    /* figure out what creature to spawn */
    if (m)
        creature = m;
    else if (c->location->context & CTX_DUNGEON)
        creature = Creature::randomForDungeon(c->location->coords.z);
    else
        creature = Creature::randomForTile(c->location->map->tileTypeAt(coords, WITHOUT_OBJECTS));

    if (creature)
        c->location->map->addCreature(creature, coords);
    return true;
}

/**
 * Destroys all creatures on the current map.
 */
void gameDestroyAllCreatures() {
    int i;

    gameSpellEffect('t', -1, SOUND_MAGIC); /* same effect as tremor */

    if (c->location->context & CTX_COMBAT) {
        /* destroy all creatures in combat */
        for (i = 0; i < AREA_CREATURES; i++) {
            CombatMap *cm = getCombatMap();
            CreatureVector creatures = cm->getCreatures();
            CreatureVector::iterator obj;

            for (obj = creatures.begin(); obj != creatures.end(); obj++) {
                if ((*obj)->getId() != LORDBRITISH_ID)
                    cm->removeObject(*obj);
            }
        }
    }
    else {
        /* destroy all creatures on the map */
        ObjectDeque::iterator current;
        Map *map = c->location->map;

        for (current = map->objects.begin(); current != map->objects.end();) {
            Creature *m = dynamic_cast<Creature*>(*current);

            if (m) {
                /* the skull does not destroy Lord British */
                if (m->getId() != LORDBRITISH_ID)
                    current = map->removeObject(current);
                else current++;
            }
            else current++;
        }
    }

    /* alert the guards! Really, the only one left should be LB himself :) */
    c->location->map->alertGuards();
}

/**
 * Creates the balloon near Hythloth, but only if the balloon doesn't already exists somewhere
 */
bool GameController::createBalloon(Map *map) {
    ObjectDeque::iterator i;

    /* see if the balloon has already been created (and not destroyed) */
    for (i = map->objects.begin(); i != map->objects.end(); i++) {
        const Object *obj = *i;
        if (obj->tile.getTileType()->isBalloon())
            return false;
    }

    const Tile *balloon = map->tileset->getByName(Tile::sym.balloon);
    ASSERT(balloon, "no balloon tile found in tileset");
    const Coords* coord = map->getLabel(Tile::sym.balloon);
    if (coord) {
        map->addObject(balloon->getId(), balloon->getId(), *coord);
        return true;
    }
    return false;
}

// Colors assigned to reagents based on my best reading of them
// from the book of wisdom.  Maybe we could use BOLD to distinguish
// the two grey and the two red reagents.
const int colors[] = {
  FG_YELLOW, FG_GREY, FG_BLUE, FG_WHITE, FG_RED, FG_GREY, FG_GREEN, FG_RED
};

void
showMixturesSuper(int page = 0) {
  screenTextColor(FG_WHITE);
  for (int i = 0; i < 13; i++) {

    const Spell *s = getSpell(i + 13 * page);
    int line = i + 8;
    screenTextAt(2, line, "%s", s->name);

    screenTextAt(6, line, "%3u", c->saveGame->mixtures[i + 13 * page]);

    screenShowChar(32, 9, line);
    int comp = s->components;
    for (int j = 0; j < 8; j++) {
      screenTextColor(colors[j]);
      screenShowChar(comp & (1 << j) ? CHARSET_BULLET : ' ', 10 + j, line);
    }
    screenTextColor(FG_WHITE);

    screenTextAt(19, line, "%2d", s->mp);
  }
}

#if 0
static void mixReagentsSuper() {

  screenMessage("Mix reagents\n");

  static int page = 0;

  struct ReagentShop {
    const char *name;
    int price[6];
  };
  ReagentShop shops[] = {
    { "BuccDen", {6, 7, 9, 9, 9, 1} },
    { "Moonglo", {2, 5, 6, 3, 6, 9} },
    { "Paws",    {3, 4, 2, 8, 6, 7} },
    { "SkaraBr", {2, 4, 9, 6, 4, 8} },
  };
  const int shopcount = sizeof (shops) / sizeof (shops[0]);

  int oldlocation = c->location->viewMode;
  c->location->viewMode = VIEW_MIXTURES;
  screenUpdate(&xu4.game->mapArea, true, true);

  screenTextAt(16, 2, "%s", "<-Shops");

  c->stats->setView(StatsView(STATS_REAGENTS));
  screenTextColor(FG_PURPLE);
  screenTextAt(2, 7, "%s", "SPELL # Reagents MP");

  for (int i = 0; i < shopcount; i++) {
    int line = i + 1;
    ReagentShop *s = &shops[i];
    screenTextColor(FG_WHITE);
    screenTextAt(2, line, "%s", s->name);
    for (int j = 0; j < 6; j++) {
      screenTextColor(colors[j]);
      screenShowChar('0' + s->price[j], 10 + j, line);
    }
  }

  for (int i = 0; i < 8; i++) {
    screenTextColor(colors[i]);
    screenShowChar('A' + i, 10 + i, 6);
  }

  bool done = false;
  while (!done) {
    showMixturesSuper(page);
    screenMessage("For Spell: ");

    int spell = EventHandler::readChoice("abcdefghijklmnopqrstuvwxyz \033\n\r");
    if (spell < 'a' || spell > 'z' ) {
      screenMessage("\nDone.\n");
      done = true;
    } else {
      spell -= 'a';
      const Spell *s = getSpell(spell);
      screenMessage("%s\n", s->name);
      page = (spell >= 13);
      showMixturesSuper(page);

      // how many can we mix?
      int mixQty = 99 - c->saveGame->mixtures[spell];
      int ingQty = 99;
      int comp = s->components;
      for (int i = 0; i < 8; i++) {
        if (comp & 1 << i) {
          int reagentQty = c->saveGame->reagents[i];
          if (reagentQty < ingQty)
            ingQty = reagentQty;
        }
      }
      screenMessage("You can make %d.\n", (mixQty > ingQty) ? ingQty : mixQty);
      screenMessage("How many? ");

      int howmany = EventHandler::readInt(2);

      if (howmany == 0) {
        screenMessage("\nNone mixed!\n");
      } else if (howmany > mixQty) {
        screenMessage("\n%cYou cannot mix that much more of that spell!%c\n", FG_GREY, FG_WHITE);
      } else if (howmany > ingQty) {
        screenMessage("\n%cYou don't have enough reagents to mix %d spells!%c\n", FG_GREY, howmany, FG_WHITE);
      } else {
        c->saveGame->mixtures[spell] += howmany;
        for (int i = 0; i < 8; i++) {
          if (comp & 1 << i) {
            c->saveGame->reagents[i] -= howmany;
          }
        }
        screenMessage("\nSuccess!\n\n");
      }
    }
    c->stats->setView(StatsView(STATS_REAGENTS));
  }

  c->location->viewMode = oldlocation;
  return;
}
#endif
