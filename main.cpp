// AFTER HOURS — PS4 Prototype 0.2
// PHASE 1: CONTROL REBUILD
// - Full SDL_GameController API (standard mapping, fixes auto-rotation
//   caused by raw joystick axis indices on OpenOrbis SDL2).
// - Left stick: move. Right stick: look (yaw + pitch). Proper dead zones.
// - Cross interact/confirm (hold = fuel), Circle back/crouch, Square use tool,
//   Triangle task notebook, L1/R1 cycle tool, D-Pad direct tool select,
//   Options pause, R2 fuel hold, L2 flashlight.
// - On-title axis debug overlay for on-console verification.

#include <SDL.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

static const int IW = 384;
static const int IH = 216;
static const int MW = 28;
static const int MH = 18;
static const float PI = 3.14159265f;
static const float FOV = 1.05f;

static const char MAP[MW * MH + 1] =
"############################"
"#~~~~~~~~~~~~~~~~~~~~~~~~~~#"
"#~~PP~~~~~~~PP~~~~~~~PP~~~~#"
"#~~PP~~~~~~~PP~~~~~~~PP~~~~#"
"#~~~~~~~~~~~~~~~~~~~~~~~~~~#"
"#~~~~~~~~~~~~~~~~~~~~~~~~~~#"
"#~~~~~~~~~~~~~~~~~~~~~~~~~~#"
"##############D#############"
"##......#..........#......##"
"##.V....#..........#.SSSS.##"
"##......D...CCC....D.SSSS.##"
"##......#...CCC....#......##"
"##......#....r..F..#......##"
"#####D###.................##"
"##........................##"
"##.B......................##"
"##############D#############"
"############################";

static_assert(sizeof(MAP) == MW * MH + 1, "map size");

struct Glyph { char c; const char bits[36]; };
static const Glyph FONT[] = {

    {' ', "00000000000000000000000000000000000"},
    {'A', "01110100011000111111100011000110001"},
    {'B', "11110100011000111110100011000111110"},
    {'C', "01111100001000010000100001000001111"},
    {'D', "11110100011000110001100011000111110"},
    {'E', "11111100001000011110100001000011111"},
    {'F', "11111100001000011110100001000010000"},
    {'G', "01111100001000010111100011000101111"},
    {'H', "10001100011000111111100011000110001"},
    {'I', "11111001000010000100001000010011111"},
    {'J', "00111000100001000010000101001001100"},
    {'K', "10001100101010011000101001001010001"},
    {'L', "10000100001000010000100001000011111"},
    {'M', "10001110111010110101100011000110001"},
    {'N', "10001110011010110011100011000110001"},
    {'O', "01110100011000110001100011000101110"},
    {'P', "11110100011000111110100001000010000"},
    {'Q', "01110100011000110001101011001001101"},
    {'R', "11110100011000111110101001001010001"},
    {'S', "01111100001000001110000010000111110"},
    {'T', "11111001000010000100001000010000100"},
    {'U', "10001100011000110001100011000101110"},
    {'V', "10001100011000110001100010101000100"},
    {'W', "10001100011000110101101011010101010"},
    {'X', "10001100010101000100010101000110001"},
    {'Y', "10001100010101000100001000010000100"},
    {'Z', "11111000010001000100010001000011111"},
    {'0', "01110100011001110101110011000101110"},
    {'1', "00100011000010000100001000010001110"},
    {'2', "01110100010000100010001000100011111"},
    {'3', "11110000010000101110000010000111110"},
    {'4', "00010001100101010010111110001000010"},
    {'5', "11111100001000011110000010000111110"},
    {'6', "01110100001000011110100011000101110"},
    {'7', "11111000010001000100010000100001000"},
    {'8', "01110100011000101110100011000101110"},
    {'9', "01110100011000101111000010000101110"},
    {'-', "00000000000000011111000000000000000"},
    {'.', "00000000000000000000000000110001100"},
    {'!', "00100001000010000100001000000000100"},
    {':', "00000011000110000000011000110000000"},
    {'/', "00001000100001000100010000100010000"},
    {'\'', "00100001000100000000000000000000000"},
    {'?', "01110100010001000100001000000000100"},
};

static uint32_t FB[IW * IH];
static float ZBUF[IW];

static char cellAt(int x, int y) {
    if (x < 0 || y < 0 || x >= MW || y >= MH) return '#';
    return MAP[y * MW + x];
}

struct Door { int x, y; bool open; };
static Door DOORS[8];
static int DOOR_COUNT = 0;

static bool doorOpenAt(int x, int y) {
    for (int i = 0; i < DOOR_COUNT; ++i)
        if (DOORS[i].x == x && DOORS[i].y == y) return DOORS[i].open;
    return false;
}

static Door* doorPtr(int x, int y) {
    for (int i = 0; i < DOOR_COUNT; ++i)
        if (DOORS[i].x == x && DOORS[i].y == y) return &DOORS[i];
    return 0;
}

static bool solidAt(int x, int y) {
    char c = cellAt(x, y);
    if (c == '#' || c == 'C' || c == 'S' || c == 'V' || c == 'P' || c == 'B') return true;
    if (c == 'D') return !doorOpenAt(x, y);
    return false;
}

static bool canMove(float x, float y) {
    const float r = 0.18f;
    return !solidAt((int)(x - r), (int)(y - r)) &&
           !solidAt((int)(x + r), (int)(y - r)) &&
           !solidAt((int)(x - r), (int)(y + r)) &&
           !solidAt((int)(x + r), (int)(y + r));
}

static uint32_t pack(int r, int g, int b) {
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    return 0x80000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void pset(int x, int y, uint32_t c) {
    if ((unsigned)x >= (unsigned)IW || (unsigned)y >= (unsigned)IH) return;
    FB[y * IW + x] = c;
}

static void fill(uint32_t c) {
    for (int i = 0; i < IW * IH; ++i) FB[i] = c;
}

static void rect(int x, int y, int w, int h, uint32_t c) {
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx) pset(xx, yy, c);
}

static const char* glyphBits(char ch) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    for (unsigned i = 0; i < sizeof(FONT) / sizeof(FONT[0]); ++i)
        if (FONT[i].c == ch) return FONT[i].bits;
    return 0;
}

static void text(int x, int y, const char* s, uint32_t c) {
    for (; s && *s; ++s) {
        const char* g = glyphBits(*s);
        if (g) {
            for (int row = 0; row < 7; ++row)
                for (int col = 0; col < 5; ++col)
                    if (g[row * 5 + col] == '1') pset(x + col, y + row, c);
        }
        x += 6;
        if (x > IW - 6) break;
    }
}

static void textf(int x, int y, uint32_t c, const char* fmt, int a) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), fmt, a);
    text(x, y, buf, c);
}

static void textf2(int x, int y, uint32_t c, const char* fmt, int a, int b) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), fmt, a, b);
    text(x, y, buf, c);
}

static int gNight = 1;
static int gMoney = 0;
static int gUnease = 0;
static int gFlags = 0;
static bool gFlash = true;
static bool gL2Held = false;
static float gBattery = 100.f;
static bool gCrouch = false;
static float gPitch = 0.f;
static int gItem = 0;
static bool gSpill = true;
static bool gRestocked = false;
static bool gStrangeDone = false;
static float gTime = 75.f;
static int gToSpawn = 2;
static int gCarsLeft = 1;
static float gFuelLiters = 0.f;
static int gFuelTarget = 25;
static int gFuelPrice = 1200;
static int gSideMission = 0;
static int gSideProgress = 0;
static bool gSideComplete = false;
static float gSideTime = 45.f;
static float gSpawnIn = 2.f;
static float gBathIn = -1.f;
static float gBackIn = -1.f;
static int gEnding = -1;
static bool gHasSave = false;
static char gMsg[64] = "CROSS START";
static float gMsgT = 4.f;
static int gCam = 0;
static bool gShowNotebook = false;  // Triangle task notebook overlay

enum Mode { MODE_TITLE = 0, MODE_PLAY, MODE_CCTV, MODE_PAUSE, MODE_END };
static int gMode = MODE_TITLE;
static int gPausedFrom = MODE_PLAY;

static float gPx = 15.5f, gPy = 14.5f, gAng = -PI * 0.5f;

struct Npc {
    bool alive;
    int kind;
    int state;
    int wp;
    float x, y;
    float wx[6], wy[6];
    int wn;
};
static Npc gNpc;

struct Car { bool active; int pump; float fuel; };
static Car gCar;
static const float PUMPX[3] = {3.5f, 12.5f, 21.5f};
static const float PUMPY[3] = {2.5f, 2.5f, 2.5f};

static const int FLAG_BATH = 1;
static const int FLAG_SERVED = 2;
static const int FLAG_REFUSED = 4;
static const int FLAG_STAY = 8;

static void say(const char* s, float t) {
    std::snprintf(gMsg, sizeof(gMsg), "%s", s);
    gMsgT = t;
}

static void closeAllDoors() {
    for (int i = 0; i < DOOR_COUNT; ++i) DOORS[i].open = false;
}

static void openDoor(int x, int y) {
    Door* d = doorPtr(x, y);
    if (d) d->open = true;
}

struct SaveData {
    char magic[4];
    int night, money, unease, flags;
};

static void saveGame() {
    SaveData s;
    std::memcpy(s.magic, "AH01", 4);
    s.night = gNight;
    s.money = gMoney;
    s.unease = gUnease;
    s.flags = gFlags;
    FILE* f = std::fopen("/data/afterhours.sav", "wb");
    if (!f) return;
    std::fwrite(&s, 1, sizeof(s), f);
    std::fclose(f);
    gHasSave = true;
}

static void loadSave() {
    SaveData s;
    FILE* f = std::fopen("/data/afterhours.sav", "rb");
    if (!f) return;
    size_t n = std::fread(&s, 1, sizeof(s), f);
    std::fclose(f);
    if (n != sizeof(s) || std::memcmp(s.magic, "AH01", 4) != 0) return;
    if (s.night < 1 || s.night > 5) return;
    gNight = s.night;
    gMoney = s.money;
    gUnease = s.unease;
    gFlags = s.flags;
    gHasSave = true;
}

static const char* sideMissionName() {
    if (gSideMission == 0) return "CLEAN THE SPILL";
    if (gSideMission == 1) return "RESTOCK THE SHOP";
    return "SERVE A CUSTOMER";
}

static void completeSideMission(int reward) {
    if (gSideComplete) return;
    gSideComplete = true;
    gSideProgress = 1;
    gMoney += reward;
    say("SIDE MISSION COMPLETE", 3.f);
}

static void setupNight() {
    gTime = 70.f;
    gFuelLiters = 0.f;
    gFuelTarget = 20 + gNight * 5;
    gFuelPrice = 1200 + (gNight - 1) * 100;
    gSideMission = (gNight - 1) % 3;
    gSideProgress = 0;
    gSideComplete = false;
    gSideTime = 42.f;
    gSpill = true;
    gRestocked = false;
    gStrangeDone = false;
    gNpc.alive = false;
    gCar.active = false;
    gFlash = gNight < 5;
    gBattery = 100.f;
    gCrouch = false;
    gPx = 15.5f;
    gPy = 14.5f;
    gAng = -PI * 0.5f;
    closeAllDoors();
    if (gNight <= 2) { gToSpawn = 2; gCarsLeft = 1; }
    else if (gNight == 3) { gToSpawn = 3; gCarsLeft = 1; }
    else if (gNight == 4) { gToSpawn = 2; gCarsLeft = 1; }
    else { gToSpawn = 2; gCarsLeft = 0; }
    gSpawnIn = 1.5f;
    gBathIn = (gNight >= 2) ? 10.f : -1.f;
    gBackIn = (gNight >= 4) ? 14.f : -1.f;
    if (gNight == 1) say("SERVE CUSTOMERS AND FUEL CARS", 5.f);
    else if (gNight == 2) say("RULE: DO NOT ENTER THE BATHROOM", 6.f);
    else if (gNight == 3) say("RULE: REFUSE THE RED CUSTOMER", 6.f);
    else if (gNight == 4) say("RULE: CLOSE THE BACK DOOR", 6.f);
    else say("THE LAST ONE WILL ASK YOU TO STAY", 6.f);
}

static const char* nightRule() {
    if (gNight == 2) return "DO NOT ENTER THE BATHROOM";
    if (gNight == 3) return "REFUSE THE RED CUSTOMER";
    if (gNight == 4) return "CLOSE THE BACK DOOR";
    if (gNight == 5) return "DO NOT AGREE TO STAY";
    return "FINISH THE SHIFT";
}

static void beginLeave(Npc* n) {
    n->state = 3;
    n->wp = 0;
    n->wn = 4;
    n->wx[0] = 10.5f; n->wy[0] = 12.5f;
    n->wx[1] = 10.5f; n->wy[1] = 9.2f;
    n->wx[2] = 14.5f; n->wy[2] = 8.4f;
    n->wx[3] = 14.5f; n->wy[3] = 5.5f;
}

static void spawnCustomer() {
    Npc* n = &gNpc;
    n->alive = true;
    n->state = 1;
    n->wp = 0;
    n->x = 14.5f;
    n->y = 8.4f;
    n->wn = 4;
    n->wx[0] = 14.5f; n->wy[0] = 9.2f;
    n->wx[1] = 10.5f; n->wy[1] = 9.2f;
    n->wx[2] = 10.5f; n->wy[2] = 12.5f;
    n->wx[3] = 11.4f; n->wy[3] = 12.6f;
    n->kind = 0;
    if (gNight == 5 && gToSpawn == 1) n->kind = 2;
    else if (gNight >= 3 && gNight < 5 && !gStrangeDone) { n->kind = 1; gStrangeDone = true; }
    gToSpawn--;
    if (n->kind == 1) say("A RED CUSTOMER IS WAITING", 4.f);
    else if (n->kind == 2) say("STAY WITH ME", 5.f);
    else say("A CUSTOMER IS WAITING", 3.f);
}

static void spawnCar() {
    gCar.active = true;
    gCar.fuel = 0.f;
    gFuelLiters = 0.f;
    gCar.pump = (gNight + gMoney) % 3;
    gCarsLeft--;
    say("A CAR IS AT THE PUMPS", 3.f);
}

static float dist2(float x, float y, float x2, float y2) {
    float dx = x - x2, dy = y - y2;
    return std::sqrt(dx * dx + dy * dy);
}

static bool nearCell(char want, float rad) {
    int x0 = (int)gPx - 2, y0 = (int)gPy - 2;
    for (int y = y0; y <= y0 + 4; ++y)
        for (int x = x0; x <= x0 + 4; ++x)
            if (cellAt(x, y) == want && dist2(gPx, gPy, x + 0.5f, y + 0.5f) < rad)
                return true;
    return false;
}

static void finishEnding(int id) {
    gEnding = id;
    gMode = MODE_END;
    gNight = 1;
    saveGame();
    std::remove("/data/afterhours.sav");
    gHasSave = false;
}

static int computeEnding() {
    if ((gFlags & FLAG_STAY) || ((gFlags & FLAG_SERVED) && gUnease >= 50)) return 1;
    if ((gFlags & FLAG_BATH) && (gFlags & FLAG_REFUSED) && !(gFlags & FLAG_STAY)) return 2;
    return 0;
}

static void completeNight() {
    say("NIGHT COMPLETE", 3.f);
    if (gNight >= 4) {
        Door* d = doorPtr(14, 16);
        if (d && d->open) gUnease += 15;
    }
    if (gNight >= 5) {
        finishEnding(computeEnding());
        return;
    }
    gNight++;
    saveGame();
    setupNight();
}

static void serveNpc(bool accept) {
    if (!gNpc.alive || gNpc.state != 2) return;
    if (gNpc.kind == 0) {
        if (!accept) { gCrouch = !gCrouch; return; }
        gMoney += 25;
        if (gSideMission == 2) completeSideMission(50);
        say("SERVED. PLUS 25", 2.f);
        beginLeave(&gNpc);
        return;
    }
    if (gNpc.kind == 1) {
        if (accept) {
            gFlags |= FLAG_SERVED;
            gUnease += 35;
            gMoney += 25;
            say("YOU SERVED THE RED ONE", 3.f);
        } else {
            gFlags |= FLAG_REFUSED;
            say("YOU REFUSED THE RED ONE", 3.f);
        }
        beginLeave(&gNpc);
        return;
    }
    if (accept) {
        gFlags |= FLAG_STAY;
        finishEnding(1);
    } else {
        gFlags |= FLAG_REFUSED;
        finishEnding(computeEnding());
    }
}

static void useTool() {
    if (gMode != MODE_PLAY) return;
    if (gItem == 0) gFlash = !gFlash && gBattery > 1.f;
    else if (gItem == 1) say(nightRule(), 4.f);
    else if (gSpill && nearCell('F', 1.4f)) {
        gSpill = false; gMoney += 10;
        if (gSideMission == 0) completeSideMission(35);
        say("SPILL CLEANED", 2.f);
    }
    else say("NOTHING TO USE", 1.5f);
}

static void interact(bool accept, bool holding) {
    if (gMode == MODE_TITLE) {
        if (accept) {
            gNight = 1;
            gMoney = 0;
            gUnease = 0;
            gFlags = 0;
            setupNight();
            gMode = MODE_PLAY;
        }
        return;
    }
    if (gMode == MODE_END) {
        if (accept) gMode = MODE_TITLE;
        return;
    }
    if (gMode == MODE_CCTV) {
        if (accept) gCam = (gCam + 1) % 3;
        else gMode = MODE_PLAY;
        return;
    }
    if (gMode != MODE_PLAY) return;
    if (gNpc.alive && gNpc.state == 2 && dist2(gPx, gPy, gNpc.x, gNpc.y) < 1.5f) {
        serveNpc(accept);
        return;
    }
    if (!accept) { gCrouch = !gCrouch; return; }
    for (int i = 0; i < DOOR_COUNT; ++i) {
        if (dist2(gPx, gPy, DOORS[i].x + 0.5f, DOORS[i].y + 0.5f) < 1.25f) {
            DOORS[i].open = !DOORS[i].open;
            say(DOORS[i].open ? "DOOR OPEN" : "DOOR CLOSED", 1.5f);
            return;
        }
    }
    if (nearCell('V', 1.5f)) { gMode = MODE_CCTV; gCam = 0; say("CCTV", 1.f); return; }
    if (!gRestocked && nearCell('S', 1.6f)) {
        gRestocked = true; gMoney += 10;
        if (gSideMission == 1) completeSideMission(40);
        say("SHELVES RESTOCKED", 2.f); return;
    }
    if (gSpill && nearCell('F', 1.3f)) {
        gSpill = false; gMoney += 10;
        if (gSideMission == 0) completeSideMission(35);
        say("SPILL CLEANED", 2.f); return;
    }
    if (gCar.active && dist2(gPx, gPy, PUMPX[gCar.pump], PUMPY[gCar.pump]) < 2.4f) {
        if (holding) return;
        say("HOLD CROSS OR R2 TO FUEL", 2.f);
    }
}

static void updateNpc(float dt) {
    Npc* n = &gNpc;
    if (!n->alive) return;
    if (n->state == 2) return;
    float tx = n->wx[n->wp], ty = n->wy[n->wp];
    float dx = tx - n->x, dy = ty - n->y;
    float d = std::sqrt(dx * dx + dy * dy);
    if (d < 0.12f) {
        n->wp++;
        if (n->wp >= n->wn) {
            if (n->state == 1) n->state = 2;
            else n->alive = false;
            return;
        }
    } else {
        float s = 1.6f * dt / d;
        float nx = n->x + dx * s, ny = n->y + dy * s;
        if (canMove(nx, n->y)) n->x = nx;
        if (canMove(n->x, ny)) n->y = ny;
    }
}

static void updatePlay(float dt, bool holding) {
    if (!gSideComplete && gSideTime > 0.f) {
        gSideTime -= dt;
        if (gSideTime <= 0.f) { gSideTime = 0.f; say("SIDE MISSION FAILED", 2.f); }
    }
    if ((int)gPx >= 1 && (int)gPx <= 7 && (int)gPy >= 14) {
        if (!(gFlags & FLAG_BATH)) say("YOU BROKE THE BATHROOM RULE", 3.f);
        gFlags |= FLAG_BATH;
        gUnease += (int)(8.f * dt);
        if (gUnease > 100) gUnease = 100;
    }
    if (gBathIn > 0.f) {
        gBathIn -= dt;
        if (gBathIn <= 0.f) { openDoor(5, 13); say("THE BATHROOM DOOR OPENS", 3.f); gBathIn = -1.f; }
    }
    if (gBackIn > 0.f) {
        gBackIn -= dt;
        if (gBackIn <= 0.f) { openDoor(14, 16); say("THE BACK DOOR OPENS", 3.f); gBackIn = -1.f; }
    }
    if (gFlash) {
        gBattery -= dt * 8.f;
        if (gBattery <= 0.f) { gBattery = 0.f; gFlash = false; say("FLASHLIGHT EMPTY", 2.f); }
    } else if (gBattery < 100.f) {
        gBattery += dt * 6.f;
        if (gBattery > 100.f) gBattery = 100.f;
    }
    updateNpc(dt);
    if (!gNpc.alive && gToSpawn > 0) {
        gSpawnIn -= dt;
        if (gSpawnIn <= 0.f) { spawnCustomer(); gSpawnIn = 14.f; }
    }
    if (!gCar.active && gCarsLeft > 0 && gSpawnIn < 10.f) spawnCar();
    if (gCar.active && holding && dist2(gPx, gPy, PUMPX[gCar.pump], PUMPY[gCar.pump]) < 2.4f) {
        gCar.fuel += dt * 0.45f;
        if (gCar.fuel >= 1.f) {
            gCar.fuel = 1.f;
            gFuelLiters = (float)gFuelTarget;
            int payout = (gFuelTarget * gFuelPrice) / 1000;
            gCar.active = false;
            gMoney += payout;
            say("CAR FUELED. PLUS IQD", 2.f);
        } else {
            gFuelLiters = gFuelTarget * gCar.fuel;
        }
    }
    gTime -= dt;
    if (gTime <= 0.f) {
        gTime = 0.f;
        if (!(gNpc.alive && gNpc.kind == 2 && gNpc.state == 2)) completeNight();
    }
}

static uint32_t shade(int r, int g, int b, float dist, float aim, float amb, bool flicker) {
    float light = amb * aim / (1.f + dist * 0.20f);
    if (flicker) light *= 0.35f;
    float fog = dist / 11.f; if (fog > 0.85f) fog = 0.85f;
    r = (int)(r * light * (1.f - fog) + 8.f * fog);
    g = (int)(g * light * (1.f - fog) + 10.f * fog);
    b = (int)(b * light * (1.f - fog) + 16.f * fog);
    return pack(r, g, b);
}

static void column(int x, int top, int bot, uint32_t c) {
    if (top < 0) top = 0;
    if (bot > IH) bot = IH;
    for (int y = top; y < bot; ++y) FB[y * IW + x] = c;
}

static void renderView(float px, float py, float ang, float pitch, bool flash, float amb, bool anomaly) {
    int horizon = IH / 2 + (int)pitch;
    bool outside = cellAt((int)px, (int)py) == '~';
    for (int y = 0; y < IH; ++y) {
        uint32_t c = y < horizon
            ? (outside ? pack(8, 10, 22) : pack(18, 16, 14))
            : (outside ? pack(22, 22, 24) : pack(32, 28, 24));
        for (int x = 0; x < IW; ++x) FB[y * IW + x] = c;
    }
    float plane = std::tan(FOV * 0.5f);
    float ca = std::cos(ang), sa = std::sin(ang);
    for (int x = 0; x < IW; ++x) {
        float cameraX = 2.f * x / (float)IW - 1.f;
        float rayAng = ang + std::atan(cameraX * plane);
        float rx = std::cos(rayAng), ry = std::sin(rayAng);
        if (std::fabs(rx) < 0.0001f) rx = 0.0001f;
        if (std::fabs(ry) < 0.0001f) ry = 0.0001f;
        int mapX = (int)px, mapY = (int)py;
        float ddx = std::fabs(1.f / rx), ddy = std::fabs(1.f / ry);
        float sideX, sideY; int stepX, stepY, side = 0;
        if (rx < 0) { stepX = -1; sideX = (px - mapX) * ddx; }
        else { stepX = 1; sideX = (mapX + 1.f - px) * ddx; }
        if (ry < 0) { stepY = -1; sideY = (py - mapY) * ddy; }
        else { stepY = 1; sideY = (mapY + 1.f - py) * ddy; }
        char hit = '#';
        for (int guard = 0; guard < 48; ++guard) {
            if (sideX < sideY) { sideX += ddx; mapX += stepX; side = 0; }
            else { sideY += ddy; mapY += stepY; side = 1; }
            hit = cellAt(mapX, mapY);
            bool wall = hit == '#' || hit == 'C' || hit == 'S' || hit == 'V' || hit == 'P' || hit == 'B' ||
                        (hit == 'D' && !doorOpenAt(mapX, mapY));
            if (wall) break;
        }
        float dist = side == 0 ? (mapX - px + (1 - stepX) / 2.f) / rx
                               : (mapY - py + (1 - stepY) / 2.f) / ry;
        dist = std::fabs(dist);
        dist *= std::cos(rayAng - ang);
        if (dist < 0.08f) dist = 0.08f;
        ZBUF[x] = dist;
        int rr = 120, gg = 110, bb = 96;
        if (hit == '#') { rr = mapY < 8 ? 90 : 120; gg = mapY < 8 ? 90 : 84; bb = mapY < 8 ? 96 : 62; }
        else if (hit == 'D') { rr = 150; gg = 96; bb = 48; }
        else if (hit == 'C') { rr = 70; gg = 78; bb = 92; }
        else if (hit == 'S') { rr = 60; gg = 90; bb = 70; }
        else if (hit == 'P') { rr = 150; gg = 40; bb = 36; }
        else if (hit == 'V') { rr = 40; gg = 70; bb = 120; }
        else if (hit == 'B') { rr = 180; gg = 180; bb = 190; }
        if (side) { rr = rr * 3 / 4; gg = gg * 3 / 4; bb = bb * 3 / 4; }
        float aim = 1.f - std::fabs(cameraX) * (flash ? 0.25f : 0.65f);
        if (aim < 0.2f) aim = 0.2f;
        bool flicker = gNight >= 2 && ((SDL_GetTicks() / 70) % 7 == 0);
        int h = (int)(IH / dist);
        if (gCrouch) h = (int)(h * 1.12f);
        int top = horizon - h / 2;
        column(x, top, top + h, shade(rr, gg, bb, dist, aim, amb, flicker));
    }
    struct Spr { float x, y, scale; int r, g, b; };
    Spr spr[6];
    int ns = 0;
    if (gNpc.alive && ns < 6) {
        spr[ns].x = gNpc.x; spr[ns].y = gNpc.y; spr[ns].scale = 0.85f;
        if (gNpc.kind == 1) { spr[ns].r = 170; spr[ns].g = 30; spr[ns].b = 28; }
        else if (gNpc.kind == 2) { spr[ns].r = 210; spr[ns].g = 200; spr[ns].b = 170; }
        else { spr[ns].r = 70; spr[ns].g = 110; spr[ns].b = 170; }
        ns++;
    }
    if (gCar.active && ns < 6) {
        spr[ns].x = PUMPX[gCar.pump]; spr[ns].y = PUMPY[gCar.pump] + 1.3f;
        spr[ns].scale = 1.4f; spr[ns].r = 30; spr[ns].g = 70; spr[ns].b = 40; ns++;
    }
    if (anomaly && ns < 6) {
        spr[ns].x = 4.2f; spr[ns].y = 15.2f; spr[ns].scale = 1.1f;
        spr[ns].r = 220; spr[ns].g = 220; spr[ns].b = 210; ns++;
    }
    if (gSpill && ns < 6) {
        spr[ns].x = 16.5f; spr[ns].y = 12.5f; spr[ns].scale = 0.25f;
        spr[ns].r = 30; spr[ns].g = 80; spr[ns].b = 30; ns++;
    }
    if (!gSideComplete && ns < 6) {
        if (gSideMission == 0) { spr[ns].x = 16.5f; spr[ns].y = 12.5f; }
        else if (gSideMission == 1) { spr[ns].x = 23.5f; spr[ns].y = 9.5f; }
        else { spr[ns].x = gNpc.alive ? gNpc.x : 15.5f; spr[ns].y = gNpc.alive ? gNpc.y : 14.5f; }
        spr[ns].scale = 0.42f; spr[ns].r = 255; spr[ns].g = 190; spr[ns].b = 35; ns++;
    }
    for (int i = 0; i < ns; ++i) {
        float dx = spr[i].x - px, dy = spr[i].y - py;
        float cf = dx * ca + dy * sa;
        float cr = dx * (-sa) + dy * ca;
        if (cf < 0.15f) continue;
        float screen = (IW * 0.5f) * (1.f + cr / (cf * plane));
        int h = (int)(IH / cf * spr[i].scale);
        int w = h;
        int x0 = (int)(screen - w * 0.5f);
        int y0 = horizon - h / 2;
        for (int sx = 0; sx < w; ++sx) {
            int xx = x0 + sx;
            if (xx < 0 || xx >= IW) continue;
            if (ZBUF[xx] < cf) continue;
            column(xx, y0, y0 + h, shade(spr[i].r, spr[i].g, spr[i].b, cf, 1.f, amb, false));
        }
    }
    pset(IW / 2 - 3, IH / 2, pack(230, 220, 190));
    pset(IW / 2 + 3, IH / 2, pack(230, 220, 190));
    pset(IW / 2, IH / 2 - 3, pack(230, 220, 190));
    pset(IW / 2, IH / 2 + 3, pack(230, 220, 190));
}

// ---------------------------------------------------------------------------
// PHASE 1 INPUT SYSTEM — SDL_GameController
// ---------------------------------------------------------------------------
// Why: the previous build read raw SDL_Joystick axes/buttons by index. On the
// OpenOrbis PS4 SDL2 port the raw axis order does not match the desktop order,
// so the "right stick" index returned a constant non-zero value -> permanent
// auto-rotation, and button indices were unreliable. SDL_GameController gives
// us a guaranteed, named mapping instead:
//   LeftStick -> move, RightStick -> look,
//   A/CROSS interact, B/CIRCLE back, X/SQUARE use, Y/TRIANGLE notebook,
//   LB/RB cycle tool, DPad direct select, START/OPTIONS pause,
//   LTriger flashlight, RTrigger fuel.
// ---------------------------------------------------------------------------

static SDL_GameController* gPad = 0;

static float gLX = 0.f, gLY = 0.f, gRX = 0.f, gRY = 0.f;   // sticks after dead zone
static float gTL = 0.f, gTR = 0.f;                          // triggers 0..1
static bool  gBtnDown[SDL_CONTROLLER_BUTTON_MAX];
static bool  gBtnPrev[SDL_CONTROLLER_BUTTON_MAX];
static bool  gBtnPress[SDL_CONTROLLER_BUTTON_MAX];

// Dead zone: kills stick drift/center offset. Rescales the remaining range so
// full deflection still reaches 1.0 and movement starts smoothly.
static float applyDeadZone(float v, float dead) {
    if (v > 1.f) v = 1.f;
    if (v < -1.f) v = -1.f;
    float a = std::fabs(v);
    if (a <= dead) return 0.f;
    float out = (a - dead) / (1.f - dead);
    // slight response curve for finer aim near the edge of the dead zone
    out = out * (0.65f + 0.35f * out);
    return v < 0.f ? -out : out;
}

static float triggerValue(Sint16 raw) {
    // SDL trigger axes rest at -32767 and reach +32767 when fully pressed
    float v = (raw + 32767.f) / 65534.f;
    if (v < 0.f) v = 0.f;
    if (v > 1.f) v = 1.f;
    return v;
}

static void readInput() {
    for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; ++i) {
        gBtnPrev[i] = gBtnDown[i];
        gBtnDown[i] = gPad ? SDL_GameControllerGetButton(gPad, (SDL_GameControllerButton)i) != 0 : false;
        gBtnPress[i] = gBtnDown[i] && !gBtnPrev[i];
    }
    if (!gPad) {
        gLX = gLY = gRX = gRY = gTL = gTR = 0.f;
        return;
    }
    gLX = applyDeadZone(SDL_GameControllerGetAxis(gPad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.f, 0.18f);
    gLY = applyDeadZone(SDL_GameControllerGetAxis(gPad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.f, 0.18f);
    gRX = applyDeadZone(SDL_GameControllerGetAxis(gPad, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.f, 0.18f);
    gRY = applyDeadZone(SDL_GameControllerGetAxis(gPad, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.f, 0.18f);
    gTL = triggerValue(SDL_GameControllerGetAxis(gPad, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
    gTR = triggerValue(SDL_GameControllerGetAxis(gPad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
}

static bool btnDown(SDL_GameControllerButton b) { return gBtnDown[b]; }
static bool btnPress(SDL_GameControllerButton b) { return gBtnPress[b]; }

static void renderHud(int padOk) {
    uint32_t ink = pack(230, 220, 190);
    uint32_t dim = pack(140, 150, 160);
    rect(0, 0, IW, 18, pack(0, 0, 0));
    textf(4, 4, ink, "NIGHT %d", gNight);
    textf(70, 4, ink, "MONEY %d", gMoney);
    textf(160, 4, ink, "TIME %d", (int)gTime);
    textf(230, 4, dim, "UNEASE %d", gUnease);
    textf(310, 4, gFlash ? pack(240, 220, 120) : dim, "L%d", (int)gBattery);
    const char* item = gItem == 0 ? "LIGHT" : gItem == 1 ? "NOTE" : "MOP";
    text(4, 22, item, dim);
    if (gMode == MODE_PLAY) {
        uint32_t sideInk = gSideComplete ? pack(100, 235, 125) : pack(255, 190, 35);
        text(4, 32, "SIDE MISSION", sideInk);
        text(4, 40, sideMissionName(), sideInk);
        textf(4, 48, dim, "OBJECTIVE IN %d SEC", (int)gSideTime);
        if (gSideComplete) text(4, 56, "REWARD COLLECTED", pack(100, 235, 125));
    }
    if (gMsgT > 0.f) text(4, IH - 28, gMsg, ink);
    if (gMode == MODE_PLAY) text(4, IH - 16, nightRule(), dim);

    if (gShowNotebook && (gMode == MODE_PLAY || gMode == MODE_PAUSE)) {
        rect(200, 24, 178, 78, pack(0, 0, 0));
        text(208, 30, "TASK BOOK", pack(255, 190, 35));
        text(208, 40, "MAIN: FINISH THE SHIFT", ink);
        text(208, 48, nightRule(), ink);
        uint32_t sideInk = gSideComplete ? pack(100, 235, 125) : pack(255, 190, 35);
        text(208, 58, sideMissionName(), sideInk);
        textf2(208, 68, dim, "LEFT %d SEC", 0, (int)gSideTime);
        text(208, 78, gSideComplete ? "SIDE: DONE" : "SIDE: ACTIVE", sideInk);
        text(208, 88, "TRIANGLE CLOSES", dim);
    }

    if (gMode == MODE_TITLE) {
        rect(70, 60, 244, 84, pack(0, 0, 0));
        text(108, 68, "AFTER HOURS", ink);
        text(96, 78, "BUILD 0.4 - PAD FIX", pack(255, 190, 35));
        text(78, 90, "CROSS STARTS THE SHIFT", ink);
        if (gHasSave) text(78, 98, "SQUARE CONTINUES", ink);
        text(78, 108, padOk ? "PAD READY" : "NO PAD", padOk ? pack(120, 200, 120) : pack(200, 80, 80));
        // On-console axis verification: values must sit at 0 when sticks are
        // untouched. Any non-zero reading here means drift/mapping issues.
        textf2(78, 118, dim, "LX %d", (int)(gLX * 99.f), (int)(gLY * 99.f));
        text(108, 118, "LY", dim);
        textf2(78, 126, dim, "RX %d", (int)(gRX * 99.f), (int)(gRY * 99.f));
        text(108, 126, "RY", dim);
    } else if (gMode == MODE_PAUSE) {
        rect(90, 80, 200, 50, pack(0, 0, 0));
        text(140, 90, "PAUSED", ink);
        text(100, 106, "OPTIONS TO RETURN", dim);
    } else if (gMode == MODE_CCTV) {
        text(4, 36, "CCTV  CROSS NEXT  CIRCLE EXIT", ink);
        textf(4, 48, ink, "CAM %d", gCam + 1);
        if (gNight >= 2 && gCam == 2 && ((SDL_GetTicks() / 400) % 3 == 0))
            text(4, 60, "SOMEONE IS ON CAMERA", pack(200, 60, 60));
    } else if (gMode == MODE_END) {
        rect(40, 60, 300, 90, pack(0, 0, 0));
        const char* name = gEnding == 1 ? "ENDING: STAY" : gEnding == 2 ? "ENDING: TRUTH" : "ENDING: LEAVE";
        text(70, 70, name, ink);
        if (gEnding == 1) text(48, 88, "THE LIGHTS NEVER COME BACK", dim);
        else if (gEnding == 2) text(48, 88, "THE NOTE NAMES YOU. YOU LEAVE IT", dim);
        else text(48, 88, "YOU LOCK UP AND DRIVE TILL DAWN", dim);
        text(70, 112, "CROSS FOR TITLE", ink);
    }
    if (gCar.active && gMode == MODE_PLAY) {
        int w = (int)(80 * gCar.fuel);
        rect(150, IH - 14, 80, 6, pack(20, 20, 20));
        rect(150, IH - 14, w, 6, pack(40, 160, 70));
        textf(245, IH - 18, ink, "FUEL %dL", (int)gFuelLiters);
        textf(305, IH - 18, dim, "PRICE %d", gFuelPrice);
    }
}

static void present(SDL_Window* window, SDL_Surface* surf) {
    if (SDL_MUSTLOCK(surf)) SDL_LockSurface(surf);
    int sw = surf->w, sh = surf->h, pitch = surf->pitch / 4;
    uint32_t* dst = (uint32_t*)surf->pixels;
    for (int i = 0; i < sh * pitch; ++i) dst[i] = 0x80000000u;
    int scale = sw / IW;
    int scaleY = sh / IH;
    if (scaleY < scale) scale = scaleY;
    if (scale < 1) scale = 1;
    int ox = (sw - IW * scale) / 2;
    int oy = (sh - IH * scale) / 2;
    for (int y = 0; y < IH; ++y) {
        for (int sy = 0; sy < scale; ++sy) {
            uint32_t* row = dst + (oy + y * scale + sy) * pitch + ox;
            const uint32_t* src = FB + y * IW;
            for (int x = 0; x < IW; ++x) {
                uint32_t c = src[x];
                for (int sx = 0; sx < scale; ++sx) row[x * scale + sx] = c;
            }
        }
    }
    if (SDL_MUSTLOCK(surf)) SDL_UnlockSurface(surf);
    SDL_UpdateWindowSurface(window);
}

int main(int, char**) {
    setvbuf(stdout, 0, _IONBF, 0);
    DOOR_COUNT = 0;
    for (int y = 0; y < MH; ++y)
        for (int x = 0; x < MW; ++x)
            if (cellAt(x, y) == 'D' && DOOR_COUNT < 8) {
                DOORS[DOOR_COUNT].x = x;
                DOORS[DOOR_COUNT].y = y;
                DOORS[DOOR_COUNT].open = false;
                DOOR_COUNT++;
            }
    loadSave();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        for (;;) {}
    }
    SDL_Window* window = SDL_CreateWindow("AFTER HOURS",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1920, 1080, 0);
    if (!window) for (;;) {}
    SDL_Surface* surf = SDL_GetWindowSurface(window);
    if (!surf || !surf->pixels) for (;;) {}
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            gPad = SDL_GameControllerOpen(i);
            if (gPad) break;
        }
    }
    uint32_t last = SDL_GetTicks();
    for (;;) {
        uint32_t now = SDL_GetTicks();
        float dt = (now - last) / 1000.f;
        last = now;
        if (dt < 0.f) dt = 0.f;
        if (dt > 0.05f) dt = 0.05f;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            // Hot-plug: if a pad connects mid-session, grab it.
            if (ev.type == SDL_CONTROLLERDEVICEADDED && !gPad)
                gPad = SDL_GameControllerOpen(ev.cdevice.which);
            else if (ev.type == SDL_CONTROLLERDEVICEREMOVED && gPad)
                gPad = 0;
        }
        readInput();

        bool crossPress  = btnPress(SDL_CONTROLLER_BUTTON_A);
        bool circlePress = btnPress(SDL_CONTROLLER_BUTTON_B);
        bool squarePress = btnPress(SDL_CONTROLLER_BUTTON_X);
        bool triPress    = btnPress(SDL_CONTROLLER_BUTTON_Y);
        bool l1Press     = btnPress(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        bool r1Press     = btnPress(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        bool optionsPress= btnPress(SDL_CONTROLLER_BUTTON_START);
        bool dUp         = btnPress(SDL_CONTROLLER_BUTTON_DPAD_UP);
        bool dDown       = btnPress(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        bool dLeft       = btnPress(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        bool dRight      = btnPress(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);

        bool holdingFuel = btnDown(SDL_CONTROLLER_BUTTON_A) || gTR > 0.45f;

        // Options: pause / resume (never on title or ending screens)
        if (optionsPress && gMode != MODE_TITLE && gMode != MODE_END) {
            if (gMode == MODE_PAUSE) gMode = gPausedFrom;
            else { gPausedFrom = gMode; gMode = MODE_PAUSE; }
        }

        // Triangle: task notebook overlay
        if (triPress && (gMode == MODE_PLAY || gMode == MODE_PAUSE))
            gShowNotebook = !gShowNotebook;

        // L1/R1: cycle tool
        if ((l1Press || r1Press) && gMode == MODE_PLAY)
            gItem = (gItem + (r1Press ? 1 : 2)) % 3;

        // D-Pad: direct tool select
        if (gMode == MODE_PLAY) {
            if (dUp)    gItem = 0;
            if (dRight) gItem = 1;
            if (dDown)  gItem = 2;
        }

        // Square: use tool / continue save on title
        if (squarePress) {
            if (gMode == MODE_TITLE && gHasSave) {
                setupNight();
                gMode = MODE_PLAY;
            } else {
                useTool();
            }
        }

        // L2: flashlight toggle
        bool l2 = gTL > 0.5f;
        if (l2 && !gL2Held && gMode == MODE_PLAY) {
            if (gFlash) gFlash = false;
            else if (gBattery > 1.f) gFlash = true;
        }
        gL2Held = l2;

        // Cross: confirm/interact (hold to fuel). Circle: back / refuse / crouch.
        if (crossPress || circlePress) interact(crossPress, holdingFuel);

        if (gMode == MODE_PLAY) {
            // Left stick moves; right stick looks. Camera only turns when the
            // right stick reports real input (dead zone already zeroed drift).
            float forward = -gLY;
            float strafe = gLX;
            float turn = gRX;
            gAng += turn * 1.9f * dt;
            gPitch -= gRY * 70.f * dt;
            if (gPitch > 40.f) gPitch = 40.f;
            if (gPitch < -40.f) gPitch = -40.f;
            float spd = (gCrouch ? 1.3f : 2.3f) * dt;
            float dx = (std::cos(gAng) * forward + (-std::sin(gAng)) * strafe) * spd;
            float dy = (std::sin(gAng) * forward + std::cos(gAng) * strafe) * spd;
            if (canMove(gPx + dx, gPy)) gPx += dx;
            if (canMove(gPx, gPy + dy)) gPy += dy;
            updatePlay(dt, holdingFuel);
        }
        if (gMsgT > 0.f) gMsgT -= dt;
        float amb = gFlash ? 1.f : 0.30f;
        if (gNight >= 5 && gMode == MODE_PLAY) amb = gFlash ? 0.8f : 0.10f;
        bool anomaly = gNight >= 2 && gMode == MODE_CCTV && gCam == 2 && ((SDL_GetTicks() / 400) % 3 == 0);
        float vx = gPx, vy = gPy, va = gAng, vp = gPitch;
        if (gMode == MODE_CCTV) {
            if (gCam == 0) { vx = 15.5f; vy = 9.5f; va = PI * 0.5f; }
            else if (gCam == 1) { vx = 14.5f; vy = 5.5f; va = -PI * 0.5f; }
            else { vx = 4.5f; vy = 14.5f; va = PI * 0.5f; }
            vp = 0.f;
        }
        if (gMode == MODE_TITLE) { amb = 0.85f; gFlash = true; }
        renderView(vx, vy, va, vp, gMode == MODE_PLAY ? gFlash : true, amb, anomaly);
        renderHud(gPad != 0);
        present(window, surf);
        uint32_t used = SDL_GetTicks() - now;
        if (used < 33) SDL_Delay(33 - used);
    }
}
