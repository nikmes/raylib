#include "cave.h"
#include "chunk.h"
#include "hal/hal.h"

/* chunk.c addresses the state struct explicitly as g_game.*; avoid shorthand macro expansion. */
#undef gridW
#undef gridH
#undef worldW
#undef worldH
#undef roomCount
#undef edgeCount
#undef lseed
#undef lf
#undef levelNo
#undef chicksTotal
#undef chicksGot
#undef chicksRequired
#undef chicksAllCollected
#undef potionsGot
#undef potsBroken

/* ------------------------------------------------------------------------------------------
 * Chunked procedural world streaming (sprint-022, variable room sizes).
 * Rooms are 10x8 minimum and up to 14x12 tiles (even sizes); a streaming chunk is 2x2
 * rooms (up to 28x24 tiles). A mandatory 3x3 active window around the player's chunk
 * holds tiles + deterministic entities; an outer ring is tile-only prefetch storage.
 * Room metadata (exit bitmask + RAM delta masks) is static-capped for the 64x64-room
 * (level 9) maximum.
 * ---------------------------------------------------------------------------------------- */

/* Room templates (10x8): '#' rock, '.' empty, '=' one-way platform, 'R' rope, 'P' pot,
 * 'H' ladder. Column 4 stays clear of content so vertical exit shafts stay clean. */
static const char *const TPL[8][ROOM_H] = {
    { "##########", "#........#", "#........#", "#===..R==#", "#.H...R..#",
      "#.H...RP.#", "##########", "##########" },
    { "##########", "#........#", "#........#", "#.==.===.#", "#.....H..#",
      "#.....H..#", "##########", "##########" },
    { "##########", "#.......R#", "#.......R#", "#.==....R#", "#.......R#",
      "#.......R#", "##########", "##########" },
    { "##########", "#........#", "#........#", "#.##.....#", "#......=.#",
      "#........#", "##########", "##########" },
    { "##########", "#........#", "#........#", "#.==.....#", "#........#",
      "#..P...P.#", "##########", "##########" },
    { "##########", "#........#", "#........#", "#==..===.#", "#.....H..#",
      "#....PH..#", "##########", "##########" },
    { "##########", "#.....R..#", "#.....R..#", "#.==..R..#", "#.....R..#",
      "#..P..R..#", "##########", "##########" },
    { "##########", "#........#", "#........#", "#....===.#", "#==...H..#",
      "#....PH..#", "##########", "##########" }
};

void validateTemplates(void)
{
    for (int ti = 0; ti < 8; ti++)
        for (int r = 0; r < ROOM_H; r++)
        {
            int len = (int)strlen(TPL[ti][r]);
            if (len != ROOM_W)
                TraceLog(LOG_WARNING, "CAVE template %d row %d len=%d expected=%d", ti, r, len, ROOM_W);
        }
}

#define ROOM_CHICK_MAX  4
#define ROOM_POTION_MAX 4
#define ROOM_LIGHT_MAX  ROOM_LIGHT_CAP
#define ROOM_DECO_MAX   96
#define ROOM_DRIP_MAX   32

typedef struct {
    int chickN;
    Pickup chicks[ROOM_CHICK_MAX];
    int potionN;
    Pickup potions[ROOM_POTION_MAX];
    int lightN;
    Torch lights[ROOM_LIGHT_MAX];
    int decoN;
    Deco decos[ROOM_DECO_MAX];
    int dripN;
    Drip drips[ROOM_DRIP_MAX];
} RoomOut;

typedef struct { unsigned int s; } RRng;

static unsigned int rrnd(RRng *r)
{
    r->s ^= r->s << 13;
    r->s ^= r->s >> 17;
    r->s ^= r->s << 5;
    return r->s;
}

static unsigned int genSeedValue(void)
{
    static unsigned int cLseed = 0, cVal = 0;
    static int cValid = 0;
    if (cValid && (cLseed == g_game.lseed)) return cVal;
    cVal = hash32(g_game.lseed ^ (0x9E3779B9u * (unsigned int)CAVE_GENERATOR_VERSION));
    cLseed = g_game.lseed;
    cValid = 1;
    return cVal;
}

static void roomSeedFor(int roomIdx, int salt, RRng *r)
{
    unsigned int s = hash32(genSeedValue() ^ ((unsigned int)roomIdx*2654435761u) ^
                            ((unsigned int)salt*2246822519u) ^ 0xC2B2AE35u);
    r->s = s ? s : 1u;
}

static int roomXOf(int roomIdx) { return roomIdx % g_game.gridW; }
static int roomYOf(int roomIdx) { return roomIdx / g_game.gridW; }
static int roomW(int rx) { return (int)g_game.colW[rx]; }
static int roomH(int ry) { return (int)g_game.rowH[ry]; }
int worldRoomW(int rx) { return (rx < 0 || rx >= g_game.gridW) ? 0 : roomW(rx); }
int worldRoomH(int ry) { return (ry < 0 || ry >= g_game.gridH) ? 0 : roomH(ry); }

/* ---------------- sprint 024: biome themes --------------------------------------------- */
typedef struct {
    const char *name;
    unsigned char tintR, tintG, tintB;     /* rock/terrain tint multiplier (255 = neutral) */
    unsigned char lightR, lightG, lightB;  /* warm light tint accent */
} ThemeDef;

static const ThemeDef THEMES[THEME_COUNT] = {
    { "MOSSY_GROTTO",   236, 255, 228,  255, 176,  92 },
    { "FUNGAL_HOLLOW",  222, 228, 250,  190, 206, 255 },
    { "CRYSTAL_CAVERN", 210, 236, 255,  164, 220, 255 },
    { "FLOODED_RUINS",  220, 232, 244,  198, 214, 232 },
    { "BONE_CATACOMBS", 244, 236, 218,  255, 206, 148 },
    { "EMBER_DEPTHS",   255, 222, 204,  255, 146,  74 }
};

static const char *const ROLE_NAMES[ROOM_ROLE_COUNT] = {
    "START", "CORRIDOR", "JUNCTION", "VERTICAL_SHAFT", "PLATFORM_GAUNTLET",
    "CHICK_NEST", "TREASURE_VAULT", "SHRINE", "QUIET_DARK", "RUIN_HALL", "GREAT_CAVERN"
};

const char *worldThemeName(int theme)
{
    if ((theme < 0) || (theme >= THEME_COUNT)) return "UNKNOWN";
    return THEMES[theme].name;
}
const char *worldRoleName(int role)
{
    if ((role < 0) || (role >= ROOM_ROLE_COUNT)) return "UNKNOWN";
    return ROLE_NAMES[role];
}
int worldThemeTint(int theme, unsigned char *r, unsigned char *g, unsigned char *b)
{
    if ((theme < 0) || (theme >= THEME_COUNT)) theme = 0;
    if (r != NULL) *r = THEMES[theme].tintR;
    if (g != NULL) *g = THEMES[theme].tintG;
    if (b != NULL) *b = THEMES[theme].tintB;
    return 1;
}
int worldThemeLight(int theme, unsigned char *r, unsigned char *g, unsigned char *b)
{
    if ((theme < 0) || (theme >= THEME_COUNT)) theme = 0;
    if (r != NULL) *r = THEMES[theme].lightR;
    if (g != NULL) *g = THEMES[theme].lightG;
    if (b != NULL) *b = THEMES[theme].lightB;
    return 1;
}

static int primaryThemeFor(unsigned int seed, int levelNo)
{
    static unsigned int cSeed = 0;
    static int cLevel = -1, cVal = 0;
    if ((seed == cSeed) && (levelNo == cLevel)) return cVal;
    int v = (levelNo <= 1)? THEME_MOSSY_GROTTO :
            (int)(hash32(seed ^ ((unsigned int)levelNo*2654435761u) ^ 0x7E34A51u) % (unsigned int)THEME_COUNT);
    cSeed = seed; cLevel = levelNo; cVal = v;
    return v;
}

#define CAVE_GEN_CACHE_N 64
typedef struct { unsigned int seed; int levelNo, rx, ry, theme, valid; } ThemeCacheEnt;
static ThemeCacheEnt s_themeCache[CAVE_GEN_CACHE_N];

static int themeAtFor(unsigned int seed, int levelNo, int rx, int ry)
{
    int ti = (int)(((unsigned int)rx*31u + (unsigned int)ry*17u) & (CAVE_GEN_CACHE_N - 1));
    ThemeCacheEnt *tc = &s_themeCache[ti];
    if (tc->valid && (tc->seed == seed) && (tc->levelNo == levelNo) &&
        (tc->rx == rx) && (tc->ry == ry))
        return tc->theme;
    int primary = primaryThemeFor(seed, levelNo);
    int result = primary;
    if (levelNo > 1)
    {
        const int period = 7;
        int gx = rx / period, gy = ry / period;
        int ffx = rx % period, ffy = ry % period;
        static unsigned int ccSeed = 0;
        static int ccLevel = -1, ccGx = -1, ccGy = -1;
        static int ccA = 0, ccB = 0, ccC = 0, ccD = 0;
        if ((ccSeed != seed) || (ccLevel != levelNo) || (ccGx != gx) || (ccGy != gy))
        {
            ccSeed = seed; ccLevel = levelNo; ccGx = gx; ccGy = gy;
            ccA = (int)(hash32(seed ^ ((unsigned int)gx*73856093u) ^ ((unsigned int)gy*19349663u) ^ 0x7E34A51u) & 15u);
            ccB = (int)(hash32(seed ^ ((unsigned int)(gx + 1)*73856093u) ^ ((unsigned int)gy*19349663u) ^ 0x7E34A51u) & 15u);
            ccC = (int)(hash32(seed ^ ((unsigned int)gx*73856093u) ^ ((unsigned int)(gy + 1)*19349663u) ^ 0x7E34A51u) & 15u);
            ccD = (int)(hash32(seed ^ ((unsigned int)(gx + 1)*73856093u) ^ ((unsigned int)(gy + 1)*19349663u) ^ 0x7E34A51u) & 15u);
        }
        int a = ccA, b = ccB, c = ccC, d = ccD;
        int top = a*(period - ffx) + b*ffx;
        int bot = c*(period - ffx) + d*ffx;
        int n = (top*(period - ffy) + bot*ffy) / (period*period);
        if (n >= 12)
        {
            int off = 1 + (int)(hash32(seed ^ 0x5AB7E3A1u ^ ((unsigned int)levelNo*2246822519u)) % (unsigned int)(THEME_COUNT - 1));
            result = (primary + off) % THEME_COUNT;
        }
    }
    tc->seed = seed; tc->levelNo = levelNo; tc->rx = rx; tc->ry = ry;
    tc->theme = result; tc->valid = 1;
    return result;
}

int worldLevelTheme(void)
{
    if (g_game.levelPlan.seed == genSeedValue())
        return (int)g_game.levelPlan.primaryTheme;
    return primaryThemeFor(genSeedValue(), g_game.levelNo);
}

int worldRoomTheme(int rx, int ry)
{
    if ((rx < 0) || (ry < 0) || (rx >= g_game.gridW) || (ry >= g_game.gridH)) return worldLevelTheme();
    return themeAtFor(genSeedValue(), g_game.levelNo, rx, ry);
}

static int findRoomAxis(const int *x0, int n, int tile)
{
    if ((n <= 0) || (tile < 0)) return 0;
    int lo = 0, hi = n - 1;
    while (lo < hi)
    {
        int mid = (lo + hi + 1) >> 1;
        if (x0[mid] <= tile) lo = mid;
        else hi = mid - 1;
    }
    return lo;
}

int worldRoomColOfTile(int c)
{
    if ((c < 0) || (c >= g_game.worldW)) return 0;
    return findRoomAxis(g_game.colX0, g_game.gridW, c);
}
int worldRoomRowOfTile(int r)
{
    if ((r < 0) || (r >= g_game.worldH)) return 0;
    return findRoomAxis(g_game.rowY0, g_game.gridH, r);
}
static int roomOriginX(int rx) { return g_game.colX0[rx]; }
static int roomOriginY(int ry) { return g_game.rowY0[ry]; }
static int chunkOriginX(int ccx) { return g_game.colX0[ccx*CHUNK_ROOMS_X]; }
static int chunkOriginY(int ccy) { return g_game.rowY0[ccy*CHUNK_ROOMS_Y]; }
int worldChunkTileW(int ccx)
{
    int rx0 = ccx*CHUNK_ROOMS_X, rx1 = rx0 + CHUNK_ROOMS_X;
    if (rx0 < 0 || rx0 >= g_game.gridW) return 0;
    if (rx1 > g_game.gridW) rx1 = g_game.gridW;
    return g_game.colX0[rx1] - g_game.colX0[rx0];
}
int worldChunkTileH(int ccy)
{
    int ry0 = ccy*CHUNK_ROOMS_Y, ry1 = ry0 + CHUNK_ROOMS_Y;
    if (ry0 < 0 || ry0 >= g_game.gridH) return 0;
    if (ry1 > g_game.gridH) ry1 = g_game.gridH;
    return g_game.rowY0[ry1] - g_game.rowY0[ry0];
}
static int cellOf(int lc, int lr) { return lr*ROOM_W_MAX + lc; }
static int floorSupport(unsigned char t) { return t == T_ROCK; }
static int columnHasClimb(const unsigned char t[ROOM_H_MAX][ROOM_W_MAX], int w, int h, int c)
{
    for (int r = 0; r < h; r++)
        if ((t[r][c] == T_ROPE) || (t[r][c] == T_LADDER)) return 1;
    (void)w;
    return 0;
}

static int templateIdForRoom(int roomIdx)
{
    if (roomIdx == 0) return 0;
    unsigned int h = hash32(genSeedValue() ^ ((unsigned int)roomIdx*2654435761u) ^ 0x51ED27u);
    return 1 + (int)(h % 7u);
}

typedef struct { unsigned int seed; int gw, gh, rx, ry; unsigned char ex; int valid; } ExitCacheEnt;
static ExitCacheEnt s_exitCache[CAVE_GEN_CACHE_N];

static unsigned char roomExitsRaw(unsigned int seed, int gridW, int gridH, int rx, int ry)
{
    unsigned char ex = 0;
    if (rx > 0) ex |= EX_L;
    if (rx < gridW - 1) ex |= EX_R;
    static unsigned int spineSeed = 0;
    static int spineGw = -1, spineVal = 0;
    if ((spineSeed != seed) || (spineGw != gridW))
    {
        spineSeed = seed; spineGw = gridW;
        spineVal = (gridW > 1)? 1 + (int)(hash32(seed ^ 0x51A7C0DEu) % (unsigned)(gridW - 1)) : 0;
    }
    int spine = spineVal;
    if (rx == spine)
    {
        if (ry > 0) ex |= EX_U;
        if (ry < gridH - 1) ex |= EX_D;
    }
    int roomIdx = ry*gridW + rx;
    /* Horizontal row chains already connect every non-boundary room; only U/D loop edges remain. */
    if ((ry > 0) && !(ex & EX_U) && !((rx == 0) && (ry == 1)))
    {
        int nb = roomIdx - gridW;
        int lo = (roomIdx < nb)? roomIdx : nb;
        int hi = (roomIdx < nb)? nb : roomIdx;
        unsigned int h = hash32(seed ^ ((unsigned int)lo*73856093u) ^
                                ((unsigned int)hi*19349663u) ^ 0xB5297A4Du);
        if ((h & 0xFFu) < 56u) ex |= EX_U;
    }
    if ((ry < gridH - 1) && !(ex & EX_D) && !((rx == 0) && (ry == 0)))
    {
        int nb = roomIdx + gridW;
        int lo = (roomIdx < nb)? roomIdx : nb;
        int hi = (roomIdx < nb)? nb : roomIdx;
        unsigned int h = hash32(seed ^ ((unsigned int)lo*73856093u) ^
                                ((unsigned int)hi*19349663u) ^ 0xB5297A4Du);
        if ((h & 0xFFu) < 56u) ex |= EX_D;
    }
    return ex;
}

unsigned char roomExitsFor(unsigned int seed, int gridW, int gridH, int rx, int ry)
{
    if ((rx < 0) || (ry < 0) || (rx >= gridW) || (ry >= gridH)) return 0;
    int ei = (int)(((unsigned int)rx*31u + (unsigned int)ry*17u) & (CAVE_GEN_CACHE_N - 1));
    ExitCacheEnt *ec = &s_exitCache[ei];
    if (ec->valid && (ec->seed == seed) && (ec->gw == gridW) && (ec->gh == gridH) &&
        (ec->rx == rx) && (ec->ry == ry))
        return ec->ex;
    unsigned char ex = roomExitsRaw(seed, gridW, gridH, rx, ry);
    ec->seed = seed; ec->gw = gridW; ec->gh = gridH; ec->rx = rx; ec->ry = ry;
    ec->ex = ex; ec->valid = 1;
    return ex;
}

/* ---------------- sprint 024: merged chambers, roles, landmarks, edge dressing ---------- */
typedef struct { unsigned int seed; int gw, gh, ccx, ccy, levelNo, bits, valid; } ClusterCacheEnt;
static ClusterCacheEnt s_clusterCache[CAVE_GEN_CACHE_N];

static int clusterBitsFor(unsigned int seed, int gw, int gh, int ccx, int ccy)
{
#if !CAVE_MERGE_CHAMBERS
    (void)seed; (void)gw; (void)gh; (void)ccx; (void)ccy;
    return 0;
#else
    int kbi = (int)(((unsigned int)ccx*31u + (unsigned int)ccy*17u) & (CAVE_GEN_CACHE_N - 1));
    ClusterCacheEnt *kc = &s_clusterCache[kbi];
    if (kc->valid && (kc->seed == seed) && (kc->gw == gw) && (kc->gh == gh) &&
        (kc->ccx == ccx) && (kc->ccy == ccy) && (kc->levelNo == g_game.levelNo))
        return kc->bits;
    int bits = 0;
    int rx0 = ccx*CHUNK_ROOMS_X, ry0 = ccy*CHUNK_ROOMS_Y;
    for (int row = 0; row < CHUNK_ROOMS_Y; row++)
    {
        int ry = ry0 + row;
        int rx1 = rx0 + 1;
        if ((rx1 >= gw) || (ry >= gh)) continue;
        if (ry == 0) continue;                 /* keep room 0 / start row unmerged */
        int i1 = ry*gw + rx0, i2 = i1 + 1;
        if ((i1 == 0) || (i2 == 0)) continue;
        unsigned int h = hash32(seed ^ ((unsigned int)ccx*73856093u) ^
                                ((unsigned int)ccy*19349663u) ^
                                ((unsigned int)row*83492791u) ^ 0xC1A57E12u);
        if ((h & 0xFFu) >= 46u) continue;
        unsigned char e1 = roomExitsRaw(seed, gw, gh, rx0, ry);
        unsigned char e2 = roomExitsRaw(seed, gw, gh, rx1, ry);
        if ((e1 | e2) & (EX_U | EX_D)) continue;   /* vertical shaft contract */
        int t1 = themeAtFor(seed, g_game.levelNo, rx0, ry);
        int t2 = themeAtFor(seed, g_game.levelNo, rx1, ry);
        if ((t1 == THEME_FLOODED_RUINS) || (t2 == THEME_FLOODED_RUINS)) continue;
        bits |= (1 << row);
    }
    kc->seed = seed; kc->gw = gw; kc->gh = gh; kc->ccx = ccx; kc->ccy = ccy;
    kc->levelNo = g_game.levelNo; kc->bits = bits; kc->valid = 1;
    return bits;
#endif
}

int worldRoomClusterBits(int ccx, int ccy)
{
    return clusterBitsFor(genSeedValue(), g_game.gridW, g_game.gridH, ccx, ccy);
}

unsigned char roomFinalExitsFor(unsigned int seed, int gw, int gh, int rx, int ry)
{
    unsigned char ex = roomExitsFor(seed, gw, gh, rx, ry);
#if !CAVE_MERGE_CHAMBERS
    return ex;
#else
    if ((rx < 0) || (ry < 0) || (rx >= gw) || (ry >= gh)) return ex;
    int ccx = rx / CHUNK_ROOMS_X, ccy = ry / CHUNK_ROOMS_Y;
    int row = ry - ccy*CHUNK_ROOMS_Y;
    int bits = clusterBitsFor(seed, gw, gh, ccx, ccy);
    if (!(bits & (1 << row))) return ex;
    int rx0 = ccx*CHUNK_ROOMS_X;
    if (rx == rx0) ex |= EX_R;
    else if (rx == rx0 + 1) ex |= EX_L;
    return ex;
#endif
}

unsigned char worldRoomFinalExits(int rx, int ry)
{
    return roomFinalExitsFor(genSeedValue(), g_game.gridW, g_game.gridH, rx, ry);
}

static int roomIsMergedPair(int rx, int ry)
{
#if !CAVE_MERGE_CHAMBERS
    (void)rx; (void)ry;
    return 0;
#else
    if ((rx < 0) || (ry < 0) || (rx >= g_game.gridW) || (ry >= g_game.gridH)) return 0;
    int ccx = rx / CHUNK_ROOMS_X, ccy = ry / CHUNK_ROOMS_Y;
    int row = ry - ccy*CHUNK_ROOMS_Y;
    int bits = clusterBitsFor(genSeedValue(), g_game.gridW, g_game.gridH, ccx, ccy);
    return (bits & (1 << row)) != 0;
#endif
}

int worldRoomMergedSeam(int rx, int ry, int dir)
{
    if (!roomIsMergedPair(rx, ry)) return 0;
    int rx0 = (rx / CHUNK_ROOMS_X)*CHUNK_ROOMS_X;
    if ((rx == rx0) && (dir == EX_R)) return 1;
    if ((rx == rx0 + 1) && (dir == EX_L)) return 1;
    return 0;
}

unsigned int edgeDressingFor(unsigned int seed, int axis, int ex, int ey)
{
    return hash32(seed ^ ((unsigned int)axis*0x9E3779B9u) ^
                  ((unsigned int)ex*73856093u) ^ ((unsigned int)ey*19349663u) ^ 0xED6E5A11u);
}

static int landmarkKindAt(int rx, int ry)
{
    if (g_game.levelPlan.seed != genSeedValue()) return LANDMARK_NONE;
    for (int i = 0; i < (int)g_game.levelPlan.landmarkN && i < LEVEL_PLAN_LANDMARKS; i++)
        if ((g_game.levelPlan.landmarks[i].rx == rx) && (g_game.levelPlan.landmarks[i].ry == ry))
            return g_game.levelPlan.landmarks[i].kind;
    return LANDMARK_NONE;
}

static int landmarkRoleForTheme(int theme)
{
    switch (theme)
    {
        case THEME_CRYSTAL_CAVERN:
        case THEME_EMBER_DEPTHS: return ROOM_ROLE_SHRINE;
        case THEME_BONE_CATACOMBS: return ROOM_ROLE_TREASURE_VAULT;
        case THEME_FUNGAL_HOLLOW: return ROOM_ROLE_CHICK_NEST;
        case THEME_FLOODED_RUINS: return ROOM_ROLE_RUIN_HALL;
        default: return ROOM_ROLE_SHRINE;
    }
}

typedef struct { unsigned int seed, planSeed; int gw, gh, levelNo, rx, ry, role, valid; } RoleCacheEnt;
static RoleCacheEnt s_roleCache[CAVE_GEN_CACHE_N];
static int roomRoleCompute(int rx, int ry, int gw, int gh);

static int roomRoleForAt(int rx, int ry)
{
    int gw = g_game.gridW, gh = g_game.gridH;
    if ((rx < 0) || (ry < 0) || (rx >= gw) || (ry >= gh)) return ROOM_ROLE_CORRIDOR;
    unsigned int gs = genSeedValue();
    int ri = (int)(((unsigned int)rx*31u + (unsigned int)ry*17u) & (CAVE_GEN_CACHE_N - 1));
    RoleCacheEnt *rce = &s_roleCache[ri];
    if (rce->valid && (rce->seed == gs) && (rce->planSeed == g_game.levelPlan.seed) &&
        (rce->gw == gw) && (rce->gh == gh) && (rce->levelNo == g_game.levelNo) &&
        (rce->rx == rx) && (rce->ry == ry))
        return rce->role;
    int role = roomRoleCompute(rx, ry, gw, gh);
    rce->seed = gs; rce->planSeed = g_game.levelPlan.seed;
    rce->gw = gw; rce->gh = gh; rce->levelNo = g_game.levelNo;
    rce->rx = rx; rce->ry = ry; rce->role = role; rce->valid = 1;
    return role;
}

static int roomRoleResolve(int rx, int ry, int gw, int gh, unsigned char ex, int merged,
                           unsigned int gs)
{
    (void)gh;
    int roomIdx = ry*gw + rx;
    if (roomIdx == 0) return ROOM_ROLE_START;
    if (merged) return ROOM_ROLE_GREAT_CAVERN;
    int lk = landmarkKindAt(rx, ry);
    if (lk == LANDMARK_TREASURE) return ROOM_ROLE_TREASURE_VAULT;
    if (lk == LANDMARK_SHRINE) return ROOM_ROLE_SHRINE;
    if (lk == LANDMARK_GREAT_CAVERN) return ROOM_ROLE_GREAT_CAVERN;
    if (lk == LANDMARK_THEMED) return landmarkRoleForTheme(themeAtFor(gs, g_game.levelNo, rx, ry));
    if (ex & (EX_U | EX_D)) return ROOM_ROLE_VERTICAL_SHAFT;
    int deg = 0;
    if (ex & EX_L) deg++;
    if (ex & EX_R) deg++;
    if (ex & EX_U) deg++;
    if (ex & EX_D) deg++;
    unsigned int h = hash32(gs ^ ((unsigned int)roomIdx*2654435761u) ^ 0x20E01E24u);
    unsigned int h3 = h % 3u;
    if ((primaryThemeFor(gs, g_game.levelNo) == THEME_FLOODED_RUINS) && (h3 != 0u))
        return ROOM_ROLE_RUIN_HALL;
    if (deg <= 1)
    {
        switch (h3)
        {
            case 0: return ROOM_ROLE_TREASURE_VAULT;
            case 1: return ROOM_ROLE_CHICK_NEST;
            default: return ROOM_ROLE_SHRINE;
        }
    }
    if (deg >= 3) return ROOM_ROLE_JUNCTION;
    switch (h3)
    {
        case 0: return ROOM_ROLE_PLATFORM_GAUNTLET;
        case 1: return ROOM_ROLE_CORRIDOR;
        default: return ROOM_ROLE_QUIET_DARK;
    }
}

static int roomRoleCompute(int rx, int ry, int gw, int gh)
{
    unsigned int gs = genSeedValue();
    int merged = roomIsMergedPair(rx, ry);
    unsigned char ex = roomFinalExitsFor(gs, gw, gh, rx, ry);
    return roomRoleResolve(rx, ry, gw, gh, ex, merged, gs);
}

int worldRoomRole(int rx, int ry)
{
    return roomRoleForAt(rx, ry);
}

int worldRoomEdgeStyle(int rx, int ry, int dir)
{
    int ex = rx, ey = ry, axis = 0;
    if (dir == EX_L) { axis = 0; ex = rx; ey = ry; }
    else if (dir == EX_R) { axis = 0; ex = rx + 1; ey = ry; }
    else if (dir == EX_U) { axis = 1; ex = rx; ey = ry; }
    else if (dir == EX_D) { axis = 1; ex = rx; ey = ry + 1; }
    unsigned int h = edgeDressingFor(genSeedValue(), axis, ex, ey);
    int style = (int)(h % 3u);
    if ((dir != EX_L) && (dir != EX_R)) return style;
    /* Canonical edge keyed style so both rooms/chunks render matching portal halves. */
    int theme = worldLevelTheme();
    if (theme == THEME_FLOODED_RUINS)
        style = ((h >> 3) & 1u)? 0 : 1;
    else if ((theme == THEME_BONE_CATACOMBS) || (theme == THEME_EMBER_DEPTHS))
        style = ((h >> 3) & 1u)? 2 : 0;
    return style;
}

int worldRoomConnectorKind(int rx, int ry, int dir)
{
    int ex = rx, ey = ry, axis = 0;
    if (dir == EX_L) { axis = 0; ex = rx; ey = ry; }
    else if (dir == EX_R) { axis = 0; ex = rx + 1; ey = ry; }
    else if (dir == EX_U) { axis = 1; ex = rx; ey = ry; }
    else if (dir == EX_D) { axis = 1; ex = rx; ey = ry + 1; }
    unsigned int h = edgeDressingFor(genSeedValue(), axis, ex, ey);
    return (int)((h >> 2) & 1u);
}

const LevelPlan *worldLevelPlan(void)
{
    return &g_game.levelPlan;
}

static int templatePotCountFor(int ti, int w, int h, unsigned char ex)
{
    static short cache[8][3][3][16];
    static int cacheInit = 0;
    if (!cacheInit)
    {
        memset(cache, 0xFF, sizeof(cache));
        cacheInit = 1;
    }
    int wi = (w - ROOM_W_MIN)/2, hi = (h - ROOM_H_MIN)/2;
    if ((ti >= 0) && (ti < 8) && (wi >= 0) && (wi < 3) && (hi >= 0) && (hi < 3) && (ex < 16))
    {
        short cv = cache[ti][wi][hi][ex];
        if (cv >= 0) return (int)cv;
    }
    int dx = (w - ROOM_W)/2, dy = h - ROOM_H;
    int door0 = h - 4, door1 = h - 3;
    int sx = w/2 - 1;
    int count = 0;
    for (int br = 1; br <= ROOM_H - 3; br++)
        for (int bc = 1; bc <= ROOM_W - 2; bc++)
        {
            if (TPL[ti][br][bc] != 'P') continue;
            int r = br + dy, c = bc + dx;
            int removed = 0;
            if ((ex & EX_L) && (r >= door0) && (r <= door1) && (c <= 0)) removed = 1;
            if ((ex & EX_R) && (r >= door0) && (r <= door1) && (c >= w - 1)) removed = 1;
            if ((ex & EX_U) && (r <= 1) && ((c == sx) || (c == sx + 1))) removed = 1;
            if ((ex & EX_D) && (r >= h - 2) && ((c == sx) || (c == sx + 1))) removed = 1;
            if (removed) continue;
            int r2 = r + 1;
            int rock = 0;
            if ((r2 == h - 2) || (r2 == h - 1))
            {
                rock = 1;
                if ((ex & EX_D) && ((c == sx) || (c == sx + 1))) rock = 0;
            }
            else if (r2 == 0)
            {
                rock = 1;
                if ((ex & EX_U) && ((c == sx) || (c == sx + 1))) rock = 0;
            }
            else
            {
                int br2 = r2 - dy, bc2 = c - dx;
                if ((br2 >= 1) && (br2 <= ROOM_H - 3) && (bc2 >= 1) && (bc2 <= ROOM_W - 2))
                    rock = (TPL[ti][br2][bc2] == '#');
            }
            if (rock) count++;
        }
    if ((ti >= 0) && (ti < 8) && (wi >= 0) && (wi < 3) && (hi >= 0) && (hi < 3) && (ex < 16))
        cache[ti][wi][hi][ex] = (short)count;
    return count;
}

static void roomManifestFill(RoomManifest *mp, int rx, int ry, int gw, int gh,
                             unsigned int seed, unsigned char ex, int role, int roomIdx,
                             int templatePotN)
{
    (void)rx; (void)ry; (void)gw; (void)gh; (void)ex;
    RoomManifest *m = mp;
    m->templatePotN = templatePotN;
    unsigned int hm = hash32(seed ^ ((unsigned int)roomIdx*2246822519u) ^ 0x4D414E49u);
    if (roomIdx == 0)
    {
        m->chickN = 1;
        m->potionN = 1;
        m->extraPotN = 0;
        m->lightN = 2;
        m->decoN = 4 + (int)(((hm >> 6) % 5u));
        m->dripN = 3 + (int)((hm >> 12) & 3u);
    }
    else
    {
        m->chickN = 1 + (int)(hm & 1u);
        m->potionN = ((hm & 6u) == 0u)? 1 : 0;
        m->extraPotN = (int)((hm >> 3) & 1u);
        unsigned int lv = (hm >> 4) & 3u;
        m->lightN = (lv == 0u)? 0 : ((lv == 3u)? 2 : 1);
        m->decoN = 4 + (int)(((hm >> 6) % 5u));
        m->dripN = (int)(((hm >> 12) % 7u));
        switch (role)
        {
            case ROOM_ROLE_TREASURE_VAULT:
                m->potionN = 1;
                m->extraPotN = 1;
                m->decoN = 8;
                break;
            case ROOM_ROLE_CHICK_NEST:
                m->chickN = 2;
                break;
            case ROOM_ROLE_SHRINE:
                m->lightN = 1 + (int)((hm >> 8) & 1u);
                m->decoN = 4 + (int)(((hm >> 6) % 4u));
                break;
            case ROOM_ROLE_QUIET_DARK:
                m->lightN = (int)((hm >> 8) & 1u);
                m->dripN = 4 + (int)(((hm >> 12) % 3u));
                break;
            case ROOM_ROLE_GREAT_CAVERN:
                if (m->lightN > 1) m->lightN = 1;
                break;
            default:
                break;
        }
    }
    m->potN = m->templatePotN + m->extraPotN;
}

RoomManifest roomManifestFor(int rx, int ry)
{
    RoomManifest m;
    memset(&m, 0, sizeof(m));
    int gridW = g_game.gridW, gridH = g_game.gridH;
    if ((rx < 0) || (ry < 0) || (rx >= gridW) || (ry >= gridH)) return m;
    int roomIdx = ry*gridW + rx;
    unsigned int seed = genSeedValue();
    unsigned char ex = roomFinalExitsFor(seed, gridW, gridH, rx, ry);
    int w = roomW(rx), h = roomH(ry);
    m.templateId = templateIdForRoom(roomIdx);
    int tpn = templatePotCountFor(m.templateId, w, h, ex);
    int role = roomRoleForAt(rx, ry);
    roomManifestFill(&m, rx, ry, gridW, gridH, seed, ex, role, roomIdx, tpn);
    return m;
}

int roomDeltaGet(const unsigned char *mask, int cellIdx)
{
    if ((cellIdx < 0) || (cellIdx >= ROOM_CELLS)) return 0;
    return (mask[cellIdx >> 3] >> (cellIdx & 7)) & 1;
}

void roomDeltaSet(unsigned char *mask, int cellIdx)
{
    if ((cellIdx < 0) || (cellIdx >= ROOM_CELLS)) return;
    mask[cellIdx >> 3] |= (unsigned char)(1u << (cellIdx & 7));
}

static void noteChunkOverflow(const char *what)
{
    if (g_game.chunkOverflowWarned < 4)
    {
        g_game.chunkOverflowWarned++;
        caveLogSpool(LOG_WARNING, "CAVE chunk overflow %s (cap hit)", what);
    }
}

static void outAddChick(RoomOut *o, int rx, int ry, int lc, int lr)
{
    if (o->chickN >= ROOM_CHICK_MAX) { noteChunkOverflow("room-chick"); return; }
    Pickup *p = &o->chicks[o->chickN++];
    int gc = roomOriginX(rx) + lc, gr = roomOriginY(ry) + lr;
    p->x = (float)gc*TILE + TILE*0.5f;
    p->y = (float)(gr + 1)*TILE;
    p->roomIdx = (unsigned int)(ry*g_game.gridW + rx);
    p->cell = (unsigned char)cellOf(lc, lr);
    p->taken = 0;
}

static void outAddPotion(RoomOut *o, int rx, int ry, int lc, int lr)
{
    if (o->potionN >= ROOM_POTION_MAX) { noteChunkOverflow("room-potion"); return; }
    Pickup *p = &o->potions[o->potionN++];
    int gc = roomOriginX(rx) + lc, gr = roomOriginY(ry) + lr;
    p->x = (float)gc*TILE + TILE*0.5f;
    p->y = (float)(gr + 1)*TILE;
    p->roomIdx = (unsigned int)(ry*g_game.gridW + rx);
    p->cell = (unsigned char)cellOf(lc, lr);
    p->taken = 0;
}

#define LIGHT_MIN_DIST_TILES 4

static int lightSpacingOk(const RoomOut *o, int gc, int gr)
{
    for (int i = 0; i < o->lightN; i++)
    {
        int lgx = (int)(o->lights[i].cx/(float)TILE + 0.5f);
        int lgy = (int)(o->lights[i].cy/(float)TILE + 0.5f);
        if ((abs(lgx - gc) + abs(lgy - gr)) < LIGHT_MIN_DIST_TILES) return 0;
    }
    return 1;
}

static int outAddLight(RoomOut *o, int gc, int gr, int type, int facing, int variant)
{
    if (o->lightN >= ROOM_LIGHT_MAX) { noteChunkOverflow("room-light"); return 0; }
    if (!lightSpacingOk(o, gc, gr)) return 0;
    Torch *th = &o->lights[o->lightN++];
    th->cx = (float)gc*TILE;
    th->cy = (float)gr*TILE;
    th->type = (unsigned char)type;
    th->variant = (unsigned char)(variant & 7);
    th->facing = facing;
    th->lampInit = 0;
    unsigned int h = hash32(genSeedValue() ^ ((unsigned int)gc*2654435761u) ^
                            ((unsigned int)gr*2246822519u));
    th->phase = (float)(h & 0xFFFFu)/65535.0f*6.2831853f;
    float rvar = 0.90f + 0.20f*((float)((h >> 16) & 0xFFu)/255.0f);
    if (type == LIGHT_LAMP)
    {
        th->ax = th->cx + 6.0f;
        th->ay = th->cy;
        th->chain = (gr <= 1)? 12.0f : 5.0f;
        th->wx = th->ax;
        th->wy = th->ay + th->chain + 6.0f;
        th->radius = 265.0f*rvar;
    }
    else if (type == LIGHT_FIRE)
    {
        th->ax = 0.0f; th->ay = 0.0f; th->chain = 0.0f;
        th->wx = th->cx + 6.0f;
        th->wy = th->cy + 4.0f;
        th->radius = 230.0f*rvar;
    }
    else if (type == LIGHT_BRAZIER)
    {
        th->ax = 0.0f; th->ay = 0.0f; th->chain = 0.0f;
        th->wx = th->cx + 6.0f;
        th->wy = th->cy + 5.0f;
        th->radius = ((variant & 7) == 1)? 160.0f*rvar : 230.0f*rvar;
    }
    else if (type == LIGHT_DECOTORCH)
    {
        th->ax = 0.0f; th->ay = 0.0f; th->chain = 0.0f;
        th->wx = th->cx + ((facing > 0)? 4.0f : 8.0f);
        th->wy = th->cy + 3.0f;
        th->radius = ((variant & 7) == 1)? 150.0f*rvar : 235.0f*rvar;
    }
    else
    {
        th->ax = 0.0f; th->ay = 0.0f; th->chain = 0.0f;
        th->wx = th->cx + 5.5f;
        th->wy = th->cy + 3.0f;
        th->radius = 235.0f*rvar;
    }
    return 1;
}

static void outAddDeco(RoomOut *o, int gc, int gr, int type, int variant)
{
    if (o->decoN >= ROOM_DECO_MAX) { noteChunkOverflow("room-deco"); return; }
    Deco *d = &o->decos[o->decoN++];
    d->x = (float)gc*TILE;
    d->y = (float)gr*TILE;
    d->type = (unsigned char)type;
    d->variant = (unsigned char)variant;
}

static void outAddDrip(RoomOut *o, float x, float y0, float landY, float fallT,
                       float period, float phase)
{
    if (o->dripN >= ROOM_DRIP_MAX) { noteChunkOverflow("room-drip"); return; }
    Drip *d = &o->drips[o->dripN++];
    d->x = x; d->y0 = y0; d->landY = landY; d->fallT = fallT;
    d->period = period; d->phase = phase;
}

/* Sprint 024 anchor repair: keep ropes/ladders anchored, pots floor supported, and the
 * vertical-exit shaft rope continuous on the final (possibly shaped) tiles. */
static void fixRoomAnchors(int rx, int ry, unsigned char t[ROOM_H_MAX][ROOM_W_MAX], unsigned char ex)
{
    int w = roomW(rx), h = roomH(ry);
    int sx = w/2 - 1;
    for (int c = 0; c < w; c++)
    {
        for (int r = 0; r < h; r++)
        {
            if (t[r][c] != T_ROPE) continue;
            int ru = r;
            while ((ru > 0) && (t[ru - 1][c] == T_ROPE)) ru--;
            int rd = r;
            while ((rd < h - 1) && (t[rd + 1][c] == T_ROPE)) rd++;
            int isShaft = ((ex & (EX_U | EX_D)) && (c == sx));
            int needed = isShaft;
            for (int y = ru; y <= rd && !needed; y++)
            {
                if ((c > 0) && (t[y][c - 1] == T_PLAT)) needed = 1;
                if ((c < w - 1) && (t[y][c + 1] == T_PLAT)) needed = 1;
            }
            if (!needed)
                for (int y = ru; y <= rd; y++) t[y][c] = T_EMPTY;
            r = rd;
        }
    }
    for (int c = 0; c < w; c++)
    {
        int r = 0;
        while (r < h)
        {
            if (t[r][c] != T_ROPE) { r++; continue; }
            int ru = r;
            while ((ru > 0) && (t[ru - 1][c] == T_ROPE)) ru--;
            int rd = r;
            while ((rd < h - 1) && (t[rd + 1][c] == T_ROPE)) rd++;
            int isShaft = ((ex & (EX_U | EX_D)) && (c == sx));
            if (!isShaft)
            {
                while ((ru > 0) && (t[ru - 1][c] == T_EMPTY)) { ru--; t[ru][c] = T_ROPE; }
                while ((rd < h - 1) && (t[rd + 1][c] == T_EMPTY)) { rd++; t[rd][c] = T_ROPE; }
                int topOk = (ru > 0) && ((t[ru - 1][c] == T_ROCK) || (t[ru - 1][c] == T_PLAT));
                int botOk = (rd < h - 1) && ((t[rd + 1][c] == T_ROCK) || (t[rd + 1][c] == T_PLAT));
                if (!topOk || !botOk)
                    for (int y = ru; y <= rd; y++) t[y][c] = T_EMPTY;
            }
            r = rd + 1;
        }
    }
    if (ex & (EX_U | EX_D))
    {
        int r0 = (ex & EX_U)? 0 : 1;
        int r1 = (ex & EX_D)? h - 1 : h - 3;
        for (int r = r0; r <= r1; r++) t[r][sx] = T_ROPE;
    }
    for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++)
            if (t[r][c] == T_POT)
            {
                if ((r + 1 >= h) || !floorSupport(t[r + 1][c])) t[r][c] = T_EMPTY;
            }
}

static int colReserved(const unsigned char t[ROOM_H_MAX][ROOM_W_MAX], int w, int h,
                       int c, unsigned char ex, int sx)
{
    if (columnHasClimb(t, w, h, c)) return 1;
    if ((c > 0) && columnHasClimb(t, w, h, c - 1)) return 1;
    if ((c < w - 1) && columnHasClimb(t, w, h, c + 1)) return 1;
    if ((ex & (EX_U | EX_D)) && ((c == sx) || (c == sx + 1))) return 1;
    return 0;
}

/* Small stamp grammar: role-selected structural platforms / pilasters on empty cells. */
static void applyRoleStamps(int rx, int ry, int role, unsigned char r[ROOM_H_MAX][ROOM_W_MAX],
                            unsigned char ex)
{
    int w = roomW(rx), h = roomH(ry);
    int sx = w/2 - 1;
    int roomIdx = ry*g_game.gridW + rx;
    unsigned int hs = hash32(genSeedValue() ^ ((unsigned int)roomIdx*2246822519u) ^ 0x57A3D024u);
    if (role == ROOM_ROLE_RUIN_HALL)
    {
        int cols[2] = { 2, w - 3 };
        for (int k = 0; k < 2; k++)
        {
            int c = cols[k];
            if (c <= 0 || c >= w - 1) continue;
            if (colReserved(r, w, h, c, ex, sx)) continue;
            for (int rr = 1; rr <= 2 && rr < h - 3; rr++)
                if (r[rr][c] == T_EMPTY) r[rr][c] = T_ROCK;
        }
        return;
    }
    if ((role == ROOM_ROLE_PLATFORM_GAUNTLET) || (role == ROOM_ROLE_SHRINE) ||
        (role == ROOM_ROLE_CHICK_NEST) || (role == ROOM_ROLE_TREASURE_VAULT) ||
        (role == ROOM_ROLE_GREAT_CAVERN))
    {
        int lo = 2, hi = h - 5;
        if (hi < lo) return;
        int row = lo + (int)((hs >> 3) % (unsigned int)(hi - lo + 1));
        int seg = 2 + (int)((hs >> 9) & 1u);
        if (seg > w - 5) seg = w - 5;
        if (seg < 1) seg = 1;
        int start = 2 + (int)((hs >> 13) % (unsigned int)(w - 3 - seg));
        for (int c = start; c < start + seg; c++)
        {
            if (c <= 0 || c >= w - 1) continue;
            if (colReserved(r, w, h, c, ex, sx)) continue;
            if (r[row][c] == T_EMPTY) r[row][c] = T_PLAT;
        }
    }
}

/* Build the room's unshaped base tile grid (template + role stamps + final exits +
 * merged-seam opening + vertical shaft) and run anchor repair. */
static void buildRoomBase(int rx, int ry, unsigned char t[ROOM_H_MAX][ROOM_W_MAX])
{
    int w = roomW(rx), h = roomH(ry);
    memset(t, 0, sizeof(unsigned char)*ROOM_H_MAX*ROOM_W_MAX);
    int roomIdx = ry*g_game.gridW + rx;
    int ti = templateIdForRoom(roomIdx);
    int dx = (w - ROOM_W)/2;
    int dy = h - ROOM_H;

    for (int c = 0; c < w; c++)
    {
        t[0][c] = T_ROCK;
        t[h - 2][c] = T_ROCK;
        t[h - 1][c] = T_ROCK;
    }
    for (int r = 0; r < h; r++)
    {
        t[r][0] = T_ROCK;
        t[r][w - 1] = T_ROCK;
    }
    for (int br = 1; br <= ROOM_H - 3; br++)
        for (int bc = 1; bc <= ROOM_W - 2; bc++)
        {
            char ch = TPL[ti][br][bc];
            unsigned char tiles = T_EMPTY;
            if (ch == '#') tiles = T_ROCK;
            else if (ch == '=') tiles = T_PLAT;
            else if (ch == 'R') tiles = T_ROPE;
            else if (ch == 'P') tiles = T_POT;
            else if (ch == 'H') tiles = T_LADDER;
            if (tiles != T_EMPTY) t[br + dy][bc + dx] = tiles;
        }

    unsigned char ex = roomFinalExitsFor(genSeedValue(), g_game.gridW, g_game.gridH, rx, ry);
    int role = roomRoleForAt(rx, ry);
    if (role != ROOM_ROLE_START) applyRoleStamps(rx, ry, role, t, ex);
    int door0 = h - 4;
    int door1 = h - 3;
    if (ex & EX_L)
        for (int r = door0; r <= door1; r++) t[r][0] = T_EMPTY;
    if (ex & EX_R)
        for (int r = door0; r <= door1; r++) t[r][w - 1] = T_EMPTY;
    int sx = w/2 - 1;
    if (ex & EX_U)
        for (int r = 0; r <= 1; r++) for (int c = sx; c <= sx + 1; c++) t[r][c] = T_EMPTY;
    if (ex & EX_D)
        for (int r = h - 2; r <= h - 1; r++) for (int c = sx; c <= sx + 1; c++) t[r][c] = T_EMPTY;

    /* merged horizontal chamber: open internal boundary column rows as empty space and
     * carve a 4-tile floor gap spanned by a walkable wooden bridge deck (T_PLAT at floor
     * height, empty air underneath): two boundary columns from each room. */
    if (roomIsMergedPair(rx, ry))
    {
        int rx0 = (rx / CHUNK_ROOMS_X)*CHUNK_ROOMS_X;
        int bc = (rx == rx0)? (w - 1) : 0;
        for (int r = 1; r <= h - 3; r++)
            if (t[r][bc] == T_ROCK) t[r][bc] = T_EMPTY;
        /* 4-tile span: two boundary columns from each room, T_PLAT deck over empty air.
         * The extra inner column (w-2 / col 1) is outside template pot/rope columns for
         * every room width, so manifests and anchor repair stay intact. */
        int inner = (rx == rx0)? (w - 2) : 1;
        int gapCols[2] = { bc, inner };
        for (int k = 0; k < 2; k++)
        {
            int c = gapCols[k];
            if ((c < 0) || (c >= w)) continue;
            if ((t[h - 2][c] == T_ROCK) && (t[h - 1][c] == T_ROCK))
            {
                t[h - 2][c] = T_PLAT;
                t[h - 1][c] = T_EMPTY;
            }
        }
    }
    fixRoomAnchors(rx, ry, t, ex);
}

static int isDoorwayCell(int lc, int lr, int w, int h, unsigned char ex)
{
    int door0 = h - 4, door1 = h - 3;
    if (((ex & EX_L) && (lc == 0)) || ((ex & EX_R) && (lc == w - 1)))
    {
        if ((lr >= door0) && (lr <= door1)) return 1;
    }
    int sx = w/2 - 1;
    if ((ex & EX_U) && (lr >= 0) && (lr <= 1) && (lc >= sx) && (lc <= sx + 1)) return 1;
    if ((ex & EX_D) && (lr >= h - 2) && (lr <= h - 1) && (lc >= sx) && (lc <= sx + 1)) return 1;
    return 0;
}

static int placeRoomLight(int rx, int ry, unsigned char t[ROOM_H_MAX][ROOM_W_MAX],
                          unsigned char used[ROOM_H_MAX][ROOM_W_MAX],
                          RoomOut *out, int type, int variant, unsigned int hs)
{
    int rw = roomW(rx), rh = roomH(ry), low = rh - 3;
    int gx = roomOriginX(rx), gy = roomOriginY(ry);
    unsigned char rex = roomFinalExitsFor(genSeedValue(), g_game.gridW, g_game.gridH, rx, ry);
    unsigned char cc[ROOM_CELLS], cr[ROOM_CELLS];
    int n = 0;
    if ((type == LIGHT_TORCH) || (type == LIGHT_DECOTORCH))
    {
        for (int r = 2; r <= rh - 4; r++)
            for (int c = 1; c <= rw - 2; c++)
            {
                if (t[r][c] != T_EMPTY || used[r][c]) continue;
                if (isDoorwayCell(c, r, rw, rh, rex)) continue;
                if ((t[r][c - 1] != T_ROCK) && (t[r][c + 1] != T_ROCK)) continue;
                if (!lightSpacingOk(out, gx + c, gy + r)) continue;
                cc[n] = (unsigned char)c; cr[n] = (unsigned char)r; n++;
            }
    }
    else if (type == LIGHT_LAMP)
    {
        for (int r = 1; r <= rh - 4; r++)
            for (int c = 1; c <= rw - 2; c++)
            {
                if (t[r][c] != T_EMPTY || used[r][c]) continue;
                if (isDoorwayCell(c, r, rw, rh, rex)) continue;
                if (t[r - 1][c] != T_ROCK) continue;
                if (columnHasClimb(t, rw, rh, c)) continue;
                if (!lightSpacingOk(out, gx + c, gy + r)) continue;
                cc[n] = (unsigned char)c; cr[n] = (unsigned char)r; n++;
            }
    }
    else
    {
        for (int r = rh - 5; r <= low; r++)
            for (int c = 1; c <= rw - 2; c++)
            {
                if (t[r][c] != T_EMPTY || used[r][c]) continue;
                if (isDoorwayCell(c, r, rw, rh, rex)) continue;
                if (!floorSupport(t[r + 1][c])) continue;
                if (!lightSpacingOk(out, gx + c, gy + r)) continue;
                cc[n] = (unsigned char)c; cr[n] = (unsigned char)r; n++;
            }
    }
    if (n <= 0) return 0;
    int k = (int)(hs % (unsigned int)n);
    int c = cc[k], r = cr[k];
    int facing = 0;
    if ((type == LIGHT_TORCH) || (type == LIGHT_DECOTORCH))
    {
        int leftRock = (t[r][c - 1] == T_ROCK), rightRock = (t[r][c + 1] == T_ROCK);
        facing = leftRock? -1 : 1;
        if (leftRock && rightRock) facing = ((hs >> 8) & 1u)? -1 : 1;
    }
    if (!outAddLight(out, gx + c, gy + r, type, facing, variant)) return 0;
    used[r][c] = 1;
    return 1;
}

static int doorChainAllowed(int rx, int ry, int c, int r)
{
    unsigned int hh = hash32(genSeedValue() ^ ((unsigned int)rx*73856093u) ^
                             ((unsigned int)ry*19349663u) ^ ((unsigned int)c*83492791u) ^
                             ((unsigned int)r*2654435761u) ^ 0xC4A11100u);
    return (hh & 3u) == 0u;    /* roughly one in four doors gets a hanging chain */
}

static int placeDecoCategory(int rx, int ry, unsigned char t[ROOM_H_MAX][ROOM_W_MAX],
                             unsigned char used[ROOM_H_MAX][ROOM_W_MAX],
                             unsigned char decoUsed[ROOM_H_MAX][ROOM_W_MAX],
                             RoomOut *out, int type, unsigned int h, int forceDoorChain)
{
    int rw = roomW(rx), rh = roomH(ry), low = rh - 3;
    int gx = roomOriginX(rx), gy = roomOriginY(ry);
    unsigned char rex = roomFinalExitsFor(genSeedValue(), g_game.gridW, g_game.gridH, rx, ry);
    int floorReq = (type == DECO_GRASS || type == DECO_SKEL || type == DECO_CHEST ||
                    type == DECO_CRATE || type == DECO_BARREL || type == DECO_POTSH ||
                    type == DECO_CRYSTAL || type == DECO_MUSHROOM || type == DECO_SKULL ||
                    type == DECO_BONES || type == DECO_ROCK || type == DECO_BOTTLE ||
                    type == DECO_BOOK);
    int hangReq = (type == DECO_CHAIN || type == DECO_HANGROPE);
    int cornerReq = (type == DECO_COBWEB);
    unsigned char cc[ROOM_CELLS], cr[ROOM_CELLS];
    int n = 0;
    for (int r = 1; r < rh - 1; r++)
        for (int c = 0; c < rw; c++)
        {
            if (t[r][c] != T_EMPTY) continue;
            if (used[r][c] || decoUsed[r][c]) continue;
            if (isDoorwayCell(c, r, rw, rh, rex))
            {
                if (type != DECO_CHAIN) continue;
                if (!forceDoorChain && !doorChainAllowed(rx, ry, c, r)) continue;
            }
            if (floorReq)
            {
                if ((r > low) || (c < 1) || (c > rw - 2)) continue;
                if (!floorSupport(t[r + 1][c])) continue;
            }
            else
            {
                if (t[r - 1][c] != T_ROCK) continue;
                if (cornerReq)
                {
                    int wallL = (c > 0) && (t[r][c - 1] == T_ROCK);
                    int wallR = (c < rw - 1) && (t[r][c + 1] == T_ROCK);
                    if (!wallL && !wallR) continue;
                }
                if (hangReq)
                {
                    if ((r + 1 >= rh - 1) || (t[r + 1][c] != T_EMPTY)) continue;
                    if (used[r + 1][c] || decoUsed[r + 1][c]) continue;
                    int nearClimb = 0;
                    for (int k = c - 1; k <= c + 1; k++)
                    {
                        if ((k < 0) || (k >= rw)) continue;
                        if (columnHasClimb(t, rw, rh, k)) { nearClimb = 1; break; }
                    }
                    if (nearClimb) continue;
                }
            }
            cc[n] = (unsigned char)c; cr[n] = (unsigned char)r; n++;
        }
    if (n <= 0) return 0;
    int k = (int)(h % (unsigned int)n);
    int c = cc[k], r = cr[k];
    int var = 0;
    switch (type)
    {
        case DECO_VINE: var = (int)(h & 1u); break;
        case DECO_SKEL: var = (int)(h & 1u); break;
        case DECO_POTSH: var = (int)(h % 2u); break;
        case DECO_SKULL: var = (int)(h % 2u); break;
        case DECO_COBWEB: var = (int)(h % 2u); break;
        default: var = (int)(h % 3u); break;
    }
    outAddDeco(out, gx + c, gy + r, type, var);
    decoUsed[r][c] = 1;
    if (floorReq) used[r][c] = 1;
    if (hangReq) decoUsed[r + 1][c] = 1;
    return 1;
}

/* Populate a room's deterministic collectibles/lights/decor/drips into tiles + RoomOut.
 * Counts come from RoomManifest (exact); placement guarantees the manifest count. */
static int themedDecoPick(int theme, int role, int sel)
{
    static const int themeChoices[THEME_COUNT][3] = {
        { DECO_VINE, DECO_GRASS, DECO_COBWEB },
        { DECO_MUSHROOM, DECO_MUSHROOM, DECO_ROCK },
        { DECO_CRYSTAL, DECO_ROCK, DECO_MUSHROOM },
        { DECO_CRATE, DECO_BARREL, DECO_BANNER },
        { DECO_SKULL, DECO_BONES, DECO_CHAIN },
        { DECO_CHAIN, DECO_CRATE, DECO_SKULL }
    };
    static const int roleChoices[ROOM_ROLE_COUNT][3] = {
        { DECO_CHEST, DECO_SKEL, DECO_CRATE },
        { DECO_GRASS, DECO_ROCK, DECO_VINE },
        { DECO_CRATE, DECO_BANNER, DECO_BARREL },
        { DECO_CHAIN, DECO_HANGROPE, DECO_ROCK },
        { DECO_CRATE, DECO_BARREL, DECO_SKULL },
        { DECO_SKULL, DECO_BONES, DECO_GRASS },
        { DECO_CHEST, DECO_BOTTLE, DECO_BOOK },
        { DECO_BANNER, DECO_CHAIN, DECO_CRYSTAL },
        { DECO_COBWEB, DECO_CHAIN, DECO_GRASS },
        { DECO_BOOK, DECO_BOTTLE, DECO_BANNER },
        { DECO_ROCK, DECO_CRATE, DECO_CHAIN }
    };
    if (sel < 0) return -1;
    if (sel < 35) return themeChoices[(theme % THEME_COUNT)][sel % 3];
    if (sel < 60) return roleChoices[(role % ROOM_ROLE_COUNT)][sel % 3];
    return -1;
}

static void roomPopulate(int rx, int ry, unsigned char t[ROOM_H_MAX][ROOM_W_MAX], RoomOut *out)
{
    int rw = roomW(rx), rh = roomH(ry);
    int low = rh - 3;
    int gx = roomOriginX(rx), gy = roomOriginY(ry);
    int roomIdx = ry*g_game.gridW + rx;
    RoomManifest mf = roomManifestFor(rx, ry);
    unsigned int seed = genSeedValue();
    unsigned int rhash = hash32(seed ^ ((unsigned int)roomIdx*2654435761u) ^ 0xD3C0B17u);
    unsigned char used[ROOM_H_MAX][ROOM_W_MAX];
    unsigned char decoUsed[ROOM_H_MAX][ROOM_W_MAX];
    memset(used, 0, sizeof(used));
    memset(decoUsed, 0, sizeof(decoUsed));
    if (roomIdx == 0) used[low][1] = 1;

    unsigned char cc[ROOM_CELLS], cr[ROOM_CELLS];
    int cn = 0;
    for (int r = 1; r <= low; r++)
        for (int c = 1; c <= rw - 2; c++)
        {
            if (t[r][c] != T_EMPTY) continue;
            if (!floorSupport(t[r + 1][c])) continue;
            cc[cn] = (unsigned char)c; cr[cn] = (unsigned char)r; cn++;
        }

    if (roomIdx == 0)
    {
        int placed = 0;
        for (int k = 0; k < cn; k++)
            if ((cc[k] == 5) && (cr[k] == low))
            {
                outAddChick(out, rx, ry, 5, low);
                used[low][5] = 1;
                placed = 1;
            }
        if (!placed && cn > 0)
        {
            int k = (int)(rhash % (unsigned int)cn);
            outAddChick(out, rx, ry, cc[k], cr[k]);
            used[cr[k]][cc[k]] = 1;
        }
        for (int k = 0; k < cn; k++)
            if ((cc[k] == 3) && (cr[k] == low) && !used[low][3])
            {
                outAddPotion(out, rx, ry, 3, low);
                used[low][3] = 1;
                break;
            }
    }
    else
    {
        for (int want = 0; want < mf.chickN; want++)
        {
            int pick = -1, avail = 0;
            for (int k = 0; k < cn; k++) if (!used[cr[k]][cc[k]]) avail++;
            if (avail <= 0) break;
            int target = (int)((rhash + (unsigned int)want*97u) % (unsigned int)avail);
            int seen = 0;
            for (int k = 0; k < cn; k++)
            {
                if (used[cr[k]][cc[k]]) continue;
                if (seen == target) { pick = k; break; }
                seen++;
            }
            if (pick < 0) break;
            outAddChick(out, rx, ry, cc[pick], cr[pick]);
            used[cr[pick]][cc[pick]] = 1;
        }
        for (int want = 0; want < mf.potionN; want++)
        {
            int pick = -1, avail = 0;
            for (int k = 0; k < cn; k++) if (!used[cr[k]][cc[k]]) avail++;
            if (avail <= 0) break;
            int target = (int)((rhash + 0x51u) % (unsigned int)avail);
            int seen = 0;
            for (int k = 0; k < cn; k++)
            {
                if (used[cr[k]][cc[k]]) continue;
                if (seen == target) { pick = k; break; }
                seen++;
            }
            if (pick < 0) break;
            outAddPotion(out, rx, ry, cc[pick], cr[pick]);
            used[cr[pick]][cc[pick]] = 1;
        }
        for (int want = 0; want < mf.extraPotN; want++)
        {
            int pick = -1, avail = 0;
            for (int k = 0; k < cn; k++) if (!used[cr[k]][cc[k]]) avail++;
            if (avail <= 0) break;
            int target = (int)((rhash + 0xA3u) % (unsigned int)avail);
            int seen = 0;
            for (int k = 0; k < cn; k++)
            {
                if (used[cr[k]][cc[k]]) continue;
                if (seen == target) { pick = k; break; }
                seen++;
            }
            if (pick < 0) break;
            t[cr[pick]][cc[pick]] = T_POT;
            used[cr[pick]][cc[pick]] = 1;
        }
    }

    /* lights: exact manifest budget, preserving type/variant variety and all spacing rules */
    if (roomIdx == 0)
    {
        int platRow = rh - 5;
        if (!columnHasClimb(t, rw, rh, 1) && outAddLight(out, gx + 1, gy + platRow, LIGHT_TORCH, -1, 0))
            used[platRow][1] = 1;
        if (!columnHasClimb(t, rw, rh, 5) && outAddLight(out, gx + 5, gy + 1, LIGHT_LAMP, 0, 0))
            used[1][5] = 1;
    }
    else
    {
        static const int lightTypes[5] = { LIGHT_TORCH, LIGHT_DECOTORCH, LIGHT_LAMP, LIGHT_FIRE, LIGHT_BRAZIER };
        for (int slot = 0; slot < mf.lightN; slot++)
        {
            unsigned int lh = hash32(seed ^ ((unsigned int)roomIdx*2654435761u) ^
                                     (0x11A70000u + (unsigned int)slot*7919u));
            int pref = (int)(lh % 5u);
            int placed = 0;
            for (int att = 0; att < 5 && !placed; att++)
            {
                int type = lightTypes[(pref + att) % 5];
                int variant = (type == LIGHT_DECOTORCH || type == LIGHT_BRAZIER)? (int)((lh >> 8) % 3u) : 0;
                if (placeRoomLight(rx, ry, t, used, out, type, variant, lh + (unsigned int)att*131u))
                    placed = 1;
            }
            (void)placed;
        }
    }

    /* decorations: room-0 fixed skeleton/chest inside the total budget, then exact fill */
    int placedDeco = 0;
    if (roomIdx == 0)
    {
        if (t[low][4] == T_EMPTY && !decoUsed[low][4] && floorSupport(t[low + 1][4]))
        {
            outAddDeco(out, gx + 4, gy + low, DECO_SKEL, 0);
            decoUsed[low][4] = 1; used[low][4] = 1; placedDeco++;
        }
        if ((rw - 2 >= 1) && t[low][rw - 2] == T_EMPTY && !decoUsed[low][rw - 2] &&
            floorSupport(t[low + 1][rw - 2]))
        {
            outAddDeco(out, gx + rw - 2, gy + low, DECO_CHEST, 0);
            decoUsed[low][rw - 2] = 1; used[low][rw - 2] = 1; placedDeco++;
        }
    }
    {
        static const int cats[18] = {
            DECO_VINE, DECO_GRASS, DECO_SKEL, DECO_CHEST, DECO_CRATE, DECO_BARREL,
            DECO_POTSH, DECO_CRYSTAL, DECO_MUSHROOM, DECO_SKULL, DECO_BONES, DECO_COBWEB,
            DECO_ROCK, DECO_BOTTLE, DECO_BOOK, DECO_BANNER, DECO_CHAIN, DECO_HANGROPE
        };
        int decoTheme = worldRoomTheme(rx, ry);
        int decoRole = roomRoleForAt(rx, ry);
        if (roomIdx != 0 && decoRole == ROOM_ROLE_TREASURE_VAULT && placedDeco < mf.decoN)
        {
            unsigned int hc = hash32(seed ^ ((unsigned int)roomIdx*2246822519u) ^ 0xC4E57024u);
            if (placeDecoCategory(rx, ry, t, used, decoUsed, out, DECO_CHEST, hc, 0)) placedDeco++;
        }
        while (placedDeco < mf.decoN)
        {
            unsigned int h = hash32(seed ^ ((unsigned int)roomIdx*2246822519u) ^
                                    (0xDEC00000u + (unsigned int)placedDeco*2654435761u));
            int base = (int)(h % 18u);
            int pref = themedDecoPick(decoTheme, decoRole, (int)((h >> 8) % 100u));
            if (pref >= 0) base = pref;
            int ok = 0;
            for (int att = 0; att < 18 && !ok; att++)
            {
                int type = cats[(base + att) % 18];
                unsigned int h2 = hash32(h ^ ((unsigned int)type*2654435761u) ^ 0x9E3779B9u);
                if (placeDecoCategory(rx, ry, t, used, decoUsed, out, type, h2, 0)) ok = 1;
            }
            if (!ok)
            {
                unsigned int hf = hash32(h ^ 0x0D00C4A1u);
                if (placeDecoCategory(rx, ry, t, used, decoUsed, out, DECO_CHAIN, hf, 1)) ok = 1;
            }
            if (!ok) break;
            placedDeco++;
        }
    }

    /* water drips: exact manifest budget from exposed rock undersides */
    {
        unsigned char dcol[ROOM_CELLS], drow[ROOM_CELLS];
        unsigned int dh[ROOM_CELLS];
        int dn = 0;
        for (int r = 0; r < rh - 1; r++)
            for (int c = 0; c < rw; c++)
            {
                if (t[r][c] != T_ROCK) continue;
                if (t[r + 1][c] != T_EMPTY) continue;
                int lr2 = r + 1;
                while ((lr2 < rh) && (t[lr2][c] != T_ROCK) && (t[lr2][c] != T_PLAT)) lr2++;
                if (lr2 >= rh) continue;
                float y0w = (float)(gy + r + 1)*TILE + 2.0f;
                float landY = (float)(gy + lr2)*TILE;
                if ((landY - y0w) < 22.0f) continue;
                unsigned int h = hash32(seed ^ ((unsigned int)(gx + c)*2654435761u) ^
                                        ((unsigned int)(gy + r)*2246822519u) ^ 0x77u);
                dcol[dn] = (unsigned char)c; drow[dn] = (unsigned char)r; dh[dn] = h; dn++;
            }
        unsigned char chosen[ROOM_CELLS];
        memset(chosen, 0, sizeof(chosen));
        int placedDrip = 0;
        int forceIdx = 0;
        if (roomIdx == 0)
        {
            for (int k = 0; k < dn && placedDrip < mf.dripN; k++)
            {
                int r = drow[k], c = dcol[k];
                if ((r == 0) && ((c == 1) || (c == 4) || (c == 5)))
                {
                    int lr2 = r + 1;
                    while ((lr2 < rh) && (t[lr2][c] != T_ROCK) && (t[lr2][c] != T_PLAT)) lr2++;
                    float y0w = (float)(gy + r + 1)*TILE + 2.0f;
                    float landY = (float)(gy + lr2)*TILE;
                    float x = (float)(gx + c)*TILE + 2.0f + (float)((dh[k] >> 8) & 7u);
                    float fallT = sqrtf(2.0f*(landY - y0w)/380.0f);
                    outAddDrip(out, x, y0w, landY, fallT, 1.8f, 0.6f*(float)forceIdx);
                    forceIdx++;
                    chosen[k] = 1;
                    placedDrip++;
                }
            }
        }
        RRng drng;
        roomSeedFor(roomIdx, 31, &drng);
        int guard = 0;
        while (placedDrip < mf.dripN && dn > 0 && guard < dn*4)
        {
            guard++;
            int k = (int)(rrnd(&drng) % (unsigned int)dn);
            if (chosen[k]) continue;
            int r = drow[k], c = dcol[k];
            int lr2 = r + 1;
            while ((lr2 < rh) && (t[lr2][c] != T_ROCK) && (t[lr2][c] != T_PLAT)) lr2++;
            float y0w = (float)(gy + r + 1)*TILE + 2.0f;
            float landY = (float)(gy + lr2)*TILE;
            float x = (float)(gx + c)*TILE + 2.0f + (float)((dh[k] >> 8) & 7u);
            float fallT = sqrtf(2.0f*(landY - y0w)/380.0f);
            float period = 1.2f + 1.0f*((float)((dh[k] >> 12) & 0xFFu)/255.0f);
            float phase = (float)((dh[k] >> 20) & 0xFFu)/255.0f*period;
            outAddDrip(out, x, y0w, landY, fallT, period, phase);
            chosen[k] = 1;
            placedDrip++;
        }
    }
}

/* ---------------- sprint 024: cavern shaping + validation ------------------------------ */
static int roomShapeConnectivityOk(int rx, int ry, const unsigned char t[ROOM_H_MAX][ROOM_W_MAX])
{
    int w = roomW(rx), h = roomH(ry), sx = w/2 - 1;
    unsigned char ex = roomFinalExitsFor(genSeedValue(), g_game.gridW, g_game.gridH, rx, ry);
    unsigned char vis[ROOM_CELLS];
    int q[ROOM_CELLS];
    memset(vis, 0, sizeof(vis));
    int sc = 1, sr = h - 3;
    if (t[sr][sc] == T_ROCK)
    {
        sc = -1;
        for (int r = 1; r < h - 1 && sc < 0; r++)
            for (int c = 1; c < w - 1 && sc < 0; c++)
                if (t[r][c] != T_ROCK) { sc = c; sr = r; }
        if (sc < 0) return 0;
    }
    int qh = 0, qt = 0;
    vis[sr*ROOM_W_MAX + sc] = 1;
    q[qt++] = sr*ROOM_W_MAX + sc;
    while (qh < qt)
    {
        int idx = q[qh++];
        int r = idx / ROOM_W_MAX, c = idx % ROOM_W_MAX;
        int dr[4] = { -1, 1, 0, 0 };
        int dc[4] = { 0, 0, -1, 1 };
        for (int d = 0; d < 4; d++)
        {
            int nr = r + dr[d], nc = c + dc[d];
            if ((nr < 0) || (nc < 0) || (nr >= h) || (nc >= w)) continue;
            if (t[nr][nc] == T_ROCK) continue;
            int ni = nr*ROOM_W_MAX + nc;
            if (vis[ni]) continue;
            vis[ni] = 1;
            q[qt++] = ni;
        }
    }
    int door1 = h - 3;
    if (ex & EX_L)
    {
        if ((t[door1][0] == T_ROCK) || !vis[door1*ROOM_W_MAX + 0]) return 0;
    }
    if (ex & EX_R)
    {
        if ((t[door1][w - 1] == T_ROCK) || !vis[door1*ROOM_W_MAX + (w - 1)]) return 0;
    }
    if (ex & EX_U)
    {
        if (((sx + 1) >= w) || (t[1][sx] == T_ROCK) || !vis[1*ROOM_W_MAX + sx]) return 0;
    }
    if (ex & EX_D)
    {
        if (((sx + 1) >= w) || (t[h - 2][sx] == T_ROCK) || !vis[(h - 2)*ROOM_W_MAX + sx]) return 0;
    }
    return 1;
}

static int roomPopulationMatches(int rx, int ry, const unsigned char src[ROOM_H_MAX][ROOM_W_MAX])
{
    unsigned char t[ROOM_H_MAX][ROOM_W_MAX];
    memcpy(t, src, sizeof(t));
    RoomOut out;
    memset(&out, 0, sizeof(out));
    roomPopulate(rx, ry, t, &out);
    RoomManifest m = roomManifestFor(rx, ry);
    int w = roomW(rx), h = roomH(ry);
    int pots = 0;
    for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++)
            if (t[r][c] == T_POT) pots++;
    return (out.chickN == m.chickN) && (out.potionN == m.potionN) &&
           (out.lightN == m.lightN) && (out.decoN == m.decoN) &&
           (out.dripN == m.dripN) && (pots == m.potN);
}

static int shapeRoomTiles(int rx, int ry, int role, unsigned char t[ROOM_H_MAX][ROOM_W_MAX],
                          unsigned char ex)
{
    int w = roomW(rx), h = roomH(ry), sx = w/2 - 1;
    int roomIdx = ry*g_game.gridW + rx;
    unsigned int base = hash32(genSeedValue() ^ ((unsigned int)roomIdx*2654435761u) ^ 0x5A4E24u);
    int changed = 0;
    int noCarveTop = (ry == 0);
    for (int c = 1; c <= w - 2; c++)
    {
        if (colReserved(t, w, h, c, ex, sx)) continue;
        int hc = hash32(base ^ ((unsigned int)c*2654435761u) ^ 0xCE11108u);
        int wantCarve = ((hc & 15u) == 0u) || ((role == ROOM_ROLE_CORRIDOR) && ((hc & 7u) == 1u));
        if (wantCarve && !noCarveTop && (t[0][c] == T_ROCK) && (t[1][c] == T_EMPTY))
        {
            t[0][c] = T_EMPTY;
            changed = 1;
        }
        else
        {
            int wantBump = ((hc >> 4) & 15u) == 0u ||
                           ((role == ROOM_ROLE_CORRIDOR) && (((hc >> 4) & 3u) == 1u));
            if (wantBump && (t[1][c] == T_EMPTY))
            {
                t[1][c] = T_ROCK;
                changed = 1;
            }
        }
        if ((c >= 3) && (c <= w - 4))
        {
            int hf = hash32(base ^ 0xF100u ^ ((unsigned int)c*2246822519u));
            int allowStep = (role == ROOM_ROLE_QUIET_DARK) || (role == ROOM_ROLE_CORRIDOR) ||
                            (role == ROOM_ROLE_TREASURE_VAULT) || (role == ROOM_ROLE_GREAT_CAVERN) ||
                            (role == ROOM_ROLE_CHICK_NEST) || (role == ROOM_ROLE_SHRINE);
            if (allowStep && ((hf & 15u) == 0u) && (t[h - 2][c] == T_ROCK) && (t[h - 1][c] == T_ROCK) &&
                (t[h - 3][c] == T_EMPTY) && (t[h - 4][c] != T_POT))
            {
                t[h - 2][c] = T_EMPTY;
                changed = 1;
            }
            int pillP;
            if (role == ROOM_ROLE_GREAT_CAVERN) pillP = (((hf >> 4) & 15u) == 0u);
            else if (role == ROOM_ROLE_PLATFORM_GAUNTLET) pillP = (((hf >> 4) & 7u) == 0u);
            else if (role == ROOM_ROLE_CORRIDOR) pillP = 0;
            else pillP = (((hf >> 4) & 31u) == 0u);
            if (pillP && (t[h - 3][c] == T_EMPTY) && (t[h - 2][c] == T_ROCK) && (t[h - 4][c] == T_EMPTY))
            {
                int tall = (((hf >> 9) & 3u) == 0u) && (h >= 10);
                t[h - 3][c] = T_ROCK;
                if (tall) t[h - 4][c] = T_ROCK;
                changed = 1;
            }
        }
    }
    return changed;
}

/* ---------------- chunk store (memory-card backed optional cache) --------------------- */

static void chunkKeyFor(int ccx, int ccy, unsigned int *seed, unsigned int *key)
{
    *seed = hash32(genSeedValue() ^ (0x43484E4Bu * (unsigned int)CAVE_GENERATOR_VERSION));
    *key = (((unsigned int)ccy & 0xFFFFu) << 16) | ((unsigned int)ccx & 0xFFFFu);
}

#if CAVE_CHUNK_STORE
static unsigned int chunkCrc32(const unsigned char *p, int n)
{
    unsigned int crc = 0xFFFFFFFFu;
    for (int i = 0; i < n; i++)
    {
        crc ^= p[i];
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (unsigned int)(-(int)(crc & 1u)));
    }
    return ~crc;
}
#endif

#define CHUNK_STORE_HDR 20
#define CHUNK_STORE_BUF (CHUNK_STORE_HDR + CHUNK_TILES)

typedef struct {
    int valid;
    unsigned int seed, key;
    unsigned char tiles[CHUNK_TILES];
} PendingChunkWrite;
static PendingChunkWrite s_pending[4];
static int s_pendingNext = 0;

static int chunkStoreEnabled(void)
{
#if CAVE_CHUNK_STORE
    return hal_caps()->has_chunk_store != 0;
#else
    return 0;
#endif
}

static void chunkStoreQueueWrite(int ccx, int ccy, const unsigned char tiles[CHUNK_TILE_H][CHUNK_TILE_W])
{
    if (!chunkStoreEnabled()) return;
    PendingChunkWrite *p = &s_pending[s_pendingNext];
    s_pendingNext = (s_pendingNext + 1) & 3;
    chunkKeyFor(ccx, ccy, &p->seed, &p->key);
    p->valid = 1;
    memcpy(p->tiles, tiles, CHUNK_TILES);
}

static int chunkStoreReadBase(int ccx, int ccy, unsigned char out[CHUNK_TILE_H][CHUNK_TILE_W])
{
    if (!chunkStoreEnabled()) return 0;
#if CAVE_CHUNK_STORE
    unsigned int seed, key;
    chunkKeyFor(ccx, ccy, &seed, &key);
    unsigned char buf[CHUNK_STORE_BUF];
    memset(buf, 0, sizeof(buf));
    int n = hal_chunk_store_read(seed, key, buf, (int)sizeof(buf));
    if (n < CHUNK_STORE_BUF)
    {
        g_game.chunkCacheMiss++;
        return 0;
    }
    if ((buf[0] != 'C') || (buf[1] != 'V') || (buf[2] != 'C') || (buf[3] != 'K'))
    {
        g_game.chunkCacheMiss++;
        return 0;
    }
    unsigned int crc = (unsigned int)buf[4] | ((unsigned int)buf[5] << 8) |
                       ((unsigned int)buf[6] << 16) | ((unsigned int)buf[7] << 24);
    unsigned int hseed = (unsigned int)buf[8] | ((unsigned int)buf[9] << 8) |
                         ((unsigned int)buf[10] << 16) | ((unsigned int)buf[11] << 24);
    unsigned int hkey = (unsigned int)buf[12] | ((unsigned int)buf[13] << 8) |
                        ((unsigned int)buf[14] << 16) | ((unsigned int)buf[15] << 24);
    unsigned int hlen = (unsigned int)buf[16] | ((unsigned int)buf[17] << 8) |
                        ((unsigned int)buf[18] << 16) | ((unsigned int)buf[19] << 24);
    if ((hseed != seed) || (hkey != key) || (hlen != CHUNK_TILES) ||
        (crc != chunkCrc32(buf + CHUNK_STORE_HDR, CHUNK_TILES)))
    {
        g_game.chunkCacheMiss++;
        return 0;
    }
    memcpy(out, buf + CHUNK_STORE_HDR, CHUNK_TILES);
    g_game.chunkCacheHit++;
    return 1;
#else
    (void)ccx; (void)ccy; (void)out;
    return 0;
#endif
}

void worldFlushChunkStore(void)
{
#if CAVE_CHUNK_STORE
    if (chunkStoreEnabled())
    {
        for (int i = 0; i < 4; i++)
        {
            PendingChunkWrite *p = &s_pending[i];
            if (!p->valid) continue;
            unsigned char buf[CHUNK_STORE_BUF];
            memset(buf, 0, sizeof(buf));
            buf[0] = 'C'; buf[1] = 'V'; buf[2] = 'C'; buf[3] = 'K';
            unsigned int crc = chunkCrc32(p->tiles, CHUNK_TILES);
            buf[4] = (unsigned char)(crc & 0xFFu); buf[5] = (unsigned char)((crc >> 8) & 0xFFu);
            buf[6] = (unsigned char)((crc >> 16) & 0xFFu); buf[7] = (unsigned char)((crc >> 24) & 0xFFu);
            buf[8] = (unsigned char)(p->seed & 0xFFu); buf[9] = (unsigned char)((p->seed >> 8) & 0xFFu);
            buf[10] = (unsigned char)((p->seed >> 16) & 0xFFu); buf[11] = (unsigned char)((p->seed >> 24) & 0xFFu);
            buf[12] = (unsigned char)(p->key & 0xFFu); buf[13] = (unsigned char)((p->key >> 8) & 0xFFu);
            buf[14] = (unsigned char)((p->key >> 16) & 0xFFu); buf[15] = (unsigned char)((p->key >> 24) & 0xFFu);
            buf[16] = (unsigned char)(CHUNK_TILES & 0xFFu); buf[17] = (unsigned char)((CHUNK_TILES >> 8) & 0xFFu);
            buf[18] = (unsigned char)((CHUNK_TILES >> 16) & 0xFFu); buf[19] = (unsigned char)((CHUNK_TILES >> 24) & 0xFFu);
            memcpy(buf + CHUNK_STORE_HDR, p->tiles, CHUNK_TILES);
            hal_chunk_store_write(p->seed, p->key, buf, (int)sizeof(buf));
            p->valid = 0;
        }
        hal_chunk_store_flush();
    }
#endif
    for (int i = 0; i < 4; i++) s_pending[i].valid = 0;
    s_pendingNext = 0;
}

/* ---------------- chunk base/load/window ----------------------------------------------- */

/* Chunk-base build hook (sprint 024 runs cluster/chamber shaping on this 2x2 canvas). */
static void buildChunkBaseTiles(int ccx, int ccy, unsigned char out[CHUNK_TILE_H][CHUNK_TILE_W])
{
    memset(out, 0, CHUNK_TILES);
    int ox = chunkOriginX(ccx), oy = chunkOriginY(ccy);
    for (int rry = 0; rry < CHUNK_ROOMS_Y; rry++)
        for (int rrx = 0; rrx < CHUNK_ROOMS_X; rrx++)
        {
            int rx = ccx*CHUNK_ROOMS_X + rrx;
            int ry = ccy*CHUNK_ROOMS_Y + rry;
            if ((rx >= g_game.gridW) || (ry >= g_game.gridH)) continue;
            int rw = roomW(rx), rh = roomH(ry);
            unsigned char rt[ROOM_H_MAX][ROOM_W_MAX];
            buildRoomBase(rx, ry, rt);
            int dx = roomOriginX(rx) - ox;
            int dy = roomOriginY(ry) - oy;
            for (int y = 0; y < rh; y++)
                for (int x = 0; x < rw; x++)
                    out[dy + y][dx + x] = rt[y][x];
        }
#if CAVE_ROOM_SHAPES
    static unsigned int s_shapeWarnSeed = 0;
    for (int rry = 0; rry < CHUNK_ROOMS_Y; rry++)
        for (int rrx = 0; rrx < CHUNK_ROOMS_X; rrx++)
        {
            int rx = ccx*CHUNK_ROOMS_X + rrx;
            int ry = ccy*CHUNK_ROOMS_Y + rry;
            if ((rx >= g_game.gridW) || (ry >= g_game.gridH)) continue;
            int roomIdx = ry*g_game.gridW + rx;
            int role = roomRoleForAt(rx, ry);
            if ((roomIdx == 0) || (role == ROOM_ROLE_START) || (role == ROOM_ROLE_RUIN_HALL)) continue;
            int rw = roomW(rx), rh = roomH(ry);
            int dx = roomOriginX(rx) - ox;
            int dy = roomOriginY(ry) - oy;
            unsigned char rt[ROOM_H_MAX][ROOM_W_MAX];
            memset(rt, 0, sizeof(rt));
            for (int y = 0; y < rh; y++)
                for (int x = 0; x < rw; x++)
                    rt[y][x] = out[dy + y][dx + x];
            unsigned char ex = roomFinalExitsFor(genSeedValue(), g_game.gridW, g_game.gridH, rx, ry);
            int changed = shapeRoomTiles(rx, ry, role, rt, ex);
            if (!changed) continue;
            fixRoomAnchors(rx, ry, rt, ex);
            int ok = roomShapeConnectivityOk(rx, ry, rt);
            if (ok) ok = roomPopulationMatches(rx, ry, rt);
            if (!ok)
            {
                unsigned int gs = genSeedValue();
                if (s_shapeWarnSeed != gs)
                {
                    s_shapeWarnSeed = gs;
                    caveLogSpool(LOG_WARNING, "CAVE shape fallback room=%d", roomIdx);
                }
                continue;
            }
            for (int y = 0; y < rh; y++)
                for (int x = 0; x < rw; x++)
                    out[dy + y][dx + x] = rt[y][x];
        }
#endif
}

static void chunkBuildBase(int ccx, int ccy, unsigned char out[CHUNK_TILE_H][CHUNK_TILE_W])
{
    buildChunkBaseTiles(ccx, ccy, out);
}

static void prefetchTake(int ccx, int ccy, unsigned char out[CHUNK_TILE_H][CHUNK_TILE_W], int *found)
{
    *found = 0;
    for (int i = 0; i < CHUNK_PREFETCH_SLOTS; i++)
    {
        CavePrefetchChunk *p = &g_game.prefetch[i];
        if (!p->valid || (p->cx != ccx) || (p->cy != ccy)) continue;
        memcpy(out, p->tiles, CHUNK_TILES);
        p->valid = 0;
        *found = 1;
        return;
    }
}

int worldRoomVerifyManifest(int rx, int ry)
{
    if ((rx < 0) || (ry < 0) || (rx >= g_game.gridW) || (ry >= g_game.gridH)) return 0;
    int ccx = rx / CHUNK_ROOMS_X, ccy = ry / CHUNK_ROOMS_Y;
    unsigned char base[CHUNK_TILE_H][CHUNK_TILE_W];
    chunkBuildBase(ccx, ccy, base);
    int ox = chunkOriginX(ccx), oy = chunkOriginY(ccy);
    int rw = roomW(rx), rh = roomH(ry);
    int dx = roomOriginX(rx) - ox, dy = roomOriginY(ry) - oy;
    unsigned char t[ROOM_H_MAX][ROOM_W_MAX];
    memset(t, 0, sizeof(t));
    for (int y = 0; y < rh; y++)
        for (int x = 0; x < rw; x++)
            t[y][x] = base[dy + y][dx + x];
    RoomOut out;
    memset(&out, 0, sizeof(out));
    roomPopulate(rx, ry, t, &out);
    RoomManifest m = roomManifestFor(rx, ry);
    int pots = 0;
    for (int r = 0; r < rh; r++)
        for (int c = 0; c < rw; c++)
            if (t[r][c] == T_POT) pots++;
    return (out.chickN == m.chickN) && (out.potionN == m.potionN) &&
           (out.lightN == m.lightN) && (out.decoN == m.decoN) &&
           (out.dripN == m.dripN) && (pots == m.potN);
}

/* ---------------- sparse delta LRU + write-behind journal ------------------------------ */
static unsigned int s_deltaSession = 0;
static unsigned int s_deltaSeq = 0;
#define DELTA_QN 16
typedef struct { unsigned int roomIdx; unsigned char masks[ROOM_DELTA_BYTES*3]; } DeltaPending;
static DeltaPending s_dq[DELTA_QN];
static int s_dqHead = 0, s_dqCount = 0;
static unsigned char s_journaled[(CAVE_MAX_ROOM_N + 7)/8];

static int deltaJournalEnabled(void)
{
#if CAVE_DELTA_JOURNAL
    return hal_caps()->has_delta_journal != 0;
#else
    return 0;
#endif
}

static void deltaJournalFlushOne(void)
{
    if (s_dqCount <= 0) return;
    DeltaPending *p = &s_dq[s_dqHead];
    if (deltaJournalEnabled())
        hal_delta_write(g_game.deltaTag, p->roomIdx, p->masks, ROOM_DELTA_BYTES*3);
    s_dqHead = (s_dqHead + 1) % DELTA_QN;
    s_dqCount--;
}

void worldDeltaFlushStep(void)
{
    deltaJournalFlushOne();
}

static void deltaEnqueue(DeltaSlot *s)
{
    if (!deltaJournalEnabled()) return;
    if (s_dqCount >= DELTA_QN) deltaJournalFlushOne();
    int idx = (s_dqHead + s_dqCount) % DELTA_QN;
    s_dq[idx].roomIdx = s->roomIdx;
    memcpy(s_dq[idx].masks, s->potBroken, ROOM_DELTA_BYTES);
    memcpy(s_dq[idx].masks + ROOM_DELTA_BYTES, s->chickTaken, ROOM_DELTA_BYTES);
    memcpy(s_dq[idx].masks + 2*ROOM_DELTA_BYTES, s->potionTaken, ROOM_DELTA_BYTES);
    s_dqCount++;
    if (s->roomIdx < CAVE_MAX_ROOM_N)
        s_journaled[s->roomIdx >> 3] |= (unsigned char)(1u << (s->roomIdx & 7));
}

static DeltaSlot *deltaSlotFor(unsigned int roomIdx)
{
    if (roomIdx >= (unsigned int)g_game.roomCount) return NULL;
    for (int i = 0; i < CAVE_DELTA_SLOTS; i++)
    {
        DeltaSlot *sl = &g_game.deltaSlots[i];
        if (sl->valid && (sl->roomIdx == roomIdx))
        {
            sl->lastUse = ++g_game.deltaClock;
            return sl;
        }
    }
    DeltaSlot *slot = NULL;
    for (int i = 0; i < CAVE_DELTA_SLOTS; i++)
        if (!g_game.deltaSlots[i].valid) { slot = &g_game.deltaSlots[i]; break; }
    if (slot == NULL)
    {
        unsigned int oldest = 0xFFFFFFFFu;
        for (int i = 0; i < CAVE_DELTA_SLOTS; i++)
            if (g_game.deltaSlots[i].lastUse < oldest)
            {
                oldest = g_game.deltaSlots[i].lastUse;
                slot = &g_game.deltaSlots[i];
            }
        if ((slot != NULL) && slot->dirty) deltaEnqueue(slot);
    }
    if (slot == NULL) return NULL;
    memset(slot, 0, sizeof(*slot));
    slot->valid = 1;
    slot->roomIdx = roomIdx;
    slot->lastUse = ++g_game.deltaClock;
    if (deltaJournalEnabled() &&
        ((s_journaled[roomIdx >> 3] >> (roomIdx & 7)) & 1u))
    {
        unsigned char buf[ROOM_DELTA_BYTES*3];
        if (hal_delta_read(g_game.deltaTag, roomIdx, buf, (int)sizeof(buf)) == (int)sizeof(buf))
        {
            memcpy(slot->potBroken, buf, ROOM_DELTA_BYTES);
            memcpy(slot->chickTaken, buf + ROOM_DELTA_BYTES, ROOM_DELTA_BYTES);
            memcpy(slot->potionTaken, buf + 2*ROOM_DELTA_BYTES, ROOM_DELTA_BYTES);
        }
    }
    return slot;
}

DeltaSlot *worldDeltaSlotPeek(unsigned int roomIdx)
{
    return deltaSlotFor(roomIdx);
}

static void worldDeltaReset(void)
{
    memset(g_game.deltaSlots, 0, sizeof(g_game.deltaSlots));
    memset(s_journaled, 0, sizeof(s_journaled));
    memset(s_dq, 0, sizeof(s_dq));
    s_dqHead = 0;
    s_dqCount = 0;
    if (s_deltaSession == 0)
    {
        unsigned int t = (unsigned int)((long long)(GetTime()*1000000.0));
        s_deltaSession = hash32(t ^ (unsigned int)(uintptr_t)&s_deltaSession ^ 0xD317A5u);
        if (s_deltaSession == 0) s_deltaSession = 1;
    }
    s_deltaSeq++;
    g_game.deltaTag = hash32(s_deltaSession ^ genSeedValue() ^
                             ((unsigned int)g_game.levelNo*2654435761u) ^
                             (s_deltaSeq*2246822519u));
    if (g_game.deltaTag == 0) g_game.deltaTag = 1;
    g_game.deltaClock = 0;
}

static int planLandmarkTaken(const LevelPlan *p, int rx, int ry)
{
    for (int i = 0; i < (int)p->landmarkN; i++)
        if ((p->landmarks[i].rx == rx) && (p->landmarks[i].ry == ry)) return 1;
    return 0;
}

static void planLandmarkAdd(LevelPlan *p, int rx, int ry, int kind)
{
    if (p->landmarkN >= LEVEL_PLAN_LANDMARKS) return;
    if (planLandmarkTaken(p, rx, ry)) return;
    int i = p->landmarkN++;
    p->landmarks[i].rx = (short)rx;
    p->landmarks[i].ry = (short)ry;
    p->landmarks[i].kind = (unsigned char)kind;
}

static void levelPlanInit(void)
{
    LevelPlan *p = &g_game.levelPlan;
    memset(p, 0, sizeof(*p));
    unsigned int gs = genSeedValue();
    p->seed = gs;
    p->primaryTheme = (unsigned char)primaryThemeFor(gs, g_game.levelNo);
    p->landmarkN = 0;
    int gw = g_game.gridW, gh = g_game.gridH;
    if ((gw <= 0) || (gh <= 0)) return;

    /* 1) one eligible GREAT_CAVERN merged cluster */
    int cgx = g_game.chunkGridW, cgy = g_game.chunkGridH;
    if (cgx > 0 && cgy > 0)
    {
        for (int i = 0; i < 2048; i++)
        {
            unsigned int h = hash32(gs ^ (0x1A4D0000u + (unsigned int)i*2654435761u));
            int ccx = (int)(h % (unsigned int)cgx);
            int ccy = (int)((h >> 11) % (unsigned int)cgy);
            int bits = clusterBitsFor(gs, gw, gh, ccx, ccy);
            if (!bits) continue;
            int row = 0;
            while (row < CHUNK_ROOMS_Y && !(bits & (1 << row))) row++;
            if (row >= CHUNK_ROOMS_Y) continue;
            int rx = ccx*CHUNK_ROOMS_X, ry = ccy*CHUNK_ROOMS_Y + row;
            if ((rx >= 0) && (ry >= 0) && (rx < gw) && (ry < gh))
            {
                planLandmarkAdd(p, rx, ry, LANDMARK_GREAT_CAVERN);
                break;
            }
        }
    }

    /* 2) landmark scan for dead-end treasure, shrine, and themed landmark (hash/bounded) */
    long long total = (long long)gw*gh;
    int scanN = (total <= 4096)? (int)total : 2048;
    int wantKind[3] = { LANDMARK_TREASURE, LANDMARK_SHRINE, LANDMARK_THEMED };
    for (int wi = 0; wi < 3; wi++)
    {
        int kind = wantKind[wi];
        int bestScore = -1, bestRx = -1, bestRy = -1;
        for (int i = 0; i < scanN; i++)
        {
            int rx, ry;
            if (total <= 4096)
            {
                rx = i % gw; ry = i / gw;
            }
            else
            {
                unsigned int h = hash32(gs ^ (0x24A00000u + (unsigned int)(wi*7919 + i)*2246822519u));
                rx = (int)(h % (unsigned int)gw);
                ry = (int)((h >> 13) % (unsigned int)gh);
            }
            if ((rx == 0) && (ry == 0)) continue;
            if (planLandmarkTaken(p, rx, ry)) continue;
            if (roomIsMergedPair(rx, ry)) continue;
            unsigned char ex = roomFinalExitsFor(gs, gw, gh, rx, ry);
            int deg = 0;
            if (ex & EX_L) deg++;
            if (ex & EX_R) deg++;
            if (ex & EX_U) deg++;
            if (ex & EX_D) deg++;
            if (kind == LANDMARK_TREASURE)
            {
                if (deg > 1) continue;
            }
            else if (kind == LANDMARK_SHRINE)
            {
                if (deg < 2) continue;
            }
            else
            {
                if (deg > 2) continue;
            }
            int score = (rx + ry)*4 + (int)(hash32(gs ^ ((unsigned int)(rx*73856093) ^
                        (unsigned int)(ry*19349663) ^ (unsigned int)(kind*97)) ) & 15u);
            if (score > bestScore) { bestScore = score; bestRx = rx; bestRy = ry; }
        }
        if (bestRx >= 0) planLandmarkAdd(p, bestRx, bestRy, kind);
    }
}

static void chunkAddPotionEntity(CaveChunk *ch, Pickup *p)
{
    if (ch->potionN >= CHUNK_POTION_MAX) { noteChunkOverflow("chunk-potion"); return; }
    ch->potions[ch->potionN++] = *p;
}

static void chunkLoad(int slot, int ccx, int ccy)
{
    CaveChunk *ch = &g_game.chunks[slot];
    memset(ch, 0, sizeof(*ch));
    ch->cx = ccx; ch->cy = ccy;
    ch->valid = 1; ch->inWindow = 1;
    ch->stamp = ++g_game.chunkStamp;

    unsigned char base[CHUNK_TILE_H][CHUNK_TILE_W];
    int found = 0;
    prefetchTake(ccx, ccy, base, &found);
    if (!found && chunkStoreReadBase(ccx, ccy, base)) found = 1;
    if (!found)
    {
        chunkBuildBase(ccx, ccy, base);
        g_game.chunkGenCount++;
        chunkStoreQueueWrite(ccx, ccy, base);
    }
    memcpy(ch->baseTiles, base, CHUNK_TILES);
    int ox = chunkOriginX(ccx), oy = chunkOriginY(ccy);

    for (int rry = 0; rry < CHUNK_ROOMS_Y; rry++)
        for (int rrx = 0; rrx < CHUNK_ROOMS_X; rrx++)
        {
            int rx = ccx*CHUNK_ROOMS_X + rrx;
            int ry = ccy*CHUNK_ROOMS_Y + rry;
            if ((rx >= g_game.gridW) || (ry >= g_game.gridH)) continue;
            int rw = roomW(rx), rh = roomH(ry);
            int dx = roomOriginX(rx) - ox;
            int dy = roomOriginY(ry) - oy;
            int roomIdx = ry*g_game.gridW + rx;
            DeltaSlot *rd = deltaSlotFor((unsigned int)roomIdx);
            if (rd == NULL) continue;
            unsigned char rt[ROOM_H_MAX][ROOM_W_MAX];
            memset(rt, 0, sizeof(rt));
            for (int y = 0; y < rh; y++)
                for (int x = 0; x < rw; x++)
                    rt[y][x] = base[dy + y][dx + x];
            RoomOut out;
            memset(&out, 0, sizeof(out));
            roomPopulate(rx, ry, rt, &out);

            for (int r = 0; r < rh; r++)
                for (int c = 0; c < rw; c++)
                {
                    int cell = cellOf(c, r);
                    unsigned char t = rt[r][c];
                    if ((t == T_POT) && roomDeltaGet(rd->potBroken, cell))
                    {
                        int gc = roomOriginX(rx) + c, gr = roomOriginY(ry) + r;
                        t = T_EMPTY;
                        if (worldPotDropRule(gc, gr) && !roomDeltaGet(rd->potionTaken, cell))
                        {
                            Pickup p;
                            p.x = (float)gc*TILE + TILE*0.5f;
                            p.y = (float)(gr + 1)*TILE;
                            p.roomIdx = (unsigned int)roomIdx;
                            p.cell = (unsigned char)cell;
                            p.taken = 0;
                            chunkAddPotionEntity(ch, &p);
                        }
                    }
                    ch->tiles[dy + r][dx + c] = t;
                }
            for (int i = 0; i < out.chickN; i++)
            {
                Pickup *p = &out.chicks[i];
                if (g_game.chicksAllCollected) continue;
                if (roomDeltaGet(rd->chickTaken, p->cell)) continue;
                if (ch->chickN >= CHUNK_CHICK_MAX) { noteChunkOverflow("chunk-chick"); continue; }
                ch->chicks[ch->chickN++] = *p;
            }
            for (int i = 0; i < out.potionN; i++)
            {
                Pickup *p = &out.potions[i];
                if (roomDeltaGet(rd->potionTaken, p->cell)) continue;
                chunkAddPotionEntity(ch, p);
            }
            for (int i = 0; i < out.lightN; i++)
            {
                if (ch->lightN >= CHUNK_LIGHT_MAX) { noteChunkOverflow("chunk-light"); break; }
                ch->lights[ch->lightN++] = out.lights[i];
            }
            for (int i = 0; i < out.decoN; i++)
            {
                if (ch->decoN >= CHUNK_DECO_MAX) { noteChunkOverflow("chunk-deco"); break; }
                ch->decos[ch->decoN++] = out.decos[i];
            }
            for (int i = 0; i < out.dripN; i++)
            {
                if (ch->dripN >= CHUNK_DRIP_MAX) { noteChunkOverflow("chunk-drip"); break; }
                ch->drips[ch->dripN++] = out.drips[i];
            }
        }
}

static void prefetchStep(float px, float py)
{
    int tileX = (int)floorf(px/TILE);
    int tileY = (int)floorf(py/TILE);
    if (tileX < 0) tileX = 0;
    if (tileY < 0) tileY = 0;
    if (tileX >= g_game.worldW) tileX = g_game.worldW - 1;
    if (tileY >= g_game.worldH) tileY = g_game.worldH - 1;
    int ccx = g_game.chunkCx, ccy = g_game.chunkCy;
    int lx = tileX - chunkOriginX(ccx);
    int ly = tileY - chunkOriginY(ccy);
    int cw = worldChunkTileW(ccx), chh = worldChunkTileH(ccy);
    int targets[4][2];
    int nt = 0;
    if (lx < CHUNK_PREFETCH_TILES) { targets[nt][0] = ccx - 2; targets[nt][1] = ccy; nt++; }
    else if (lx >= cw - CHUNK_PREFETCH_TILES) { targets[nt][0] = ccx + 2; targets[nt][1] = ccy; nt++; }
    if (ly < CHUNK_PREFETCH_TILES) { targets[nt][0] = ccx; targets[nt][1] = ccy - 2; nt++; }
    else if (ly >= chh - CHUNK_PREFETCH_TILES) { targets[nt][0] = ccx; targets[nt][1] = ccy + 2; nt++; }
    for (int ti = 0; ti < nt; ti++)
    {
        int cx = targets[ti][0], cy = targets[ti][1];
        if ((cx < 0) || (cy < 0) || (cx >= g_game.chunkGridW) || (cy >= g_game.chunkGridH)) continue;
        int have = 0;
        for (int i = 0; i < CHUNK_ACTIVE_N; i++)
            if (g_game.chunks[i].valid && (g_game.chunks[i].cx == cx) && (g_game.chunks[i].cy == cy)) { have = 1; break; }
        if (have) continue;
        for (int i = 0; i < CHUNK_PREFETCH_SLOTS; i++)
            if (g_game.prefetch[i].valid && (g_game.prefetch[i].cx == cx) && (g_game.prefetch[i].cy == cy)) { have = 1; break; }
        if (have) continue;
        int slot = -1;
        for (int i = 0; i < CHUNK_PREFETCH_SLOTS; i++)
            if (!g_game.prefetch[i].valid) { slot = i; break; }
        if (slot < 0)
        {
            unsigned int bestStamp = 0xFFFFFFFFu;
            for (int i = 0; i < CHUNK_PREFETCH_SLOTS; i++)
                if (g_game.prefetch[i].stamp < bestStamp) { bestStamp = g_game.prefetch[i].stamp; slot = i; }
        }
        if (slot < 0) break;
        CavePrefetchChunk *p = &g_game.prefetch[slot];
        unsigned char base[CHUNK_TILE_H][CHUNK_TILE_W];
        int hit = 0;
#if CAVE_CHUNK_STORE
        hit = chunkStoreReadBase(cx, cy, base);
#else
        (void)hit;
#endif
        if (!hit)
        {
            chunkBuildBase(cx, cy, base);
            g_game.chunkGenCount++;
            chunkStoreQueueWrite(cx, cy, base);
        }
        memcpy(p->tiles, base, CHUNK_TILES);
        p->cx = cx; p->cy = cy; p->valid = 1;
        p->stamp = ++g_game.chunkStamp;
        break;   /* at most one prefetch per tick */
    }
}

void worldUpdateStreaming(float px, float py)
{
    if (g_game.chunkGridW <= 0 || g_game.chunkGridH <= 0) return;
    int tileX = (int)floorf(px/TILE);
    int tileY = (int)floorf(py/TILE);
    if (tileX < 0) tileX = 0;
    if (tileY < 0) tileY = 0;
    if (tileX >= g_game.worldW) tileX = g_game.worldW - 1;
    if (tileY >= g_game.worldH) tileY = g_game.worldH - 1;
    int ncx = worldRoomColOfTile(tileX) / CHUNK_ROOMS_X;
    int ncy = worldRoomRowOfTile(tileY) / CHUNK_ROOMS_Y;
    if (ncx < 0) ncx = 0;
    if (ncy < 0) ncy = 0;
    if (ncx >= g_game.chunkGridW) ncx = g_game.chunkGridW - 1;
    if (ncy >= g_game.chunkGridH) ncy = g_game.chunkGridH - 1;
    int needSlide = (ncx != g_game.chunkCx) || (ncy != g_game.chunkCy) || (g_game.activeMap[4] < 0);
    if (needSlide)
    {
        unsigned char keep[CHUNK_ACTIVE_N];
        for (int i = 0; i < CHUNK_ACTIVE_N; i++)
        {
            CaveChunk *ch = &g_game.chunks[i];
            if (ch->valid && (abs(ch->cx - ncx) <= CHUNK_ACTIVE_R) && (abs(ch->cy - ncy) <= CHUNK_ACTIVE_R))
                keep[i] = 1;
            else
            {
                keep[i] = 0;
                if (ch->valid)
                {
                    chunkStoreQueueWrite(ch->cx, ch->cy, ch->baseTiles);
                    g_game.chunkEvictCount++;
                }
                memset(ch, 0, sizeof(*ch));
            }
        }
        for (int i = 0; i < CHUNK_ACTIVE_N; i++) g_game.chunks[i].inWindow = 0;
        int map[CHUNK_ACTIVE_N];
        for (int i = 0; i < CHUNK_ACTIVE_N; i++) map[i] = -1;
        for (int dy = -CHUNK_ACTIVE_R; dy <= CHUNK_ACTIVE_R; dy++)
            for (int dx = -CHUNK_ACTIVE_R; dx <= CHUNK_ACTIVE_R; dx++)
            {
                int cx = ncx + dx, cy = ncy + dy;
                int idx = (dy + CHUNK_ACTIVE_R)*3 + (dx + CHUNK_ACTIVE_R);
                if ((cx < 0) || (cy < 0) || (cx >= g_game.chunkGridW) || (cy >= g_game.chunkGridH)) continue;
                int found = -1;
                for (int i = 0; i < CHUNK_ACTIVE_N; i++)
                    if (keep[i] && g_game.chunks[i].valid &&
                        (g_game.chunks[i].cx == cx) && (g_game.chunks[i].cy == cy)) { found = i; break; }
                if (found < 0)
                {
                    for (int i = 0; i < CHUNK_ACTIVE_N; i++)
                        if (!keep[i] && !g_game.chunks[i].valid) { found = i; break; }
                    if (found < 0) continue;
                    chunkLoad(found, cx, cy);
                }
                map[idx] = found;
            }
        for (int i = 0; i < CHUNK_ACTIVE_N; i++) g_game.activeMap[i] = map[i];
        for (int i = 0; i < CHUNK_ACTIVE_N; i++) g_game.chunks[i].inWindow = 0;
        for (int i = 0; i < CHUNK_ACTIVE_N; i++)
            if (g_game.activeMap[i] >= 0) g_game.chunks[g_game.activeMap[i]].inWindow = 1;
        g_game.chunkCx = ncx;
        g_game.chunkCy = ncy;
    }
    prefetchStep(px, py);
}

static int activeChunkAt(int c, int r, int *lx, int *ly)
{
    if ((c < 0) || (r < 0) || (c >= g_game.worldW) || (r >= g_game.worldH)) return -1;
    int rx = worldRoomColOfTile(c), ry = worldRoomRowOfTile(r);
    int ccx = rx / CHUNK_ROOMS_X, ccy = ry / CHUNK_ROOMS_Y;
    int dx = ccx - g_game.chunkCx, dy = ccy - g_game.chunkCy;
    if ((dx < -CHUNK_ACTIVE_R) || (dx > CHUNK_ACTIVE_R) ||
        (dy < -CHUNK_ACTIVE_R) || (dy > CHUNK_ACTIVE_R)) return -1;
    int idx = (dy + CHUNK_ACTIVE_R)*3 + (dx + CHUNK_ACTIVE_R);
    int ci = g_game.activeMap[idx];
    if ((ci < 0) || (ci >= CHUNK_ACTIVE_N) || !g_game.chunks[ci].valid) return -1;
    if ((lx != NULL) && (ly != NULL))
    {
        *lx = c - chunkOriginX(ccx);
        *ly = r - chunkOriginY(ccy);
    }
    return ci;
}

int worldTileAt(int c, int r)
{
    int lx = 0, ly = 0;
    int ci = activeChunkAt(c, r, &lx, &ly);
    if (ci < 0) return T_ROCK;
    return g_game.chunks[ci].tiles[ly][lx];
}

void worldSetTile(int c, int r, unsigned char t)
{
    int lx = 0, ly = 0;
    int ci = activeChunkAt(c, r, &lx, &ly);
    if (ci < 0) return;
    g_game.chunks[ci].tiles[ly][lx] = t;
}

CaveChunk *worldChunkForTile(int c, int r, int *lx, int *ly)
{
    int lx2 = 0, ly2 = 0;
    int ci = activeChunkAt(c, r, &lx2, &ly2);
    if (ci < 0) return NULL;
    if (lx != NULL) *lx = lx2;
    if (ly != NULL) *ly = ly2;
    return &g_game.chunks[ci];
}

CaveChunk *worldChunkForRoom(int roomIdx)
{
    int rx = roomXOf(roomIdx), ry = roomYOf(roomIdx);
    int ccx = rx / CHUNK_ROOMS_X, ccy = ry / CHUNK_ROOMS_Y;
    for (int i = 0; i < CHUNK_ACTIVE_N; i++)
        if (g_game.chunks[i].valid && g_game.chunks[i].inWindow &&
            (g_game.chunks[i].cx == ccx) && (g_game.chunks[i].cy == ccy))
            return &g_game.chunks[i];
    return NULL;
}

void worldChunkAddPotion(CaveChunk *ch, float x, float y, unsigned int roomIdx, unsigned char cell)
{
    if (ch == NULL) return;
    if (ch->potionN >= CHUNK_POTION_MAX) { noteChunkOverflow("chunk-potion"); return; }
    Pickup *p = &ch->potions[ch->potionN++];
    p->x = x; p->y = y;
    p->roomIdx = roomIdx;
    p->cell = cell;
    p->taken = 0;
}

int worldRoomCellOf(int c, int r, int *roomIdx, int *cellIdx)
{
    if ((c < 0) || (r < 0) || (c >= g_game.worldW) || (r >= g_game.worldH)) return 0;
    int rx = worldRoomColOfTile(c), ry = worldRoomRowOfTile(r);
    if ((rx >= g_game.gridW) || (ry >= g_game.gridH)) return 0;
    if (roomIdx != NULL) *roomIdx = ry*g_game.gridW + rx;
    if (cellIdx != NULL) *cellIdx = cellOf(c - roomOriginX(rx), r - roomOriginY(ry));
    return 1;
}

int worldPotDropRule(int c, int r)
{
    if ((c == 7) && (r == 5)) return 1;
    unsigned int h = hash32(genSeedValue() ^ ((unsigned int)c*73856093u) ^ ((unsigned int)r*19349663u));
    return (h % 100u) < 70u;
}

void worldMarkPotBroken(int roomIdx, int cellIdx)
{
    if ((roomIdx < 0) || (roomIdx >= g_game.roomCount)) return;
    DeltaSlot *sl = deltaSlotFor((unsigned int)roomIdx);
    if (sl == NULL) return;
    roomDeltaSet(sl->potBroken, cellIdx);
    sl->dirty = 1;
}

void worldMarkPickupTaken(const Pickup *p, int isPotion)
{
    if (p == NULL) return;
    if (p->roomIdx >= (unsigned int)g_game.roomCount) return;
    DeltaSlot *sl = deltaSlotFor(p->roomIdx);
    if (sl == NULL) return;
    if (isPotion) roomDeltaSet(sl->potionTaken, p->cell);
    else roomDeltaSet(sl->chickTaken, p->cell);
    sl->dirty = 1;
}

void worldForceCollectAllChicks(void)
{
    g_game.chicksAllCollected = 1;
    for (int i = 0; i < CHUNK_ACTIVE_N; i++)
    {
        CaveChunk *ch = &g_game.chunks[i];
        if (!ch->valid) continue;
        for (int k = 0; k < ch->chickN; k++) ch->chicks[k].taken = 1;
    }
    g_game.chicksGot = g_game.chicksTotal;
}

void worldInitLevel(void)
{
    worldFlushChunkStore();
    ropePbdReset();
    if (g_game.chunkStamp != 0)
        caveLogSpool(LOG_INFO, "CAVE chunks gen=%d hit=%d miss=%d evict=%d overflow=%d",
                 g_game.chunkGenCount, g_game.chunkCacheHit, g_game.chunkCacheMiss,
                 g_game.chunkEvictCount, g_game.chunkOverflowWarned);
    int rx, ry;
    caveLevelGridFor(g_game.levelNo, &rx, &ry);
    g_game.gridW = rx; g_game.gridH = ry;
    unsigned int gs = genSeedValue();
    for (int ix = 0; ix < rx; ix++)
    {
        if (ix == 0) g_game.colW[ix] = ROOM_W_MIN;
        else g_game.colW[ix] = (unsigned char)(ROOM_W_MIN + 2 * (int)(hash32(gs ^ ((unsigned int)ix*0x9E3779B1u) ^ 0x51A7C0DEu) % 3u));
    }
    for (int iy = 0; iy < ry; iy++)
    {
        if (iy == 0) g_game.rowH[iy] = ROOM_H_MIN;
        else g_game.rowH[iy] = (unsigned char)(ROOM_H_MIN + 2 * (int)(hash32(gs ^ ((unsigned int)iy*0x85EBCA6Bu) ^ 0x2B7E1516u) % 3u));
    }
    g_game.colX0[0] = 0;
    for (int ix = 0; ix < rx; ix++) g_game.colX0[ix + 1] = g_game.colX0[ix] + (int)g_game.colW[ix];
    g_game.rowY0[0] = 0;
    for (int iy = 0; iy < ry; iy++) g_game.rowY0[iy + 1] = g_game.rowY0[iy] + (int)g_game.rowH[iy];
    g_game.worldW = g_game.colX0[rx];
    g_game.worldH = g_game.rowY0[ry];
    g_game.roomCount = rx*ry;
    g_game.edgeCount = ry*(rx - 1) + rx*(ry - 1);
    g_game.chunkGridW = rx / CHUNK_ROOMS_X;
    g_game.chunkGridH = ry / CHUNK_ROOMS_Y;
    g_game.chunkCx = -1; g_game.chunkCy = -1;
    g_game.chunkStamp = 0;
    g_game.chunkGenCount = g_game.chunkCacheHit = g_game.chunkCacheMiss = 0;
    g_game.chunkEvictCount = 0; g_game.chunkOverflowWarned = 0;
    memset(g_game.chunks, 0, sizeof(g_game.chunks));
    memset(g_game.prefetch, 0, sizeof(g_game.prefetch));
    for (int i = 0; i < CHUNK_ACTIVE_N; i++) g_game.activeMap[i] = -1;

    worldDeltaReset();
    levelPlanInit();

    int chicks = 0, pots = 0, potions = 0, lights = 0, decos = 0, drips = 0;
    for (int ccy2 = 0; ccy2 < g_game.chunkGridH; ccy2++)
        for (int ccx2 = 0; ccx2 < g_game.chunkGridW; ccx2++)
        {
            int bits = clusterBitsFor(gs, rx, ry, ccx2, ccy2);
            for (int row = 0; row < CHUNK_ROOMS_Y; row++)
                for (int col = 0; col < CHUNK_ROOMS_X; col++)
                {
                    int rx2 = ccx2*CHUNK_ROOMS_X + col;
                    int ry2 = ccy2*CHUNK_ROOMS_Y + row;
                    if ((rx2 >= rx) || (ry2 >= ry)) continue;
                    int roomIdx = ry2*rx + rx2;
                    unsigned char ex = roomExitsRaw(gs, rx, ry, rx2, ry2);
                    int merged = ((bits >> row) & 1) != 0;
                    if (merged)
                    {
                        if (col == 0) ex |= EX_R;
                        else ex |= EX_L;
                    }
                    int role = roomRoleResolve(rx2, ry2, rx, ry, ex, merged, gs);
                    int ti = (roomIdx == 0)? 0 :
                             1 + (int)(hash32(gs ^ ((unsigned int)roomIdx*2654435761u) ^ 0x51ED27u) % 7u);
                    int tpn = templatePotCountFor(ti, roomW(rx2), roomH(ry2), ex);
                    RoomManifest m;
                    m.templateId = ti;
                    roomManifestFill(&m, rx2, ry2, rx, ry, gs, ex, role, roomIdx, tpn);
                    chicks += m.chickN;
                    potions += m.potionN;
                    pots += m.potN;
                    lights += m.lightN;
                    decos += m.decoN;
                    drips += m.dripN;
                }
        }
    unsigned int sig = hash32(gs ^ (0x9E3779B9u * (unsigned int)CAVE_GENERATOR_VERSION) ^
                              ((unsigned int)rx*2654435761u) ^ ((unsigned int)ry*2246822519u) ^ 0x53494731u);
    g_game.levelSig = sig;
    g_game.roomConnected = rx*ry;
    g_game.chicksTotal = chicks;
    g_game.chicksRequired = chicks;
    g_game.potionsTotalLevel = potions;
    g_game.torchTotalLevel = lights;
    g_game.decoTotalLevel = decos;
    g_game.dripTotalLevel = drips;
    g_game.potTotalLevel = pots;
    g_game.chicksGot = 0;
    g_game.potionsGot = 0;
    g_game.chicksAllCollected = 0;
}

void worldFreeLevel(void)
{
    worldFlushChunkStore();
    if (g_game.chunkStamp != 0)
        caveLogSpool(LOG_INFO, "CAVE chunks gen=%d hit=%d miss=%d evict=%d overflow=%d",
                 g_game.chunkGenCount, g_game.chunkCacheHit, g_game.chunkCacheMiss,
                 g_game.chunkEvictCount, g_game.chunkOverflowWarned);
    memset(g_game.chunks, 0, sizeof(g_game.chunks));
    memset(g_game.prefetch, 0, sizeof(g_game.prefetch));
    memset(g_game.deltaSlots, 0, sizeof(g_game.deltaSlots));
    memset(s_journaled, 0, sizeof(s_journaled));
    s_dqHead = 0; s_dqCount = 0;
    for (int i = 0; i < CHUNK_ACTIVE_N; i++) g_game.activeMap[i] = -1;
    g_game.chunkCx = -1; g_game.chunkCy = -1;
}
