// Pure unit tests for dungeon line-of-sight rules (src/dungeonsight.h).
// Keeps first-person sight, doors, room doorways, secret doors, magic fields,
// side passages, and draw range free of x-ray leaks.
#include "dungeonsight.h"
#include <array>
#include <cassert>

using namespace dungeonsight;

static uint8_t charToken(char ch) {
    switch (ch) {
    case '.': return Corridor;
    case 'U': return LadderUp;
    case 'D': return LadderDown;
    case 'B': return LadderBoth;
    case '$': return Chest;
    case 'o': return MagicOrb;
    case 'T': return Trap;
    case 'F': return Fountain;
    case '~': return Field;
    case 'A': return Altar;
    case '+': return Door;
    case 'R': return Room;
    case 'S': return SecretDoor;
    case '#': return Wall;
    default:  assert(false && "unknown map token"); return Wall;
    }
}

using Grid = std::array<const char*, 8>;

static SightResult sightOn(const Grid& g, int x, int y, Direction dir, bool lit = true) {
    return computeSight(x, y, dir, lit, [&](int cx, int cy) {
        return charToken(g[cy & 7][cx & 7]);
    });
}

int main() {
    // Despise Level 1: room doorway at (3,1) must stop sight; corner wall at (2,4)
    // must not leak the fountain at (1,4) or side corridor at (3,4).
    const Grid despiseL1 = {
        "##.#####",
        "#U.R..+.",
        "##.####.",
        "#....R#.",
        "#F#.###+",
        "###F#D..",
        "#.######",
        "..+..T#."
    };

    // Darkness sees nothing.
    auto dark = sightOn(despiseL1, 1, 1, DIR_EAST, false);
    for (int y = 0; y < 8; ++y)
        assert(dark.seenMap[y] == 0 && dark.seenNow[y] == 0);

    // Entrance (1,1) facing East sees corridor to (3,1) R, and stops at R.
    auto s = sightOn(despiseL1, 1, 1, DIR_EAST);
    assert(s.hasMap(1, 1) && s.hasNow(1, 1));
    assert(s.hasMap(1, 0) && s.hasMap(1, 2)); // walls beside (1,1)
    assert(s.hasMap(2, 1) && s.hasNow(2, 1));
    // Open side passages at (2,0) and (2,2) stay unmapped until looked into.
    assert(!s.hasMap(2, 0) && !s.hasMap(2, 2));
    assert(!s.hasNow(2, 0) && !s.hasNow(2, 2));
    // Room doorway at (3,1) is seen, but neither its side neighbors nor beyond it.
    assert(s.hasMap(3, 1) && s.hasNow(3, 1));
    assert(!s.hasMap(3, 0) && !s.hasMap(3, 2));
    assert(!s.hasMap(4, 1) && !s.hasMap(5, 1) && !s.hasMap(6, 1));

    // Stepping to (2,1) facing East still stops at R (3,1), never revealing (4,1)..(6,1).
    s = sightOn(despiseL1, 2, 1, DIR_EAST);
    assert(s.hasMap(3, 1) && !s.hasMap(3, 0) && !s.hasMap(3, 2));
    assert(!s.hasMap(4, 1) && !s.hasMap(5, 1) && !s.hasMap(6, 1));

    // Looking South from (2,1) hits wall (2,4) at distance 3; must not leak fountain (1,4)
    // or open side branches (1,3)/(3,3)/(3,4).
    s = sightOn(despiseL1, 2, 1, DIR_SOUTH);
    assert(s.hasMap(2, 1) && s.hasMap(2, 2) && s.hasMap(2, 3) && s.hasMap(2, 4));
    assert(!s.hasMap(1, 4) && !s.hasMap(3, 4));
    assert(!s.hasMap(1, 3) && !s.hasMap(3, 3));
    assert(s.hasMap(1, 2) && s.hasMap(3, 2)); // corridor walls lining (2,2)

    // Looking West from (2,3) sees corridor (1,3) and wall (0,3), without leaking
    // the alcove fountain (1,4) on the left until facing South from (1,3).
    s = sightOn(despiseL1, 2, 3, DIR_WEST);
    assert(s.hasMap(1, 3) && s.hasMap(0, 3));
    assert(s.hasMap(1, 2)); // wall on right
    assert(!s.hasMap(1, 4) && !s.hasNow(1, 4)); // fountain in side alcove stays hidden
    assert(!s.hasMap(0, 2) && !s.hasMap(0, 4)); // cells beside blocking wall stay hidden

    // Facing South from (1,3) directly sees the fountain at (1,4).
    s = sightOn(despiseL1, 1, 3, DIR_SOUTH);
    assert(s.hasMap(1, 4) && s.hasNow(1, 4));
    assert(s.hasMap(0, 4) && s.hasMap(2, 4)); // walls flanking the fountain
    assert(s.hasMap(1, 5) && !s.hasMap(0, 5) && !s.hasMap(2, 5)); // wall stops sight

    // Deceit Level 1: door at (4,1) hides (4,0)/(4,2) and everything beyond;
    // standing IN the door (4,1) looks straight ahead without seeing (4,0)/(4,2).
    const Grid deceitL1 = {
        "###.###.",
        "#U..+.#.",
        "#.###.#.",
        "..#R..#.",
        "#+#.####",
        "#...#D.F",
        "#####.#.",
        "....#F.."
    };
    s = sightOn(deceitL1, 1, 1, DIR_EAST);
    assert(s.hasMap(4, 1) && s.hasNow(4, 1));
    assert(!s.hasMap(4, 0) && !s.hasMap(4, 2));
    assert(!s.hasMap(5, 1));

    // Standing inside regular door (4,1) facing East sees forward to (5,1) and wall (6,1),
    // but NOT the wall jambs (4,0)/(4,2) or cells beside (6,1).
    s = sightOn(deceitL1, 4, 1, DIR_EAST);
    assert(s.hasMap(4, 1) && s.hasNow(4, 1));
    assert(!s.hasMap(4, 0) && !s.hasMap(4, 2));
    assert(s.hasMap(5, 1) && s.hasNow(5, 1));
    assert(s.hasMap(5, 0) && !s.hasMap(5, 2)); // wall north of (5,1), open passage south
    assert(s.hasMap(6, 1) && !s.hasMap(6, 0) && !s.hasMap(6, 2));
    assert(!s.hasMap(7, 1));

    // Standing inside a secret door (invisible wall) sees ONLY itself — never through
    // the wall or into adjacent walls (Despise L3 secret door at (6,7) before ladder D).
    const Grid despiseL3 = {
        "#.###.##",
        "..#U#..#",
        ".##.##.$",
        "##D~D###",
        ".##.##.$",
        "..#D#..#",
        "#.###.##",
        "..$#$.SD"
    };
    s = sightOn(despiseL3, 5, 7, DIR_EAST);
    assert(s.hasMap(6, 7) && !s.hasMap(6, 6) && !s.hasMap(6, 0));
    assert(!s.hasMap(7, 7)); // ladder behind secret door stays hidden

    s = sightOn(despiseL3, 6, 7, DIR_EAST);
    assert(s.hasMap(6, 7) && s.hasNow(6, 7));
    assert(!s.hasMap(7, 7) && !s.hasMap(0, 7)); // cannot see through secret door from inside
    assert(!s.hasMap(6, 6) && !s.hasMap(6, 0));

    // Once past the secret door at (7,7), the ladder and wrapped corridor ahead are visible.
    s = sightOn(despiseL3, 7, 7, DIR_EAST);
    assert(s.hasMap(7, 7) && s.hasMap(0, 7) && s.hasMap(1, 7) && s.hasMap(2, 7));
    assert(!s.hasMap(3, 7)); // distance 4 wall is beyond 3-D wall draw range

    // Hythloth Level 1: magic fields stop sight both from ahead and when standing inside.
    const Grid hythlothL1 = {
        "###.###.",
        "#U#~~~S.",
        "#.#####.",
        "...o#~#.",
        "#####.##",
        "#A#~.D.~",
        "#.###.##",
        "#...#~#D"
    };
    s = sightOn(hythlothL1, 3, 1, DIR_EAST);
    assert(s.hasMap(3, 1) && s.hasNow(3, 1));
    assert(!s.hasMap(4, 1) && !s.hasMap(5, 1) && !s.hasMap(6, 1));
    assert(!s.hasMap(3, 0) && !s.hasMap(3, 2));

    // Open corridor facing a field at distance 1 stops at the field.
    s = sightOn(hythlothL1, 4, 5, DIR_WEST);
    assert(s.hasMap(4, 5) && s.hasMap(3, 5));
    assert(!s.hasMap(2, 5) && !s.hasMap(1, 5));
    assert(!s.hasMap(3, 4) && !s.hasMap(3, 6));

    // Side-wall doorway IS seen along an open corridor, while creatures only use seenNow (center).
    const Grid sideDoors = {
        "########",
        "#......#",
        "#+R#.#+#",
        "########",
        "########",
        "########",
        "########",
        "########"
    };
    s = sightOn(sideDoors, 1, 1, DIR_EAST);
    // Corridor (1,1)->(4,1) is open (distance 0..3); (5,1) is distance 4 and not marked.
    assert(s.hasMap(1, 1) && s.hasMap(2, 1) && s.hasMap(3, 1) && s.hasMap(4, 1));
    assert(!s.hasMap(5, 1));
    // Side walls/doors at fwd 0..3 ARE mapped, but never in seenNow (no creature radar).
    assert(s.hasMap(1, 2) && s.hasMap(2, 2) && s.hasMap(3, 2));
    assert(!s.hasNow(1, 2) && !s.hasNow(2, 2) && !s.hasNow(3, 2));
    // Open side passage at (4,2) is NOT mapped from the corridor.
    assert(!s.hasMap(4, 2) && !s.hasNow(4, 2));

    return 0;
}
