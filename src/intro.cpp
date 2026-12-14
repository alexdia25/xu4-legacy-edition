/*
 * $Id$
 */


#include <algorithm>
#include <cstring>
#include "u4.h"

#include "intro.h"
#include "update.h"
#include "gamepad.h"
#include "context.h"
#include "location.h"
#include "discourse.h"
#include "docs.h"
#include "docreader.h"
#include "gamebrowser.h"
#include "worldmap.h"
#include "game.h"
#include "image.h"

#include "debug.h"
#include "error.h"
#include "imagemgr.h"
#include "legacy.h"
#include "sound.h"
#include "party.h"
#include "screen.h"
#include "settings.h"
#include "tileset.h"
#include "u4file.h"
#include "steam.h"
#include "utils.h"
#include "xu4.h"

#ifdef GPU_RENDER
extern bool loadMapData(Map *map, U4FILE *uf, Symbol borderTile);
#endif
#include "gpu.h"

extern uint32_t getTicks();

using namespace std;

#define INTRO_MAP_HEIGHT 5
#define INTRO_MAP_WIDTH 19
#define INTRO_TEXT_X 0
#define INTRO_TEXT_Y 19
#define INTRO_TEXT_WIDTH 40
#define INTRO_TEXT_HEIGHT 6

#define GYP_PLACES_FIRST 0
#define GYP_PLACES_TWOMORE 1
#define GYP_PLACES_LAST 2
#define GYP_UPON_TABLE 3
#define GYP_SEGUE1 13
#define GYP_SEGUE2 14

#ifndef GPU_RENDER
class IntroObjectState {
public:
    IntroObjectState() : x(0), y(0), tile(0) {}
    int x, y;
    MapTile tile; /* base tile + tile frame */
};
#endif

/* temporary place-holder for settings changes */
SettingsData settingsChanged;

const int IntroBinData::INTRO_TEXT_OFFSET = 17445 - 1;  // (start at zero)
const int IntroBinData::INTRO_MAP_OFFSET = 30339;
const int IntroBinData::INTRO_FIXUPDATA_OFFSET = 29806;
const int IntroBinData::INTRO_SCRIPT_TABLE_SIZE = 548;
const int IntroBinData::INTRO_SCRIPT_TABLE_OFFSET = 30434;
const int IntroBinData::INTRO_BASETILE_TABLE_SIZE = 15;
const int IntroBinData::INTRO_BASETILE_TABLE_OFFSET = 16584;
const int IntroBinData::BEASTIE1_FRAMES = 0x80;
const int IntroBinData::BEASTIE2_FRAMES = 0x40;
const int IntroBinData::BEASTIE_FRAME_TABLE_OFFSET = 0x7380;
const int IntroBinData::BEASTIE1_FRAMES_OFFSET = 0;
const int IntroBinData::BEASTIE2_FRAMES_OFFSET = 0x78;

IntroBinData::IntroBinData() :
    sigData(NULL),
    scriptTable(NULL),
    baseTileTable(NULL),
    beastie1FrameTable(NULL),
    beastie2FrameTable(NULL) {
}

IntroBinData::~IntroBinData() {
    delete [] sigData;
    delete [] scriptTable;
    delete [] baseTileTable;
    delete [] beastie1FrameTable;
    delete [] beastie2FrameTable;

    introQuestions.clear();
    introText.clear();
    introGypsy.clear();
}

bool IntroBinData::load() {
    int i;
    const UltimaSaveIds* usaveIds = xu4.config->usaveIds();
    const Tileset* tileset = xu4.config->tileset();

    U4FILE *title = u4fopen("title.exe");
    if (!title)
        return false;

    introQuestions = u4read_stringtable(title, INTRO_TEXT_OFFSET, 28);
    introText = u4read_stringtable(title, -1, 24);
    introGypsy = u4read_stringtable(title, -1, 15);

    /* clean up stray newlines at end of strings */
    for (i = 0; i < 15; i++) {
        string& str = introGypsy[i];
        if (! str.empty() && str.back() == '\n')
           str.pop_back();
    }

    if (sigData)
        delete sigData;
    sigData = new uint8_t[533];
    u4fseek(title, INTRO_FIXUPDATA_OFFSET, SEEK_SET);
    u4fread(sigData, 1, 533, title);

    u4fseek(title, INTRO_MAP_OFFSET, SEEK_SET);
#ifdef GPU_RENDER
    introMap.id     = 255;      // Unique Id required by screenUpdateMap.
    introMap.border_behavior = Map::BORDER_WRAP;
    introMap.width  = INTRO_MAP_WIDTH;
    introMap.height = INTRO_MAP_HEIGHT;
    introMap.flags  = NO_LINE_OF_SIGHT;
    introMap.tileset = xu4.config->tileset();
    loadMapData(&introMap, title, 0);
#else
    introMap.resize(INTRO_MAP_WIDTH * INTRO_MAP_HEIGHT, MapTile(0));
    for (i = 0; i < INTRO_MAP_HEIGHT * INTRO_MAP_WIDTH; i++)
        introMap[i] = usaveIds->moduleId(u4fgetc(title));
#endif

    u4fseek(title, INTRO_SCRIPT_TABLE_OFFSET, SEEK_SET);
    scriptTable = new uint8_t[INTRO_SCRIPT_TABLE_SIZE];
    u4fread(scriptTable, 1, INTRO_SCRIPT_TABLE_SIZE, title);

    u4fseek(title, INTRO_BASETILE_TABLE_OFFSET, SEEK_SET);
    baseTileTable = new const Tile*[INTRO_BASETILE_TABLE_SIZE];
    for (i = 0; i < INTRO_BASETILE_TABLE_SIZE; i++) {
        MapTile tile = usaveIds->moduleId(u4fgetc(title));
        baseTileTable[i] = tileset->get(tile.id);
    }

    /* --------------------------
       load beastie frame table 1
       -------------------------- */
    beastie1FrameTable = new uint8_t[BEASTIE1_FRAMES];
    u4fseek(title, BEASTIE_FRAME_TABLE_OFFSET + BEASTIE1_FRAMES_OFFSET, SEEK_SET);
    for (i = 0; i < BEASTIE1_FRAMES; i++) {
        beastie1FrameTable[i] = u4fgetc(title);
    }

    /* --------------------------
       load beastie frame table 2
       -------------------------- */
    beastie2FrameTable = new uint8_t[BEASTIE2_FRAMES];
    u4fseek(title, BEASTIE_FRAME_TABLE_OFFSET + BEASTIE2_FRAMES_OFFSET, SEEK_SET);
    for (i = 0; i < BEASTIE2_FRAMES; i++) {
        beastie2FrameTable[i] = u4fgetc(title);
    }

    u4fclose(title);

    return true;
}

IntroController::IntroController() :
    Controller(1),
    backgroundArea(),
    menuArea(1 * CHAR_WIDTH, 13 * CHAR_HEIGHT, 38, 11),
    extendedMenuArea(2 * CHAR_WIDTH, 10 * CHAR_HEIGHT, 36, 13),
    questionArea(INTRO_TEXT_X * CHAR_WIDTH, INTRO_TEXT_Y * CHAR_HEIGHT, INTRO_TEXT_WIDTH, INTRO_TEXT_HEIGHT),
    mapArea(BORDER_WIDTH, (TILE_HEIGHT * 6) + BORDER_HEIGHT, INTRO_MAP_WIDTH, INTRO_MAP_HEIGHT),
    binData(NULL),
    titles(),                   // element list
    title(titles.begin()),      // element iterator
    bSkipTitles(false),
    apple2Title(false),
    c64Title(false),
    smsTitle(false),
    bookTitle(false),
    inGame(false),
    inGameMenu(false),
    hubStatus("")
{
    // initialize menus
    confMenu.setTitle("XU4 Configuration:", 0, 0);
    confMenu.add(MI_CONF_VIDEO,               "\010 Video Options",              2,  2,/*'v'*/  2);
    confMenu.add(MI_CONF_SOUND,               "\010 Sound Options",              2,  3,/*'s'*/  2);
    confMenu.add(MI_CONF_INPUT,               "\010 Input Options",              2,  4,/*'i'*/  2);
    confMenu.add(MI_CONF_SPEED,               "\010 Speed Options",              2,  5,/*'p'*/  3);
    confMenu.add(MI_CONF_MODULES,             "\010 Graphics & Music",           2,  6,/*'r'*/  3);
    confMenu.add(MI_CONF_01, new BoolMenuItem("Game Enhancements         %s",    2,  7,/*'e'*/  5, &settingsChanged.enhancements));
    confMenu.add(MI_CONF_GAMEPLAY,            "\010 Enhanced Gameplay Options",  2,  9,/*'g'*/ 11);
    confMenu.add(MI_CONF_INTERFACE,           "\010 Enhanced Interface Options", 2, 10,/*'n'*/ 12);
    confMenu.add(MI_CONF_LEGACY,              "\010 Legacy Edition Options",     2, 11,/*'l'*/  2);
    confMenu.add(CANCEL,                      "\017 Main Menu",                  2, 12,/*'m'*/  2);
    confMenu.addShortcutKey(CANCEL, ' ');
    confMenu.addShortcutKey(CANCEL, U4_ESC);
    confMenu.setClosesMenu(CANCEL);

    /* set the default visibility of the two enhancement menus */
    confMenu.getItemById(MI_CONF_GAMEPLAY)->setVisible(xu4.settings->enhancements);
    confMenu.getItemById(MI_CONF_INTERFACE)->setVisible(xu4.settings->enhancements);

    videoMenu.setTitle("Video Options:", 0, 0);
    videoMenu.add(MI_VIDEO_CONF_GFX,              "\010 Game Graphics Options",  2,  2,/*'g'*/  2);
    videoMenu.add(MI_VIDEO_04,    new IntMenuItem("Scale                x%d", 2,  4,/*'s'*/  0, reinterpret_cast<int *>(&settingsChanged.scale), 1, 5, 1));
    videoMenu.add(MI_VIDEO_05,  (new BoolMenuItem("Mode                 %s",  2,  5,/*'m'*/  0, &settingsChanged.fullscreen))->setValueStrings("Fullscreen", "Window"));
    videoMenu.add(MI_VIDEO_06,   new EnumMenuItem("Filter               %s",  2,  6,/*'f'*/  0, &settingsChanged.filter, screenGetFilterNames()));
    videoMenu.add(MI_VIDEO_08,    new IntMenuItem("Gamma                %s",  2,  7,/*'a'*/  1, &settingsChanged.gamma, 50, 150, 10, MENU_OUTPUT_GAMMA));
    videoMenu.add(MI_VIDEO_SMOOTH, new BoolMenuItem("Smooth Motion        %s",  2,  8,/*'o'*/  2, &settingsChanged.legacy.smoothMotion));
    videoMenu.add(USE_SETTINGS,                   "\010 Use These Settings",  2, 11,/*'u'*/  2);
    videoMenu.add(CANCEL,                         "\010 Cancel",              2, 12,/*'c'*/  2);
    videoMenu.addShortcutKey(CANCEL, ' ');
    videoMenu.addShortcutKey(CANCEL, U4_ESC);
    videoMenu.setClosesMenu(USE_SETTINGS);
    videoMenu.setClosesMenu(CANCEL);

    gfxMenu.setTitle("Game Graphics Options", 0,0);
    gfxMenu.add(MI_GFX_TILE_TRANSPARENCY,               (new BoolMenuItem("Tile Backgrounds   %s", 2,  2,/*'t'*/ 0, &settingsChanged.enhancementsOptions.u4TileTransparencyHack))->setValueStrings("Transparent", "DOS Black"));
    gfxMenu.add(MI_GFX_TILE_TRANSPARENCY_SHADOW_SIZE,    new IntMenuItem("  Shadow Size:     %d", 2,  3,/*'s'*/ 9, &settingsChanged.enhancementsOptions.u4TrileTransparencyHackShadowBreadth, 0, 16, 1));
    gfxMenu.add(MI_GFX_TILE_TRANSPARENCY_SHADOW_OPACITY, new IntMenuItem("  Shadow Opacity:  %d", 2,  4,/*'o'*/ 9, &settingsChanged.enhancementsOptions.u4TileTransparencyHackPixelShadowOpacity, 8, 256, 8));
    gfxMenu.add(MI_GFX_MAP_VIEW,                        new EnumMenuItem("Map View           %s", 2,  5,/*'m'*/ 0, &settingsChanged.legacy.mapView, Settings::mapViewStrings()));
    gfxMenu.add(MI_VIDEO_02,                          new StringMenuItem("Gem Layout         %s", 2,  6,/*'e'*/ 1, &settingsChanged.gemLayout, screenGetGemLayoutNames()));
    gfxMenu.add(MI_VIDEO_03,                            new EnumMenuItem("Line Of Sight      %s", 2,  7,/*'l'*/ 0, &settingsChanged.lineOfSight, screenGetLineOfSightStyles()));
    gfxMenu.add(MI_VIDEO_07,                            new BoolMenuItem("Screen Shaking     %s", 2,  8,/*'k'*/ 8, &settingsChanged.screenShakes));
    gfxMenu.add(MI_GFX_SCANLINES,                       new BoolMenuItem("Scanlines          %s", 2,  9,/*'c'*/ 1, &settingsChanged.legacy.scanlines));
    gfxMenu.add(MI_GFX_BATTERY,                         new BoolMenuItem("Battery Saver      %s", 2, 10,/*'b'*/ 0, &settingsChanged.legacy.batterySaver));
    gfxMenu.add(MI_LEGACY_09,                           new BoolMenuItem("Pause Unfocused    %s", 2, 11,/*'p'*/ 0, &settingsChanged.legacy.pauseUnfocused));
    gfxMenu.add(MI_GFX_RETURN,               "\010 Return to Video Options",              2,  12,/*'r'*/  2);
    gfxMenu.addShortcutKey(MI_GFX_RETURN, U4_ESC);
    gfxMenu.setClosesMenu(MI_GFX_RETURN);


    soundMenu.setTitle("Sound Options:", 0, 0);
    soundMenu.add(MI_SOUND_01,  new IntMenuItem("Music Volume         %s", 2,  2,/*'m'*/  0, &settingsChanged.musicVol, 0, MAX_VOLUME, 1, MENU_OUTPUT_VOLUME));
    soundMenu.add(MI_SOUND_02,  new IntMenuItem("Sound Effect Volume  %s", 2,  3,/*'s'*/  0, &settingsChanged.soundVol, 0, MAX_VOLUME, 1, MENU_OUTPUT_VOLUME));
    soundMenu.add(MI_SOUND_03, new BoolMenuItem("Fading               %s", 2,  4,/*'f'*/  0, &settingsChanged.volumeFades));
    soundMenu.add(MI_SOUND_04, new BoolMenuItem("Menu Sounds          %s", 2,  5,/*'e'*/  1, &settingsChanged.legacy.menuSounds));
    soundMenu.add(MI_SOUND_05, new BoolMenuItem("Smoother Sound       %s", 2,  6,/*'o'*/  2, &settingsChanged.legacy.smoothSound));
    soundMenu.add(USE_SETTINGS,                 "\010 Use These Settings", 2, 11,/*'u'*/  2);
    soundMenu.add(CANCEL,                       "\010 Cancel",             2, 12,/*'c'*/  2);
    soundMenu.addShortcutKey(CANCEL, ' ');
    soundMenu.addShortcutKey(CANCEL, U4_ESC);
    soundMenu.setClosesMenu(USE_SETTINGS);
    soundMenu.setClosesMenu(CANCEL);

    inputMenu.setTitle("Keyboard Options:", 0, 0);
    inputMenu.add(MI_INPUT_01,  new IntMenuItem("Repeat Delay        %4d msec", 2,  2,/*'d'*/  7, &settingsChanged.keydelay, 100, MAX_KEY_DELAY, 100));
    inputMenu.add(MI_INPUT_02,  new IntMenuItem("Repeat Interval     %4d msec", 2,  3,/*'i'*/  7, &settingsChanged.keyinterval, 10, MAX_KEY_INTERVAL, 10));
    inputMenu.add(MI_INPUT_PACE, new EnumMenuItem("Held Key Pace     %s", 2,  4,/*'h'*/  0, &settingsChanged.legacy.heldPace, Settings::heldPaceStrings()));
    inputMenu.add(MI_INPUT_SCENE, new BoolMenuItem("Stop At New Scene    %s", 2,  5,/*'n'*/  8, &settingsChanged.legacy.sceneStop));
    /* "Mouse Options:" is drawn in the updateInputMenu() function */
    inputMenu.add(MI_INPUT_03, new BoolMenuItem("Mouse                %s",      2,  7,/*'m'*/  0, &settingsChanged.mouseOptions.enabled));
    inputMenu.add(MI_INPUT_PAD,                 "\010 Gamepad Buttons",         2,  9,/*'g'*/  2);
    inputMenu.add(USE_SETTINGS,                 "\010 Use These Settings",      2, 11,/*'u'*/  2);
    inputMenu.add(CANCEL,                       "\010 Cancel",                  2, 12,/*'c'*/  2);
    inputMenu.addShortcutKey(CANCEL, ' ');
    inputMenu.addShortcutKey(CANCEL, U4_ESC);
    inputMenu.setClosesMenu(USE_SETTINGS);
    inputMenu.setClosesMenu(CANCEL);

    // What each gamepad button does on the map and in combat.
    padMenu.setTitle("Gamepad Buttons In Play:", 0, 0);
    {
    static const char* padRows[PadMap_Count] = {
        "A  %s", "B  %s", "X  %s", "Y  %s", "L  %s", "R  %s"
    };
    for (int i = 0; i < PadMap_Count; ++i)
        padMenu.add(MI_PAD_A + i, new EnumMenuItem(padRows[i], 2, 1 + i, 0, &settingsChanged.legacy.padMap[i], padActionNames));
    }
    padMenu.add(MI_PAD_CLASSIC,               "\010 Classic Layout",         2,  8,/*'c'*/  2);
    padMenu.add(MI_PAD_SMART,                 "\010 Smart Enter Layout",     2,  9,/*'s'*/  2);
    padMenu.add(USE_SETTINGS,                 "\010 Use These Settings",     2, 11,/*'u'*/  2);
    padMenu.add(CANCEL,                       "\010 Cancel",                 2, 12,/*'n'*/  4);
    padMenu.addShortcutKey(CANCEL, ' ');
    padMenu.addShortcutKey(CANCEL, U4_ESC);
    padMenu.setClosesMenu(USE_SETTINGS);
    padMenu.setClosesMenu(CANCEL);

    speedMenu.setTitle("Speed Options:", 0, 0);
    speedMenu.add(MI_SPEED_01, new IntMenuItem("Game Cycles per Second    %3d",      2,  2,/*'g'*/  0, &settingsChanged.gameCyclesPerSecond, 1, MAX_CYCLES_PER_SECOND, 1));
    speedMenu.add(MI_SPEED_02, new IntMenuItem("Battle Speed              %3d",      2,  3,/*'b'*/  0, &settingsChanged.battleSpeed, 1, MAX_BATTLE_SPEED, 1));
    speedMenu.add(MI_SPEED_03, new IntMenuItem("Spell Effect Length       %s",       2,  4,/*'p'*/  1, &settingsChanged.spellEffectSpeed, 1, MAX_SPELL_EFFECT_SPEED, 1, MENU_OUTPUT_SPELL));
    speedMenu.add(MI_SPEED_04, new IntMenuItem("Camping Length            %3d sec",  2,  5,/*'m'*/  2, &settingsChanged.campTime, 1, MAX_CAMP_TIME, 1));
    speedMenu.add(MI_SPEED_05, new IntMenuItem("Inn Rest Length           %3d sec",  2,  6,/*'i'*/  0, &settingsChanged.innTime, 1, MAX_INN_TIME, 1));
    speedMenu.add(MI_SPEED_06, new IntMenuItem("Shrine Meditation Length  %3d sec",  2,  7,/*'s'*/  0, &settingsChanged.shrineTime, 1, MAX_SHRINE_TIME, 1));
    speedMenu.add(MI_SPEED_07, new IntMenuItem("Screen Shake Interval     %3d msec", 2,  8,/*'r'*/  2, &settingsChanged.shakeInterval, MIN_SHAKE_INTERVAL, MAX_SHAKE_INTERVAL, 10));
    speedMenu.add(MI_SPEED_08, new EnumMenuItem("Moon Speed                %s",      2,  9,/*'o'*/  1, &settingsChanged.legacy.moonSpeed, Settings::moonSpeedStrings()));
    speedMenu.add(USE_SETTINGS,                "\010 Use These Settings",            2, 11,/*'u'*/  2);
    speedMenu.add(CANCEL,                      "\010 Cancel",                        2, 12,/*'c'*/  2);
    speedMenu.addShortcutKey(CANCEL, ' ');
    speedMenu.addShortcutKey(CANCEL, U4_ESC);
    speedMenu.setClosesMenu(USE_SETTINGS);
    speedMenu.setClosesMenu(CANCEL);

    /* move the BATTLE DIFFICULTY, DEBUG, and AUTOMATIC ACTIONS settings to "enhancementsOptions" */
    gameplayMenu.setTitle                              ("Enhanced Gameplay Options:", 0, 0);
    gameplayMenu.add(MI_GAMEPLAY_01,   new EnumMenuItem("Battle Difficulty          %s", 2,  2,/*'b'*/  0, &settingsChanged.battleDiff, Settings::battleDiffStrings()));
    gameplayMenu.add(MI_GAMEPLAY_02,   new BoolMenuItem("Fixed Chest Traps          %s", 2,  3,/*'t'*/ 12, &settingsChanged.enhancementsOptions.c64chestTraps));
    gameplayMenu.add(MI_GAMEPLAY_03,   new BoolMenuItem("Gazer Spawns Insects       %s", 2,  4,/*'g'*/  0, &settingsChanged.enhancementsOptions.gazerSpawnsInsects));
    gameplayMenu.add(MI_GAMEPLAY_04,   new BoolMenuItem("Gem View Shows Objects     %s", 2,  5,/*'e'*/  1, &settingsChanged.enhancementsOptions.peerShowsObjects));
    gameplayMenu.add(MI_GAMEPLAY_05,   new BoolMenuItem("Slime Divides              %s", 2,  6,/*'s'*/  0, &settingsChanged.enhancementsOptions.slimeDivides));
    gameplayMenu.add(MI_GAMEPLAY_SNAP, new BoolMenuItem("Snap Attacks               %s", 2,  7,/*'n'*/  2, &settingsChanged.legacy.snapAttacks));
    gameplayMenu.add(MI_GAMEPLAY_06,   new BoolMenuItem("Debug Mode (Cheats)        %s", 2,  8,/*'d'*/  0, &settingsChanged.debug));
    gameplayMenu.add(MI_RULES_07,      new BoolMenuItem("Cheats In Settings         %s", 2,  9,/*'i'*/  7, &settingsChanged.legacy.cheatsMenu));
    gameplayMenu.add(MI_RULES_CHEATS,                   "\010 Cheats",                   2, 10,/*'h'*/  3);
    gameplayMenu.add(USE_SETTINGS,                      "\010 Use These Settings",       2, 11,/*'u'*/  2);
    gameplayMenu.add(CANCEL,                            "\010 Cancel",                   2, 12,/*'c'*/  2);
    gameplayMenu.addShortcutKey(CANCEL, ' ');
    gameplayMenu.addShortcutKey(CANCEL, U4_ESC);
    gameplayMenu.setClosesMenu(USE_SETTINGS);
    gameplayMenu.setClosesMenu(CANCEL);

    interfaceMenu.setTitle("Enhanced Interface Options:", 0, 0);
    interfaceMenu.add(MI_INTERFACE_01, new BoolMenuItem("Automatic Actions          %s", 2,  2,/*'a'*/  0, &settingsChanged.shortcutCommands));
    /* "(Open, Jimmy, etc.)" */
    interfaceMenu.add(MI_INTERFACE_02, new BoolMenuItem("Set Active Player          %s", 2,  4,/*'p'*/ 11, &settingsChanged.enhancementsOptions.activePlayer));
    interfaceMenu.add(MI_INTERFACE_03, new BoolMenuItem("Smart 'Enter' Key          %s", 2,  5,/*'e'*/  7, &settingsChanged.enhancementsOptions.smartEnterKey));
    interfaceMenu.add(MI_INTERFACE_04, new BoolMenuItem("Text Colorization          %s", 2,  6,/*'t'*/  0, &settingsChanged.enhancementsOptions.textColorization));
    interfaceMenu.add(MI_INTERFACE_05, new BoolMenuItem("Ultima V Shrines           %s", 2,  7,/*'s'*/  9, &settingsChanged.enhancementsOptions.u5shrines));
    interfaceMenu.add(MI_INTERFACE_06, new BoolMenuItem("Ultima V Spell Mixing      %s", 2,  8,/*'m'*/ 15, &settingsChanged.enhancementsOptions.u5spellMixing));
    interfaceMenu.add(MI_INTERFACE_08, new BoolMenuItem("Party Colours              %s", 2,  9,/*'c'*/  6, &settingsChanged.legacy.partyColours));
    interfaceMenu.add(MI_INTERFACE_09, new BoolMenuItem("Dim Topics Asked           %s", 2, 10,/*'d'*/  0, &settingsChanged.legacy.dimAsked));
    interfaceMenu.add(USE_SETTINGS,                     "\010 Use These Settings",       2, 11,/*'u'*/  2);
    interfaceMenu.add(CANCEL,                           "\010 Cancel",                   2, 12,/*'c'*/  2);
    interfaceMenu.addShortcutKey(CANCEL, ' ');
    interfaceMenu.addShortcutKey(CANCEL, U4_ESC);

    LegacyOptions& lo = settingsChanged.legacy;
    // The Legacy Edition options are pages in a row, with Next Page and
    // Previous Page; Use and Cancel close them all (see runLegacyPages).
    legacyMenu.setTitle("Legacy Edition Options (1/7):", 0, 0);
    legacyMenu.add(MI_INTERFACE_07, new BoolMenuItem("Console (SMS) Menus      %s", 2,  1,/*'m'*/ 14, &settingsChanged.enhancementsOptions.smsInterface));
    legacyMenu.add(MI_LEGACY_01, new BoolMenuItem("Walk Into To Act         %s", 2,  2,/*'w'*/  0, &lo.bumpToAct));
    legacyMenu.add(MI_LEGACY_02, new BoolMenuItem("Fold Repeated Moves      %s", 2,  3,/*'f'*/  0, &lo.foldMoves));
    legacyMenu.add(MI_LEGACY_03, new BoolMenuItem("Cancel Spends No Turn    %s", 2,  4,/*'s'*/  7, &lo.freeCancel));
    legacyMenu.add(MI_LEGACY_07, new EnumMenuItem("Auto Combat     %s", 2,  5,/*'a'*/  0, &lo.autoCombat, Settings::autoCombatStrings()));
    legacyMenu.add(MI_LEGACY_08, new EnumMenuItem("Dungeon Map     %s", 2,  6,/*'d'*/  0, &lo.dungeonMap, Settings::dungeonMapStrings()));
    legacyMenu.add(MI_LEGACY_04, new BoolMenuItem("Shops Compare Arms       %s", 2,  7,/*'o'*/  2, &lo.shopCompare));
    legacyMenu.add(MI_LEGACY_05, new BoolMenuItem("Spell Info In Lists      %s", 2,  8,/*'i'*/  6, &lo.spellInfo));
    legacyMenu.add(MI_LEGACY_06, new BoolMenuItem("Heal In Action Menu      %s", 2,  9,/*'h'*/  0, &lo.healShortcut));
    legacyMenu.add(MI_LEGACY_NEXT,                 "\010 Next Page",              2, 10,/*'n'*/  2);
    legacyMenu.add(USE_SETTINGS,                   "\010 Use These Settings",     2, 11,/*'u'*/  2);
    legacyMenu.add(CANCEL,                         "\010 Cancel",                 2, 12,/*'c'*/  2);
    legacyMenu.addShortcutKey(CANCEL, ' ');
    legacyMenu.addShortcutKey(CANCEL, U4_ESC);
    legacyMenu.setClosesMenu(MI_LEGACY_NEXT);
    legacyMenu.setClosesMenu(USE_SETTINGS);
    legacyMenu.setClosesMenu(CANCEL);

    rulesMenu.setTitle("Rules (2/7):", 0, 0);
    rulesMenu.add(MI_RULES_PRESET, new EnumMenuItem("Difficulty      %s", 2,  1,/*'d'*/  0, &lo.preset, Settings::legacyPresetStrings()));
    rulesMenu.add(MI_RULES_01, new BoolMenuItem("  Poison Kills           %s", 2,  2,/*'k'*/  9, &lo.poisonKills));
    rulesMenu.add(MI_RULES_02, new EnumMenuItem("  Starvation    %s", 2,  3,/*'s'*/  2, &lo.starvation, Settings::starvationStrings()));
    rulesMenu.add(MI_RULES_03, new BoolMenuItem("  Shared Experience      %s", 2,  4,/*'e'*/  9, &lo.sharedXp));
    rulesMenu.add(MI_RULES_04, new EnumMenuItem("  Turn Timer    %s", 2,  5,/*'t'*/  2, &lo.turnTimer, Settings::turnTimerStrings()));
    rulesMenu.add(MI_RULES_05, new BoolMenuItem("  Party Wipe     %s", 2,  6,/*'w'*/  8, &lo.wipeChoice));
    rulesMenu.add(MI_RULES_09, new BoolMenuItem("Hit Wakes Sleepers       %s", 2,  7,/*'h'*/  0, &lo.wakeOnHit));
    rulesMenu.add(MI_RULES_10, new EnumMenuItem("Armour Bonus    %s", 2,  8,/*'a'*/  0, &lo.armourBonus, Settings::armourBonusStrings()));
    rulesMenu.add(MI_LEGACY_PREV,                 "\010 Previous Page",          2,  9,/*'p'*/  2);
    rulesMenu.add(MI_LEGACY_NEXT,                 "\010 Next Page",              2, 10,/*'n'*/  2);
    rulesMenu.add(USE_SETTINGS,                   "\010 Use These Settings",     2, 11,/*'u'*/  2);
    rulesMenu.add(CANCEL,                         "\010 Cancel",                 2, 12,/*'c'*/  2);
    rulesMenu.addShortcutKey(CANCEL, ' ');
    rulesMenu.addShortcutKey(CANCEL, U4_ESC);
    rulesMenu.setClosesMenu(MI_LEGACY_PREV);
    rulesMenu.setClosesMenu(MI_LEGACY_NEXT);
    rulesMenu.setClosesMenu(USE_SETTINGS);
    rulesMenu.setClosesMenu(CANCEL);

    rulesMenu2.setTitle("More Rules & Saving (3/7):", 0, 0);
    rulesMenu2.add(MI_RULES_11, new BoolMenuItem("Heavy Hitters            %s", 2,  1,/*'v'*/  3, &lo.heavyHitters));
    rulesMenu2.add(MI_RULES_12, new BoolMenuItem("Ambush Wakes Sleepers    %s", 2,  2,/*'w'*/  7, &lo.ambushWakes));
    rulesMenu2.add(MI_RULES_13, new BoolMenuItem("Idle Fights Pause        %s", 2,  3,/*'i'*/  0, &lo.idlePause));
    rulesMenu2.add(MI_RULES_14, new BoolMenuItem("Cancel Keeps Mana        %s", 2,  4,/*'k'*/  7, &lo.cancelMana));
    rulesMenu2.add(MI_RULES_06, new BoolMenuItem("Autosave & History       %s", 2,  5,/*'a'*/  0, &lo.autosave));
    rulesMenu2.add(MI_RULES_08, new BoolMenuItem("Keep Characters          %s", 2,  6,/*'h'*/  6, &lo.keepCharacters));
    rulesMenu2.add(MI_MORE_PERCHAR, new BoolMenuItem("Settings Per Character   %s", 2,  7,/*'e'*/  1, &lo.perCharacter));
    rulesMenu2.add(MI_RULES_STEAM, new BoolMenuItem("Steam Cloud Saves        %s", 2,  8,/*'t'*/  1, &lo.steamSaves));
    rulesMenu2.add(MI_LEGACY_PREV,                 "\010 Previous Page",          2,  9,/*'p'*/  2);
    rulesMenu2.add(MI_LEGACY_NEXT,                 "\010 Next Page",              2, 10,/*'n'*/  2);
    rulesMenu2.add(USE_SETTINGS,                   "\010 Use These Settings",     2, 11,/*'u'*/  2);
    rulesMenu2.add(CANCEL,                         "\010 Cancel",                 2, 12,/*'c'*/  2);
    rulesMenu2.addShortcutKey(CANCEL, ' ');
    rulesMenu2.addShortcutKey(CANCEL, U4_ESC);
    rulesMenu2.setClosesMenu(MI_LEGACY_PREV);
    rulesMenu2.setClosesMenu(MI_LEGACY_NEXT);
    rulesMenu2.setClosesMenu(USE_SETTINGS);
    rulesMenu2.setClosesMenu(CANCEL);

    moreMenu.setTitle("Help & Screen (4/7):", 0, 0);
    moreMenu.add(MI_MORE_HINTS, new BoolMenuItem("Journal Hints            %s", 2,  1,/*'j'*/  0, &lo.journalHints));
    moreMenu.add(MI_MORE_TIPS, new BoolMenuItem("Combat Tips              %s", 2,  2,/*'t'*/  7, &lo.combatTips));
    moreMenu.add(MI_MORE_ASK, new BoolMenuItem("Ask Rules At New Game    %s", 2,  3,/*'r'*/  4, &lo.askRules));
    moreMenu.add(MI_MORE_GUIDE, new BoolMenuItem("Spoiler Guide            %s", 2,  4,/*'g'*/  8, &lo.spoilerGuide));
    moreMenu.add(MI_MORE_UPDATE, new BoolMenuItem("Update Notice            %s", 2,  5,/*'e'*/  5, &lo.updateNotice));
    moreMenu.add(MI_MORE_BLOCK, new BoolMenuItem("Say What Blocks          %s", 2,  6,/*'w'*/  4, &lo.blockReason));
    moreMenu.add(MI_MORE_QUICKFX, new BoolMenuItem("Effects Don't Stop Play  %s", 2,  7,/*'d'*/  8, &lo.quickFx));
    moreMenu.add(MI_MORE_FRAME, new BoolMenuItem("Frame Colour By Place    %s", 2,  8,/*'f'*/  0, &lo.frameTint));
    moreMenu.add(MI_LEGACY_PREV,                 "\010 Previous Page",          2,  9,/*'p'*/  2);
    moreMenu.add(MI_LEGACY_NEXT,                 "\010 Next Page",              2, 10,/*'n'*/  2);
    moreMenu.add(USE_SETTINGS,                   "\010 Use These Settings",     2, 11,/*'u'*/  2);
    moreMenu.add(CANCEL,                         "\010 Cancel",                 2, 12,/*'c'*/  2);
    moreMenu.addShortcutKey(CANCEL, ' ');
    moreMenu.addShortcutKey(CANCEL, U4_ESC);
    moreMenu.setClosesMenu(MI_LEGACY_PREV);
    moreMenu.setClosesMenu(MI_LEGACY_NEXT);
    moreMenu.setClosesMenu(USE_SETTINGS);
    moreMenu.setClosesMenu(CANCEL);

    moreMenu2.setTitle("Action Menus & Spells (5/7):", 0, 0);
    moreMenu2.add(MI_MORE_COUNTS, new BoolMenuItem("Counts In Action Menu    %s", 2,  1,/*'o'*/  1, &lo.menuCounts));
    moreMenu2.add(MI_MORE_LIGHT, new BoolMenuItem("Light In The Dark        %s", 2,  2,/*'l'*/  0, &lo.lightFirst));
    moreMenu2.add(MI_MORE_STEAL, new BoolMenuItem("Name Stealing            %s", 2,  3,/*'s'*/  5, &lo.nameSteal));
    moreMenu2.add(MI_MORE_XP, new BoolMenuItem("Experience On Ztats      %s", 2,  4,/*'e'*/  0, &lo.xpOnZtats));
    moreMenu2.add(MI_MORE_SPELL, new BoolMenuItem("Spell Card Extras        %s", 2,  5,/*'a'*/  7, &lo.spellExtras));
    moreMenu2.add(MI_MORE_SPELLS, new BoolMenuItem("Quick Spells In Menus    %s", 2,  6,/*'q'*/  0, &lo.spellShortcuts));
    moreMenu2.add(MI_MORE_MIX, new BoolMenuItem("Quick Mixing             %s", 2,  7,/*'m'*/  6, &lo.quickMix));
    moreMenu2.add(MI_MORE_WHO, new BoolMenuItem("Who? Picks Likely One    %s", 2,  8,/*'w'*/  0, &lo.smartWho));
    moreMenu2.add(MI_LEGACY_PREV,                 "\010 Previous Page",          2,  9,/*'p'*/  2);
    moreMenu2.add(MI_LEGACY_NEXT,                 "\010 Next Page",              2, 10,/*'n'*/  2);
    moreMenu2.add(USE_SETTINGS,                   "\010 Use These Settings",     2, 11,/*'u'*/  2);
    moreMenu2.add(CANCEL,                         "\010 Cancel",                 2, 12,/*'c'*/  2);
    moreMenu2.addShortcutKey(CANCEL, ' ');
    moreMenu2.addShortcutKey(CANCEL, U4_ESC);
    moreMenu2.setClosesMenu(MI_LEGACY_PREV);
    moreMenu2.setClosesMenu(MI_LEGACY_NEXT);
    moreMenu2.setClosesMenu(USE_SETTINGS);
    moreMenu2.setClosesMenu(CANCEL);

    moreMenu3.setTitle("Fights & Shops (6/7):", 0, 0);
    moreMenu3.add(MI_MORE_AUTO, new BoolMenuItem("Auto Combat Extras       %s", 2,  1,/*'a'*/  0, &lo.autoExtras));
    moreMenu3.add(MI_MORE_SNAP, new BoolMenuItem("Snap Target Mark         %s", 2,  2,/*'k'*/ 15, &lo.snapMark));
    moreMenu3.add(MI_MORE_REACH, new BoolMenuItem("Out Of Reach Is Free     %s", 2,  3,/*'o'*/  0, &lo.outOfReach));
    moreMenu3.add(MI_MORE_DIALS, new BoolMenuItem("Shop Dials Stop At Gold  %s", 2,  4,/*'d'*/  5, &lo.capDials));
    moreMenu3.add(MI_MORE_WARES, new BoolMenuItem("Grey Wares Too Dear      %s", 2,  5,/*'g'*/  0, &lo.shopColours));
    moreMenu3.add(MI_MORE_BUYER, new BoolMenuItem("Shop Buyer First         %s", 2,  6,/*'b'*/  5, &lo.shopBuyer));
    moreMenu3.add(MI_LEGACY_PREV,                 "\010 Previous Page",          2,  7,/*'p'*/  2);
    moreMenu3.add(MI_LEGACY_NEXT,                 "\010 Next Page",              2,  8,/*'n'*/  2);
    moreMenu3.add(USE_SETTINGS,                   "\010 Use These Settings",     2, 11,/*'u'*/  2);
    moreMenu3.add(CANCEL,                         "\010 Cancel",                 2, 12,/*'c'*/  2);
    moreMenu3.addShortcutKey(CANCEL, ' ');
    moreMenu3.addShortcutKey(CANCEL, U4_ESC);
    moreMenu3.setClosesMenu(MI_LEGACY_PREV);
    moreMenu3.setClosesMenu(MI_LEGACY_NEXT);
    moreMenu3.setClosesMenu(USE_SETTINGS);
    moreMenu3.setClosesMenu(CANCEL);

    moreMenu4.setTitle("Maps & Moving (7/7):", 0, 0);
    moreMenu4.add(MI_MORE_HERE, new BoolMenuItem("Map Opens Where You Are  %s", 2,  1,/*'m'*/  0, &lo.mapHere));
    moreMenu4.add(MI_MORE_GATES, new BoolMenuItem("Moongates Say Where      %s", 2,  2,/*'o'*/  1, &lo.gateNotes));
    moreMenu4.add(MI_MORE_PLACES, new BoolMenuItem("Heard-Of Places On Map   %s", 2,  3,/*'h'*/  0, &lo.mapPlaces));
    moreMenu4.add(MI_MORE_FOES, new BoolMenuItem("Creatures On Mini Map    %s", 2,  4,/*'r'*/  1, &lo.mapCreatures));
    moreMenu4.add(MI_MORE_STEP, new BoolMenuItem("Step Onto To Use         %s", 2,  5,/*'t'*/ 10, &lo.stepOnto));
    moreMenu4.add(MI_MORE_TOWNFIX, new BoolMenuItem("Fix Town Data Mistakes   %s", 2,  6,/*'x'*/  2, &lo.townFixes));
    moreMenu4.add(MI_LEGACY_PREV,                 "\010 Previous Page",          2,  7,/*'p'*/  2);
    moreMenu4.add(USE_SETTINGS,                   "\010 Use These Settings",     2, 11,/*'u'*/  2);
    moreMenu4.add(CANCEL,                         "\010 Cancel",                 2, 12,/*'c'*/  2);
    moreMenu4.addShortcutKey(CANCEL, ' ');
    moreMenu4.addShortcutKey(CANCEL, U4_ESC);
    moreMenu4.setClosesMenu(MI_LEGACY_PREV);
    moreMenu4.setClosesMenu(USE_SETTINGS);
    moreMenu4.setClosesMenu(CANCEL);

    ((BoolMenuItem*) rulesMenu.getItemById(MI_RULES_05))->setValueStrings("Ask To Reload", "Lord British");

    gameMenu.setTitle("Game Menu:", 0, 0);
    gameMenu.add(CANCEL,          "\017 Return to Game",       2,  1,/*'r'*/  2);
    gameMenu.add(MI_HUB_JOURNAL,  "\010 Journal",              2,  2,/*'j'*/  2);
    gameMenu.add(MI_HUB_HELP,     "\010 How to Play",          2,  3,/*'h'*/  2);
    gameMenu.add(MI_HUB_TIPS,     "\010 Tips",                 2,  4,/*'t'*/  2);
    gameMenu.add(MI_HUB_BOOKS,    "\010 Books of Britannia",   2,  5,/*'b'*/  2);
    gameMenu.add(MI_HUB_MAP,      "\010 World Map",            2,  6,/*'w'*/  2);
    gameMenu.add(MI_HUB_SAVE,     "\010 Save Game",            2,  7,/*'s'*/  2);
    gameMenu.add(MI_HUB_LOAD,     "\010 Load a Save",          2,  8,/*'l'*/  2);
    gameMenu.add(MI_HUB_SETTINGS, "\010 Settings",             2,  9,/*'e'*/  3);
    gameMenu.add(MI_HUB_MODULES,  "\010 Graphics & Music",     2, 10,/*'g'*/  2);
    gameMenu.add(MI_HUB_QUIT,     "\010 Quit Game",            2, 11,/*'q'*/  2);
    gameMenu.addShortcutKey(MI_HUB_MAP, 'm');
    gameMenu.addShortcutKey(MI_HUB_BOOKS, 'd');
    gameMenu.addShortcutKey(CANCEL, U4_ESC);
    gameMenu.addShortcutKey(CANCEL, U4_PAD_SELECT);
    gameMenu.setClosesMenu(CANCEL);
    initMenuHelp();

    quitMenu.setTitle("Quit Game:", 0, 0);
    quitMenu.add(MI_QUIT_SAVE,    "\010 Save and Quit",        2,  2,/*'s'*/  2);
    quitMenu.add(MI_QUIT_NOSAVE,  "\010 Quit Without Saving",  2,  3,/*'q'*/  2);
    quitMenu.add(CANCEL,          "\017 Cancel",               2,  5,/*'c'*/  2);
    quitMenu.addShortcutKey(CANCEL, U4_ESC);
    quitMenu.addShortcutKey(CANCEL, ' ');
    quitMenu.setClosesMenu(MI_QUIT_SAVE);
    quitMenu.setClosesMenu(MI_QUIT_NOSAVE);
    quitMenu.setClosesMenu(CANCEL);

    cheatsMenu.setTitle("Cheats:", 0, 0);
    cheatsMenu.add(MI_CHEAT_HEAL,     "Heal & Cure The Party",     2,  1,/*'h'*/  0);
    cheatsMenu.add(MI_CHEAT_GOLD,     "Gold +500",                 2,  2,/*'g'*/  0);
    cheatsMenu.add(MI_CHEAT_FOOD,     "Food +100",                 2,  3,/*'f'*/  0);
    cheatsMenu.add(MI_CHEAT_REAGENTS, "Reagents +10",              2,  4,/*'r'*/  0);
    cheatsMenu.add(MI_CHEAT_TOOLS,    "Keys, Gems & Torches +5",   2,  5,/*'k'*/  0);
    cheatsMenu.add(MI_CHEAT_LEVEL,    "Raise Every Level",         2,  6,/*'l'*/  6);
    cheatsMenu.add(MI_CHEAT_VIRTUE,   "Advance Every Virtue",      2,  7,/*'v'*/  8);
    cheatsMenu.add(MI_CHEAT_ITEMS,    "All Quest Items",           2,  8,/*'q'*/  4);
    cheatsMenu.add(MI_CHEAT_EQUIP,    "Best Arms & Armour",        2,  9,/*'b'*/  0);
    cheatsMenu.add(MI_CHEAT_MAP,      "Map All Of Britannia",      2, 10,/*'m'*/  0);
    cheatsMenu.add(CANCEL,            "\010 Done",                 2, 12,/*'d'*/  2);
    cheatsMenu.addShortcutKey(CANCEL, ' ');
    cheatsMenu.addShortcutKey(CANCEL, U4_ESC);
    cheatsMenu.setClosesMenu(CANCEL);
    interfaceMenu.setClosesMenu(USE_SETTINGS);
    interfaceMenu.setClosesMenu(CANCEL);
}

IntroController::~IntroController() {
    for (unsigned i=0; i < titles.size(); i++) {
        delete titles[i].srcImage;
        delete titles[i].destImage;
    }
}

bool IntroController::present() {
    init();
    preloadMap();
    listenerId = gs_listen(1<<SENDER_MENU, introNotice, this);

    // Party Wipe: go straight back to the last save.
    if (legacyReloadPending) {
        legacyReloadPending = false;
        mode = INTRO_MENU;

        // The titles are not shown, so undo the faster timer init() set for
        // them or the game would run at that speed.
        bSkipTitles = true;
        xu4.eventHandler->setTimerInterval(1000 /
                                    xu4.settings->gameCyclesPerSecond);
        startGame(true);
    }
    return true;
}

void IntroController::conclude() {
    gs_unplug(listenerId);
    deleteIntro();
}

#ifdef GPU_RENDER
void IntroController::enableMap() {
    Coords center(INTRO_MAP_WIDTH / 2, INTRO_MAP_HEIGHT / 2);
    screenUpdateMap(&mapArea, &binData->introMap, center);
}

#define MAP_ENABLE  enableMap()
#define MAP_DISABLE mapArea.clear()
#else
#define MAP_ENABLE
#define MAP_DISABLE
#endif

/**
 * Initializes intro state and loads in introduction graphics, text
 * and map data from title.exe.
 */
/*
 * Place the views again after the screen size changed.
 */
void IntroController::reinitViews() {
    backgroundArea.reinit();
    menuArea.reinit();
    extendedMenuArea.reinit();
    questionArea.reinit();
    mapArea.reinit();
}

/*
 * Place the menu text for the font of the graphics module (at start, and
 * when another module is chosen during play).
 */
void IntroController::graphicsChanged() {
    // The Apple II title has a narrower map frame which fits the text
    // only when using the 7 pixel wide Apple font.
    bool a2 = (xu4.imageMgr->imageFixup(BKGD_INTRO) == FIXUP_APPLE2INTRO);
    int cw = a2 ? 7 : CHAR_WIDTH;
    menuArea.x         = a2 ? 20 + 7 : 1 * CHAR_WIDTH;
    extendedMenuArea.x = a2 ? 20 + 14 : 2 * CHAR_WIDTH;
    questionArea.x     = a2 ? 20 : INTRO_TEXT_X * CHAR_WIDTH;
    menuArea.setCharWidth(cw);
    extendedMenuArea.setCharWidth(cw);
    questionArea.setCharWidth(cw);

    // A title with a map_frame (NES) has the menu written on its cover, a
    // row higher, and its map framed.
    const SubImage* sub;
    ImageInfo* info = xu4.imageMgr->imageInfo(xu4.config->intern("map_frame"),
                                              &sub);
    bookTitle = (info && sub);
    menuArea.y = (bookTitle ? 12 : 13) * CHAR_HEIGHT;
    if (bookTitle) {
        info->image->getPixel(U4_SCREEN_W / 2, 17 * CHAR_HEIGHT, coverColor);
        menuArea.setBackground(&coverColor);
    } else
        menuArea.setBackground(NULL);

    reinitViews();
}

/*
 * Draw the top of the configuration screens.
 */
void IntroController::drawOptionsTop() {
    backgroundArea.draw(BKGD_OPTIONS_TOP, 0, 0);
}

/*
 * Draw the background of the option screens: the title with a panel for
 * text at the bottom.
 */
void IntroController::drawOptionsBackground() {
    menuArea.setBackground(NULL);
    backgroundArea.draw(BKGD_INTRO);
    if (bookTitle)
        backgroundArea.draw(xu4.config->intern("map_frame"), 0, 96);
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

/*
 * Draw the background of the intro menu or map.
 */
void IntroController::drawMenuBackground(bool map) {
    menuArea.setBackground(bookTitle ? &coverColor : NULL);
    backgroundArea.draw(BKGD_INTRO);
    if (bookTitle) {
        if (map)
            backgroundArea.draw(xu4.config->intern("map_frame"), 0, 96);
    } else if (! map)
        backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

bool IntroController::init() {

    justInitiatedNewGame = false;
    introMusic = musicAvailable(MUSIC_TITLE) ? MUSIC_TITLE : MUSIC_TOWNS;

    uint16_t saveGroup = xu4_setResourceGroup(StageIntro);

    // sigData is referenced during Titles initialization
    binData = new IntroBinData();
    binData->load();

    Symbol sym[2];
    xu4.config->internSymbols(sym, 2, "beast0frame00 beast1frame00");
    beastiesImg = xu4.imageMgr->get(BKGD_ANIMATE);  // Assign resource group.
    beastieSub[0] = beastiesImg->subImageIndex[sym[0]];
    beastieSub[1] = beastiesImg->subImageIndex[sym[1]];

    // The image may set where the beasties are drawn with the optional
    // beast0_pos & beast1_pos subimages.
    {
    static const char* posName[2] = { "beast0_pos", "beast1_pos" };
    beastiePos[0][0] = 0;
    beastiePos[1][0] = 320 - 48;
    for (int i = 0; i < 2; ++i) {
        beastiePos[i][1] = 0;
        std::map<Symbol, int>::const_iterator it =
            beastiesImg->subImageIndex.find(xu4.config->intern(posName[i]));
        if (it != beastiesImg->subImageIndex.end()) {
            const SubImage* pos = beastiesImg->subImages + it->second;
            beastiePos[i][0] = pos->x;
            beastiePos[i][1] = pos->y;
        }
    }

    // With the optional beast_steps subimage (width: the number of
    // frames, height: milliseconds per frame) both beasties step through
    // their frames in order, as the SMS figures do, instead of following
    // the frame tables of the DOS title.
    beastSteps = 0;
    std::map<Symbol, int>::const_iterator it =
        beastiesImg->subImageIndex.find(xu4.config->intern("beast_steps"));
    if (it != beastiesImg->subImageIndex.end()) {
        const SubImage* steps = beastiesImg->subImages + it->second;
        beastSteps  = steps->width;
        beastStepMs = steps->height ? steps->height : 1;
    }
    }

    if (xu4.errorMessage)
        bSkipTitles = true;

    if (bSkipTitles)
    {
        // the init() method is called again from within the
        // game via ALT-Q, so return to the menu
        //
        mode = INTRO_MENU;
        beastiesVisible = true;
        beastieOffset = 0;

        musicPlay(introMusic);
    }
    else
    {
        // initialize the titles
        initTitles();
        mode = INTRO_TITLES;
        beastiesVisible = false;
        beastieOffset = -32;
    }

    beastie1Cycle = 0;
    beastie2Cycle = 0;

    sleepCycles = 0;
    menuSel = 1;
    scrPos = 0;
#ifndef GPU_RENDER
    objectStateTable = new IntroObjectState[IntroBinData::INTRO_BASETILE_TABLE_SIZE];
#endif

    graphicsChanged();

    // only update the screen if we are returning from game mode
    if (bSkipTitles)
        updateScreen();

    xu4_setResourceGroup(saveGroup);
    return true;
}

bool IntroController::hasInitiatedNewGame()
{
    return this->justInitiatedNewGame;
}

/**
 * Frees up data not needed after introduction.
 */
void IntroController::deleteIntro() {
    delete binData;
    binData = NULL;

#ifdef GPU_RENDER
    // Ensure that any running map animations are freed.
    Animator* fa = &xu4.eventHandler->flourishAnim;
    if (fa->used)
        anim_clear(fa);
#else
    delete [] objectStateTable;
    objectStateTable = NULL;
#endif

    xu4_freeResourceGroup(StageIntro);
    beastiesImg = NULL;
}

uint8_t *IntroController::getSigData() {
    ASSERT(binData->sigData != NULL, "intro sig data not loaded");
    return binData->sigData;
}

/**
 * Handles keystrokes during the introduction.
 */
bool IntroController::keyPressed(int key) {
    bool valid = true;

    switch (mode) {

    case INTRO_TITLES:
        // the user pressed a key to abort the sequence
        skipTitles();
        break;

    case INTRO_MAP:
        MAP_DISABLE;
        mode = INTRO_MENU;
        updateScreen();
        break;

    case INTRO_MENU:
        if (EventHandler::smsMenus()) {
            static const char menuKey[] = "rjicaq";
            switch (key) {
            case U4_UP:
                menuSel = (menuSel > 0) ? menuSel - 1 : 5;
                drawMenuCursor();
                return true;
            case U4_DOWN:
                menuSel = (menuSel < 5) ? menuSel + 1 : 0;
                drawMenuCursor();
                return true;
            case U4_ENTER:
            case U4_SPACE:
                key = menuKey[menuSel];
                break;
            }
        }
        switch (key) {
        case 'i':
            initiateNewGame();
            break;
        case 'j':
            journeyOnward();
            break;
        case 'r':
            mode = INTRO_MAP;
            updateScreen();
            MAP_ENABLE;
            break;
        case 'c': {
            // Make a copy of our settings so we can change them.  Apply
            // what using a gamepad switches on first, or the copy would
            // switch it off again when the menus save it.
            EventHandler::smsMenus();
            settingsChanged = *xu4.settings;
            screenHideCursor();
            runMenu(&confMenu, &extendedMenuArea, true);
            screenShowCursor();
            updateScreen();
            break;
        }
        case 'a':
            about();
            break;
        case 'q':
            xu4.eventHandler->quitGame();
            break;
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
        {
            int n = key - '0';
            if (n > MUSIC_NONE && n < MUSIC_MAX)
                musicPlay(introMusic = n);
        }
            break;
        default:
            valid = false;
            break;
        }
        break;

    default:
        ASSERT(0, "key handler called in wrong mode");
        return true;
    }

    return valid || EventHandler::defaultKeyHandler(key);
}

bool IntroController::inputEvent(const InputEvent* ev) {
    int px, py;
    if (EventHandler::pointerTap(ev, &px, &py))
    {
        if (mode == INTRO_TITLES || mode == INTRO_MAP)
            keyPressed(U4_SPACE);
        else if (mode == INTRO_MENU) {
            int cx, cy;
            menuArea.mouseTextPos(ev->x, ev->y, cx, cy);

            // Matches text position in updateScreen().
            if (cx >= 10 && cx <= 28) {
                if (cy >= 5 && cy <= 9) {
                    static const char menuKey[] = "rjica";
                    keyPressed( menuKey[cy - 5] );
                }
            }
        }
    }
    return true;
}

/**
 * Draws the console style cursor beside the main menu items.
 */
void IntroController::drawMenuCursor() {
    if (! EventHandler::smsMenus())
        return;
    for (int i = 0; i < 6; ++i)
        menuArea.textAtFmt(8, 5 + i, "%c", (i == menuSel) ? CHARSET_BULLET : ' ');
}

/**
 * Draws the small map on the intro screen.
 */
void IntroController::drawMap() {
    if (sleepCycles > 0) {
        drawMapStatic();
        drawMapAnimated();
        sleepCycles--;
    }
    else {
        TileId tileId;
        int frame;
        int x, y;
        uint8_t commandNibble;
        uint8_t dataNibble;
        const uint8_t* script = binData->scriptTable;

        do {
            commandNibble = script[scrPos] >> 4;

            switch(commandNibble) {
                /* 0-4 = set object position and tile frame */
            case 0:
            case 1:
            case 2:
            case 3:
            case 4:
                /* ----------------------------------------------------------
                   Set object position and tile frame
                   Format: yi [t(3); x(5)]
                   i = table index
                   x = x coordinate (5 least significant bits of second byte)
                   y = y coordinate
                   t = tile frame (3 most significant bits of second byte)
                   ---------------------------------------------------------- */
                dataNibble = script[scrPos] & 0xf;
                x = script[scrPos+1] & 0x1f;
                y = commandNibble;

                // See if the tile id needs to be recalculated
                tileId = binData->baseTileTable[dataNibble]->getId();
                frame = script[scrPos+1] >> 5;
                if (frame >= binData->baseTileTable[dataNibble]->getFrames()) {
                    frame -= binData->baseTileTable[dataNibble]->getFrames();
                    tileId += 1;
                }

#ifdef GPU_RENDER
                {
                VisualEffect* fx =
                    mapArea.useEffect(dataNibble, tileId, (float)x, (float)y);
                fx->vid += frame;
                }
#else
                objectStateTable[dataNibble].x = x;
                objectStateTable[dataNibble].y = y;
                objectStateTable[dataNibble].tile = MapTile(tileId);
                objectStateTable[dataNibble].tile.frame = frame;
#endif

                scrPos += 2;
                break;
            case 7:
                /* ---------------
                   Delete object
                   Format: 7i
                   i = table index
                   --------------- */
                dataNibble = script[scrPos] & 0xf;
#ifdef GPU_RENDER
                mapArea.removeEffect(dataNibble);
#else
                objectStateTable[dataNibble].tile = 0;
#endif
                scrPos++;
                break;
            case 8:
                /* ----------------------------------------------
                   Redraw intro map and objects, then go to sleep
                   Format: 8c
                   c = cycles to sleep
                   ---------------------------------------------- */
                drawMapStatic();
                drawMapAnimated();

                /* set sleep cycles */
                sleepCycles = script[scrPos] & 0xf;
                scrPos++;
                break;
            case 0xf:
                /* -------------------------------------
                   Jump to the start of the script table
                   Format: f?
                   ? = doesn't matter
                   ------------------------------------- */
                scrPos = 0;
                break;
            default:
                /* invalid command */
                scrPos++;
                break;
            }

        } while (commandNibble != 8);
    }
}

void IntroController::drawMapStatic() {
#ifndef GPU_RENDER
    int x, y;

    // draw unmodified map
    for (y = 0; y < INTRO_MAP_HEIGHT; y++)
        for (x = 0; x < INTRO_MAP_WIDTH; x++)
            mapArea.drawTile(binData->introMap[x + (y * INTRO_MAP_WIDTH)], x, y);
#endif
}

void IntroController::drawMapAnimated() {
#ifndef GPU_RENDER
    int i;

    // draw animated objects
    Image::enableBlend(1);
    for (i = 0; i < IntroBinData::INTRO_BASETILE_TABLE_SIZE; i++) {
        IntroObjectState& state = objectStateTable[i];
        if (state.tile != 0)
            mapArea.drawTile(state.tile, state.x, state.y);
    }
    Image::enableBlend(0);
#endif
}

/**
 * Draws the animated beasts in the upper corners of the screen.
 */
void IntroController::drawBeasties() {
    if (inGame || ! binData || bookTitle)   // No creatures on the NES book.
        return;
    if (beastSteps) {
        int step = (getTicks() / beastStepMs) % beastSteps;
        drawBeastie(0, beastieOffset, step);
        drawBeastie(1, beastieOffset, step);
    } else {
        drawBeastie(0, beastieOffset,
                    binData->beastie1FrameTable[beastie1Cycle]);
        drawBeastie(1, beastieOffset,
                    binData->beastie2FrameTable[beastie2Cycle]);
    }
    if (beastieOffset < 0)
        beastieOffset++;
}

/**
 * Animates the "beasties".  The animate intro image is made up frames
 * for the two creatures in the top left and top right corners of the
 * screen.  This function draws the frame for the given beastie on the
 * screen.  vertoffset is used lower the creatures down from the top
 * of the screen.
 */
void IntroController::drawBeastie(int beast, int vertoffset, int frame) {
    ASSERT(beast == 0 || beast == 1, "invalid beast: %d", beast);

    const SubImage* si = beastiesImg->subImages + beastieSub[beast] + frame;
    int h = si->height;

    // The first subimage of a run of frames ("name N" in the module) spans
    // the whole run, so take the frame height from the next one.
    if (beastSteps && frame == 0)
        h = si[1].height;

    beastiesImg->image->drawSubRect(
                        backgroundArea.x + beastiePos[beast][0],
                        backgroundArea.y + beastiePos[beast][1] + vertoffset,
                        si->x, si->y, si->width, h);
}

/**
 * Animates the moongate in the tree intro image.  There are two
 * overlays in the part of the image normally covered by the text.  If
 * the frame parameter is "moongate", the moongate overlay is painted
 * over the image.  If frame is "items", the second overlay is
 * painted: the circle without the moongate, but with a small white
 * dot representing the anhk and history book.
 */
void IntroController::animateTree(ImageInfo* tree, Symbol frame) {
    int fi, fcount;
    int gateH, deltaH;
    int x, y;
    const SubImage* moongate = tree->subImages + treeSub[0];
    const SubImage* gate_pos = tree->subImages + treeSub[1];

    x = gate_pos->x;
    y = gate_pos->y + moongate->height;
    fcount = moongate->height;

    if (frame == IMG_MOONGATE) {
        soundPlay(SOUND_GATE_OPEN);
        gateH = 1;
        deltaH = 1;
    } else {
        gateH = moongate->height - 1;
        deltaH = -1;
    }

    for (fi = 0; fi < fcount; ++fi) {
        if (deltaH < 0)
            backgroundArea.draw(frame, x, gate_pos->y);

        tree->image->drawSubRect(x, y - gateH, moongate->x, moongate->y,
                                 moongate->width, gateH);
        gateH += deltaH;
        if (gateH < 0)
            gateH = 0;
        else if (gateH > moongate->height)
            gateH = moongate->height;

        screenUploadToGPU();
        if (EventHandler::wait_msecs(42))
            break;
    }
}

/**
 * Draws the cards in the character creation sequence with the gypsy.
 */
void IntroController::drawCard(int card, int x, int y) {
    static const char *cardNames[] = {
        "honestycard", "compassioncard", "valorcard", "justicecard",
        "sacrificecard", "honorcard", "spiritualitycard", "humilitycard"
    };
    ASSERT(card < 8, "invalid card: %d", card);

    backgroundArea.draw(xu4.config->intern(cardNames[card]), x, y);
}

/**
 * Draws the beads in the abacus during the character creation sequence
 */
/**
 * Draw a bead in a column of the abacus.  The beads are found by name; they
 * need not be part of the abacus image.  A bead image may hold a different
 * bead for each of the 8 columns, side by side.
 */
void IntroController::drawBead(const char* name, const SubImage* pos,
                               int column, int y) {
    const SubImage* bead;
    Symbol sym = xu4.config->intern(name);
    const ImageInfo* info = xu4.imageMgr->imageInfo(sym, &bead);
    if (! info || ! bead) {
        errorLoadImage(sym);
        return;
    }

    int w = bead->width;
    int sx = bead->x;
    if (w >= 8 * pos->width) {
        w /= 8;
        sx += column * w;
    }
    info->image->drawSubRect(backgroundArea.x + pos->x + column * pos->width,
                             backgroundArea.y + y,
                             sx, bead->y, w, bead->height);
}

void IntroController::drawAbacusBeads(int row, int selectedVirtue, int rejectedVirtue) {
    ASSERT(row >= 0 && row < 7, "invalid row: %d", row);
    ASSERT(selectedVirtue < 8 && selectedVirtue >= 0, "invalid virtue: %d", selectedVirtue);
    ASSERT(rejectedVirtue < 8 && rejectedVirtue >= 0, "invalid virtue: %d", rejectedVirtue);

    const SubImage* pos = abacusImg->subImages + beadPosSub;
    int y = pos->y + (row * pos->height);
    Image::enableBlend(1);
    drawBead("whitebead", pos, selectedVirtue, y);
    drawBead("blackbead", pos, rejectedVirtue, y);
    Image::enableBlend(0);
}

/**
 * Paints the screen.
 */
void IntroController::updateScreen() {
    screenHideCursor();

    switch (mode) {
    case INTRO_MAP:
        drawMenuBackground(true);
        drawMap();
        drawBeasties();
        // display the profile name if a local profile is being used
        {
        const string& pname = xu4.settings->profile;
        if (! pname.empty())
            screenTextAt(40-pname.length(), 24, "%s", pname.c_str());
        }
        break;

    case INTRO_MENU:
        // draw the extended background for all option screens
        drawMenuBackground(false);

        // if there is an error message to display, show it
        if (xu4.errorMessage)
        {
            int len = strlen(xu4.errorMessage);
            menuArea.textAt(19 - len / 2, 5, xu4.errorMessage);
            xu4.errorMessage = NULL;

            drawBeasties();
            screenUploadToGPU();

            // wait for a couple seconds
            EventHandler::wait_msecs(3000);
            // clear the screen again
            drawMenuBackground(false);
        }

        if (bookTitle) {
            // On the NES book the line is wrapped inside its borders.
            menuArea.textAt(10, 0, "In another world,");
            menuArea.textAt(10, 1, "in a time to come.");
        } else
            menuArea.textAt(1,  1, "In another world, in a time to come.");
        menuArea.textAt(14, 3, "Options:");
        menuArea.textAtKey(10, 5, "Return to the view", 0);
        menuArea.textAtKey(10, 6, "Journey Onward", 0);
        menuArea.textAtKey(10, 7, "Initiate New Game", 0);
        menuArea.textAtKey(10, 8, "Configure", 0);
        menuArea.textAtKey(10, 9, "About", 0);
        if (EventHandler::smsMenus())
            menuArea.textAtKey(10, 10, "Quit", 0);
        drawMenuCursor();
        drawBeasties();

        // draw the cursor last
        menuArea.setCursorPos(23, 3);
        break;

    default:
        ASSERT(0, "bad mode in updateScreen");
    }
}

/**
 * Initiate a new savegame by reading the name, sex, then presenting a
 * series of questions to determine the class of the new character.
 */
void IntroController::initiateNewGame() {
    // draw the extended background for all option screens
    drawOptionsBackground();

    // display name prompt and read name from keyboard
    menuArea.textAt(3, 3, "By what name shalt thou be known");
    menuArea.textAt(3, 4, "in this world and time?");

    // enable the text cursor after setting it's initial position
    // this will avoid drawing in undesirable areas like 0,0
    menuArea.setCursorPos(11, 7);

    drawBeasties();

    string nameBuffer = EventHandler::readStringView(12, &menuArea, "\033");
    if (nameBuffer.length() == 0) {
        // the user didn't enter a name
        menuArea.hideCursor();
        screenShowCursor();
        updateScreen();
        return;
    }

    // draw the extended background for all option screens
    drawOptionsBackground();

    // display sex prompt and read sex from keyboard
    menuArea.textAt(3, 3, "Art thou Male or Female?");

    // the cursor is already enabled, just change its position
    menuArea.setCursorPos(28, 3);

    drawBeasties();

    SexType sex;
    int sexChoice;
    if (EventHandler::smsMenus()) {
        // A list on lines of their own, so a tap picks either one.
        static const char* sexes[2] = { "Male", "Female" };
        menuArea.hideCursor();
        int n = EventHandler::chooseList(&menuArea, 12, 5, 8, 2, sexes, 2);
        sexChoice = (n == 1) ? 'f' : 'm';
        menuArea.textAt(12, 5, "        ");
        menuArea.textAt(12, 6, "        ");
        menuArea.textAt(28, 3, sexes[n == 1]);
    } else
        sexChoice = EventHandler::readChoice("mf");
    if (sexChoice == 'm')
        sex = SEX_MALE;
    else
        sex = SEX_FEMALE;

    // Display entry for a moment.
    menuArea.hideCursor();
    screenUploadToGPU();
    EventHandler::wait_msecs(250);

    if (xu4.settings->legacy.askRules)
        askNewGameRules();

    finishInitiateGame(nameBuffer, sex);
}

/*
 * Ask which rules the new journey is played by (Ask Rules At New Game).
 * The choice is kept in the settings, as if made in Rules & Saving.
 */
void IntroController::askNewGameRules()
{
    static const char* rules[4] = {
        "Story", "Modern", "Classic", "As Set"
    };
    static const int presets[3] = {
        LegacyPreset_Story, LegacyPreset_Modern, LegacyPreset_Classic
    };
    const char* setName =
        Settings::legacyPresetStrings()[ xu4.settings->legacy.preset ];

    menuArea.textAt(3, 5, "Which rules?");
    menuArea.textAtFmt(3, 10, "As Set is %s.", setName);
    drawBeasties();
    int n = EventHandler::chooseList(&menuArea, 16, 5, 8, 4, rules, 4);
    for (int y = 5; y < 11; ++y)
        menuArea.textAtFmt(3, y, "%-30s", "");

    if (n >= 0 && n < 3) {
        SettingsData data(*xu4.settings);
        Settings::applyLegacyPreset(data, presets[n]);
        xu4.settings->setData(data);
        xu4.settings->write();
    }
    menuArea.textAtFmt(3, 5, "Rules: %s",
        Settings::legacyPresetStrings()[ xu4.settings->legacy.preset ]);
    screenUploadToGPU();
    EventHandler::wait_msecs(250);
}

void IntroController::finishInitiateGame(const string &nameBuffer, SexType sex)
{
    {
    uint16_t saveGroup = xu4_setResourceGroup(StageIntro);

    // show the lead up story
    showStory();
    if (xu4.stage != StageIntro)
        return;

    // ask questions that determine character class
    startQuestions();
    if (xu4.stage != StageIntro)
        return;

    xu4_setResourceGroup(saveGroup);
    }

    // write out save game an segue into game

    delete xu4.saveGame;
    xu4.saveGame = NULL;    // Make GameController::init() reload the game.

    // Keep Characters: the game being played is kept, not overwritten.
    if (xu4.settings->legacy.keepCharacters)
        legacyParkActive();

    FILE *saveGameFile = fopen((xu4.settings->getUserPath() + PARTY_SAV).c_str(), "wb");
    if (!saveGameFile) {
        questionArea.hideCursor();
        xu4.errorMessage = "Unable to create save game!";
        updateScreen();
        return;
    }

    {
    SaveGame saveGame;
    SaveGamePlayerRecord avatar;

    avatar.init();
    strcpy(avatar.name, nameBuffer.c_str());
    avatar.sex = sex;
    saveGame.init(&avatar);
    initPlayers(&saveGame);
    saveGame.food = 30000;
    saveGame.gold = 200;
    saveGame.reagents[REAG_GINSENG] = 3;
    saveGame.reagents[REAG_GARLIC] = 4;
    saveGame.torches = 2;
    saveGame.write(saveGameFile);
    }

    fclose(saveGameFile);
    if (xu4.settings->legacy.keepCharacters)
        legacyNameNewCharacter(nameBuffer.c_str());

    // Start with no conversation words heard & an empty journal.
    talkWordsClear();
    legacyJournalReset();
    remove((xu4.settings->getUserPath() + TALKWORDS_SAV).c_str());

    saveGameFile = fopen((xu4.settings->getUserPath() + MONSTERS_SAV).c_str(), "wb");
    if (saveGameFile) {
        saveGameMonstersWrite(NULL, saveGameFile);
        fclose(saveGameFile);
    }
    justInitiatedNewGame = true;

    // show the text thats segues into the main game
    showText(binData->introGypsy[GYP_SEGUE1]);
    soundSpeakLine(VOICE_GYPSY, 4);
    EventHandler::waitAnyKey();

    showText(binData->introGypsy[GYP_SEGUE2]);
    EventHandler::waitAnyKey();

    // done: exit intro and let game begin
    questionArea.hideCursor();

    if (xu4.stage != StageExitGame)
        xu4.stage = StagePlay;
    xu4.eventHandler->setControllerDone();
}

void IntroController::showStory() {
    ImageInfo* treeImg = xu4.imageMgr->get(BKGD_TREE);
    if (! treeImg)
        errorLoadImage(BKGD_TREE);

    Symbol sym[2];
    xu4.config->internSymbols(sym, 2, "moongate gate_pos");
    treeSub[0] = treeImg->subImageIndex[sym[0]];
    treeSub[1] = treeImg->subImageIndex[sym[1]];

    beastiesVisible = false;
    if (musicAvailable(MUSIC_STORY))
        musicPlay(MUSIC_STORY);

    questionArea.setCursorFollowsText(true);

    for (int storyInd = 0; storyInd < 24; storyInd++) {
        if (storyInd == 0)
            treeImg->image->draw(0, 0);
        else if (storyInd == 6)
            backgroundArea.draw(BKGD_PORTAL);
        else if (storyInd == 11)
            treeImg->image->draw(0, 0);
        else if (storyInd == 15)
            backgroundArea.draw(BKGD_OUTSIDE);
        else if (storyInd == 17)
            backgroundArea.draw(BKGD_INSIDE);
        else if (storyInd == 20)
            backgroundArea.draw(BKGD_WAGON);
        else if (storyInd == 21)
            backgroundArea.draw(BKGD_GYPSY);
        else if (storyInd == 23)
            backgroundArea.draw(BKGD_ABACUS);

        showText(binData->introText[storyInd]);

        switch (storyInd) {
            case 3:
                questionArea.hideCursor();
                animateTree(treeImg, IMG_MOONGATE);
                break;
            case 5:
                questionArea.hideCursor();
                animateTree(treeImg, IMG_ITEMS);
                break;
            case 20:
                soundSpeakLine(VOICE_GYPSY, 0);
                break;
            case 22:
                soundSpeakLine(VOICE_GYPSY, 1);
                break;
            case 23:
                soundSpeakLine(VOICE_GYPSY, 2);
                break;
        }

        // enable the cursor here to avoid drawing in undesirable locations
        questionArea.showCursor();
        EventHandler::waitAnyKey();
        if (xu4.stage != StageIntro)
            break;

        // The story tells the player to read the History, so offer to
        // open it (when the documents were found).
        if (binData->introText[storyInd].find("Read the Book of History") !=
                string::npos)
            offerHistory();
    }
}

/*
 * Ask to read the History of Britannia now, and show it in the document
 * reader if wanted.
 */
void IntroController::offerHistory() {
    string text;
    if (! docsLoad(DOC_HISTORY, text))
        return;

    questionArea.clear();
    questionArea.textAt(0, 1, "Wilt thou read the History of");
    if (EventHandler::smsMenus()) {
        // Yes & No on lines of their own, to be tapped or picked.
        static const char* yesNo[2] = { "Yes", "No" };
        questionArea.textAt(0, 2, "Britannia now?");
        int n = EventHandler::chooseList(&questionArea, 2, 3, 5, 2, yesNo, 2);
        questionArea.clear();
        if (n == 0)
            gameShowBook(DOC_HISTORY);
        return;
    }
    questionArea.textAt(0, 2, "Britannia now? (Y/N)");
    questionArea.setCursorPos(21, 2);
    questionArea.showCursor();

    // Enter (A on a gamepad) also says yes.
    char choice = EventHandler::readKey("yn\r \033");
    questionArea.hideCursor();
    if (choice == 'y' || choice == U4_ENTER)
        gameShowBook(DOC_HISTORY);
}

/**
 * Starts the gypsys questioning that eventually determines the new
 * characters class.
 */
void IntroController::startQuestions() {
    questionRound = 0;
    initQuestionTree();

    abacusImg = xu4.imageMgr->get(BKGD_ABACUS);
    if (! abacusImg)
        errorLoadImage(BKGD_ABACUS);

    Symbol sym[2];
    xu4.config->internSymbols(sym, 2, "bead_pos card_pos");
    beadPosSub = abacusImg->subImageIndex[sym[0]];

    const SubImage* cardPos =
            abacusImg->subImages + abacusImg->subImageIndex[sym[1]];

    const vector<string>& gypsyText = binData->introGypsy;
    int i1, i2, n;

    while (xu4.stage == StageIntro) {
        // draw the abacus background, if necessary
        if (questionRound == 0) {
            abacusImg->image->draw(0, 0);
            n = GYP_PLACES_FIRST;
        } else {
            n = (questionRound == 6) ? GYP_PLACES_LAST : GYP_PLACES_TWOMORE;
        }

        i1 = questionRound * 2;
        i2 = i1 + 1;

        // draw the cards and show the lead up text

        questionArea.hideCursor();
        questionArea.clear();
        questionArea.textAt(0, 0, gypsyText[n].c_str());
        questionArea.textAt(0, 1, gypsyText[GYP_UPON_TABLE].c_str());
        EventHandler::wait_msecs(1000);

        const string& virtue1 = gypsyText[questionTree[i1] + 4];
        questionArea.textAtFmt(0, 2, "%s and", virtue1.c_str());
        drawCard(questionTree[i1], cardPos->x, cardPos->y);
        EventHandler::wait_msecs(1000);

        soundSpeakLine(VOICE_GYPSY, 3);
        questionArea.textAtFmt(virtue1.size() + 4, 2, " %s.  She says",
                               gypsyText[questionTree[i2] + 4].c_str());
        drawCard(questionTree[i2], cardPos->x + cardPos->width, cardPos->y);
        questionArea.textAt(0, 3, "\"Consider this:\"");
        questionArea.showCursor();

        // wait for a key
        EventHandler::waitAnyKey();

        // show the question to choose between virtues
        showText(getQuestion(questionTree[i1], questionTree[i2]));

        // wait for an answer
        int choice;
        if (EventHandler::smsMenus()) {
            // Tapping a card (the left or right half above the text) picks
            // its virtue.
            static const char* ab[2] = { "A", "B" };
            const int16_t half = U4_SCREEN_W / 2;
            const int16_t cardsH = INTRO_TEXT_Y * CHAR_HEIGHT;
            const int16_t cards[8] = {
                0, 0, half, cardsH,  half, 0, half, cardsH
            };
            choice = EventHandler::chooseInline(&questionArea, ab, 2, cards)
                        ? 'b' : 'a';
        } else
            choice = EventHandler::readChoice("ab");

        // update the question tree
        if (doQuestion(choice == 'a' ? 0 : 1))
            return;
    }
}

/**
 * Get the text for the question giving a choice between virtue v1 and
 * virtue v2 (zero based virtue index, starting at honesty).
 */
string IntroController::getQuestion(int v1, int v2) {
    int i = 0;
    int d = 7;

    ASSERT(v1 < v2, "first virtue must be smaller (v1 = %d, v2 = %d)", v1, v2);

    while (v1 > 0) {
        i += d;
        d--;
        v1--;
        v2--;
    }

    ASSERT((i + v2 - 1) < 28, "calculation failed");

    return binData->introQuestions[i + v2 - 1];
}

/**
 * Starts the game.
 */
void IntroController::journeyOnward() {
    // Keep Characters: choose whose journey, or an earlier save.
    if (xu4.settings->legacy.keepCharacters) {
        int choice = chooseJourney();
        if (choice < 0) {
            updateScreen();
            return;
        }
        if (choice > 0) {
            offerSteamSave();
            startGame(true);
            return;
        }
    }
    startGame(offerSteamSave());
}

/*
 * Steam Cloud Saves: if the Steam release's folder has a newer save (one
 * made on another computer, brought by Steam Cloud), offer to take it up.
 * Returns true if it replaced the save here.
 */
bool IntroController::offerSteamSave() {
    if (! xu4.settings->legacy.steamSaves || ! steamGameFilesUsed())
        return false;
    std::string user = xu4.settings->getUserPath();
    SteamSaveInfo info;
    if (! steamSavesNewer(user, &info))
        return false;

    drawListScreen("Steam has a newer save:",
                   "Yours is kept in before-steam.");
    char line[64];
    snprintf(line, sizeof(line), "%s, level %d", info.name.c_str(),
             info.level);
    menuArea.textAt(3, 2, line);
    if (! info.when.empty())
        menuArea.textAt(3, 3, info.when.c_str());
    static const char* items[2] = { "Use the Steam save", "Keep this one" };
    int n = EventHandler::chooseList(&menuArea, 1, 5, 30, 2, items, 2);
    updateScreen();
    if (n != 0)
        return false;
    if (! steamSavesImport(user)) {
        xu4.errorMessage = "The Steam save could not be copied!";
        return false;
    }
    return true;
}

/*
 * Return to a running game or attempt to load a saved one.  If reload is
 * true the saved game replaces any game running.
 */
void IntroController::startGame(bool reload) {
    if (reload) {
        delete xu4.saveGame;
        xu4.saveGame = NULL;
        justInitiatedNewGame = true;    // Makes the game reinitialize.
    }
    if (xu4.saveGame || saveGameLoad()) {
        xu4.stage = StagePlay;
        xu4.eventHandler->setControllerDone();
    } else {
        justInitiatedNewGame = false;
        updateScreen();     // Shows errorMessage set by saveGameLoad().
    }
}

/*
 * Draw a list screen in the menu area with a title and hint.
 */
void IntroController::drawListScreen(const char* title, const char* hint) {
    menuArea.setBackground(bookTitle ? &coverColor : NULL);
    backgroundArea.draw(BKGD_INTRO);
    if (! bookTitle)
        menuArea.clear();       // The book cover is behind the menu text.
    screenHideCursor();
    menuArea.textAt(1, 0, title);
    if (hint)
        menuArea.textAt(1, 10, hint);
    drawBeasties();
}

/*
 * Ask whose journey to take up (Keep Characters option).  Returns -1 if
 * cancelled, 0 to carry on with the active game as is, 1 if another game
 * was made active (which must then be loaded).
 */
int IntroController::chooseJourney() {
    for (;;) {
        std::vector<LegacySaveInfo> chars = legacyCharacters();
        if (chars.empty())
            return 0;   // Nothing kept; Journey Onward reports this.

        std::vector<std::string> labels;
        for (const LegacySaveInfo& ch : chars)
            labels.push_back(ch.active ? ch.label + " *" : ch.label);
        labels.push_back("Earlier saves...");
        labels.push_back("Delete a character...");

        std::vector<const char*> items;
        for (const std::string& str : labels)
            items.push_back(str.c_str());

        drawListScreen("Whose journey?", "* is the one last played");
        int n = EventHandler::chooseList(&menuArea, 1, 2, 37, 8,
                                         items.data(), items.size());
        if (n < 0)
            return -1;

        int nchars = chars.size();
        if (n < nchars) {
            if (chars[n].active)
                return 0;
            legacySelectCharacter(chars[n]);
            return 1;
        }

        // Earlier saves or deletion: pick the character first.
        bool earlier = (n == nchars);
        items.resize(nchars);
        drawListScreen(earlier ? "Earlier saves of whom?"
                               : "Delete which character?", NULL);
        int who = EventHandler::chooseList(&menuArea, 1, 2, 37, 8,
                                           items.data(), nchars);
        if (who < 0)
            continue;

        if (earlier) {
            std::vector<LegacySaveInfo> saves = legacySaveHistory(chars[who]);
            if (saves.empty()) {
                drawListScreen("No earlier saves are kept.",
                               "Saves are kept with Autosave & History.");
                EventHandler::waitAnyKey();
                continue;
            }
            std::vector<const char*> sitems;
            for (const LegacySaveInfo& sv : saves)
                sitems.push_back(sv.label.c_str());
            drawListScreen("Which save? (newest first)", NULL);
            int pick = EventHandler::chooseList(&menuArea, 1, 2, 37, 8,
                                                sitems.data(), sitems.size());
            if (pick < 0)
                continue;
            legacyRestoreSave(saves[pick]);
            return 1;
        }

        // Delete, once asked twice.
        drawListScreen(chars[who].label.c_str(), NULL);
        menuArea.textAt(1, 3, "Delete this character and all");
        menuArea.textAt(1, 4, "of their saves?");
        static const char* noYes[2] = { "No", "Yes" };
        if (EventHandler::chooseList(&menuArea, 1, 6, 10, 2, noYes, 2) != 1)
            continue;
        menuArea.textAt(1, 4, "of their saves?  Truly?");
        if (EventHandler::chooseList(&menuArea, 1, 6, 10, 2, noYes, 2) != 1)
            continue;
        if (chars[who].active) {
            delete xu4.saveGame;
            xu4.saveGame = NULL;
            justInitiatedNewGame = true;
        }
        legacyDeleteCharacter(chars[who]);
    }
}

/**
 * Shows an about box.
 */
void IntroController::about() {
    // draw the extended background for all option screens
    drawOptionsBackground();

    screenHideCursor();
    menuArea.textAtFmt(14, 1, "%s", xu4_versionLE());
    menuArea.textAt(1, 3, "xu4 is free software; you can redist-");
    menuArea.textAt(1, 4, "ribute it and/or modify it under the");
    menuArea.textAt(1, 5, "terms of the GNU GPL as published by");
    menuArea.textAt(1, 6, "the FSF.  See COPYING.");
    menuArea.textAt(4, 8, "Copyright \011 2002-2026, xu4 Team");
    menuArea.textAt(4, 9, "Copyright \011 1987, Lord British");
    drawBeasties();

    EventHandler::waitAnyKey();

    screenShowCursor();
    updateScreen();
}

/**
 * Shows text in the question area.
 */
void IntroController::showText(const string &text) {
    string current = text;
    int lineNo = 0;

    questionArea.clear();

    unsigned long pos = current.find("\n");
    while (pos < current.length()) {
        questionArea.textAt(0, lineNo++, current.substr(0, pos).c_str());
        current = current.substr(pos+1);
        pos = current.find("\n");
    }

    /* write the last line (possibly only line) */
    questionArea.textAt(0, lineNo++, current.substr(0, pos).c_str());
}

/**
 * Run a menu and return when the menu has been closed.  Screen
 * updates are handled by observing the menu.
 */
void IntroController::runMenu(Menu *menu, TextView *view, bool withBeasties) {
    menu->reset();

    // if the menu has an extended height, fill the menu background, otherwise reset the display
    menu->show(view);
    if (withBeasties)
        drawBeasties();

    MenuController menuController(menu, view);
    xu4.eventHandler->pushController(&menuController);
    menuController.waitFor();

    // enable the cursor here, after the menu has been established
    view->hideCursor();
}

/*
 * Go to the configuration menus from the title screen (for the Settings
 * button of the xu4 menu).
 */
void IntroController::openConfigure() {
    if (mode == INTRO_TITLES) {
        skipTitles();
        return;
    }
    if (mode == INTRO_MAP)
        keyPressed(U4_SPACE);
    if (mode == INTRO_MENU)
        keyPressed('c');
}

/*
 * Run the configuration menus during play, over the game screen, which is
 * put back afterwards.  This is how the settings are reached from the xu4
 * menu without going back to the title screen.
 */
/*
 * Take over the game screen for the title menus: the game stops drawing the
 * map & stats, and the screen is put back by endInGame().
 */
void IntroController::beginInGame() {
    GameController* game = xu4.game;
    const ScreenState* ss = screenState();

    igs.cutScene = game->cutScene;
    igs.cursor   = ss->cursorVisible;
    igs.cursorX  = ss->cursorX;
    igs.cursorY  = ss->cursorY;
    igs.saved    = Image::duplicate(xu4.screenImage);

    // Stop the game from drawing the map & stats over the menus.
    game->cutScene = true;
    xu4.eventHandler->setScreenUpdate(NULL);
    screenHideCursor();
#ifdef GPU_RENDER
    screenDisableMap();
#endif
    screenSetLayer(LAYER_HUD, NULL, NULL);

    // The option backgrounds are fixed up with data from title.exe.
    igs.resGroup = xu4_setResourceGroup(StageIntro);
    igs.loadBin = (binData == NULL);
    if (igs.loadBin) {
        binData = new IntroBinData();
        binData->load();
    }
    inGame = true;
    EventHandler::smsMenus();   // See the 'c' case of keyPressed.
    settingsChanged = *xu4.settings;
    listenerId = gs_listen(1<<SENDER_MENU, introNotice, this);

    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

void IntroController::endInGame() {
    GameController* game = xu4.game;

    gs_unplug(listenerId);
    inGame = false;
    if (igs.loadBin) {
        delete binData;
        binData = NULL;
    }
    xu4_freeResourceGroup(StageIntro);
    xu4_setResourceGroup(igs.resGroup);

    igs.saved->draw(0, 0);
    delete igs.saved;
    igs.saved = NULL;
    game->cutScene = igs.cutScene;
    xu4.eventHandler->setScreenUpdate(&gameUpdateScreen);
    game->redrawScreen();
    screenSetCursorPixel(igs.cursorX, igs.cursorY);
    screenShowCursor(igs.cursor);
}

/*
 * Run the configuration menus.  The video settings need the graphics to be
 * reloaded, which can only be done from the title screen.
 */
void IntroController::settingsFromGameMenu() {
    // The game menu may have changed the settings (such as the soundtrack
    // picked in Graphics & Music) since the copy was made.
    settingsChanged = *xu4.settings;

    MenuItem* videoItem = confMenu.getItemById(MI_CONF_VIDEO);
    MenuItem* backItem  = confMenu.getItemById(CANCEL);
    videoItem->setVisible(false);
    backItem->setText(inGameMenu ? "\017 Return to Menu"
                                 : "\017 Return to Game");

    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
    runMenu(&confMenu, &extendedMenuArea, false);

    videoItem->setVisible(true);
    backItem->setText("\017 Main Menu");
}

/*
 * Run the configuration menus during play, over the game screen, which is
 * put back afterwards.
 */
void IntroController::configureInGame() {
    beginInGame();
    settingsFromGameMenu();
    endInGame();
}

/*
 * The game menu (Escape during play): the journal, books, map, saving,
 * settings & quitting, drawn like the title menus.
 */
void IntroController::gameMenuInGame() {
    if (inGameMenu)
        return;
    beginInGame();
    inGameMenu = true;
    hubStatus = "";
    runMenu(&gameMenu, &extendedMenuArea, false);
    inGameMenu = false;
    endInGame();
}

/*
 * Go back to a save of the character being played: the last save or an
 * earlier one kept in its history (Load a Save in the game menu, and the
 * Party Wipe choice).  Returns true if the game will be reloaded from it.
 */
bool IntroController::loadSaveInGame() {
    std::vector<LegacySaveInfo> saves = legacyLoadableSaves();
    bool framed = ! inGame;
    if (framed)
        beginInGame();

    bool chosen = false;
    for (;;) {
        drawOptionsTop();
        backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
        extendedMenuArea.clear();
        screenHideCursor();
        if (saves.empty()) {
            extendedMenuArea.textAt(1, 0, "No game is saved yet.");
            EventHandler::waitAnyKey();
            break;
        }
        extendedMenuArea.textAt(1, 0, "Load which save? (newest first)");
        if (saves.size() == 1)
            extendedMenuArea.textAt(1, 11, "Earlier saves: Autosave & History");
        std::vector<const char*> items;
        for (const LegacySaveInfo& sv : saves)
            items.push_back(sv.label.c_str());
        int pick = EventHandler::chooseList(&extendedMenuArea, 1, 2, 34, 8,
                                            items.data(), items.size());
        if (pick < 0)
            break;

        extendedMenuArea.clear();
        extendedMenuArea.textAt(1, 0, saves[pick].label.c_str());
        extendedMenuArea.textAt(1, 2, "Load it?  Play since the last");
        extendedMenuArea.textAt(1, 3, "save is lost.");
        static const char* noYes[2] = { "No", "Yes" };
        if (EventHandler::chooseList(&extendedMenuArea, 1, 5, 10, 2,
                                     noYes, 2) != 1)
            continue;
        if (pick > 0)
            legacyRestoreSave(saves[pick]);
        chosen = true;
        break;
    }

    if (chosen && inGameMenu)
        gameMenu.setClosed(true);
    if (framed)
        endInGame();
    if (chosen)
        legacyReloadLast();
    return chosen;
}

/**
 * Timer callback for the intro sequence.  Handles animating the intro
 * map, the beasties, etc..
 */
void IntroController::timerFired() {
    screenCycle();

    if (mode == INTRO_TITLES)
        if (updateTitle() == false)
        {
            // setup the map screen
            mode = INTRO_MAP;
            beastiesVisible = true;
            musicPlay(introMusic);
            updateScreen();
            MAP_ENABLE;
        }

    if (mode == INTRO_MAP) {
        drawMap();
        // Update Notice: offer a newer release at the title menu.
        if (xu4.eventHandler->getController() == this)
            updateNoticeShow();
    }

    if (beastiesVisible)
        drawBeasties();

    if (xu4_random(2) && ++beastie1Cycle >= IntroBinData::BEASTIE1_FRAMES)
        beastie1Cycle = 0;
    if (xu4_random(2) && ++beastie2Cycle >= IntroBinData::BEASTIE2_FRAMES)
        beastie2Cycle = 0;

    screenUploadToGPU();
}

/*
 * What each setting does, shown over the subtitle of the options screen
 * while the setting is highlighted.
 */
void IntroController::initMenuHelp() {
    struct Help { Menu* menu; int id; const char* text; };
    const Help help[] = {
        { &confMenu, MI_CONF_VIDEO, "Scale, window or full screen, filter and gamma, and the game's graphics options." },
        { &confMenu, MI_CONF_SOUND, "The music and sound effect volumes." },
        { &confMenu, MI_CONF_INPUT, "Key repeat, the mouse and the gamepad buttons." },
        { &confMenu, MI_CONF_SPEED, "How fast the game, battles, spells, rests and the moons go." },
        { &confMenu, MI_CONF_MODULES, "Choose the graphics and the music: DOS, Upgrade, Apple II, C64, SMS." },
        { &confMenu, MI_CONF_01, "Off plays as the DOS game did. On allows the enhanced options." },
        { &confMenu, MI_CONF_GAMEPLAY, "Battle difficulty, chest traps, gazers, slimes, snap attacks and cheats." },
        { &confMenu, MI_CONF_INTERFACE, "Automatic actions, Smart Enter, colours, Ultima V shrines & mixing." },
        { &confMenu, MI_CONF_LEGACY, "This edition's conveniences, difficulty, saving and cheats." },

        { &videoMenu, MI_VIDEO_CONF_GFX, "Tile backgrounds, map view, gems, line of sight, scanlines..." },
        { &videoMenu, MI_VIDEO_04, "How many times the 320 by 200 screen is enlarged in a window." },
        { &videoMenu, MI_VIDEO_05, "Play in a window or on the whole screen." },
        { &videoMenu, MI_VIDEO_06, "How the picture is enlarged. Point keeps the pixels sharp." },
        { &videoMenu, MI_VIDEO_08, "The brightness of the picture." },
        { &videoMenu, MI_VIDEO_SMOOTH, "The map slides from square to square as the party walks, instead of jumping." },

        { &gfxMenu, MI_GFX_TILE_TRANSPARENCY, "Transparent draws people and things over the ground; DOS Black on black." },
        { &gfxMenu, MI_GFX_TILE_TRANSPARENCY_SHADOW_SIZE, "The shadow round people and things on transparent tiles." },
        { &gfxMenu, MI_GFX_TILE_TRANSPARENCY_SHADOW_OPACITY, "How dark the shadow round people and things is." },
        { &gfxMenu, MI_GFX_MAP_VIEW, "Fill Space shows more of the map when the tiles are smaller than DOS's." },
        { &gfxMenu, MI_VIDEO_02, "How the map is drawn when peering at a gem." },
        { &gfxMenu, MI_VIDEO_03, "How the places the party cannot see are hidden." },
        { &gfxMenu, MI_VIDEO_07, "Shake the screen when the party is hit or the earth quakes." },
        { &gfxMenu, MI_GFX_SCANLINES, "Dark lines between the rows of pixels, as on an old monitor." },
        { &gfxMenu, MI_GFX_BATTERY, "Stop animating a minute after the last key, until the next one." },
        { &gfxMenu, MI_LEGACY_09, "The game waits while its window is in the background." },

        { &soundMenu, MI_SOUND_01, "How loud the music plays." },
        { &soundMenu, MI_SOUND_02, "How loud the sound effects play." },
        { &soundMenu, MI_SOUND_03, "The music fades out and in when it changes." },
        { &soundMenu, MI_SOUND_04, "Menus tick as the cursor moves and sound as you pick or back out." },
        { &soundMenu, MI_SOUND_05, "The music dips under a long effect, and no effect restarts over itself." },

        { &inputMenu, MI_INPUT_01, "How long a held key waits before it repeats." },
        { &inputMenu, MI_INPUT_02, "How quickly a held key repeats." },
        { &inputMenu, MI_INPUT_PACE, "How fast a held key, stick or touch repeats, keeping a steady walk." },
        { &inputMenu, MI_INPUT_SCENE, "A held key stops repeating at a fight, a new map or a moongate." },
        { &inputMenu, MI_INPUT_03, "Play with the mouse or by touch: tap to walk, tap the party for the menu." },
        { &inputMenu, MI_INPUT_PAD, "Choose what each gamepad button does in play." },

        { &padMenu, MI_PAD_CLASSIC, "A the action menu, B back, X pass, Y Ztats, L map, R the obvious action." },
        { &padMenu, MI_PAD_SMART, "A the obvious action, X the action menu, B pass." },

        { &speedMenu, MI_SPEED_01, "How fast the world runs: how often everything moves." },
        { &speedMenu, MI_SPEED_02, "How fast foes act in battle." },
        { &speedMenu, MI_SPEED_03, "How long spell effects show." },
        { &speedMenu, MI_SPEED_04, "How many seconds a camp lasts." },
        { &speedMenu, MI_SPEED_05, "How many seconds a night at an inn lasts." },
        { &speedMenu, MI_SPEED_06, "Seconds for each cycle of meditation at a shrine." },
        { &speedMenu, MI_SPEED_07, "How fast the screen shakes." },
        { &speedMenu, MI_SPEED_08, "How fast the moons and moongates turn. Normal is the DOS game's pace." },

        { &gameplayMenu, MI_GAMEPLAY_01, "How strong foes are in battle." },
        { &gameplayMenu, MI_GAMEPLAY_02, "Chest traps go off as in the C64 version." },
        { &gameplayMenu, MI_GAMEPLAY_03, "Gazers call up insect swarms in battle." },
        { &gameplayMenu, MI_GAMEPLAY_04, "A gem's view shows people, creatures and things as well as the land." },
        { &gameplayMenu, MI_GAMEPLAY_05, "Slimes split in two when they are hit." },
        { &gameplayMenu, MI_GAMEPLAY_SNAP, "In battle X (or Strike in the action menu) hits a foe in reach, no aiming." },
        { &gameplayMenu, MI_GAMEPLAY_06, "Ctrl-C opens the developers' cheat commands." },
        { &gameplayMenu, MI_RULES_07, "The Cheats menu here and in the game menu." },
        { &gameplayMenu, MI_RULES_CHEATS, "Healing, gold, food, levels, quest items and more." },

        { &interfaceMenu, MI_INTERFACE_01, "Open, Jimmy and the like pick their target when only one fits." },
        { &interfaceMenu, MI_INTERFACE_02, "Choose one member to act for the party with the number keys." },
        { &interfaceMenu, MI_INTERFACE_03, "Enter does the obvious action: board, klimb, descend, enter..." },
        { &interfaceMenu, MI_INTERFACE_04, "Colour the status letters and the key letters of the menus." },
        { &interfaceMenu, MI_INTERFACE_05, "Meditate at the shrines as in Ultima V." },
        { &interfaceMenu, MI_INTERFACE_06, "Mix several of a spell at once, as in Ultima V." },
        { &interfaceMenu, MI_INTERFACE_08, "Names coloured by state and hit points yellow or red when low." },
        { &interfaceMenu, MI_INTERFACE_09, "Talk menus show in grey what was already asked of that person." },

        { &legacyMenu, MI_LEGACY_NEXT, "Rules: the difficulty and the rules it sets." },
        { &rulesMenu, MI_LEGACY_PREV, "Back to the main Legacy Edition options." },
        { &rulesMenu, MI_LEGACY_NEXT, "More rules, autosave, characters and Steam saves." },
        { &rulesMenu2, MI_LEGACY_PREV, "Back to the rules and the difficulty." },
        { &rulesMenu2, MI_LEGACY_NEXT, "Hints, tips, the guide, update notice and screen options." },
        { &moreMenu, MI_LEGACY_PREV, "Back to more rules and saving." },
        { &moreMenu, MI_LEGACY_NEXT, "Action menu, spell and Who? helps." },
        { &moreMenu2, MI_LEGACY_PREV, "Back to hints, tips and screen options." },
        { &moreMenu2, MI_LEGACY_NEXT, "Fight and shop helps." },
        { &moreMenu3, MI_LEGACY_PREV, "Back to the action menu and spell helps." },
        { &moreMenu3, MI_LEGACY_NEXT, "Map and moving helps." },
        { &moreMenu4, MI_LEGACY_PREV, "Back to the fight and shop helps." },
        { &legacyMenu, MI_INTERFACE_07, "Menus and lists in place of letter keys, as in the Master System version." },
        { &legacyMenu, MI_LEGACY_01, "Walking into someone talks, into a foe attacks, into a door opens it." },
        { &legacyMenu, MI_LEGACY_02, "\"North (x5)\" in place of five lines; Blocked! and Pass fold too." },
        { &legacyMenu, MI_LEGACY_03, "Backing out of a command costs no turn." },
        { &legacyMenu, MI_LEGACY_04, "Shops show how arms compare with what each has, and offer to ready them." },
        { &legacyMenu, MI_LEGACY_05, "Spell lists show what each spell costs; ? opens its page of Wisdom." },
        { &legacyMenu, MI_LEGACY_06, "A Heal or Cure line in the action menu when someone needs it." },
        { &legacyMenu, MI_LEGACY_07, "The party fights by itself. Companions leaves the Avatar to you." },
        { &legacyMenu, MI_LEGACY_08, "A mini map beside the dungeon view, or a map from above in its place." },

        { &moreMenu, MI_MORE_HINTS, "A place's journal page names who still knows more, not what." },
        { &moreMenu, MI_MORE_TIPS, "A tip in the log at the start of each of the first six fights." },
        { &moreMenu, MI_MORE_COUNTS, "The action menu shows the torches, gems and keys left." },
        { &moreMenu, MI_MORE_LIGHT, "In a dark dungeon, a torch or the Light spell is offered first." },
        { &moreMenu, MI_MORE_STEAL, "A chest in a town is offered as Steal Chest: taking it costs virtue." },
        { &moreMenu, MI_MORE_DIALS, "Shop number dials stop at what thy gold buys, and show the cost." },
        { &moreMenu, MI_MORE_XP, "Ztats in the action menu shows XP against the next level." },
        { &moreMenu, MI_MORE_FOES, "The dungeon mini map marks a creature the party can see." },
        { &moreMenu, MI_MORE_SNAP, "Snap Attacks mark their target; PgUp/PgDn or L/R pick another foe." },
        { &moreMenu3, MI_MORE_PLACES, "The map names the places visited, and those heard of in a box." },
        { &moreMenu3, MI_MORE_REACH, "An attack with no foe in reach is not made and spends no turn." },
        { &moreMenu3, MI_MORE_WHO, "Who? starts on the likely one: the hurt for Heal, the dead to raise." },
        { &moreMenu3, MI_MORE_SPELLS, "Action menus offer the last spell again, Undead and Open." },
        { &moreMenu3, MI_MORE_GUIDE, "Adds the Guide, a walkthrough of the whole quest, to the Books." },
        { &moreMenu3, MI_MORE_PERCHAR, "With Keep Characters, each character keeps their own play options." },
        { &moreMenu3, MI_MORE_STEP, "With Walk Into To Act, a chest or ladder stepped on offers to be used." },
        { &moreMenu3, MI_MORE_TOWNFIX, "Serpent's Hold gate guards say their own lines, not Sentri's (as SMS)." },
        { &moreMenu3, MI_MORE_UPDATE, "Once a day, ask GitHub if a newer release is out (Windows, Mac, Linux)." },
        { &moreMenu3, MI_MORE_QUICKFX, "Spell flashes are brief and storms don't wait for their sound." },
        { &moreMenu2, MI_MORE_SPELL, "Spell lists show mana and mixtures made, castable spells first." },
        { &moreMenu2, MI_MORE_WARES, "Shop lists show in grey what thy gold cannot buy." },
        { &moreMenu2, MI_MORE_MIX, "With menus, a recipe mixed before is made again by the number." },
        { &moreMenu2, MI_MORE_BLOCK, "\"Blocked by water!\" in place of \"Blocked!\"." },
        { &moreMenu2, MI_MORE_HERE, "In a town or dungeon the map shows it first; W or Here for Britannia." },
        { &moreMenu2, MI_MORE_GATES, "Zoomed in, the map names the town each moongate last led to." },
        { &moreMenu2, MI_MORE_BUYER, "Arms shops ask who is buying; what they cannot use shows in grey." },
        { &moreMenu3, MI_MORE_FRAME, "The border turns gold at a shrine and grey in a dungeon, darker deeper." },
        { &moreMenu2, MI_MORE_ASK, "A new game asks which rules to play by: Story, Modern or Classic." },
        { &moreMenu2, MI_MORE_AUTO, "Auto on the party panel, Auto Combat in the fight menu, stops if stuck." },
        { &rulesMenu, MI_RULES_PRESET, "Classic is the game as it was. Modern and Story are gentler." },
        { &rulesMenu, MI_RULES_01, "Off: poison stops at 1 hit point." },
        { &rulesMenu, MI_RULES_02, "Mild stops at half the hit points. None never hurts." },
        { &rulesMenu, MI_RULES_03, "The experience for a kill is shared by the whole party." },
        { &rulesMenu, MI_RULES_04, "How long the game waits before it passes a turn for you." },
        { &rulesMenu, MI_RULES_05, "A fallen party may go back to the last save or an earlier one." },
        { &rulesMenu2, MI_RULES_09, "A sleeper who is hit in a fight has an even chance to wake." },
        { &rulesMenu2, MI_RULES_10, "Armour turns blows better: Modern +16, Story +32 while fed." },
        { &rulesMenu2, MI_RULES_11, "Daemons, dragons and balrons strike for at least half their blow." },
        { &rulesMenu2, MI_RULES_12, "When a camp's ambush is over, those still asleep wake up." },
        { &rulesMenu2, MI_RULES_13, "A fight left alone a minute stops passing turns until you are back." },
        { &rulesMenu2, MI_RULES_14, "Backing out of the Energy Field spell's choice costs no mana." },
        { &rulesMenu, MI_RULES_06, "Save on entering and leaving places, keeping the 8 saves before." },
        { &rulesMenu, MI_RULES_08, "A new game keeps the others; choose whose journey to take up." },
        { &rulesMenu, MI_RULES_STEAM, "Saves also go to the Steam release, so Steam Cloud carries them." },

        { &gameMenu, MI_HUB_JOURNAL, "The virtues, the quest, the places found and the clues heard." },
        { &gameMenu, MI_HUB_HELP, "A short guide for new players." },
        { &gameMenu, MI_HUB_TIPS, "Pointers on talking, virtue, food, healing, magic, dungeons..." },
        { &gameMenu, MI_HUB_BOOKS, "The History, the Book of Mystic Wisdom, the Hints, the runes, the map." },
        { &gameMenu, MI_HUB_MAP, "The parts of Britannia the party has explored." },
        { &gameMenu, MI_HUB_SAVE, "Save the game here: outdoors or in a dungeon, not in towns or battles." },
        { &gameMenu, MI_HUB_LOAD, "Go back to the last save, or an earlier one." },
        { &gameMenu, MI_HUB_SETTINGS, "All the options, without leaving the game." },
        { &gameMenu, MI_HUB_MODULES, "Choose the graphics and the music." },
        { &gameMenu, MI_HUB_QUIT, "Back to the title, saving first if wanted." },
    };
    Menu* legacyPages[] = {
        &legacyMenu, &rulesMenu, &rulesMenu2, &moreMenu, &moreMenu2,
        &moreMenu3, &moreMenu4
    };
    for (const Help& h : help) {
        MenuItem* mi = h.menu->getItemById(h.id);
        // The Legacy Edition options may be on any of their pages.
        for (int i = 0; ! mi && isLegacyPage(h.menu) && i < 7; ++i)
            mi = legacyPages[i]->getItemById(h.id);
        if (mi)
            mi->setHelp(h.text);
    }
}

#define HELP_Y      43      // The subtitle strip of the options screen.
#define HELP_H      21

/*
 * Show what the highlighted item of an options menu does in place of the
 * subtitle, or put the subtitle back.
 */
void IntroController::drawMenuHelp(Menu* menu) {
    if (menu->getCurrent() == menu->end())
        return;
    const char* help = (*menu->getCurrent())->getHelp();
    if (! help) {
        const SubImage* sub;
        ImageInfo* info = xu4.imageMgr->imageInfo(BKGD_OPTIONS_TOP, &sub);
        if (info) {
            int sx = sub ? sub->x : 0;
            int sy = sub ? sub->y : 0;
            info->image->drawSubRect(0, HELP_Y, sx, sy + HELP_Y,
                                     U4_SCREEN_W, HELP_H);
        }
        return;
    }

    xu4.screenImage->fillRect(0, HELP_Y, U4_SCREEN_W, HELP_H, 0, 0, 0);
    const int cols = U4_SCREEN_W / CHAR_WIDTH;
    std::string text(help), lines[2];
    size_t pos = 0;
    for (int n = 0; n < 2 && pos < text.size(); ++n) {
        size_t len = text.size() - pos;
        if (len > size_t(cols)) {
            len = text.rfind(' ', pos + cols);
            len = (len == std::string::npos || len <= pos) ? cols : len - pos;
        }
        lines[n] = text.substr(pos, len);
        pos += len;
        while (pos < text.size() && text[pos] == ' ')
            ++pos;
    }
    int nlines = lines[1].empty() ? 1 : 2;
    int y = HELP_Y + (HELP_H - nlines * CHAR_HEIGHT) / 2;
    for (int n = 0; n < nlines; ++n) {
        TextView line((cols - lines[n].size()) * CHAR_WIDTH / 2,
                      y + n * CHAR_HEIGHT, lines[n].size(), 1);
        line.textAt(0, 0, lines[n].c_str());
    }
}

/**
 * Update the screen when an observed menu is reset or has an item
 * activated.
 * TODO, reduce duped code.
 */
void IntroController::introNotice(int sender, void* eventData, void* user) {
    MenuEvent* event = (MenuEvent*) eventData;
    ((IntroController*) user)->dispatchMenu(event->menu, *event);
}

void IntroController::dispatchMenu(const Menu *menu, MenuEvent &event) {
    if (menu == &confMenu)
        updateConfMenu(event);
    else if (menu == &videoMenu)
        updateVideoMenu(event);
    else if (menu == &gfxMenu)
        updateGfxMenu(event);
    else if (menu == &soundMenu)
        updateSoundMenu(event);
    else if (menu == &inputMenu)
        updateInputMenu(event);
    else if (menu == &speedMenu)
        updateSpeedMenu(event);
    else if (menu == &gameplayMenu)
        updateGameplayMenu(event);
    else if (menu == &interfaceMenu)
        updateInterfaceMenu(event);
    else if (isLegacyPage(menu))
        updateLegacyMenu(event);
    else if (menu == &padMenu)
        updatePadMenu(event);
    else if (menu == &cheatsMenu)
        updateCheatsMenu(event);
    else if (menu == &gameMenu)
        updateGameMenu(event);
    else if (menu == &quitMenu)
        updateQuitMenu(event);

    if (menu != &cheatsMenu)
        drawMenuHelp((Menu*) menu);

    // beasties are always visible on the menus
    drawBeasties();
}

void IntroController::updateConfMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {

        // show or hide game enhancement options if enhancements are enabled/disabled
        confMenu.getItemById(MI_CONF_GAMEPLAY)->setVisible(settingsChanged.enhancements);
        confMenu.getItemById(MI_CONF_INTERFACE)->setVisible(settingsChanged.enhancements);

        // save settings
        xu4.settings->setData(settingsChanged);
        xu4.settings->write();

        switch(event.item->getId()) {
        case MI_CONF_VIDEO:
            runMenu(&videoMenu, &extendedMenuArea, true);
            break;
        case MI_VIDEO_CONF_GFX:
            runMenu(&gfxMenu, &extendedMenuArea, true);
            break;
        case MI_CONF_SOUND:
            runMenu(&soundMenu, &extendedMenuArea, true);
            break;
        case MI_CONF_INPUT:
            runMenu(&inputMenu, &extendedMenuArea, true);
            break;
        case MI_CONF_SPEED:
            runMenu(&speedMenu, &extendedMenuArea, true);
            break;
        case MI_CONF_GAMEPLAY:
            gameplayMenu.getItemById(MI_RULES_CHEATS)->setVisible(
                            inGame && settingsChanged.legacy.cheatsMenu);
            runMenu(&gameplayMenu, &extendedMenuArea, true);
            break;
        case MI_CONF_INTERFACE:
            runMenu(&interfaceMenu, &extendedMenuArea, true);
            break;
        case MI_CONF_LEGACY:
            runLegacyPages();
            break;
        case MI_CONF_MODULES:
            // The module list, so a first time player with no keyboard or
            // corner menu icon in mind can find it.
            if (! xu4.gameBrowser)
                xu4.gameBrowser = new GameBrowser;
            xu4.gameBrowser->openSettings = false;
            xu4.eventHandler->runController(xu4.gameBrowser);
            xu4.gameBrowser->openSettings = false;  // Already here.
            // The module list saves the game & soundtrack picked.  Take
            // them into the copy, or leaving these menus would put the old
            // ones back.
            settingsChanged = *xu4.settings;
            break;
        case CANCEL:
            // discard settings
            settingsChanged = *xu4.settings;
            break;
        default: break;
        }
    }

    // draw the extended background for all option screens
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

void IntroController::updateVideoMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {

        switch(event.item->getId()) {
        case USE_SETTINGS:
            /* save settings (if necessary) */
            if (*xu4.settings != settingsChanged) {
                xu4.settings->setData(settingsChanged);
                xu4.settings->write();

                if (inGame) {
                    screenReInit();
                    break;
                }

                /* FIXME: resize images, etc. */
                deleteIntro();  // delete intro stuff
                screenReInit();
                init();         // re-fix the backgrounds and scale images, etc.

                // go back to menu mode
                mode = INTRO_MENU;
            }
            break;
        case MI_VIDEO_CONF_GFX:
            runMenu(&gfxMenu, &extendedMenuArea, true);
            break;
        case CANCEL:
            // discard settings
            settingsChanged = *xu4.settings;
            break;
        default: break;
        }
    }

    // draw the extended background for all option screens
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

void IntroController::updateGfxMenu(MenuEvent &event)
{
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {


        switch(event.item->getId()) {
        case MI_GFX_RETURN:
            runMenu(&videoMenu, &extendedMenuArea, true);
            break;
        default: break;
        }
    }

    // draw the extended background for all option screens
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

void IntroController::updateSoundMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {

        switch(event.item->getId()) {
            case MI_SOUND_01:
                musicSetVolume(settingsChanged.musicVol);
                break;
            case MI_SOUND_02:
                soundSetVolume(settingsChanged.soundVol);
                soundPlay(SOUND_FLEE);
                break;
            case USE_SETTINGS:
                // save settings
                xu4.settings->setData(settingsChanged);
                xu4.settings->write();
                if (inGame)
                    musicPlayLocale();
                else
                    musicPlay(introMusic);
                break;
            case CANCEL:
                musicSetVolume(xu4.settings->musicVol);
                soundSetVolume(xu4.settings->soundVol);
                // discard settings
                settingsChanged = *xu4.settings;
                break;
            default: break;
        }
    }

    // draw the extended background for all option screens
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

void IntroController::updateInputMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {

        switch(event.item->getId()) {
        case USE_SETTINGS:
            // save settings
            xu4.settings->setData(settingsChanged);
            xu4.settings->write();

            // re-initialize keyboard
            EventHandler::setKeyRepeat(settingsChanged.keydelay, settingsChanged.keyinterval);
            screenShowMouseCursor(xu4.settings->mouseOptions.enabled);
            break;
        case MI_INPUT_PAD:
            runMenu(&padMenu, &extendedMenuArea, true);
            break;
        case CANCEL:
            // discard settings
            settingsChanged = *xu4.settings;
            break;
        default: break;
        }
    }

    // draw the extended background for all option screens
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);

    // after drawing the menu, extra menu text can be added here
    extendedMenuArea.textAt(0, 6, "Mouse Options:");
}

void IntroController::updatePadMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {
        uint8_t* map = settingsChanged.legacy.padMap;
        switch(event.item->getId()) {
        case MI_PAD_CLASSIC:
            gamepad_defaultMap(map);
            break;
        case MI_PAD_SMART:
            // The layout of 1.2-pre1: A the obvious action, X the action
            // menu, B passes, Y & L the world map.
            map[PadMap_A] = PadAct_Smart;
            map[PadMap_B] = PadAct_Pass;
            map[PadMap_X] = PadAct_Actions;
            map[PadMap_Y] = PadAct_WorldMap;
            map[PadMap_L] = PadAct_WorldMap;
            map[PadMap_R] = PadAct_None;
            break;
        case USE_SETTINGS:
            xu4.settings->setData(settingsChanged);
            xu4.settings->write();
            break;
        case CANCEL:
            settingsChanged = *xu4.settings;
            break;
        default: break;
        }
    }

    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
    extendedMenuArea.textAt(2, 10, "In menus A & X pick, B backs out.");
}

void IntroController::updateSpeedMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {

        switch(event.item->getId()) {
        case USE_SETTINGS:
            // save settings
            xu4.settings->setData(settingsChanged);
            xu4.settings->write();

            // re-initialize events
            xu4.eventHandler->setTimerInterval(1000 /
                                        xu4.settings->gameCyclesPerSecond);
            break;
        case CANCEL:
            // discard settings
            settingsChanged = *xu4.settings;
            break;
        default: break;
        }
    }

    // draw the extended background for all option screens
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

void IntroController::updateGameplayMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {

        switch(event.item->getId()) {
        case MI_RULES_07:
            gameplayMenu.getItemById(MI_RULES_CHEATS)->setVisible(
                            inGame && settingsChanged.legacy.cheatsMenu);
            break;
        case MI_RULES_CHEATS:
            runMenu(&cheatsMenu, &extendedMenuArea, true);
            break;
        case USE_SETTINGS:
            // save settings
            xu4.settings->setData(settingsChanged);
            xu4.settings->write();
            break;
        case CANCEL:
            // discard settings
            settingsChanged = *xu4.settings;
            break;
        default: break;
        }
    }

    // draw the extended background for all option screens
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

void IntroController::updateInterfaceMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {

        switch(event.item->getId()) {
            case USE_SETTINGS:
                // save settings
                xu4.settings->setData(settingsChanged);
                xu4.settings->write();
                break;
            case CANCEL:
                // discard settings
                settingsChanged = *xu4.settings;
                break;
            default: break;
        }
    }

    // draw the extended background for all option screens
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);

    // after drawing the menu, extra menu text can be added here
    extendedMenuArea.textAt(2, 3, "  (Open, Jimmy, etc.)");
}

/*
 * Run the Legacy Edition option pages from the configuration menu.  Next
 * Page and Previous Page go from one to the next; Use These Settings and
 * Cancel (or Escape) on any page go back to the configuration menu, saving
 * or dropping the changes made on every page.
 */
void IntroController::runLegacyPages() {
    Menu* pages[] = {
        &legacyMenu, &rulesMenu, &rulesMenu2, &moreMenu, &moreMenu2,
        &moreMenu3, &moreMenu4
    };
    const int count = sizeof(pages) / sizeof(pages[0]);

    // Only for the Steam release's game files.
    rulesMenu2.getItemById(MI_RULES_STEAM)->setVisible(steamGameFilesUsed());

    legacyPage = 0;
    while (legacyPage >= 0 && legacyPage < count) {
        int page = legacyPage;
        legacyPage = -1;
        runMenu(pages[page], &extendedMenuArea, true);
        if (legacyPage == -2)           // Previous Page
            legacyPage = page - 1;
        else if (legacyPage == -3)      // Next Page
            legacyPage = page + 1;
    }
    legacyPage = -1;
}

bool IntroController::isLegacyPage(const Menu* menu) const {
    return menu == &legacyMenu || menu == &rulesMenu || menu == &rulesMenu2 ||
           menu == &moreMenu || menu == &moreMenu2 || menu == &moreMenu3 ||
           menu == &moreMenu4;
}

void IntroController::updateLegacyMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE ||
        event.type == MenuEvent::INCREMENT ||
        event.type == MenuEvent::DECREMENT) {

        LegacyOptions& lo = settingsChanged.legacy;
        switch(event.item->getId()) {
            case MI_LEGACY_PREV:
                legacyPage = -2;
                break;
            case MI_LEGACY_NEXT:
                legacyPage = -3;
                break;
            case MI_RULES_PRESET:
                // Custom is only reached by changing one of the rules.
                if (lo.preset == LegacyPreset_Custom)
                    lo.preset = (event.type == MenuEvent::DECREMENT) ?
                                LegacyPreset_Story : LegacyPreset_Classic;
                Settings::applyLegacyPreset(settingsChanged, lo.preset);
                break;
            case MI_RULES_01:
            case MI_RULES_02:
            case MI_RULES_03:
            case MI_RULES_04:
            case MI_RULES_05:
            case MI_RULES_09:
            case MI_RULES_10:
            case MI_RULES_11:
            case MI_RULES_12:
            case MI_RULES_13:
            case MI_RULES_14:
                lo.preset = LegacyPreset_Custom;
                break;
            case USE_SETTINGS:
                // Every page shares settingsChanged, so this keeps them all.
                xu4.settings->setData(settingsChanged);
                xu4.settings->write();
                break;
            case CANCEL:
                settingsChanged = *xu4.settings;
                break;
            default: break;
        }
    }

    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

void IntroController::updateCheatsMenu(MenuEvent &event) {
    static const char* done = "";

    if (event.type == MenuEvent::ACTIVATE) {
        int id = event.item->getId();
        if (id >= MI_CHEAT_HEAL && id <= MI_CHEAT_MAP)
            done = legacyCheat(CHEAT_HEAL + (id - MI_CHEAT_HEAL));
        else if (id == CANCEL)
            done = "";
    }

    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
    extendedMenuArea.textAt(2, 11, done);
}

void IntroController::updateGameMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE) {
        hubStatus = "";
        switch (event.item->getId()) {
        case MI_HUB_JOURNAL:
            gameShowBook(DocReader::BOOK_JOURNAL);
            break;
        case MI_HUB_HELP:
            gameShowBook(DocReader::BOOK_HELP);
            break;
        case MI_HUB_TIPS:
            gameShowBook(DocReader::BOOK_TIPS);
            break;
        case MI_HUB_BOOKS:
            gameShowBook(-1);
            break;
        case MI_HUB_MAP:
            worldMapShow();
            break;
        case MI_HUB_SAVE:
            if (! (c->location->context & CTX_CAN_SAVE_GAME))
                hubStatus = "Not here!  Save outdoors.";
            else if (gameSave(xu4.settings->getUserPath().c_str()))
                hubStatus = "Game saved.";
            else
                hubStatus = "The game could not be saved!";
            break;
        case MI_HUB_LOAD:
            if (loadSaveInGame())
                return;
            break;
        case MI_HUB_SETTINGS:
            settingsFromGameMenu();
            break;
        case MI_HUB_MODULES:
            if (! xu4.gameBrowser)
                xu4.gameBrowser = new GameBrowser;
            xu4.gameBrowser->openSettings = false;
            xu4.eventHandler->runController(xu4.gameBrowser);
            if (xu4.gameBrowser->openSettings) {
                xu4.gameBrowser->openSettings = false;
                settingsFromGameMenu();
            }
            if (gameModuleSwitchWaiting())
                hubStatus = "The new graphics load outdoors.";
            else if (gameGraphicsWaiting()) {
                // Back to the game to show the new graphics.
                gameMenu.setClosed(true);
                return;
            }
            break;
        case MI_HUB_QUIT:
            quitMenu.getItemById(MI_QUIT_SAVE)->setVisible(
                    (c->location->context & CTX_CAN_SAVE_GAME) != 0);
            drawOptionsTop();
            backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
            runMenu(&quitMenu, &extendedMenuArea, false);
            break;
        default: break;
        }
    }

    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
    extendedMenuArea.textAt(2, 12, hubStatus);
}

void IntroController::updateQuitMenu(MenuEvent &event) {
    if (event.type == MenuEvent::ACTIVATE) {
        int id = event.item->getId();
        if (id == MI_QUIT_SAVE || id == MI_QUIT_NOSAVE) {
            if (id == MI_QUIT_SAVE &&
                ! gameSave(xu4.settings->getUserPath().c_str())) {
                // Not saved: stay in the game.
                hubStatus = "Not saved!  The game goes on.";
                quitMenu.setClosed(true);
                drawOptionsTop();
                backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
                return;
            }
            musicFadeOut(500);
            gameMenu.setClosed(true);
            xu4.eventHandler->quitGame();
        }
    }
    drawOptionsTop();
    backgroundArea.draw(BKGD_OPTIONS_BTM, 0, 120);
}

/**
 * Initializes the question tree.  The tree starts off with the first
 * eight entries set to the numbers 0-7 in a random order.
 */
void IntroController::initQuestionTree() {
    int i, tmp, r;

    for (i = 0; i < 8; i++)
        questionTree[i] = i;

    for (i = 0; i < 8; i++) {
        r = xu4_random(8);
        tmp = questionTree[r];
        questionTree[r] = questionTree[i];
        questionTree[i] = tmp;
    }
    answerInd = 8;

    if (questionTree[0] > questionTree[1]) {
        tmp = questionTree[0];
        questionTree[0] = questionTree[1];
        questionTree[1] = tmp;
    }

}

/**
 * Updates the question tree with the given answer, and advances to
 * the next round.
 * @return true if all questions have been answered, false otherwise
 */
bool IntroController::doQuestion(int answer) {
    if (!answer)
        questionTree[answerInd] = questionTree[questionRound * 2];
    else
        questionTree[answerInd] = questionTree[questionRound * 2 + 1];

    drawAbacusBeads(questionRound, questionTree[answerInd],
                    questionTree[questionRound * 2 + ((answer) ? 0 : 1)]);

    answerInd++;
    questionRound++;

    if (questionRound > 6)
        return true;

    if (questionTree[questionRound * 2] > questionTree[questionRound * 2 + 1]) {
        int tmp = questionTree[questionRound * 2];
        questionTree[questionRound * 2] = questionTree[questionRound * 2 + 1];
        questionTree[questionRound * 2 + 1] = tmp;
    }

    return false;
}

/**
 * Build the initial avatar player record from the answers to the
 * gypsy's questions.
 */
void IntroController::initPlayers(SaveGame *saveGame) {
    int i, p;
    static const struct {
        WeaponType weapon;
        ArmorType armor;
        int level, xp, x, y;
    } initValuesForClass[] = {
        { WEAP_STAFF,  ARMR_CLOTH,   2, 125, 231, 136 }, /* CLASS_MAGE */
        { WEAP_SLING,  ARMR_CLOTH,   3, 240,  83, 105 }, /* CLASS_BARD */
        { WEAP_AXE,    ARMR_LEATHER, 3, 205,  35, 221 }, /* CLASS_FIGHTER */
        { WEAP_DAGGER, ARMR_CLOTH,   2, 175,  59,  44 }, /* CLASS_DRUID */
        { WEAP_MACE,   ARMR_LEATHER, 2, 110, 158,  21 }, /* CLASS_TINKER */
        { WEAP_SWORD,  ARMR_CHAIN,   3, 325, 105, 183 }, /* CLASS_PALADIN */
        { WEAP_SWORD,  ARMR_LEATHER, 2, 150,  23, 129 }, /* CLASS_RANGER */
        { WEAP_STAFF,  ARMR_CLOTH,   1,   5, 186, 171 }  /* CLASS_SHEPHERD */
    };
    static const struct {
        const char *name;
        int str, dex, intel;
        SexType sex;
    } initValuesForNpcClass[] = {
        { "Mariah",    9, 12, 20, SEX_FEMALE }, /* CLASS_MAGE */
        { "Iolo",     16, 19, 13, SEX_MALE },   /* CLASS_BARD */
        { "Geoffrey", 20, 15, 11, SEX_MALE },   /* CLASS_FIGHTER */
        { "Jaana",    17, 16, 13, SEX_FEMALE }, /* CLASS_DRUID */
        { "Julia",    15, 16, 12, SEX_FEMALE }, /* CLASS_TINKER */
        { "Dupre",    17, 14, 17, SEX_MALE },   /* CLASS_PALADIN */
        { "Shamino",  16, 15, 15, SEX_MALE },   /* CLASS_RANGER */
        { "Katrina",  11, 12, 10, SEX_FEMALE }  /* CLASS_SHEPHERD */
    };

    saveGame->players[0].klass = static_cast<ClassType>(questionTree[14]);

    ASSERT(saveGame->players[0].klass < 8, "bad class: %d", saveGame->players[0].klass);

    saveGame->players[0].weapon = initValuesForClass[saveGame->players[0].klass].weapon;
    saveGame->players[0].armor = initValuesForClass[saveGame->players[0].klass].armor;
    saveGame->players[0].xp = initValuesForClass[saveGame->players[0].klass].xp;
    saveGame->x = initValuesForClass[saveGame->players[0].klass].x;
    saveGame->y = initValuesForClass[saveGame->players[0].klass].y;

    saveGame->players[0].str = 15;
    saveGame->players[0].dex = 15;
    saveGame->players[0].intel = 15;

    for (i = 0; i < VIRT_MAX; i++)
        saveGame->karma[i] = 50;

    for (i = 8; i < 15; i++) {
        saveGame->karma[questionTree[i]] += 5;
        switch (questionTree[i]) {
        case VIRT_HONESTY:
            saveGame->players[0].intel += 3;
            break;
        case VIRT_COMPASSION:
            saveGame->players[0].dex += 3;
            break;
        case VIRT_VALOR:
            saveGame->players[0].str += 3;
            break;
        case VIRT_JUSTICE:
            saveGame->players[0].intel++;
            saveGame->players[0].dex++;
            break;
        case VIRT_SACRIFICE:
            saveGame->players[0].dex++;
            saveGame->players[0].str++;
            break;
        case VIRT_HONOR:
            saveGame->players[0].intel++;
            saveGame->players[0].str++;
            break;
        case VIRT_SPIRITUALITY:
            saveGame->players[0].intel++;
            saveGame->players[0].dex++;
            saveGame->players[0].str++;
            break;
        case VIRT_HUMILITY:
            /* no stats for you! */
            break;
        }
    }

    PartyMember player(NULL, &saveGame->players[0]);
    saveGame->players[0].hp = saveGame->players[0].hpMax = player.getMaxLevel() * 100;
    saveGame->players[0].mp = player.getMaxMp();

    p = 1;
    for (i = 0; i < VIRT_MAX; i++) {
        player = PartyMember(NULL, &saveGame->players[i]);

        /* Initial setup for party members that aren't in your group yet... */
        if (i != saveGame->players[0].klass) {
            saveGame->players[p].klass = static_cast<ClassType>(i);
            saveGame->players[p].xp = initValuesForClass[i].xp;
            saveGame->players[p].str = initValuesForNpcClass[i].str;
            saveGame->players[p].dex = initValuesForNpcClass[i].dex;
            saveGame->players[p].intel = initValuesForNpcClass[i].intel;
            saveGame->players[p].weapon = initValuesForClass[i].weapon;
            saveGame->players[p].armor = initValuesForClass[i].armor;
            strcpy(saveGame->players[p].name, initValuesForNpcClass[i].name);
            saveGame->players[p].sex = initValuesForNpcClass[i].sex;
            saveGame->players[p].hp = saveGame->players[p].hpMax = initValuesForClass[i].level * 100;
            saveGame->players[p].mp = player.getMaxMp();
            p++;
        }
    }
}


/**
 * Preload map tiles
 */
void IntroController::preloadMap()
{
#ifndef GPU_RENDER
    int x, y, i;

    // draw unmodified map
    for (y = 0; y < INTRO_MAP_HEIGHT; y++)
        for (x = 0; x < INTRO_MAP_WIDTH; x++)
            mapArea.loadTile(binData->introMap[x + (y * INTRO_MAP_WIDTH)]);

    // draw animated objects
    for (i = 0; i < IntroBinData::INTRO_BASETILE_TABLE_SIZE; i++) {
        if (objectStateTable[i].tile != 0)
            mapArea.loadTile(objectStateTable[i].tile);
    }
#endif
}


//
// Initialize the title elements
//
void IntroController::initTitles()
{
    int titleDur = soundDuration(SOUND_TITLE_FADE);
    if (titleDur < 1000)
        titleDur = 5000;

    // add the intro elements
    //          x,  y,   w,  h, method,  delay, duration
    //
    addTitle(  97,  0, 130, 16, SIGNATURE,   1000, 3000 );  // "Lord British"
    addTitle( 148, 17,  24,  4, AND,         1000,  100 );  // "and"
    addTitle(  84, 31, 152,  1, BAR,         1000,  500 );  // <bar>
    addTitle(  86, 21, 148,  9, ORIGIN,      1000,  100 );  // "Origin Systems, Inc."
    addTitle( 133, 33,  54,  5, PRESENT,        0,  100 );  // "present"
    addTitle(  59, 33, 202, 46, TITLE,       1000, titleDur );  // "Ultima IV"
    addTitle(  40, 80, 240, 13, SUBTITLE,    1000,  100 );  // "Quest of the Avatar"
    addTitle(   0, 96, 320, 96, MAP,         1000,  100 );  // the map

    // The title image may move elements with t_<name> subimages.
    {
    static const char* elemName[8] = {
        "t_signature", "t_and", "t_bar", "t_origin",
        "t_present", "t_title", "t_subtitle", "t_map"
    };
    ImageInfo* info = xu4.imageMgr->get(BKGD_INTRO);
    if (info) {
        for (int i = 0; i < 8; ++i) {
            std::map<Symbol, int>::const_iterator it =
                info->subImageIndex.find(xu4.config->intern(elemName[i]));
            if (it != info->subImageIndex.end()) {
                const SubImage* si = info->subImages + it->second;
                titles[i].rx = si->x;
                titles[i].ry = si->y;
                titles[i].rw = si->width;
                titles[i].rh = si->height;
            }
        }
    }
    }

    // get the source data for the elements
    getTitleSourceData();

    // reset the iterator
    title = titles.begin();

    // speed up the timer while the intro titles are displayed
    xu4.eventHandler->setTimerInterval(xu4.settings->titleSpeedOther);
}


//
// Add the intro element to the element list
//
void IntroController::addTitle(int x, int y, int w, int h, AnimType method, int delay, int duration)
{
    AnimElement data = {
        x, y,               // source x and y
        w, h,               // source width and height
        method,             // render method
        0,                  // animStep
        0,                  // animStepMax
        0,                  // timeBase
        delay,              // delay before rendering begins
        duration,           // total animation time
        NULL,               // storage for the source image
        NULL,               // storage for the animation frame
        std::vector<AnimPlot>()
    };
    titles.push_back(data);
}


//
// Get the source data for title elements
// that have already been initialized
//
void IntroController::getTitleSourceData()
{
    unsigned int r, g, b, a;        // color values
    uint8_t *srcData;               // plot data

    // The BKGD_INTRO image is assumed to have not been
    // loaded yet.  The unscaled version will be loaded
    // here, and elements of the image will be stored
    // individually.  Afterward, the BKGD_INTRO image
    // will be scaled appropriately.
    ImageInfo *info = xu4.imageMgr->get(BKGD_INTRO);
    if (!info)
        errorLoadImage(BKGD_INTRO);
    apple2Title = (info->fixup == FIXUP_APPLE2INTRO);
    c64Title = (info->fixup == FIXUP_C64INTRO);
    smsTitle = (info->fixup == FIXUP_SMSINTRO);
    const std::string& tfile = info->getFilename();
    cgaTitle = (tfile.size() > 4 &&
                tfile.compare(tfile.size() - 4, 4, ".pic") == 0);

    // for each element, get the source data
    for (unsigned i=0; i < titles.size(); i++)
    {
        // The SMS signature & underline are drawn from the image.
        if (smsTitle || ((titles[i].method != SIGNATURE)
            && (titles[i].method != BAR)))
        {
            // create a place to store the source image
            titles[i].srcImage = Image::create(titles[i].rw, titles[i].rh);

            // get the source image
            info->image->drawSubRectOn(titles[i].srcImage, 0, 0,
                                       titles[i].rx, titles[i].ry,
                                       titles[i].rw, titles[i].rh);
        }

        // after getting the srcImage
        switch (titles[i].method)
        {
            case SIGNATURE:
            {
                if (smsTitle) {
                    // The pixels of the image, a column at a time, as if
                    // written from left to right.
                    for (int x = 0; x < titles[i].rw; ++x) {
                        for (int y = 0; y < titles[i].rh; ++y) {
                            titles[i].srcImage->getPixel(x, y, r, g, b, a);
                            if (r || g || b) {
                                AnimPlot plot = {
                                    uint8_t(x+1), uint8_t(y+1),
                                    uint8_t(r), uint8_t(g), uint8_t(b), 255
                                };
                                titles[i].plotData.push_back(plot);
                            }
                        }
                    }
                    titles[i].animStepMax = titles[i].plotData.size();
                    break;
                }

                // PLOT: "Lord British"
                srcData = getSigData();

                RGBA color = apple2Title ?
                        info->image->setColor(255, 255, 255) :
                             c64Title ?
                        info->image->setColor(112, 164, 178) : // C64 cyan
                        info->image->setColor(0, 255, 255);    // cyan for EGA
                int blue[16] = {255, 250, 226, 226, 210, 194, 161, 161,
                                129,  97,  97,  64,  64,  32,  32,   0};
                int x = 0;
                int y = 0;

                while (srcData[titles[i].animStepMax] != 0)
                {
                    x = srcData[titles[i].animStepMax] - 0x4C;
                    y = 0xC0 - srcData[titles[i].animStepMax+1];

                    if (xu4.imageMgr->usingVGA() && ! apple2Title &&
                        ! c64Title)
                    {
                        // yellow gradient
                        color = info->image->setColor(255, (y == 2 ? 250 : 255), blue[y-1]);
                    }
                    AnimPlot plot = {
                        uint8_t(x),
                        uint8_t(y),
                        uint8_t(color.r),
                        uint8_t(color.g),
                        uint8_t(color.b),
                        255};
                    titles[i].plotData.push_back(plot);
                    titles[i].animStepMax += 2;
                }
                titles[i].animStepMax = titles[i].plotData.size();
                break;
            }

            case BAR:
            {
                titles[i].animStepMax = titles[i].rw;  // image width
                break;
            }

            case TITLE:
            {
                // Area of PRESENT (element 4) to exclude.
                const AnimElement& pres = titles[4];
                int px0 = pres.rx - titles[i].rx;
                int py0 = pres.ry - titles[i].ry;

                for (int y=0; y < titles[i].rh; y++)
                {
                    // Here x is set to exclude PRESENT at top of image.
                    bool moved = apple2Title || c64Title || smsTitle;
                    int x = (y < 6 && ! moved) ? 133 : 0;
                    for ( ; x < titles[i].rw ; x++)
                    {
                        if (moved &&
                            x >= px0 && x < px0 + pres.rw &&
                            y >= py0 && y < py0 + pres.rh)
                            continue;
                        titles[i].srcImage->getPixel(x, y, r, g, b, a);
                        if (r || g || b)
                        {
                            AnimPlot plot = {
                                uint8_t(x+1), uint8_t(y+1),
                                uint8_t(r), uint8_t(g), uint8_t(b), uint8_t(a)
                            };
                            titles[i].plotData.push_back(plot);
                        }
                    }
                }
                titles[i].animStepMax = titles[i].plotData.size();
                break;
            }

            case MAP:
            {
                // fill the map area with the transparent color
                titles[i].srcImage->fillRect(mapArea.x - titles[i].rx,
                                             mapArea.y - titles[i].ry,
                                             mapArea.width, mapArea.height,
                                             0, 0, 0, 0);
                titles[i].animStepMax = 20;
                break;
            }

            default:
            {
                titles[i].animStepMax = titles[i].rh ;  // image height
                break;
            }
        }

        // create the initial animation frame
        titles[i].destImage = Image::create(2 + titles[i].rw,
                                            2 + titles[i].rh);
        titles[i].destImage->fill(Image::black);
    }
}


void IntroController::shufflePlot(AnimPlot* it, int count)
{
    AnimPlot tmp;
    AnimPlot* randomPick;
    AnimPlot* last = it + count - 1;

    for (; it != last; ++it) {
        randomPick = it + xu4_randomFx(count--);
        if (randomPick != it) {
            tmp = *it;
            *it = *randomPick;
            *randomPick = tmp;
        }
    }
}


//
// Update the title element, drawing the appropriate frame of animation
//
bool IntroController::updateTitle()
{
    int animStepTarget = 0;

    int timeCurrent = getTicks();
    float timePercent = 0;

    if (title->animStep == 0 && !bSkipTitles)
    {
        if (title->timeBase == 0)
        {
            // reset the base time
            title->timeBase = timeCurrent;

            if (title == titles.begin()) {
                // clear the screen
                xu4.screenImage->fill(Image::black);
            }
        }
    }

    // abort after processing all elements
    if (title == titles.end())
        return false;

    // delay the drawing of this phase
    if ((timeCurrent - title->timeBase) < title->timeDelay)
        return true;

    // determine how much of the animation should have been drawn up until now
    timePercent = float(timeCurrent - title->timeBase - title->timeDelay) / title->timeDuration;
    if (timePercent > 1 || bSkipTitles)
        timePercent = 1;
    animStepTarget = int(title->animStepMax * timePercent);

    // perform the animation
    switch (title->method)
    {
        case SIGNATURE:
        {
            // The DOS signature is plotted in pixel pairs.
            int plotW = smsTitle ? 1 : 2;
            while (animStepTarget > title->animStep)
            {
                // blit the pixel-pair to the src surface
                title->destImage->fillRect(
                    title->plotData[title->animStep].x,
                    title->plotData[title->animStep].y,
                    plotW,
                    1,
                    title->plotData[title->animStep].r,
                    title->plotData[title->animStep].g,
                    title->plotData[title->animStep].b);
                title->animStep++;
            }
            break;
        }

        case BAR:
        {
            if (smsTitle) {
                // The underline of the image, drawn from left to right.
                title->animStep = animStepTarget;
                title->srcImage->drawSubRectOn(title->destImage, 1, 1, 0, 0,
                                    title->animStep, title->srcImage->height());
                break;
            }
            RGBA color;
            while (animStepTarget > title->animStep)
            {
                title->animStep++;
                if (apple2Title)
                    color = title->destImage->setColor(20, 207, 253);
                else if (c64Title)
                    color = title->destImage->setColor(112, 164, 178);
                else if (cgaTitle)
                    color = title->destImage->setColor(255, 85, 255);
                else
                    color = title->destImage->setColor(128, 0, 0); // dark red for the underline

                // blit bar to the canvas
                title->destImage->fillRect(
                    1,
                    1,
                    title->animStep,
                    1,
                    color.r,
                    color.g,
                    color.b);
            }
            break;
        }

        case AND:
        {
            // blit the entire src to the canvas
            title->srcImage->drawOn(title->destImage, 1, 1);
            title->animStep = title->animStepMax;
            break;
        }

        case ORIGIN:
        {
            if (bSkipTitles)
                title->animStep = title->animStepMax;
            else
            {
                title->animStep++;
                title->timeDelay = getTicks() - title->timeBase + 100;
            }

            // blit src to the canvas one row at a time, bottom up
            title->srcImage->drawSubRectOn(
                title->destImage,
                1,
                title->destImage->height() - 1 - title->animStep,
                0,
                0,
                title->srcImage->width(),
                title->animStep);
            break;
        }

        case PRESENT:
        {
            if (bSkipTitles)
                title->animStep = title->animStepMax;
            else
            {
                title->animStep++;
                title->timeDelay = getTicks() - title->timeBase + 100;
            }

            // blit src to the canvas one row at a time, top down
            title->srcImage->drawSubRectOn(
                title->destImage,
                1,
                1,
                0,
                title->srcImage->height() - title->animStep,
                title->srcImage->width(),
                title->animStep);
            break;
        }

        case TITLE:
        {
            if (title->animStep == 0 && !bSkipTitles) {
                // Begin sound on first frame of "Ultima IV".
                soundPlay(SOUND_TITLE_FADE);
            }

            // blit src to the canvas in a random pixelized manner
            title->animStep = animStepTarget;

            shufflePlot(title->plotData.data(), title->plotData.size());
            title->destImage->fillRect(1, 1, title->rw, title->rh, 0, 0, 0);

            // @TODO: animStepTarget (for this loop) should not exceed
            // half of animStepMax.  If so, instead draw the entire
            // image, and then black out the necessary pixels.
            // this should speed the loop up at the end
            for (int i=0; i < animStepTarget; ++i)
            {
                title->destImage->putPixel(
                    title->plotData[i].x,
                    title->plotData[i].y,
                    title->plotData[i].r,
                    title->plotData[i].g,
                    title->plotData[i].b,
                    title->plotData[i].a);
            }

            // Re-draw the PRESENT area.
            if (! smsTitle)
                title->srcImage->drawSubRectOn(title->destImage, 73, 1,
                    72, 0, 58, 5);
            break;
        }

        case SUBTITLE:
        {
            if (bSkipTitles)
                title->animStep = title->animStepMax;
            else
            {
                title->animStep++;
                title->timeDelay = getTicks() - title->timeBase + 100;
            }

            // Blit src top & bottom halves so it expands horiz. center out.
            Image* src = title->srcImage;
            int h = src->height();
            int drawH = title->animStep;
            if (drawH <= h) {
                int y = int(title->rh / 2) + 2;
                int w = src->width();
                int botH = drawH / 2;
                int topH = drawH - botH;    // If odd, top gets extra row.
                src->drawSubRectOn(title->destImage, 1, y-topH, 0, 0, w, topH);
                src->drawSubRectOn(title->destImage, 1, y, 0, h-botH, w, botH);
            }
        }
            break;

        case MAP:
        {
            if (bSkipTitles)
                title->animStep = title->animStepMax;
            else
            {
                title->animStep++;
                title->timeDelay = getTicks() - title->timeBase + 100;
            }

            int step = (title->animStep == title->animStepMax ? title->animStepMax - 1 : title->animStep);

            // blit src to the canvas one row at a time, center out
            title->srcImage->drawSubRectOn(title->destImage,
                                    153-(step*8), 1,
                                    0, 0,
                                    (step+1) * 8, title->srcImage->height());
            title->srcImage->drawSubRectOn(title->destImage,
                                    161, 1,
                                    312-(step*8), 0,
                                    (step+1) * 8, title->srcImage->height());

#ifdef GPU_RENDER
            //printf( "KR reveal %d\n", step );
            if (step >= mapArea.columns)
                mapArea.scissor = NULL;
            else {
                float scale = screenState()->aspectW / float(U4_SCREEN_W);
                mapScissor[0] = int(scale * (160 - step * 8));  // Left
                mapScissor[1] = mapArea.screenRect[1];          // Bottom
                mapScissor[2] = int(scale * (step * 2 * 8));    // Width
                mapScissor[3] = mapArea.screenRect[3];      // Height
                mapArea.scissor = mapScissor;

                if (step == 1) {
                    MAP_ENABLE;
                }
            }
#else
            // create a destimage for the map tiles
            int newtime = getTicks();
            if (newtime > title->timeDuration + 250/4)
            {
                // draw the updated map display
                drawMapStatic();

                xu4.screenImage->drawSubRectOn(title->srcImage, 8, 8,
                                               8, 13*8, 38*8, 10*8);

                title->timeDuration = newtime + 250/4;
            }

            title->srcImage->drawSubRectOn(title->destImage,
                                           161 - (step * 8), 9,
                                           160 - (step * 8), 8,
                                           (step * 2) * 8, 10 * 8);
#endif
            break;
        }
    }

    // draw the titles
    drawTitle();

    // if the animation for this title has completed,
    // move on to the next title
    if (title->animStep >= title->animStepMax)
    {
        // free memory that is no longer needed
        compactTitle();
        title++;

        if (title == titles.end())
        {
            // reset the timer to the pre-titles granularity
            xu4.eventHandler->setTimerInterval(1000 /
                                        xu4.settings->gameCyclesPerSecond);

            // make sure the titles only appear when the app first loads
            bSkipTitles = true;

            return false;
        }

        if (title->method == TITLE)
        {
            xu4.eventHandler->setTimerInterval(xu4.settings->titleSpeedRandom);
        }
        else if (title->method == MAP)
        {
            xu4.eventHandler->setTimerInterval(xu4.settings->titleSpeedOther);
        }
        else
        {
            xu4.eventHandler->setTimerInterval(xu4.settings->titleSpeedOther);
        }
    }

    return true;
}


//
// The title element has finished drawing all frames, so
// delete, remove, or free data that is no longer needed
//
void IntroController::compactTitle()
{
    if (title->srcImage)
    {
        delete title->srcImage;
        title->srcImage = NULL;
    }
    title->plotData.clear();
}


//
// Scale the animation canvas, then draw it to the screen
//
void IntroController::drawTitle()
{
    title->destImage->drawSubRect(title->rx, title->ry, 1, 1,
                                  title->rw, title->rh);
}


//
// skip the remaining titles
//
void IntroController::skipTitles()
{
    bSkipTitles = true;
    soundStop();
}
