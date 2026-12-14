/*
 * game.h
 */

#ifndef GAME_H
#define GAME_H

#include <vector>

#include "controller.h"
#include "discourse.h"
#include "event.h"
#include "map.h"
#include "sound.h"
#include "tileview.h"
#include "types.h"

using std::vector;

struct Portal;
class Creature;
class MoveEvent;

typedef enum {
    VIEW_NORMAL,
    VIEW_GEM,
    VIEW_DUNGEON,
    VIEW_CUTSCENE,
    VIEW_CUTSCENE_MAP,
    VIEW_MIXTURES
} ViewMode;

/**
 * Controls interaction while Ztats are being displayed.
 */
class ZtatsController : public WaitableController<void *> {
public:
    bool keyPressed(int key);
    bool inputEvent(const InputEvent*);
};

class TurnController : public Controller {
public:
    TurnController(short timerInterval) : Controller(timerInterval) {}
    // Gamepad B passes a turn on the map or in combat, rather than opening
    // the game menu as Escape does.
    virtual bool handlesPadB() const { return true; }
    virtual void finishTurn() = 0;
};

struct ScreenState;

/**
 * The main game controller that handles basic game flow and keypresses.
 *
 * @todo
 *  <ul>
 *      <li>separate the dungeon specific stuff into another class (subclass?)</li>
 *  </ul>
 */
class GameController : public TurnController {
public:
    void updateBorderTint(bool force);
    bool stepOntoAction();
    GameController();
    ~GameController();

    /* controller functions */
    virtual bool present();
    virtual void conclude();
    virtual bool keyPressed(int key);
    virtual bool inputEvent(const InputEvent*);
    virtual void timerFired();

    /* main game functions */
    void setMap(Map *map, bool saveLocation, const Portal *portal, TurnController *turnCompleter = NULL);
    int exitToParentMap();
    MapId combatMapForTile(const Tile *groundTile, Object *obj);
    virtual void finishTurn();

    bool initContext();
    void updateMoons(bool showmoongates);
    void redrawScreen();

    static void flashTile(const Coords &coords, MapTile tile, int timeFactor);
    static void flashTile(const Coords &coords, Symbol tilename, int timeFactor);

    TileView mapArea;
    Discourse vendorDisc;
    Discourse castleDisc;
    bool cutScene;
    bool uniqueSpellSounds;
    std::map<const Tile*, MapId> tileMap;
    std::map<const Tile*, MapId> dungeontileMap;
    void (*spellCastCallback)(int spell, int caster, int subject, int spellMp);

private:
    static void gameNotice(int, void*, void*);
    static void renderHud(ScreenState* ss, void* data);
    void initScreenWithoutReloadingState();
    void setHud();
    void drawBorderImage(bool all);
    void initMoons();

    void avatarMoved(MoveEvent &event);
    void avatarMovedInDungeon(MoveEvent &event);

    void creatureCleanup();
    void checkBridgeTrolls();
    void checkRandomCreatures();
    void checkSpecialCreatures(Direction dir);
    bool checkMoongates();

    bool createBalloon(Map *map);

    float* borderAttr;
    int borderAttrLen;
    int listenerId;
};

/* map and screen functions */
void gameSetViewMode(ViewMode newMode);
void gameUpdateScreen();
void gameTintFrameRect(int x, int y, int w, int h);

/* spell functions */
void castSpell(int player = -1);
void castSpellAs(int player, int spell);
int gameLastSpell(int member);
void gameSpellEffect(int spell, int player, Sound sound);
void gameCastSpell(unsigned int spell, int caster, int param);
int gameSave(const char* userPath);
void gameShowJournal();
void gameShowBook(int book);
void gameShowWisdom(const char* name);
void gameSwitchModules(bool reloadData = false);
void gameApplyGraphics();
bool gameGraphicsWaiting();
bool gameModuleSwitchWaiting();

/* action functions */
void destroy();
void attack();
void board();
void fire();
void getChest(int player = -1);
void holeUp();
void jimmy();
void opendoor();
bool gamePeerCity(int city, void *data);
void peer(bool useGem = true);
void talk();
bool fireAt(const Coords &coords, bool originAvatar);
Direction gameGetDirection();
void readyWeapon(int player = -1);

/* creature functions */
bool creatureRangeAttack(const Coords &coords, Creature *m);
bool gameSpawnCreature(const class Creature *m);
void gameDestroyAllCreatures();

/* etc */
void gameBadCommand();
const char* gameGetInput(int maxlen = 30);
int gameTapKey(int x, int y);
int gameTapCommand(Controller* con, const InputEvent* ev);
int gameGetPlayer(bool canBeDisabled, bool canBeActivePlayer);
void gameGetPlayerForCommand(bool (*commandFn)(int player), bool canBeDisabled, bool canBeActivePlayer);
void gameDamageParty(int minDamage, int maxDamage);
bool gameDamageShip(int minDamage, int maxDamage);
void gameSetActivePlayer(int player);
vector<Coords> gameGetDirectionalActionPath(int dirmask, int validDirections, const Coords &origin, int minDistance, int maxDistance, bool (*blockedPredicate)(const Tile *tile), bool includeBlocked);

#define gameStampCommandTime()      c->lastCommandTime = c->commandTimer
#define gameTimeSinceLastCommand()  ((c->commandTimer - c->lastCommandTime)/1000)

#endif
