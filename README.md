XU4 Legacy Edition
==================

XU4 Legacy Edition is a fork of [XU4], the remake of Ultima IV that runs
the original DOS game data on modern systems.  All credit for XU4 itself
goes to the original XU4 team (see [AUTHORS](AUTHORS)).  Official XU4
releases are on the [XU4 download page], and its development continues
on [Codeberg].

This fork aims to make Ultima IV smoother and easier to get into,
especially for someone who has just downloaded the free release from
[GOG].  Like XU4, it needs the Ultima IV for DOS data files, which are
freeware from [GOG].  No game data is stored in this repository.

What it adds to XU4:

 - [Gamepad, mouse and touch play](#gamepad-mouse-and-touch), with
   console style menus modelled on the Sega Master System version.
 - A [game menu](#the-game-menu) on Escape, drawn like the title menus.
 - The [Books of Britannia](#books-of-britannia) in the game: the
   History, the Book of Mystic Wisdom, the Hints, the reference card, the
   runes, a How to Play guide, Tips and a Journal of the quest.
 - A [world map](#world-map) and a [dungeon map](#dungeon-map).
 - [Legacy Edition options](#legacy-edition-options): conveniences,
   difficulty presets, autosave and several characters.
 - [Graphics & music modules](#graphics--music-modules) for the Apple II,
   Commodore 64, Sega Master System and NES versions, read from your own
   disk images or ROMs, each framing the game screen in that version's own
   window borders, and the DOS release's own four-colour CGA look.  They
   can be switched anywhere in play.
 - [Builds](#installing) for Windows, macOS, Linux and Android, a web
   version that also installs on iPhones and iPads, and a Flatpak for the
   Steam Deck.

Features
--------

### Gamepad, Mouse and Touch

The whole game can be played with a gamepad, a mouse or a touch screen.
The **console style menus**, modelled on the Sega Master System version,
replace one key per command with an action menu, list the topics of a
conversation as they are discovered instead of having them typed, and
give pickers for spells, items, numbers and letters, the virtue to
meditate on at a shrine, and the topics heard in conversation to ask a
barkeep about (the right pub must still be found).  They switch on by
themselves when a gamepad is used or the screen is tapped, and can be
turned on for keyboard play in Settings > Legacy Edition Options.

![The action menu](doc/screenshots/dos-action-menu.png)
![Conversation topics](doc/screenshots/dos-talk-topics.png)

Talk topics unlock by the rules of the Master System version: a topic
opens once the right answer, topic or hint has been heard, and hints
from other people are saved with the game.  One mistake of the Master
System version is corrected: there Barren in Paws only talks of the
Rune after Nate the Snake is asked about the Stone, though it is Nate's
answer about the Rune that sends you to Barren.

| In play                | Keyboard            | Gamepad      | Mouse & touch               |
|------------------------|---------------------|--------------|-----------------------------|
| Walk                   | Arrow keys          | Stick, D-pad | Tap beside the party (hold to keep walking, drag to steer) |
| Action menu            | Tab                 | A            | Tap the party or the messages |
| Back out, cancel       | Escape              | B            | Tap outside the list        |
| Pass a turn            | Space               | X            |                             |
| Party status (Ztats)   | Z                   | Y            | Tap the party list          |
| World map              | Escape, then W      | L            | The corner icon, then Map   |
| The obvious action (board, klimb, descend...) | Enter | R | |
| Game menu              | Escape              | Select (View) | The icon in the top left corner |
| Pause                  | Pause               | Start        |                             |

In menus and lists, A or X picks and B backs out, and a tap picks an
item (a tap outside a list cancels).  Direction prompts take a tap
toward the target, and the gypsy's questions a tap on a card.  The
obvious action is XU4's Smart 'Enter' Key; with that option off, Enter
opens the action menu instead.

The gamepad buttons used in play can be changed in Settings > Input
Options > Gamepad Buttons, which also offers a Smart Enter layout
(A the obvious action, X the action menu, B pass).  The letter
commands of the original game all still work, and Enter keeps XU4's
behaviour when the console menus are on.  The first
time a gamepad is used, Automatic Actions is switched on as well, so
Open and Jimmy pick the door by themselves.  Walk Into To Act (walking
into someone talks, into a door opens it) starts off.

### The Game Menu

Escape (Select on a gamepad) opens a menu drawn like the title menus:
Return to Game, Journal, How to Play, Tips, Books of Britannia, World Map,
Save Game, Load a Save, Settings, Graphics & Music (the module list) and
Quit Game.  Load a Save goes back to the last save, or to an earlier one
from the save history.  Settings can be changed without leaving the
game, and Quit Game offers to save first.  Every option in the settings
menus has a line saying what it does over the menu.

![The game menu](doc/screenshots/game-menu.png)

### Books of Britannia

The printed material that came with the game is read inside it.  The
ULTIMA4.TXT file of the GOG release is split into the History of
Britannia, the Book of Mystic Wisdom, the Hints and the player reference
card, and each book is read a chapter at a time (Left/Right, or Enter
for the contents).  The reader also has:

 - **Runes**: the rune for each letter, the combined runes, and some
   words written in runes.
 - **How to Play**: a short guide for new players, from talking to
   people to the quest and the options.
 - **Tips**: pointers by topic (first steps, talking, virtue, shrines,
   food and gold, healing, magic, levels, travel, dungeons, and what to
   do when stuck) that point the way without giving answers away.
 - **Journal**: the path of each virtue, the quest items found, the
   places found (castles, townes and villages, with how many of their
   clues have been heard; M, or X on a gamepad, shows a place on the
   World Map), and the clues heard, grouped by topic (mantras, runes,
   stones, bell book & candle, the key, the Abyss), with the ones acted
   on already apart.  "Journal updated" is shown when a clue is noted.
   With Journal Hints, a place's page also names the people there who
   know more than has been heard from them.
 - **Map**: the whole cloth map of Britannia.
 - **Guide** (with the Spoiler Guide option, off at first): a
   walkthrough of the whole quest, written from the game's own data.
 - **Three text sizes**: - and + (or the shoulder buttons) change the
   size of the text, which rewraps to fit.

![The History, with its contents](doc/screenshots/reader-contents.png)
![The runes](doc/screenshots/reader-runes.png)

The books also turn up when they are needed: the History of Britannia
is offered when the story asks you to read it, and with Spell Info In
Lists on, ? on a spell or reagent in a list (the right shoulder button,
a right click, or holding it on a touch screen) opens its page of the
Book of Mystic Wisdom.

![Spell list with costs](doc/screenshots/spell-list.png)
![The Fireball page of the Book of Mystic Wisdom](doc/screenshots/wisdom-entry.png)

![The journal](doc/screenshots/journal.png)

### World Map

World Map in the game menu (or L on a gamepad) shows the parts of
Britannia the party has explored, drawn with the tiles of the chosen
module, so a Gem still has its use.  The party is framed in yellow, the
moongates found are marked with the moon phase that opens them, and the
names written on the cloth map are shown in runes, or in English with R
(Y on a gamepad).  The Map tab of the Books of Britannia shows a cloth map
drawn from the world terrain in the same style for every graphics module.
It marks seven moongates by moon phase and leaves out the party and hidden
locations.  The Tiles button (T, or X on a gamepad) shows it in the tiles of
the chosen module instead, and Cloth switches back; the choice is kept.  The Cheats menu has Map All Of Britannia.  Games saved before
1.2 show the whole map.  Zoom with
+/- (A, the shoulder buttons, the mouse wheel or a tap) and pan with the
arrows or by dragging.

![Books of Britannia cloth map with runic labels](doc/screenshots/dos-worldmap.png)
![Cloth map zoomed in with English labels](doc/screenshots/dos-worldmap-zoom.png)

### Dungeon Map

Dungeons remember the rooms seen.  The Dungeon Map option shows them as
a mini map beside the first person view, or replaces the view with a top
down map.

![Dungeon mini map](doc/screenshots/dungeon-minimap.png)
![Top down dungeon map](doc/screenshots/dungeon-topdown.png)

### Legacy Edition Options

Settings > Legacy Edition Options holds the conveniences of this
edition.  Each can be switched off for the game as it was.  They are on
seven pages, one option to a line: Next Page and Previous Page go from
one to the next, and Use These Settings or Cancel (Escape) on any page
goes back to Settings, keeping or dropping the changes made on all of
them.  Page 1 holds:

![Legacy Edition options](doc/screenshots/legacy-options.png)

| Option                 | What it does                                       | Starts |
|------------------------|----------------------------------------------------|--------|
| Console (SMS) Menus    | The action menu and pickers described above        | On with a gamepad or a tap |
| Walk Into To Act       | Walking into someone talks, into a foe attacks, into a locked door opens it | Off |
| Fold Repeated Moves    | "North (x5)" instead of five lines, and the same for Blocked!, Slow progress! and Pass | On |
| Cancel Spends No Turn  | Backing out of a command costs nothing             | On     |
| Shops Compare Arms     | Shops show, in the party panel, how gear compares with what each member has, and offer to equip it | On |
| Spell Info In Lists    | Spell lists show in the party panel what the spell under the cursor does, costs and is mixed from, and ? opens its Wisdom page | On |
| Heal In Action Menu    | A Heal or Cure shortcut when someone needs it      | On     |
| Auto Combat            | The party fights on its own; any key or button takes the battle back, and it stops when someone is badly hurt | Off |
| Dungeon Map            | Off, Mini Map or Top Down                          | Mini Map |

The rules and saving options are on pages 2 and 3 (see Rules
below).  Pages 4 to 7 hold these, most starting on:

**Help & Screen (page 4)**

| Option                     | What it does |
|----------------------------|--------------|
| Journal Hints              | A place's journal page names who still has clues to tell, never what |
| Combat Tips                | A tip in the log at the start of each of the first six fights, once per character |
| Ask Rules At New Game      | A new game asks which rules to play by (Story, Modern, Classic, or as set) after Male or Female |
| Spoiler Guide              | Adds the Guide, a walkthrough of the whole quest, to the Books of Britannia (off at first) |
| Update Notice              | On Windows, macOS and Linux (not the Flatpak, which updates itself), once a day the game asks GitHub for the latest release and offers its download page when a newer one is out; Not This One skips that release |
| Say What Blocks            | "Blocked by water!", "Blocked by mountains!", "Blocked by someone!" and so on in place of "Blocked!" |
| Effects Don't Stop Play    | A spell's screen flash is brief while its sound plays on, and a storm or whirlpool doesn't hold the game for its sound |
| Frame Colour By Place      | The blue border turns gold at a shrine and grey in a dungeon, darker on each level down (with the DOS border picture) |

**Action Menus & Spells (page 5)**

| Option                     | What it does |
|----------------------------|--------------|
| Counts In Action Menu      | The action menu shows the torches, gems and keys left ("Ignite x3") |
| Light In The Dark          | In a dark dungeon the action menu offers a torch, or the Light spell, first |
| Name Stealing              | A chest in a town is offered as Steal Chest, since taking it costs virtue |
| Experience On Ztats        | With Ztats under the cursor in the action menu, the party panel shows each member's XP against the next level, blue when Lord British would raise a level |
| Spell Card Extras          | Picking a caster shows each member's mana, the spells the caster can afford come first, and the spell panel shows the mixtures made |
| Quick Spells In Menus      | In a fight the action menu offers the member's last spell again (Cast Missile, Cast Heal...) and Cast Undead when undead are on the field; on a chest it offers Cast Open, in and out of fights |
| Quick Mixing               | With console menus, Mix offers By Recipe for a spell already mixed once: pick it and dial how many, and the reagents are taken for you |
| Who? Picks Likely One      | A Who? list starts on the likely member: the most hurt for Heal, the poisoned for Cure, the dead to Resurrect, the most mana to Cast, the nimblest to open a chest |

**Fights & Shops (page 6)**

| Option                     | What it does |
|----------------------------|--------------|
| Auto Combat Extras         | "Auto" shows over the party panel while Auto Combat fights, the fight menu has Auto Combat (for that battle, even with the option Off), and it hands the battle back after 30 turns with no foe hurt |
| Snap Target Mark           | With Snap Attacks, the foe X would strike is marked in red; Page Up/Page Down or the shoulder buttons pick another foe in reach |
| Out Of Reach Is Free       | An attack with no foe in reach that way is not made and spends no turn |
| Shop Dials Stop At Gold    | A shop's number dial stops at what the party can pay for (and carry, for food) and shows the cost |
| Grey Wares Too Dear        | Weapon and armour shop lists show in grey what your gold cannot buy |
| Shop Buyer First           | Weapon and armour shops ask who is buying (the Avatar alone is never asked); the list greys what they cannot use, and a purchase is offered to them to ready or wear |

**Maps & Moving (page 7)**

| Option                     | What it does |
|----------------------------|--------------|
| Map Opens Where You Are    | In a town, castle, shrine or dungeon the map shows that place first (a dungeon level shows the cells seen); W, Y or the World button switches to Britannia and Here back |
| Moongates Say Where        | Zoomed in on the world map, a moongate the party has gone through names the town it led to last |
| Heard-Of Places On Map     | The in-game world map (not the books' cloth map) names in yellow the towns, castles, villages and dungeons the party has been to, and in grey, with a box where the land is still unexplored, those someone has named in conversation |
| Creatures On Mini Map      | The dungeon mini map marks a creature in a cell the party can see |
| Step Onto To Use           | With Walk Into To Act on, stepping onto a chest offers to open it, and onto a ladder to climb or descend it (off at first) |
| Fix Town Data Mistakes     | The gate guards of Serpent's Hold say their own lines, as on the Master System, not Sentri's as in the DOS data (on at first; off is the DOS game) |

Keyboard Options also has **Stop At New Scene**: a held key, direction or
touch stops repeating at a fight, a new map or a moongate until it is
pressed again (on by default).

**Rules** (page 2) sets the difficulty: Classic is the game as
it was, while Modern and Story are gentler, and each rule can also be
set on its own (whether poison kills, starvation, shared experience, the
turn timer, and whether a fallen party is raised by Lord British or may
reload: when the whole party falls, it then offers the last save, an
earlier save or Lord British's aid).  With them are the combat rules of
the Ultima V and III ports, which go on to page 3, **More Rules &
Saving**: Hit Wakes Sleepers (a sleeper hit in a fight has
an even chance to wake), Armour Bonus (Modern adds a tier of armour, 16,
to every member's defence; Story two tiers while the party has food),
Heavy Hitters (daemons, dragons and balrons strike for at least half of
their full blow), Ambush Wakes Sleepers (once a camp's ambush is
over, nobody walks on asleep), Idle Fights Pause (a fight left alone
for a minute stops passing turns until you are back) and Cancel Keeps
Mana (backing out of the Energy Field spell's choice costs no mana).
Classic has them all off, Modern and Story on.  Page 3 also turns on
autosave with a history of saves to go back to and several characters
each with their own saves (these start off), and Settings Per Character:
with Keep Characters, each character keeps their own play options (the
Legacy Edition options, rules, console menus and battle difficulty);
display, sound, gamepad and saving settings stay the device's.
With the Steam release's game files it also has **Steam Cloud Saves**
(see [Steam Cloud saves](#steam-cloud-saves)).

Enhanced Gameplay Options adds **Snap Attacks** (on at first): in
combat, X (or Strike in the action menu) hits a foe in reach without
aiming, the one last struck if it is still there, else the nearest.
With no foe in reach it says so and spends no turn.  It also holds
Cheats In Settings, which adds a Cheats menu there and in the game menu
(off at first).  Input Options adds
**Held Key Pace**: a held key, gamepad direction or touch repeats at a
steady pace set by the game (Slow, Medium or Fast), or at the system's
key repeat rate (System).  Medium is the default.

![Rules & Saving](doc/screenshots/rules-saving.png)

The Graphics options add Scanlines, a Battery Saver, and Pause Unfocused
(the game waits while its window is in the background).  Video Options
adds **Smooth Motion**: the map slides from square to square as the
party walks, and creatures, people and party members glide from square
to square too, instead of jumping, in towns, castles and battles as on
Britannia (dungeon corridors still step; off at first).  Enhanced Interface
Options adds **Party Colours**: hit points turn yellow below half and red
below a quarter, names are green when poisoned, purple asleep, grey when
dead and blue when a level is due at Lord British (on at first), and
**Dim Topics Asked**: in the console talk menus, the topics already asked
of a person (or told without asking, like a name) are shown in grey, and
so are Lord British's and Hawkwind's, kept with the saved game (on at
first).  **Map View**
set to Fill Space shows more of the towns, castles and Britannia when
the tiles are smaller than the DOS ones: with the SMS module's 12 pixel
tiles the map area holds 15 by 15 tiles (the outer ones cut at the edge)
instead of 11 by 11 with a black border.  Combat and other small maps
keep their size, and the DOS-sized tile sets look the same either way.  The video
filter defaults to point scaling, for pixel sharp graphics.

Speed Options adds **Moon Speed**: Normal is XU4's pace, close to the
DOS game's (the moons turn in real time on the world map, a phase of
Felucca every 4 seconds, against about 3.6 in GOG's DOSBox), while Slow, Slower and Slowest give the moons and their
moongates a half, a quarter or an eighth of that speed, and Fast,
Faster and Fastest two, three (about the Master System's pace) or four
times that speed.

### Graphics & Music Modules

Graphics & Music in the game menu lists the modules in two sections:
Graphics, where one game module is chosen, and Music, where one
soundtrack (or the game's own music) is chosen, so any soundtrack can go
with any graphics.  Changing them during play swaps the pictures, font
and music in place, anywhere (in a town, a dungeon, a battle), and the
game goes on where it was.  A
module is only listed when the files it needs are found.  Besides XU4's own Ultima-IV and U4-Upgrade modules, there are:

 - **Apple-II** and **Apple-II-Music**: the title, intro, tiles, font,
   line drawn dungeons, shrine and ending pictures, and the Mockingboard
   music of the Apple II release, read from its disk images (see
   [Apple II Disk Images](#apple-ii-disk-images)).
 - **C64** and **C64-Music**: the title, intro pictures, tiles, font and
   virtue cards, and the SID music of the Commodore 64 release, read from
   its disk images.  **C64-Remastered** uses the art of the Ultima IV
   Remastered fan release (see [C64 Disk Images](#c64-disk-images)).
 - **SMS** and **SMS-Music**: the title, map tiles, font, story pictures,
   the gypsy's cards, the shrine visions and the endgame pictures, and
   the music of the Sega Master System release, read from its ROM (see
   [SMS ROM](#sms-rom)).  **SMS-FM-Music** is the game's second
   soundtrack, for the FM Sound Unit.  **SMS-Music-50Hz** and
   **SMS-FM-Music-50Hz** play them as on a 50 Hz (PAL) console.
 - **NES** and **NES-Music**: the title (the NES book, with the menu on
   its cover), map tiles with the NES shore edges, character sprites,
   font, the first-person dungeon view drawn by the NES game's own code,
   the gypsy's cards, and the music of the NES release with its tunes for
   each place and its jingles, read from its ROM (see [NES ROM](#nes-rom)).

The **CGA** module draws the game with the DOS release's own
four-colour CGA graphics (black, cyan, magenta and white): the tiles
(`SHAPES.CGA`), the font (`CHARSET.CGA`) and the title and story
pictures (the `.PIC` files), which come with every copy of the DOS game,
GOG's included.  The dungeon walls are recoloured to the same four
colours.  It is listed when `SHAPES.CGA` is found.

The game itself (maps, rules and conversations) stays the DOS one.

The SMS, NES, C64 and Apple II modules also frame the game screen in the
borders of their own version: the SMS its window frame, the NES the
chain of its title panels, and the C64 and Apple II the frame round the
map on their titles.  The same frame runs between the map and the party
list, along the top of the party list, and round the full screen pages
(the module list, the books and the world map).  Paused is shown in a
box with that frame, written in the module's font (the DOS graphics keep
the DOS frame).  The NES font also brings its own prompt arrow, blinking
cursor and male and female signs.  The SMS and NES figures have outlines
of their own, so they are drawn without the soft shadow XU4 puts round
the DOS figures.

![Apple II tiles on the overworld](doc/screenshots/apple2-overworld.png)
![Apple II tiles in Yew, with the action menu](doc/screenshots/apple2-town.png)

![C64 tiles on the overworld](doc/screenshots/c64-overworld.png)
![C64 tiles in Yew, with the action menu](doc/screenshots/c64-town.png)

The C64 module (top) and the C64-Remastered module (bottom): the title,
the moongate of the intro, the gypsy's cards and the first view of
Britannia.

![C64 and C64-Remastered modules](doc/screenshots/c64-modules.png)

![CGA tiles in Moonglow](doc/screenshots/cga-town.png)
![CGA story picture](doc/screenshots/cga-intro.png)

![SMS tiles on the overworld](doc/screenshots/sms-overworld.png)
![SMS tiles in Yew, with the action menu](doc/screenshots/sms-town.png)

The game screen framed by the SMS module, with the Paused box, the title
map and the module list:

![SMS frames](doc/screenshots/frames-sms.png)

The NES, C64 and Apple II frames:

![NES, C64 and Apple II frames](doc/screenshots/frames-nes-c64-apple2.png)

![NES title](doc/screenshots/nes-title.png)
![NES gypsy's cards](doc/screenshots/nes-gypsy.png)

Getting Started
---------------

### Installing

Every download is on the [releases page]; the latest is [1.3.3], with
the NES modules, the SMS FM and 50 Hz soundtracks, the CGA look, the
console window frames and the other features listed in its release notes.
The game data
(`ultima4.zip`, or the files of the GOG release) goes in one of the
[data folders](#data-folders).  The Steam release is found by itself
wherever Steam installed it.

 - **Windows**: unpack the zip anywhere and run `xu4.exe`.  If the GOG
   release is installed in its default folder, or the Steam release in
   any Steam library, it is found by itself.
 - **macOS** (11 or later, Apple Silicon and Intel): open the `.dmg` and
   drag XU4 Legacy to Applications.  Put the game data in
   `~/Library/Application Support/xu4` (in Finder, Go > Go to Folder;
   the folder is made on the first run).  The app is not signed by an
   Apple developer, so the first launch is refused: open System Settings
   > Privacy & Security, scroll down to Security and click Open Anyway
   beside XU4 Legacy.  Or once in Terminal:
   `xattr -dr com.apple.quarantine "/Applications/XU4 Legacy.app"`.
 - **Steam Deck and Linux with Flatpak**: install from the
   [Flatpak repository], which keeps the game up to date like any other
   Flatpak (see [Steam Deck](#steam-deck) below).  From a terminal:

       flatpak install --user https://alexdia25.github.io/xu4-legacy-edition/flatpak/xu4-legacy.flatpakref

   The `.flatpak` file on the releases page is the same build for an
   offline install (`flatpak install --user <file>`), which never
   updates by itself.  Put the game data in `~/.local/share/xu4`.
 - **Other Linux**: the `.deb` package, or the `-linux.tar.gz` archive
   with its `setup` installer.
 - **Android** (phones, tablets and handhelds such as the Retroid Pocket
   or AYN Odin; Android 7 or later): download the `.apk` on the device
   and open it (Android asks once to allow installs from the browser or
   file manager), or let [Obtainium] install it and keep it updated from
   the releases.  On the first run the game asks for the game files: the
   folder the GOG installer made on a PC (copied to the device), its
   files, a zip of it, or `ultima4.zip`.  The Files button of Graphics &
   Music lists the game files, adds more (u4upgrad.zip, Apple II or C64
   disk images, the SMS and NES ROMs, the documents; loose or zipped) and removes
   them, and its Saves button exports the settings and saved games as a
   zip, or imports such a zip (from this or the web version).  Files can
   also be copied over USB to
   `Android/data/io.github.alexdia25.xu4_legacy_edition/files`.  The game
   is played with touch or a gamepad; Back opens the game menu.  Once a
   day it asks GitHub for the latest release, and offers its download
   page when a newer one is out (Not This One skips that release); this
   is the only use of the internet permission.
 - **Web browser, iPhone and iPad**: [play in the browser], on a
   computer, phone or tablet.  It asks for the game files the first time
   and keeps them, with the settings and saved games, in the browser.
   GOG sells Ultima IV as a Windows installer, which a browser cannot
   run: install it on a PC and choose the folder it made (`C:\GOG
   Games\Ultima 4 - Quest of the Avatar`), or all the files in it, or a
   zip of that folder (the way to get them onto an iPhone or iPad, via
   iCloud Drive or Files).  `ultima4.zip` works too.  The Files button
   (and Game Files on the start screen) adds more at any time:
   `u4upgrad.zip`, Apple II or C64 disk images and the SMS and NES ROMs, loose or
   zipped, read after a restart.  It also exports the saves as a zip and
   imports them again (from this or the Android version); if the game
   stops, a box offers Copy Details for a bug report and Export Saves, and
   a bar says when a new version is out.  On an iPhone or iPad open
   it in Safari and choose Share > Add to Home Screen: it then runs full
   screen, works offline and keeps its saves (Safari clears the storage of
   a site not visited for seven days, but not of a Home Screen app).
   Chrome and Android offer to install it as an app as well.

### Steam Deck

 1. Switch to Desktop Mode (Steam button > Power > Switch to Desktop).
 2. Open the [Flatpak repository] page in a browser and click Install;
    open the downloaded file and Discover installs XU4 Legacy Edition.
    (If Discover asks for a password and the Deck has none, set one in
    Konsole with `passwd`.)
 3. Copy `ultima4.zip` (and any disk images or ROM for the other
    modules) to `~/.local/share/xu4`, in the Dolphin file manager
    (Home, then show hidden files with Ctrl+H).
 4. In Steam, still in Desktop Mode, choose Add a Game > Add a Non-Steam
    Game, tick XU4 Legacy Edition and click Add Selected Programs.
 5. Return to Game Mode.  The game is in the library under Non-Steam.
    The Deck's controls work as a gamepad, which turns on the console
    menus; Quit Game is in the game menu (the View button).

### Data Folders

XU4 Legacy Edition looks for the game data, modules, disk images and ROMs
in the same places as XU4 (listed under Running in the original readme
below), and on Windows also in `C:\GOG Games\Ultima 4 - Quest of the Avatar`,
where the GOG release installs by default.

The DOS game can also be in a zip file of any name, even in a folder
inside it (the books' documents and a copy with the VGA upgrade installed
are used from it too).  Apple II and C64 disk images, the Master System
ROM and `u4upgrad.zip` can likewise be in any zip put with the game
files: they are taken out once into the `imported` folder of the data
folder.

The [Steam release](https://store.steampowered.com/app/3067510/) is found
in every Steam library (`steamapps/common/Ultima IV`), on Windows and on
Linux or a Steam Deck where Steam installed it through Proton.

### Steam Cloud Saves

With the Steam release's game files in use, Settings > Legacy Edition
Options, page 3 (More Rules & Saving), has **Steam Cloud Saves** (off at first).  The
Steam release runs the DOS game, which keeps its save (`PARTY.SAV`,
`MONSTERS.SAV`, and `DNGMAP.SAV` & `OUTMONST.SAV` in a dungeon) in its
install folder, and Steam Cloud carries that save between computers.
XU4 saves in the same format, so with the option on every save made
outdoors or in a dungeon is also written there.  At Journey Onward, a
newer save found there (made on another computer, or in the DOS game) is
offered; taking it keeps the save it replaces in the `before-steam`
folder of the saved games.  The journal, talk words and maps of explored
places stay on each computer.  The DOS game and XU4 share this one save,
so the DOS game can carry on a journey begun in XU4 and the other way
round.

Steam only syncs when it starts the game itself, so let Steam start
XU4 in place of DOSBox: in the game's Properties > General > Launch
Options, put the path of XU4 followed by `--steam %command%`, e.g.

    "C:\Games\xu4-legacy\xu4.exe" --steam %command%

(on Linux or a Steam Deck, the path of `xu4`, or
`flatpak run io.github.alexdia25.xu4_legacy_edition --steam %command%`).
XU4 ignores the DOSBox command after `--steam`.  Started this way, Steam
fetches the cloud save before XU4 opens and uploads it after XU4 quits.

On macOS the folder is `~/Library/Application Support/xu4`, which also
holds the settings and saved games.

The Flatpak can only see `~/.local/share/xu4` (for the game data, extra
modules, disk images and the SMS and NES ROMs) and `~/.config/xu4` (settings and
saved games), so put the files there.  It can also read Steam's
libraries (in `~/.local/share/Steam`, the Steam Flatpak's folder and SD
cards under `/run/media`) to find the Steam release.

### Apple II Disk Images

The Apple-II module reads its graphics straight from the disk images of
Ultima IV for the Apple II, and the Apple-II-Music soundtrack reads the
Mockingboard tunes from them.  They are only listed in Graphics & Music
when all four disks are found.  The DOS game files are still needed for
everything else.

The release came on two floppy disks, used on both sides, so there are four
disk images:

| Disk side | Contents                          |
|-----------|-----------------------------------|
| Program    | Title screen, intro pictures, tiles & font |
| Britannia  | World map, combat maps & shrines           |
| Towne      | Towns, castles & conversations             |
| Underworld | Dungeons, the Abyss & the ending           |

Each image must be a 140 KB (143,360 byte) file in DOS 3.3 sector order,
which usually has a `.dsk` or `.do` extension.  Images in other formats
(`.po`, `.nib`, `.woz`, `.2mg`) are not read; tools such as CiderPress can
convert them.  Cracked copies such as the 4am crack work.

The file names don't matter, since xu4 tells the disks apart by the files on
them.  Put the four images in any of the [data folders](#data-folders), or in an
`apple2` folder inside one of them.  For example:

 - Windows: `%LOCALAPPDATA%\xu4\apple2\`
 - Linux: `~/.local/share/xu4/apple2/`

Other files that come with the images (text notes, scans, `.woz` copies)
aren't needed.

### C64 Disk Images

The C64 module reads the title screen, intro pictures, tiles, font and
virtue cards straight from the disk images of Ultima IV for the Commodore
64, and the C64-Music soundtrack plays its SID music by running the game's
own music player.  Both need only the Program disk; the dungeons, shrines
and ending still use the DOS pictures.

The C64 release also came on two floppy disks used on both sides (Program,
Britannia, Towne & Underworld), so a full set is four `.d64` images, though
some sets name them "Disk 1" and "Disk 2".  The images are told apart by
their contents, so the file names don't matter, and cracked copies work.
The images must be plain 35 track `.d64` files.

The C64-Remastered module uses the graphics of
[Ultima IV Remastered](https://github.com/MagerValp/u4remastered) 2.2.1 by
Per Olofsson & Vanja Utne: the more colorful tiles and the new intro
pictures and cards.  It reads them from `u4remastered.d81`, `u4remastered.d71`,
`u4remastered-a.d64` or the EasyFlash cartridge `u4remastered.crt` (any one
of them is enough; `u4remastered-b.d64` is not needed).

Put the images in any of the [data folders](#data-folders), or in a `c64` folder
inside one of them, such as `%LOCALAPPDATA%\xu4\c64\` on Windows.  The
modules are only listed in Graphics & Music when their disk images are
found.

### SMS ROM

The SMS module reads the title screen, map tiles, font, story pictures,
the gypsy's abacus & virtue cards, the shrine visions and the pictures of
the end (the Codex, infinity and the stone circle) of Ultima IV: Quest of
the Avatar for the Sega Master System straight from its ROM, and the
SMS-Music soundtrack plays its music by running the game's own sound driver
on a model of the console's Z80 & PSG sound chip.  The game also has an FM
version of every tune for the FM Sound Unit (the YM2413 chip of the Japanese
Master System and the Mark III's add-on); the SMS-FM-Music soundtrack plays
those by telling the driver the unit is fitted, on Mitsutaka Okazaki's
[emu2413](https://github.com/digital-sound-antiques/emu2413) model of the
chip (MIT licence).  The 50 Hz soundtracks run the driver as a PAL console
does: it switches to its PAL tempo table, and the chips run on the slightly
slower PAL clock, so the tunes sound a little lower.  The dungeons still use
the DOS pictures, and the game itself (maps, dungeons, talk) stays the DOS
one.

The ROM must be the Europe/USA release (512 KB, SHA-1
`a90e21e5961bcf2e10b715a009c04e7c2017a3b1`) with the `.sms` extension; its
file name doesn't matter.  Put it in any of the [data folders](#data-folders), or in
an `sms` folder inside one of them, such as `%LOCALAPPDATA%\xu4\sms\` on
Windows.  The modules are only listed in Graphics & Music when the
ROM is found.  Nothing from the ROM is stored in the modules.

### NES ROM

The NES module reads the map tiles, the character and creature sprites,
the font and the title's chain frame of Ultima: Quest of the Avatar for the NES straight from its
ROM, and the NES-Music soundtrack plays its music by running the game's
own sound driver on a model of the console's 6502 & sound unit, with
the NES title tune at the title and its story tune for the story and the
gypsy.  It also plays the NES tunes where the NES game does: the village
tune in Paws, Vesper and Cove, the Abyss tune in the Abyss, the sailing
and balloon tunes aboard, the dungeon battle tune for fights in
dungeons, the altar room tune, the Codex hall tune in the Codex chamber,
the ending tune at the end and a tune when the party dies, and its
jingles when someone goes up a level, joins the party, wakes at an
inn, rings the bell, blows the horn or is healed by a healer.  Other music
modules can add these tunes too (see `src/sound.h`).  The NES
game draws Lord British's castle as two tiles, so the square west of its
gate shows grass.  A few DOS tiles have no NES picture; they are drawn
from NES pieces in their own colours (the ship's mast and wheel, the
bull, the corpse, the city, the ruins, the runes and the twister).  The first-person dungeon view is
drawn by running the NES game's own drawing code on the dungeon in
front of you, with its walls, doors, ladders, chests, orbs, fountains and
altars; monsters there are the NES sprites.  On the world map, grass,
brush, hills and water take the NES shore edges where land meets water.  The title is the NES title
screen's blue book with its logo panel; the menu is written on the
cover, and the map and the other intro
screens get a chain framed panel like the logo's, and the gypsy deals the NES cards on its green
table with the NES abacus and beads.  The NES game has no story pictures,
so those stay the DOS ones, and the game itself stays the DOS one.

The ROM must be the USA release (256 KB of program data, SHA-1
`f603c7f274cb6db9be0508a9aa150521ff27d14c` for the `.nes` file with its
16 byte header) with the `.nes` extension; its file name doesn't matter.
Put it in any of the [data folders](#data-folders), or in a `nes` folder
inside one of them.  The modules are only listed in Graphics & Music when
the ROM is found.  Nothing from the ROM is stored in the modules.

About This Fork
---------------

### Why SDL3 Only

XU4 could be built with several platform layers (GLV, GLFW, Allegro, SDL
1) and used separate libraries for PNG images (libpng) and sound (Faun,
with Ogg Vorbis and PulseAudio).  This fork now uses SDL3 for all of it:
windows, input and gamepads, OpenGL setup, PNG loading and audio.  The
remaining libraries are zlib for reading zip files and Boron, the
scripting language of the game modules.

Why we did this:

 - **Fewer dependencies.**  One library replaces six, so building on a
   new system needs only SDL3, Boron and zlib, and a Windows release ships
   one DLL.
 - **One code path.**  Every feature (gamepads, touch, the console menus)
   only has to be written and tested once, instead of per backend or
   being missing on some.
 - **Checked to behave the same.**  The change was compared against the
   previous version with the replay tests in [tools/test](tools/test):
   scripted play from the title through a town, combat and a dungeon gave
   identical screenshots and save games.

Future benefits:

 - **More platforms.**  SDL3 runs on Windows, macOS, Linux, Android, iOS
   and the Steam Deck, so ports need little more than a build script.
 - **Touch and controllers.**  SDL3's touch, gamepad and on-screen
   keyboard support build on the mouse-only and console menu work.
 - **Easier upkeep.**  Fewer libraries to update, and audio, video and
   input now share one well maintained, widely used project.
 - **Safe big changes.**  The replay tests run on every pull request, so
   later rewrites can be checked against the previous version in the same
   way.

### Thanks

A big thank you to [/u/randyrobbinsmusic](https://www.reddit.com/user/randyrobbinsmusic/)
from the [/r/ultima](https://www.reddit.com/r/ultima/) community, whose
knowledge of the game, and of the Sega Master System version in
particular, made testing move so much quicker.

Thank you to [u/Cassoule](https://www.reddit.com/user/Cassoule/) for helping test on Android.

The original XU4 readme follows.

[XU4]: https://xu4.sourceforge.net/
[XU4 download page]: https://xu4.sourceforge.net/download.html
[Codeberg]: https://codeberg.org/xU4/xu4
[GOG]: https://www.gog.com/en/game/ultima_iv_quest_of_the_avatar
[releases page]: https://github.com/alexdia25/xu4-legacy-edition/releases/latest
[1.3.3]: https://github.com/alexdia25/xu4-legacy-edition/releases/tag/legacy-1.3.3
[Flatpak repository]: https://alexdia25.github.io/xu4-legacy-edition/
[Obtainium]: https://github.com/ImranR98/Obtainium
[play in the browser]: https://alexdia25.github.io/xu4-legacy-edition/play/


XU4
===

> Prepare yourself for a grand adventure: Ultima IV, sixteen times
> larger than Ultima III, is a milestone in computer gaming.  Lord
> British has produced a game to challenge, not only your physical
> and mental skills, but the true fabric of your character.  The evil
> triad of Mondain, Minax, and the hellspawn Exodus, have been
> vanquished and peace reigns throughout the land of Britannia.  Evil
> yet abounds, but in isolated pockets and in the hearts of men.  A
> new age awaits the coming of one who can conquer evil on all
> frontiers through the mastery of both magic and the use of force.
> Daemons, dragons and long-dead wizards still plague the countryside
> and must be destroyed.  The seeker on the path of the avatar will
> faces hostile groups composed of mixed enemy types and will survive
> such encounters only by strategic use of weapons and terrain.
> Earthly victories over seemingly impossible odds lead to the final
> conflict, where the ultimate challenge -- the self -- awaits...
>
>   -- Back cover of Ultima IV box

XU4 is a remake of the computer game Ultima IV.  The goal is to make
it easy and convenient to play this classic on modern operating
systems.  XU4 is primarily inspired by the much more ambitious project
Exult.  Linux is the primary development platform but it gets built
for Windows regularly.  It should be easy to port to any system with
[SDL] 3 support.

XU4 isn't a new game based on the Ultima IV story -- it is a faithful
recreation of the old game, right up to the crappy graphics.  If you
are looking for a game with modern gameplay and graphics, this is not
it -- yet.  New features that improve the gameplay and keep with the
spirit of the original game will be added.

XU4 also tries to maintain strict compatibility with the original for
its savegame files.  You can use a game saved in XU4 with the original
and vice versa, at least in theory.


Status
------

The game is fully playable and can use the original DOS EGA and
upgraded VGA graphics.

Some optional features have been added such as reagent mixing similar to
Ultima 5, speech for non-player characters, and unique spell sounds.

Some thoughts for possible improvements:
 - Ultima 5 style aiming in combat (i.e. allow angle shots)
 - More sound effects
 - Support for higher-resolution tile sets
 - Allow the map view to display more of the world
 - Menu-based interface, like Sega version
 - Use GPU for all rendering.
 - Formal modding system to extend the world or create entirely new adventures.


Compiling
---------

To build the binary on Linux use these commands:

    ./configure
    make

If the required libraries & headers are present, make will create the
executable `src/xu4`.

For more detailed build instructions see [doc/build.md](doc/build.md).


Running
-------

The actual data files from Ultima 4 are loaded at runtime, which means
that a copy of Ultima 4 for DOS must be present.  Fortunately, Ultima IV is
available as closed-source freeware from [www.gog.com].

Some graphics and sounds are stored in module files which have a `.mod`
extension.  Soundtrack modules that only contain music streams are also
available.  One game module and one soundtrack module can be selected using
the Game Module Browser, which is opened with the Escape key.  Modules can be
found on the [XU4 Download] page.

If you have the optional u4upgrad.zip XU4 can read the data files straight
out of the zipfile.  To use it select the U4-Upgrade module.

XU4 searches for data, modules and zipfiles in the following places:
 - The current directory when xu4 is run
 - On Linux: `$HOME/.local/share/xu4`, `/usr/share/xu4` & `/usr/local/share/xu4`
 - On Windows: `%LOCALAPPDATA%\xu4`
 - On macOS: `$HOME/Library/Application Support/xu4` and the app's
   Resources folder

The DOS game zipfiles (ultima4.zip & u4upgrad.zip) don't need to be unpacked,
but if they are the contents may be in a subdirectory named `ultima4` or `u4`.

### Settings & Options

At the title screen, a configuration menu can be accessed by pressing
'c'.  Here, the screen scale, filter, volume and other settings can be
modified.  These settings are stored in `$HOME/.config/xu4/xu4rc` on Linux,
`$HOME/Library/Application Support/xu4/xu4rc` on macOS and
`%APPDATA%\xu4\xu4.cfg` on Windows.

The saved game files are stored in the settings directory.  On Windows
and Linux, a folder named `portable` beside the program is used in its
place, so the saves and settings go wherever the program is carried.
Only one copy of the game runs at a time on the same settings directory.
Alt+Enter or F11 switches between full screen and a window, and Sound
Options has **Menu Sounds** (the in-game pick lists tick and click) and
**Smoother Sound** (the music dips under a long effect, and an effect is
not restarted over itself).

XU4 also accepts the following command line options:

        --filter <string>   Specify display filtering mode.
                            (point, HQX, xBR-lv2, xBRZ, point-43, xBRZ-43)
    -f, --fullscreen        Run in fullscreen mode.
    -h, --help              Print this message and quit.
    -i, --skip-intro        Skip the intro. and load the last saved game.
    -m, --module <file>     Specify game module (default is Ultima-IV).
    -p, --profile <string>  Use another set of settings and save files.
    -q, --quiet             Disable audio.
    -s, --scale <int>       Specify display scaling factor (1-5).
    -v, --verbose           Enable verbose console output.

### Profiles

Profiles are stored in the `profiles` sub-directory.
Use quotation marks around profile names that include spaces.
The active profile name is shown on the introduction map view off the main menu.


Ultima 4 Documentation
----------------------

Included with Ultima 4 for DOS, as downloaded from one of the above
sites, are electronic copies of the printed documentation from the
original Ultima IV box.  HISTORY.TXT contains the "The History of
Britannia", a general introduction to the world of Ultima IV.
WISDOM.TXT contains "The Book of Mystic Wisdom", which explains the
system of magic and provides descriptions of the spells and reagents.

PDF versions of these books are included in the official download in
the EXTRA folder of the zip file.
As an added bonus this folder also includes a pdf of the offical 
Ultima IV cluebook.

An image of the cloth map from the original Ultima IV box is also
included in the EXTRA folder.


Debug Mode (cheats)
-------------------

XU4 has a very useful debug mode (you can also think of it as a cheat mode).
To enable it:
- press 'c' in the main menu
- make sure that
  1) Game Enhancements = On
  2) Enhanced Gameplay Options -> Debug Mode (Cheats) = On

Cheat list:
* ctrl-c (cheat menu; press one of the following keys to use a cheat)

        1-8   gate (teleports you to a moongate location)
        F1-F8 virtue +10
        a     advance moons (advances the left moon [Trammel] to its next phase)
        c     collision (lets you walk across water, through mountains, etc.)
        e     equipment (gives the party Armour and Weapons)
        f     full stats (gives all party members 50 str, dex & intel and level 8)
        g     goto (enter a location and you will be teleported there)
        h     help (displays list of available cheats)
        i     items (gives the party Items and Equipment)
        j     joined by companions (if eligible)
        k     show karma (shows your virtues)
        l     location (displays current map and coordinates)
        m     mixtures (gives the party 99 mixtures of all spells)
        n     new word (type a keyword, e.g. from a guide; the talk menu then offers it)
        o     opacity (lets you see through opaque tiles)
        p     peer (switches between normal and gem view)
        r     reagents (gives the party 99 of all reagents)
        s     summon (enter a monster name, and it will appear somewhere nearby)
        t     transports (press b/h/s + arrow key to create a balloon/horse/ship)
        v     full virtues (makes you a full avatar)
        w     change wind (changes or locks the wind direction)
        x     exit map (teleports the party to where it entered the current map)
        y     y-up (like the Y-up spell, but free)
        z     z-down (like the Z-down spell, but free)

* ctrl-d (destroy monster/object; doesn't work on energy fields)
* ctrl-e (end combat)
* ctrl-h (teleport to Lord British's throne room)
* ctrl-v (switch between 3-d and 2-d view; dungeons only)
* F1-F8 (teleport to a dungeon entrance; surface only)
* F9-F11 (teleport to the altar room of truth/love/courage; surface only)
* F12 (display torch duration)

Note:
Except for the ctrl-e command, none of the cheats work during combat.


Misc.
-----

See http://xu4.sourceforge.net/links.html for some other interesting
Ultima IV related links.

Please send an email to wickedsmoke@users.sourceforge.net if you are
interested in helping.


[SDL]: https://www.libsdl.org/
[www.gog.com]: https://www.gog.com/en/game/ultima_iv_quest_of_the_avatar
[XU4 Download]: https://xu4.sourceforge.net/download.html#release
