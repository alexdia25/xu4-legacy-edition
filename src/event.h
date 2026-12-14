/*
 * event.h
 */

#ifndef EVENT_H
#define EVENT_H

#include <cstddef>
#include <list>
#include <vector>

#include "anim.h"
#include "controller.h"
#include "types.h"

#ifdef DEBUG
#include "irecord.h"
#endif

#define U4_UP           '['
#define U4_DOWN         '/'
#define U4_LEFT         ';'
#define U4_RIGHT        '\''
#define U4_BACKSPACE    8
#define U4_TAB          9
#define U4_SPACE        ' '
#define U4_ESC          27
#define U4_ENTER        13

// Key modifier masks.
#define U4_ALT          0x080
#define U4_META         0x200

// The following are 0x100 + USB HID Usage Ids.
#define U4_FKEY         0x13a
#define U4_PAUSE        0x148
#define U4_HOME         0x14a
#define U4_PAGE_UP      0x14b
#define U4_END          0x14d
#define U4_PAGE_DOWN    0x14e
#define U4_KEYPAD_ENTER 0x158

// Gamepad buttons which have no keyboard equivalent.
#define U4_PAD_START    0x1F0   // Pause, like the SMS console button.
#define U4_PAD_B        0x1F1   // Escape, except on the map or in combat.
#define U4_PAD_SELECT   0x1F2   // Open or close the xu4 (Escape) menu.
#define U4_PAD_L        0x1F3   // Left shoulder.
#define U4_PAD_R        0x1F4   // Right shoulder.
#define U4_PAD_A        0x1F9   // Enter, except on the map or in combat.
#define U4_PAD_X        0x1FA   // Enter, except on the map or in combat.
#define U4_WORLD_MAP    0x1FB   // Open the world map.

#define U4_ACTIONS      0x1F6   // Tab or a tap on the party: action menu.
#define U4_PAD_Y        0x1F7   // Y.
#define U4_SMART        0x1F8   // Smart Enter (a tap on the party on Android &
                                // web, gamepad R).

// Sent by setPointerRepeat when the pointer is held down (press & hold).
#define U4_HOLD         0x1F5
#define POINTER_HOLD_TIME 500

// Only found in test recordings (see tools/test).
#define U4_TEST_SNAPSHOT 0x1FE  // Save the next frame to XU4_TEST_DIR.

enum InputEventType {
    IE_MOUSE_MOVE,
    IE_MOUSE_PRESS,
    IE_MOUSE_RELEASE,
    IE_MOUSE_WHEEL
};

enum ControllerMouseButton {
    CMOUSE_LEFT = 1,
    CMOUSE_MIDDLE,
    CMOUSE_RIGHT
};

struct InputEvent {
    uint16_t type;      // InputEventType
    uint16_t n;         // Button id
    uint16_t state;     // Button mask
    int16_t  x, y;      // Axis value
};

//----------------------------------------------------------------------------

/**
 * A class for handling timed events.
 */
class TimedEvent {
public:
    /* Typedefs */
    typedef void (*Callback)(void *);

    /* Constructors */
    TimedEvent(Callback callback, int interval, void *data = NULL);

    /* Member functions */
    Callback getCallback() const;
    void *getData();
    void tick();

    /* Properties */
protected:
    Callback callback;
    void *data;
    int interval;
    int current;
};


/**
 * A class for managing timed events
 */
class TimedEventMgr {
public:
    typedef std::list<TimedEvent*> List;

    TimedEventMgr() : locked(0) {}
    ~TimedEventMgr();

    /** Returns true if the event list is locked (in use) */
    bool isLocked() const { return locked > 0; }

    void add(TimedEvent::Callback callback, int interval, void *data = NULL);
    List::iterator remove(List::iterator i);
    void remove(TimedEvent* event);
    void remove(TimedEvent::Callback callback, void *data = NULL);
    void tick();

private:
    bool isDeferred(const TimedEvent* event) const;

    /* Properties */
    int locked;
    List events;
    List deferredRemovals;
};

#define FS_SAMPLES  8

struct FrameSleep {
    uint32_t frameInterval;     // Milliseconds between display updates.
    uint32_t realTime;
    int ftime[FS_SAMPLES];      // Msec elapsed for past frames.
    int ftimeSum;
    uint16_t ftimeIndex;
    uint16_t fsleep;            // Msec to sleep - adjusted slowly.
};

typedef void(*updateScreenCallback)(void);

struct _MouseArea;
class TextView;

/**
 * A class for handling game events.
 */
class EventHandler {
public:
    /* Constructors */
    EventHandler(int gameCycleDuration, int frameDuration);
    ~EventHandler();

    /* Static user input functions. */
    static int       choosePlayer();
    static int       readAlphaAction(char letter, const char* prompt);
    static char      readChoice(const char* choices,
                                const char* const* labels = NULL);
    static char      readKey(const char* choices);
    static Direction readDir();
    static int       readInt(int maxlen);
    static const char* readString(int maxlen, const char *extraChars = NULL);
    static const char* readStringView(int maxlen, TextView *view,
                                      const char *extraChars = NULL);
    static void waitAnyKey();
    static void waitAnyKeyTimeout();
    static bool wait_msecs(unsigned int msecs);
    static void ignoreInput();
    static int  chooseItem(const char* const* items, int count,
                           int start = 0, int maxRows = 8,
                           void (*info)(int) = NULL,
                           void (*highlight)(int) = NULL);
    static bool smsMenus();

    // Prompts backed out of while a command is armed (see gameCancelArm).
    static int  cancelCount;
    static bool cancelArmed;

    // Time of the last key, button or pointer press (getTicks).
    static uint32_t lastInputTime;
    // Count of key, button & pointer presses (Auto Combat stops on one).
    static uint32_t pressCount;
    // Counts scene changes (combat, a new map, a moongate).  With Stop At
    // New Scene, a held key, direction or touch stops repeating at one.
    static uint32_t sceneCount;
    static bool pickShowsMana;  // choosePlayer lists each member's MP.
    static int  pickStart;      // choosePlayer's first highlighted member.
    static void sceneBreak();
    static bool repeatStopped(uint32_t sceneAtPress);
    static void noteCancel() { if (cancelArmed) ++cancelCount; }
    static int  chooseNumber(int maxValue);
    // Set by the dial-limit script function for the next chooseNumber.
    static int  dialLimit;
    static int  dialPrice;
    // Set by the dial-start script function for the next chooseNumber.
    static int  dialStart;
    static const char* readLetters(int maxlen);
    static int  chooseList(TextView* view, int x, int y, int width,
                           int rows, const char* const* items, int count);
    static int  chooseInline(TextView* view, const char* const* items,
                             int count, const int16_t* tapAreas = NULL);

    /* Pointer (mouse & touch) functions */
    static void pointerPos(const InputEvent* ev, int* x, int* y);
    static bool pointerTap(const InputEvent* ev, int* x, int* y);
    void setPointerRepeat(Controller* con, int key, int delay = 300);
    bool pointerHeld(const Controller* con) const {
        return repeatCon == con;
    }

    /* Static functions */
    static bool timerQueueEmpty();
    static int setKeyRepeat(int delay, int interval);
    static bool globalKeyHandler(int key);
    static bool defaultKeyHandler(int key);

    /* Member functions */
    void setTimerInterval(int msecs);
    uint32_t getTimerInterval() const { return timerInterval; }
    TimedEventMgr* getTimer();

    /* Event functions */
    bool run();
    void setScreenUpdate(void (*updateScreen)(void));
    void togglePause();
    bool isPaused() const { return paused; }
    void expose();

    /* Controller functions */
    void runController(Controller*);
    Controller *pushController(Controller *c);
    Controller *popController();
    Controller *getController() const;
    void setController(Controller *c);
    void setControllerDone(bool exit = true);
    bool getControllerDone();
    void quitGame();

    /* Mouse area functions */
    void pushMouseAreaSet(const _MouseArea *mouseAreas);
    void popMouseAreaSet();
    const _MouseArea* getMouseAreaSet() const;
    const _MouseArea* mouseAreaForPoint(int x, int y) const;

#ifdef DEBUG
    bool beginRecording(const char* file, uint32_t seed) {
        return irec_beginRecording(&inputRec, file, seed);
    }
    void recordKey(int key) {
        const int modMask = U4_ALT | U4_META;
        irec_recordKey(&inputRec, key & ~modMask, (key & modMask) >> 4);
    }
    int  recordedKey() {
        uint32_t keym = irec_recordedKey(&inputRec);
        int key = IREC_KEY(keym) | (IREC_MOD(keym) << 4);
        if (key && key != U4_TEST_SNAPSHOT)
            ++pressCount;
        return key;
    }
    void recordTick() { irec_recordTick(&inputRec); }
    uint32_t replay(const char* file) {
        return irec_replay(&inputRec, file);
    }
    bool replayEnded() const { return inputRec.mode == 0; }
#endif

    void advanceFlourishAnim() {
        anim_advance(&flourishAnim, float(timerInterval) * 0.001f);
    }

    Animator flourishAnim;
    Animator fxAnim;

protected:
    void handleInputEvents(Controller*, updateScreenCallback);
    bool runPause();
    void pointerRepeat();

    FrameSleep fs;
    uint32_t timerInterval;     // Milliseconds between timedEvents ticks.
    uint32_t runTime;
    int runRecursion;
    bool paused;
    bool controllerDone;
    bool ended;
#ifdef DEBUG
    InputRecorder inputRec;
#endif
    TimedEventMgr timedEvents;
    std::vector<Controller *> controllers;
    std::list<const _MouseArea*> mouseAreaSets;
    updateScreenCallback updateScreen;
    Controller* repeatCon;      // Controller sent repeatKey while held.
    int repeatKey;
    uint32_t repeatTime;
    uint32_t repeatScene;
    char readStringBuf[33];
};

#endif
