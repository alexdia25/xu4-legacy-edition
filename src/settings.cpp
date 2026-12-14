/*
 * $Id$
 */

#include <cctype>
#include <cstring>

#include "settings.h"

#include "error.h"
#include "filesystem.h"
#include "gamepad.h"
#include "screen.h"
#include "xu4.h"
#include <sys/stat.h>
#include <SDL3/SDL_filesystem.h>

#ifdef ANDROID
extern "C" const char* androidInternalData();
#elif defined(_WIN32) || defined(__CYGWIN__)
#include <windows.h>
#include <shlobj.h>
#elif defined(MACOSX)
#include <CoreServices/CoreServices.h>
#elif defined(IOS)
#include <CoreFoundation/CoreFoundation.h>
#include "U4CFHelper.h"
#include "ios_helpers.h"
#endif

using namespace std;

#if defined(_WIN32) || defined(__CYGWIN__)
#define SETTINGS_BASE_FILENAME "xu4.cfg"
#else
#define SETTINGS_BASE_FILENAME "xu4rc"
#endif

bool SettingsData::operator==(const SettingsData &s) const {
    intptr_t offset = (intptr_t)&end_of_bitwise_comparators - (intptr_t)this;
    if (memcmp(this, &s, offset) != 0)
        return false;

    if (gemLayout != s.gemLayout)
        return false;
    if (logging != s.logging)
        return false;

    return true;
}

bool SettingsData::operator!=(const SettingsData &s) const {
    return !operator==(s);
}


/**
 * Initialize the settings.
 */
void Settings::init(const char* profileName) {
    if (profileName && profileName[0]) {
        userPath = "./profiles/";
        userPath += profileName;
        userPath += "/";

        profile = profileName;
        if (profile.length() > 20)
            errorFatal("Profile name must be no more than 20 characters.");
    } else {
        profile.clear();

#if defined(ANDROID)
        userPath = androidInternalData();
        userPath += '/';
#elif defined(__EMSCRIPTEN__)
        userPath = "/xu4/";     // Kept in IndexedDB by web/shell.html.
#elif defined(MACOSX)
            FSRef folder;
            OSErr err = FSFindFolder(kUserDomain, kApplicationSupportFolderType, kCreateFolder, &folder);
            if (err == noErr) {
                UInt8 path[2048];
                if (FSRefMakePath(&folder, path, 2048) == noErr) {
                    userPath.append(reinterpret_cast<const char *>(path));
                    userPath.append("/xu4/");
                }
            }
            if (userPath.empty()) {
                char *home = getenv("HOME");
                if (home && home[0]) {
                    if (userPath.size() == 0) {
                        userPath += home;
                        userPath += "/.xu4";
                        userPath += "/";
                    }
                } else {
                    userPath = "./";
                }
            }
#elif defined(IOS)
        boost::intrusive_ptr<CFURL> urlForLocation = cftypeFromCreateOrCopy(U4IOS::copyAppSupportDirectoryLocation());
        if (urlForLocation != 0) {
            char path[2048];
            boost::intrusive_ptr<CFString> tmpStr = cftypeFromCreateOrCopy(CFURLCopyFileSystemPath(urlForLocation.get(), kCFURLPOSIXPathStyle));
            if (CFStringGetFileSystemRepresentation(tmpStr.get(), path, 2048) != false) {
                userPath.append(path);
                userPath += "/";
            }
        }
#elif defined(__APPLE__)
        char *home = getenv("HOME");
        if (home && home[0]) {
            userPath += home;
            userPath += "/Library/Application Support/xu4/";
        } else
            userPath = "./";
#elif defined(__unix__)
        char *home = getenv("HOME");
        if (home && home[0]) {
            userPath += home;
#ifdef __linux__
            userPath += "/.config/xu4/";
#else
            userPath += "/.xu4/";
#endif
        } else
            userPath = "./";
#elif defined(_WIN32) || defined(__CYGWIN__)
        char* appdata = getenv("APPDATA");
        if (appdata) {
            userPath = appdata;
            userPath += "\\xu4\\";
        } else
            userPath = ".\\";
#else
        userPath = "./";
#endif

    }

#if !defined(ANDROID) && !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
    // Portable: a "portable" folder beside the program keeps the saves &
    // settings there, so they go wherever the program is carried.
    if (profile.empty()) {
        const char* base = SDL_GetBasePath();
        if (base) {
            std::string port = std::string(base) + "portable";
            struct stat st;
            if (stat(port.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
#ifdef _WIN32
                userPath = port + "\\";
#else
                userPath = port + "/";
#endif
            }
        }
    }
#endif

#ifndef ANDROID
    FileSystem::createDirectory(userPath);
#endif

    filename = userPath + SETTINGS_BASE_FILENAME;

    read();
}

void Settings::setData(const SettingsData &data) {
    // bitwise copy is safe
    *(SettingsData *)this = data;
}

static void setStringZ(char* dst, const char* src, size_t bufSize) {
    size_t len = strlen(src);
    memcpy(dst, src, len);
    memset(dst + len, 0, bufSize - len);
}

void Settings::setGame(const char* modName) {
    setStringZ(game, modName, sizeof(game));
}

void Settings::setSoundtrack(const char* modName) {
    setStringZ(soundtrack, modName, sizeof(soundtrack));
}

/*
 * Return index of value in the names string list, or zero (the first name) if
 * there is no matching name.
 */
uint8_t Settings::settingEnum(const char** names, const char* value) {
    const char** it = names;
    while (*it) {
        if (strcasecmp(*it, value) == 0)
            return it - names;
        ++it;
    }
    return 0;
}

// Return pointer to start of trimmed line.
static char* trimLine(char* buf) {
    char* end;
    int ch;

    // Trim spaces & tabs from start.
    while ((ch = *buf)) {
        if (ch != ' ' && ch != '\t')
            break;
        ++buf;
    }

    // Find end of line.
    end = buf;
    while (*end)
        ++end;

    // Remove whitespace from end of line.
    while (end != buf && isspace(end[-1])) {
        --end;
        *end = '\0';
    }
    return buf;
}

// Return pointer to setting value or NULL if buf does not start with name.
static const char* settingValue(const char* buf, const char* name) {
    // Check the initial character first to provide a fast fail path.
    if (name[0] == buf[0]) {
        int n = strlen(name);
        if (strncmp(buf, name, n) == 0)
            return buf + n;
    }
    return NULL;
}

static int toInt(const char* str) {
    return (int) strtoul(str, NULL, 0);
}

/**
 * Read settings in from the settings file.
 */
bool Settings::read() {
    char buffer[256];
    const char* cp;
    const char* val;
    FILE *settingsFile;

    /* default settings */
    scale                 = DEFAULT_SCALE;
    fullscreen            = DEFAULT_FULLSCREEN;
    filter                = DEFAULT_FILTER;
    gemLayout             = DEFAULT_GEM_LAYOUT;
    lineOfSight           = DEFAULT_LINEOFSIGHT;
    screenShakes          = DEFAULT_SCREEN_SHAKES;
    gamma                 = DEFAULT_GAMMA;
    musicVol              = DEFAULT_MUSIC_VOLUME;
    soundVol              = DEFAULT_SOUND_VOLUME;
    volumeFades           = DEFAULT_VOLUME_FADES;
    shortcutCommands      = DEFAULT_SHORTCUT_COMMANDS;
    keydelay              = DEFAULT_KEY_DELAY;
    keyinterval           = DEFAULT_KEY_INTERVAL;
    filterMoveMessages    = DEFAULT_FILTER_MOVE_MESSAGES;
    battleSpeed           = DEFAULT_BATTLE_SPEED;
    enhancements          = DEFAULT_ENHANCEMENTS;
    gameCyclesPerSecond   = DEFAULT_CYCLES_PER_SECOND;
    screenAnimationFramesPerSecond = DEFAULT_ANIMATION_FRAMES_PER_SECOND;
    debug                 = DEFAULT_DEBUG;
    battleDiff            = DEFAULT_BATTLE_DIFFICULTY;
    spellEffectSpeed      = DEFAULT_SPELL_EFFECT_SPEED;
    campTime              = DEFAULT_CAMP_TIME;
    innTime               = DEFAULT_INN_TIME;
    shrineTime            = DEFAULT_SHRINE_TIME;
    shakeInterval         = DEFAULT_SHAKE_INTERVAL;
    titleSpeedRandom      = DEFAULT_TITLE_SPEED_RANDOM;
    titleSpeedOther       = DEFAULT_TITLE_SPEED_OTHER;

#if 0
    pauseForEachMovement  = DEFAULT_PAUSE_FOR_EACH_MOVEMENT;
    pauseForEachTurn      = DEFAULT_PAUSE_FOR_EACH_TURN;
#endif

    /* all specific minor enhancements default to "on", any major enhancements default to "off" */
    enhancementsOptions.activePlayer     = true;
    enhancementsOptions.u5spellMixing    = true;
    enhancementsOptions.u5shrines        = true;
    enhancementsOptions.slimeDivides     = true;
    enhancementsOptions.gazerSpawnsInsects = true;
    enhancementsOptions.textColorization = false;
    enhancementsOptions.c64chestTraps    = true;
    enhancementsOptions.smartEnterKey    = true;
    enhancementsOptions.smsInterface     = false;
    enhancementsOptions.peerShowsObjects = false;
    enhancementsOptions.u5combat         = false;
    enhancementsOptions.u4TileTransparencyHack = true;
    enhancementsOptions.u4TileTransparencyHackPixelShadowOpacity = DEFAULT_SHADOW_PIXEL_OPACITY;
    enhancementsOptions.u4TrileTransparencyHackShadowBreadth = DEFAULT_SHADOW_PIXEL_SIZE;

    innAlwaysCombat = 0;
    campingAlwaysCombat = 0;

    memset(&legacy, 0, sizeof(legacy));
    applyLegacyPreset(*this, LegacyPreset_Classic);
    // The conveniences of this edition are on by default, except Walk
    // Into To Act (walking into people starting a talk annoys some).
    legacy.foldMoves    = true;
    legacy.freeCancel   = true;
    legacy.shopCompare  = true;
    legacy.spellInfo    = true;
    legacy.healShortcut = true;
    legacy.snapAttacks  = true;
    legacy.journalHints = true;
    legacy.combatTips   = true;
    legacy.menuCounts   = true;
    legacy.lightFirst   = true;
    legacy.nameSteal    = true;
    legacy.capDials     = true;
    legacy.blockReason  = true;
    legacy.askRules     = true;
    legacy.mapHere      = true;
    legacy.gateNotes    = true;
    legacy.shopBuyer    = true;
    legacy.frameTint    = true;
    legacy.quickFx      = true;
    legacy.updateNotice = true;
    legacy.stepOnto     = false;
    legacy.townFixes    = true;
    legacy.perCharacter = true;
    legacy.mapPlaces    = true;
    legacy.spoilerGuide = false;
    legacy.outOfReach   = true;
    legacy.smartWho     = true;
    legacy.spellShortcuts = true;
    legacy.menuSounds   = true;
    legacy.smoothSound  = true;
    legacy.quickMix     = true;
    legacy.shopColours  = true;
    legacy.spellExtras  = true;
    legacy.sceneStop    = true;
    legacy.autoExtras   = true;
    legacy.snapMark     = true;
    legacy.mapCreatures = true;
    legacy.xpOnZtats    = true;
    legacy.partyColours = true;
    legacy.dimAsked     = true;
    legacy.dungeonMap   = 1;    // Mini Map
    legacy.moonSpeed    = MoonSpeed_Normal;
    legacy.heldPace     = HeldPace_Medium;
    gamepad_defaultMap(legacy.padMap);
#if defined(ANDROID) || defined(__EMSCRIPTEN__)
    // Phones, tablets & browsers are mostly played by touch: Automatic
    // Actions picks what to open or jimmy.
    shortcutCommands    = true;
#endif

    /* mouse defaults to on */
    mouseOptions.enabled = 1;

    logging = DEFAULT_LOGGING;
    setGame("Ultima-IV");
    setSoundtrack("");

    if (xu4.verbose)
        printf("Reading settings %s\n", filename.c_str());

    settingsFile = fopen(filename.c_str(), "rt");
    if (!settingsFile)
        return false;

#define VALUE(name) (val = settingValue(cp, name))

    while(fgets(buffer, sizeof(buffer), settingsFile) != NULL) {
        cp = trimLine(buffer);

        // Skip empty and comment lines.
        if (cp[0] == '\n' || cp[0] == '#' || cp[0] == ';')
            continue;

        if (strncmp(cp, "pad", 3) == 0) {
            // Gamepad Buttons: padA=Action Menu, etc.
            int b;
            for (b = 0; b < PadMap_Count; ++b) {
                char name[8];
                snprintf(name, sizeof(name), "pad%s=", padButtonNames[b]);
                if (VALUE(name)) {
                    legacy.padMap[b] = settingEnum(padActionNames, val);
                    break;
                }
            }
            if (b < PadMap_Count)
                continue;
        }

        if (VALUE("scale="))
            scale = (unsigned int) toInt(val);
        else if (VALUE("fullscreen="))
            fullscreen = toInt(val);
        else if (VALUE("filter="))
            filter = settingEnum(screenGetFilterNames(), val);
        else if (VALUE("lineOfSight="))
            lineOfSight = settingEnum(screenGetLineOfSightStyles(), val);
        else if (VALUE("video="))
            ;                               // Removed in v1.1.
        else if (VALUE("gemLayout="))
            gemLayout = val;
        else if (VALUE("screenShakes="))
            screenShakes = toInt(val);
        else if (VALUE("gamma="))
            gamma = toInt(val);
        else if (VALUE("musicVol="))
            musicVol = toInt(val);
        else if (VALUE("soundVol="))
            soundVol = toInt(val);
        else if (VALUE("volumeFades="))
            volumeFades = toInt(val);
        else if (VALUE("shortcutCommands="))
            shortcutCommands = toInt(val);
        else if (VALUE("keydelay="))
            keydelay = toInt(val);
        else if (VALUE("keyinterval="))
            keyinterval = toInt(val);
        else if (VALUE("filterMoveMessages="))
            filterMoveMessages = toInt(val);
        else if (VALUE("battlespeed="))
            battleSpeed = toInt(val);
        else if (VALUE("enhancements="))
            enhancements = toInt(val);
        else if (VALUE("gameCyclesPerSecond="))
            gameCyclesPerSecond = toInt(val);
        else if (VALUE("debug="))
            debug = toInt(val);
        else if (VALUE("battleDiff="))
            battleDiff = settingEnum(battleDiffStrings(), val);
        else if (VALUE("spellEffectSpeed="))
            spellEffectSpeed = toInt(val);
        else if (VALUE("campTime="))
            campTime = toInt(val);
        else if (VALUE("innTime="))
            innTime = toInt(val);
        else if (VALUE("shrineTime="))
            shrineTime = toInt(val);
        else if (VALUE("shakeInterval="))
            shakeInterval = toInt(val);
        else if (VALUE("titleSpeedRandom="))
            titleSpeedRandom = toInt(val);
        else if (VALUE("titleSpeedOther="))
            titleSpeedOther = toInt(val);

        /* minor enhancement options */
        else if (VALUE("activePlayer="))
            enhancementsOptions.activePlayer = toInt(val);
        else if (VALUE("u5spellMixing="))
            enhancementsOptions.u5spellMixing = toInt(val);
        else if (VALUE("u5shrines="))
            enhancementsOptions.u5shrines = toInt(val);
        else if (VALUE("slimeDivides="))
            enhancementsOptions.slimeDivides = toInt(val);
        else if (VALUE("gazerSpawnsInsects="))
            enhancementsOptions.gazerSpawnsInsects = toInt(val);
        else if (VALUE("textColorization="))
            enhancementsOptions.textColorization = toInt(val);
        else if (VALUE("c64chestTraps="))
            enhancementsOptions.c64chestTraps = toInt(val);
        else if (VALUE("smartEnterKey="))
            enhancementsOptions.smartEnterKey = toInt(val);
        else if (VALUE("smsInterface="))
            enhancementsOptions.smsInterface = toInt(val);

        /* major enhancement options */
        else if (VALUE("peerShowsObjects="))
            enhancementsOptions.peerShowsObjects = toInt(val);
        else if (VALUE("u5combat="))
            enhancementsOptions.u5combat = toInt(val);
        else if (VALUE("innAlwaysCombat="))
            innAlwaysCombat = toInt(val);
        else if (VALUE("campingAlwaysCombat="))
            campingAlwaysCombat = toInt(val);

        /* legacy options */
        else if (VALUE("bumpToAct="))
            legacy.bumpToAct = toInt(val);
        else if (VALUE("foldMoves="))
            legacy.foldMoves = toInt(val);
        else if (VALUE("freeCancel="))
            legacy.freeCancel = toInt(val);
        else if (VALUE("shopCompare="))
            legacy.shopCompare = toInt(val);
        else if (VALUE("spellInfo="))
            legacy.spellInfo = toInt(val);
        else if (VALUE("snapAttacks="))
            legacy.snapAttacks = toInt(val);
        else if (VALUE("healShortcut="))
            legacy.healShortcut = toInt(val);
        else if (VALUE("pauseUnfocused="))
            legacy.pauseUnfocused = toInt(val);
        else if (VALUE("autosave="))
            legacy.autosave = toInt(val);
        else if (VALUE("keepCharacters="))
            legacy.keepCharacters = toInt(val);
        else if (VALUE("readerSize=")) {
            legacy.readerSize = toInt(val);
            if (legacy.readerSize > 2)
                legacy.readerSize = 0;
        }
        else if (VALUE("batterySaver="))
            legacy.batterySaver = toInt(val);
        else if (VALUE("scanlines="))
            legacy.scanlines = toInt(val);
        else if (VALUE("smoothMotion="))
            legacy.smoothMotion = toInt(val);
        else if (VALUE("partyColours="))
            legacy.partyColours = toInt(val);
        else if (VALUE("dimAsked="))
            legacy.dimAsked = toInt(val);
        else if (VALUE("cheatsMenu="))
            legacy.cheatsMenu = toInt(val);
        else if (VALUE("steamSaves="))
            legacy.steamSaves = toInt(val);
        else if (VALUE("journalHints="))
            legacy.journalHints = toInt(val);
        else if (VALUE("combatTips="))
            legacy.combatTips = toInt(val);
        else if (VALUE("menuCounts="))
            legacy.menuCounts = toInt(val);
        else if (VALUE("lightFirst="))
            legacy.lightFirst = toInt(val);
        else if (VALUE("nameSteal="))
            legacy.nameSteal = toInt(val);
        else if (VALUE("capDials="))
            legacy.capDials = toInt(val);
        else if (VALUE("blockReason="))
            legacy.blockReason = toInt(val);
        else if (VALUE("askRules="))
            legacy.askRules = toInt(val);
        else if (VALUE("mapHere="))
            legacy.mapHere = toInt(val);
        else if (VALUE("gateNotes="))
            legacy.gateNotes = toInt(val);
        else if (VALUE("shopBuyer="))
            legacy.shopBuyer = toInt(val);
        else if (VALUE("frameTint="))
            legacy.frameTint = toInt(val);
        else if (VALUE("quickFx="))
            legacy.quickFx = toInt(val);
        else if (VALUE("updateNotice="))
            legacy.updateNotice = toInt(val);
        else if (VALUE("stepOnto="))
            legacy.stepOnto = toInt(val);
        else if (VALUE("townFixes="))
            legacy.townFixes = toInt(val);
        else if (VALUE("perCharacter="))
            legacy.perCharacter = toInt(val);
        else if (VALUE("mapPlaces="))
            legacy.mapPlaces = toInt(val);
        else if (VALUE("spoilerGuide="))
            legacy.spoilerGuide = toInt(val);
        else if (VALUE("outOfReach="))
            legacy.outOfReach = toInt(val);
        else if (VALUE("smartWho="))
            legacy.smartWho = toInt(val);
        else if (VALUE("spellShortcuts="))
            legacy.spellShortcuts = toInt(val);
        else if (VALUE("menuSounds="))
            legacy.menuSounds = toInt(val);
        else if (VALUE("smoothSound="))
            legacy.smoothSound = toInt(val);
        else if (VALUE("tileMap="))
            legacy.tileMap = toInt(val);
        else if (VALUE("quickMix="))
            legacy.quickMix = toInt(val);
        else if (VALUE("shopColours="))
            legacy.shopColours = toInt(val);
        else if (VALUE("spellExtras="))
            legacy.spellExtras = toInt(val);
        else if (VALUE("sceneStop="))
            legacy.sceneStop = toInt(val);
        else if (VALUE("autoExtras="))
            legacy.autoExtras = toInt(val);
        else if (VALUE("snapMark="))
            legacy.snapMark = toInt(val);
        else if (VALUE("mapCreatures="))
            legacy.mapCreatures = toInt(val);
        else if (VALUE("xpOnZtats="))
            legacy.xpOnZtats = toInt(val);
        else if (VALUE("autoCombat="))
            legacy.autoCombat = settingEnum(autoCombatStrings(), val);
        else if (VALUE("moonSpeed="))
        {
            const char** names = moonSpeedStrings();
            for (int i = 0; names[i]; ++i) {
                if (strcasecmp(names[i], val) == 0)
                    legacy.moonSpeed = i;
            }
        }
        else if (VALUE("heldPace="))
            legacy.heldPace = settingEnum(heldPaceStrings(), val);
        else if (VALUE("dungeonMap="))
            legacy.dungeonMap = settingEnum(dungeonMapStrings(), val);
        else if (VALUE("mapView="))
            legacy.mapView = settingEnum(mapViewStrings(), val);
        else if (VALUE("rules=")) {
            legacy.preset = settingEnum(legacyPresetStrings(), val);
            // Older files lack the newer rules; they follow the preset.
            bool eased = (legacy.preset == LegacyPreset_Modern ||
                          legacy.preset == LegacyPreset_Story);
            legacy.wakeOnHit    = eased;
            legacy.heavyHitters = eased;
            legacy.ambushWakes  = eased;
            legacy.idlePause    = eased;
            legacy.cancelMana   = eased;
            legacy.armourBonus  = (legacy.preset == LegacyPreset_Story) ?
                                  Armour_Story : eased ? Armour_Modern
                                                       : Armour_None;
        }
        else if (VALUE("starvation="))
            legacy.starvation = settingEnum(starvationStrings(), val);
        else if (VALUE("turnTimer="))
            legacy.turnTimer = settingEnum(turnTimerStrings(), val);
        else if (VALUE("poisonKills="))
            legacy.poisonKills = toInt(val);
        else if (VALUE("sharedXp="))
            legacy.sharedXp = toInt(val);
        else if (VALUE("wipeChoice="))
            legacy.wipeChoice = toInt(val);
        else if (VALUE("wakeOnHit="))
            legacy.wakeOnHit = toInt(val);
        else if (VALUE("armourBonus="))
            legacy.armourBonus = settingEnum(armourBonusStrings(), val);
        else if (VALUE("heavyHitters="))
            legacy.heavyHitters = toInt(val);
        else if (VALUE("ambushWakes="))
            legacy.ambushWakes = toInt(val);
        else if (VALUE("idlePause="))
            legacy.idlePause = toInt(val);
        else if (VALUE("cancelMana="))
            legacy.cancelMana = toInt(val);

        /* mouse options */
        else if (VALUE("mouseEnabled="))
            mouseOptions.enabled = toInt(val);
        else if (VALUE("logging="))
            logging = val;
        else if (VALUE("game="))
            setGame(val);
        else if (VALUE("soundtrack="))
            setSoundtrack(val);

        /* graphics enhancements options */
        else if (VALUE("renderTileTransparency="))
            enhancementsOptions.u4TileTransparencyHack = toInt(val);
        else if (VALUE("transparentTilePixelShadowOpacity="))
            enhancementsOptions.u4TileTransparencyHackPixelShadowOpacity = toInt(val);
        else if (VALUE("transparentTileShadowSize="))
            enhancementsOptions.u4TrileTransparencyHackShadowBreadth = toInt(val);
        else
            errorWarning("invalid line in settings file %s", buffer);
    }

    fclose(settingsFile);
    return true;
}

const char* Settings::baseFilename() {
    return SETTINGS_BASE_FILENAME;
}

/*
 * Settings Per Character: take the play options (the Legacy Edition
 * options, rules, console menus & battle difficulty) from the settings file
 * kept with a character.  The device's own settings (display, sound, the
 * gamepad layout, saving) stay as they are.  The settings are not written.
 */
bool Settings::readCharacter(const std::string& path) {
    SettingsData keep(*this);
    std::string fn = filename;
    filename = path;
    bool ok = read();
    filename = fn;

    SettingsData mine(*this);
    *static_cast<SettingsData*>(this) = keep;
    if (! ok)
        return false;

    LegacyOptions lo = mine.legacy;
    const LegacyOptions& dev = keep.legacy;
    lo.pauseUnfocused = dev.pauseUnfocused;
    lo.keepCharacters = dev.keepCharacters;
    lo.batterySaver   = dev.batterySaver;
    lo.scanlines      = dev.scanlines;
    lo.smoothMotion   = dev.smoothMotion;
    lo.cheatsMenu     = dev.cheatsMenu;
    lo.steamSaves     = dev.steamSaves;
    lo.updateNotice   = dev.updateNotice;
    lo.perCharacter   = dev.perCharacter;
    lo.readerSize     = dev.readerSize;
    lo.heldPace       = dev.heldPace;
    lo.mapView        = dev.mapView;
    lo.menuSounds     = dev.menuSounds;
    lo.smoothSound    = dev.smoothSound;
    lo.tileMap        = dev.tileMap;
    memcpy(lo.padMap, dev.padMap, sizeof lo.padMap);
    legacy = lo;
    enhancementsOptions.smsInterface = mine.enhancementsOptions.smsInterface;
    battleDiff = mine.battleDiff;
    return true;
}

/**
 * Write the settings out into a human readable file.  This also
 * notifies observers that changes have been commited.
 */
bool Settings::write() {
    FILE *settingsFile;

    settingsFile = fopen(filename.c_str(), "wt");
    if (!settingsFile) {
        errorWarning("can't write settings file");
        return false;
    }

    fprintf(settingsFile,
            "scale=%d\n"
            "fullscreen=%d\n"
            "filter=%s\n"
            "gemLayout=%s\n"
            "lineOfSight=%s\n"
            "screenShakes=%d\n"
            "gamma=%d\n"
            "musicVol=%d\n"
            "soundVol=%d\n"
            "volumeFades=%d\n"
            "shortcutCommands=%d\n"
            "keydelay=%d\n"
            "keyinterval=%d\n"
            "filterMoveMessages=%d\n"
            "battlespeed=%d\n"
            "enhancements=%d\n"
            "gameCyclesPerSecond=%d\n"
            "debug=%d\n"
            "battleDiff=%s\n"
            "spellEffectSpeed=%d\n"
            "campTime=%d\n"
            "innTime=%d\n"
            "shrineTime=%d\n"
            "shakeInterval=%d\n"
            "titleSpeedRandom=%d\n"
            "titleSpeedOther=%d\n",
            scale,
            fullscreen,
            screenGetFilterNames()[ filter ],
            gemLayout.c_str(),
            screenGetLineOfSightStyles()[ lineOfSight ],
            screenShakes,
            gamma,
            musicVol,
            soundVol,
            volumeFades,
            shortcutCommands,
            keydelay,
            keyinterval,
            filterMoveMessages,
            battleSpeed,
            enhancements,
            gameCyclesPerSecond,
            debug,
            battleDiffStrings()[ battleDiff ],
            spellEffectSpeed,
            campTime,
            innTime,
            shrineTime,
            shakeInterval,
            titleSpeedRandom,
            titleSpeedOther);

    // Enhancements Options
    fprintf(settingsFile,
            "activePlayer=%d\n"
            "u5spellMixing=%d\n"
            "u5shrines=%d\n"
            "slimeDivides=%d\n"
            "gazerSpawnsInsects=%d\n"
            "textColorization=%d\n"
            "c64chestTraps=%d\n"
            "smartEnterKey=%d\n"
            "smsInterface=%d\n"
            "peerShowsObjects=%d\n"
            "u5combat=%d\n"
            "innAlwaysCombat=%d\n"
            "campingAlwaysCombat=%d\n"
            "mouseEnabled=%d\n"
            "logging=%s\n"
            "game=%s\n"
            "soundtrack=%s\n"
            "renderTileTransparency=%d\n"
            "transparentTilePixelShadowOpacity=%d\n"
            "transparentTileShadowSize=%d\n",
            enhancementsOptions.activePlayer,
            enhancementsOptions.u5spellMixing,
            enhancementsOptions.u5shrines,
            enhancementsOptions.slimeDivides,
            enhancementsOptions.gazerSpawnsInsects,
            enhancementsOptions.textColorization,
            enhancementsOptions.c64chestTraps,
            enhancementsOptions.smartEnterKey,
            enhancementsOptions.smsInterface,
            enhancementsOptions.peerShowsObjects,
            enhancementsOptions.u5combat,
            innAlwaysCombat,
            campingAlwaysCombat,
            mouseOptions.enabled,
            logging.c_str(),
            game,
            soundtrack,
            enhancementsOptions.u4TileTransparencyHack,
            enhancementsOptions.u4TileTransparencyHackPixelShadowOpacity,
            enhancementsOptions.u4TrileTransparencyHackShadowBreadth);

    fprintf(settingsFile,
            "bumpToAct=%d\n"
            "foldMoves=%d\n"
            "freeCancel=%d\n"
            "shopCompare=%d\n"
            "spellInfo=%d\n"
            "healShortcut=%d\n"
            "snapAttacks=%d\n"
            "pauseUnfocused=%d\n"
            "autosave=%d\n"
            "keepCharacters=%d\n"
            "readerSize=%d\n"
            "batterySaver=%d\n"
            "scanlines=%d\n"
            "partyColours=%d\n"
            "dimAsked=%d\n"
            "smoothMotion=%d\n"
            "cheatsMenu=%d\n"
            "steamSaves=%d\n"
            "journalHints=%d\n"
            "combatTips=%d\n"
            "menuCounts=%d\n"
            "lightFirst=%d\n"
            "nameSteal=%d\n"
            "capDials=%d\n"
            "blockReason=%d\n"
            "askRules=%d\n"
            "mapHere=%d\n"
            "gateNotes=%d\n"
            "shopBuyer=%d\n"
            "frameTint=%d\n"
            "quickFx=%d\n"
            "updateNotice=%d\n"
            "stepOnto=%d\n"
            "townFixes=%d\n"
            "perCharacter=%d\n"
            "mapPlaces=%d\n"
            "spoilerGuide=%d\n"
            "outOfReach=%d\n"
            "smartWho=%d\n"
            "spellShortcuts=%d\n"
            "menuSounds=%d\n"
            "smoothSound=%d\n"
            "tileMap=%d\n"
            "quickMix=%d\n"
            "shopColours=%d\n"
            "spellExtras=%d\n"
            "sceneStop=%d\n"
            "autoExtras=%d\n"
            "snapMark=%d\n"
            "mapCreatures=%d\n"
            "xpOnZtats=%d\n"

            "autoCombat=%s\n"
            "dungeonMap=%s\n"
            "mapView=%s\n"
            "moonSpeed=%s\n"
            "heldPace=%s\n"
            "rules=%s\n"
            "starvation=%s\n"
            "turnTimer=%s\n"
            "poisonKills=%d\n"
            "sharedXp=%d\n"
            "wipeChoice=%d\n"
            "wakeOnHit=%d\n"
            "armourBonus=%s\n"
            "heavyHitters=%d\n"
            "ambushWakes=%d\n"
            "idlePause=%d\n"
            "cancelMana=%d\n",
            legacy.bumpToAct,
            legacy.foldMoves,
            legacy.freeCancel,
            legacy.shopCompare,
            legacy.spellInfo,
            legacy.healShortcut,
            legacy.snapAttacks,
            legacy.pauseUnfocused,
            legacy.autosave,
            legacy.keepCharacters,
            legacy.readerSize,
            legacy.batterySaver,
            legacy.scanlines,
            legacy.partyColours,
            legacy.dimAsked,
            legacy.smoothMotion,
            legacy.cheatsMenu,
            legacy.steamSaves,
            legacy.journalHints,
            legacy.combatTips,
            legacy.menuCounts,
            legacy.lightFirst,
            legacy.nameSteal,
            legacy.capDials,
            legacy.blockReason,
            legacy.askRules,
            legacy.mapHere,
            legacy.gateNotes,
            legacy.shopBuyer,
            legacy.frameTint,
            legacy.quickFx,
            legacy.updateNotice,
            legacy.stepOnto,
            legacy.townFixes,
            legacy.perCharacter,
            legacy.mapPlaces,
            legacy.spoilerGuide,
            legacy.outOfReach,
            legacy.smartWho,
            legacy.spellShortcuts,
            legacy.menuSounds,
            legacy.smoothSound,
            legacy.tileMap,
            legacy.quickMix,
            legacy.shopColours,
            legacy.spellExtras,
            legacy.sceneStop,
            legacy.autoExtras,
            legacy.snapMark,
            legacy.mapCreatures,
            legacy.xpOnZtats,

            autoCombatStrings()[ legacy.autoCombat ],
            dungeonMapStrings()[ legacy.dungeonMap ],
            mapViewStrings()[ legacy.mapView ],
            moonSpeedStrings()[ legacy.moonSpeed ],
            heldPaceStrings()[ legacy.heldPace ],
            legacyPresetStrings()[ legacy.preset ],
            starvationStrings()[ legacy.starvation ],
            turnTimerStrings()[ legacy.turnTimer ],
            legacy.poisonKills,
            legacy.sharedXp,
            legacy.wipeChoice,
            legacy.wakeOnHit,
            armourBonusStrings()[ legacy.armourBonus ],
            legacy.heavyHitters,
            legacy.ambushWakes,
            legacy.idlePause,
            legacy.cancelMana);

    for (int i = 0; i < PadMap_Count; ++i)
        fprintf(settingsFile, "pad%s=%s\n", padButtonNames[i],
                padActionNames[ legacy.padMap[i] ]);

    fclose(settingsFile);

    gs_emitMessage(SENDER_SETTINGS, this);

    return true;
}

const char** Settings::battleDiffStrings() {
    static const char* difficulty[] = {"Normal", "Hard", "Expert", NULL};
    return difficulty;
}

const char** Settings::legacyPresetStrings() {
    static const char* names[] = {"Classic", "Modern", "Story", "Custom", NULL};
    return names;
}

const char** Settings::armourBonusStrings() {
    static const char* names[] = {"None", "+16", "+32", NULL};
    return names;
}

const char** Settings::starvationStrings() {
    static const char* names[] = {"Classic", "Mild", "None", NULL};
    return names;
}

const char** Settings::turnTimerStrings() {
    static const char* names[] = {"Fast", "Slow", "Off", NULL};
    return names;
}

const char** Settings::autoCombatStrings() {
    static const char* names[] = {"Off", "Companions", "Whole Party", NULL};
    return names;
}

const char** Settings::heldPaceStrings() {
    static const char* names[] = {"System", "Slow", "Medium", "Fast", NULL};
    return names;
}

/*
 * Return the milliseconds before a held key first repeats (*delay) and
 * between repeats (the return value), or 0 for the system's key repeat.
 */
int Settings::heldRepeat(int* delay) const {
    static const int interval[] = { 0, 250, 160, 110 };
    *delay = 300;
    return interval[ legacy.heldPace <= HeldPace_Fast ? legacy.heldPace : 0 ];
}

const char** Settings::moonSpeedStrings() {
    static const char* names[] = {"Slowest", "Slower", "Slow", "Normal",
                                  "Fast", "Faster", "Fastest", NULL};
    return names;
}

const char** Settings::dungeonMapStrings() {
    static const char* names[] = {"Off", "Mini Map", "Top Down", NULL};
    return names;
}

const char** Settings::mapViewStrings() {
    static const char* names[] = {"Standard", "Fill Space", NULL};
    return names;
}

/*
 * Set the rules of a difficulty preset.  Classic is the game as it was,
 * Modern eases the harsh parts, and Story takes away most of the danger
 * of the long journey.
 */
void Settings::applyLegacyPreset(SettingsData& data, int preset) {
    LegacyOptions& lo = data.legacy;
    lo.preset = preset;
    switch (preset) {
        case LegacyPreset_Classic:
            lo.poisonKills = true;
            lo.starvation  = Starve_Classic;
            lo.turnTimer   = TurnTimer_Fast;
            lo.sharedXp    = false;
            lo.wipeChoice  = false;
            lo.wakeOnHit   = false;
            lo.armourBonus = Armour_None;
            lo.heavyHitters = false;
            lo.ambushWakes = false;
            lo.idlePause   = false;
            lo.cancelMana  = false;
            break;
        case LegacyPreset_Modern:
            lo.poisonKills = false;
            lo.starvation  = Starve_Mild;
            lo.turnTimer   = TurnTimer_Slow;
            lo.sharedXp    = true;
            lo.wipeChoice  = true;
            lo.wakeOnHit   = true;
            lo.armourBonus = Armour_Modern;
            lo.heavyHitters = true;
            lo.ambushWakes = true;
            lo.idlePause   = true;
            lo.cancelMana  = true;
            break;
        case LegacyPreset_Story:
            lo.poisonKills = false;
            lo.starvation  = Starve_None;
            lo.turnTimer   = TurnTimer_Off;
            lo.sharedXp    = true;
            lo.wipeChoice  = true;
            lo.wakeOnHit   = true;
            lo.armourBonus = Armour_Story;
            lo.heavyHitters = true;
            lo.ambushWakes = true;
            lo.idlePause   = true;
            lo.cancelMana  = true;
            break;
    }
}
