// HOMEFIELD — a rural CRPG/JRPG in the PS1 manner, at 480x320.
//
// Party-based turn battles, a scripted three-chapter campaign across the
// county, generated farm-tool weapons, stacking relics, a peddler's camp and
// the Assessor at the fairgrounds. The whole game (state, rules, rendering)
// lives in this directory and uses ShapoGFX and the C++ standard library only.

#ifndef HF_GAME_HPP
#define HF_GAME_HPP

#include <cstdint>
#include <cstddef>

#include "shapoco/gfx2d/graphics2d.hpp"

#ifndef SCREEN_W
#define SCREEN_W 480
#define SCREEN_H 320
#endif

namespace hf {

namespace g2 = shapoco::gfx2d;

constexpr int W = SCREEN_W, H = SCREEN_H;

// --- the diorama (rendering only; the battles are formations, not a grid) ---

constexpr int GW = 15, GH = 11, MAX_PROPS = 56;

enum Ground : uint8_t { G_GRASS, G_DIRT, G_ROAD, G_CORN, G_CONCRETE, G_FAIR, G_COUNT };

enum PropKind : uint8_t {
  P_NONE,
  P_BARN, P_SILO, P_ELEVATOR, P_RAILCAR, P_TENT, P_WHEEL, P_POLE, P_FENCE, P_MAILBOX,
  P_TRUCK, P_HAYBALE, P_CRATE, P_TRACTOR, P_PUMP,
  P_COUNT
};

struct Prop {
  uint8_t kind = P_NONE;
  int8_t x = 0, y = 0;
  uint8_t bw = 1, bh = 1;
  float phase = 0;
};

struct Scene {
  uint8_t ground[GW * GH] = {};
  Prop props[MAX_PROPS];
  int nProps = 0;
};
extern Scene S;

// --- random numbers: splitmix64 ---------------------------------------------

struct Rng {
  uint64_t s = 1;
  uint32_t next() {
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (uint32_t)((z ^ (z >> 31)) >> 32);
  }
  int range(int n) { return n <= 1 ? 0 : (int)(next() % (uint32_t)n); }
  int range(int lo, int hi) { return lo + range(hi - lo + 1); }
  bool chance(int pct) { return (int)(next() % 100u) < pct; }
};

// --- weapons (Borderlands-style generated farm tools) ------------------------

enum Stance : uint8_t { S_CLEAVE, S_THRUST, S_SPIN, S_LUNGE, S_COUNT };
enum Attach : uint8_t { AT_NONE, AT_VOLLEY, AT_CHAIN, AT_SCATTER, AT_THUNDER, AT_COUNT };
enum Brand : uint8_t { B_HANKS, B_WHITFIELD, B_COOP, B_PEARLS, B_LONESTAR, B_COUNT };
enum Rarity : uint8_t { R_JUNK, R_COMMON, R_FINE, R_HEIRLOOM, RAR_COUNT };

struct Weapon {
  uint8_t stance = S_THRUST, attach = AT_NONE, brand = B_WHITFIELD, rarity = R_COMMON;
  int atk = 2, crit = 5;
  char name[44] = {};
};
int weaponScore(const Weapon &w);

// --- relics (stacking party accessories) -------------------------------------

enum Relic : uint8_t {
  RL_IRON, RL_FEATHER, RL_CLOVER, RL_COFFEE, RL_TWINE, RL_DIVIDEND, RL_BARREL, RL_LIGHTNING, RL_GAS, RL_GOODBOOK,
  RL_COUNT
};

// --- party -------------------------------------------------------------------

enum Role : uint8_t { R_EARL, R_MABEL, R_JOSIAH, R_COUNT };

enum SkillId : uint8_t {
  SK_NONE,
  SK_CUTS,      // Earl: whole target group, 85%
  SK_HURL,      // Earl: 2 random foes in target group, 130%
  SK_COVER,     // Mabel: 4 random foes any group, 50%
  SK_FLASH,     // Mabel: one group, 35% + stun
  SK_HANDS,     // Josiah: heal one ally
  SK_HYMN,      // Josiah: all enemies, 70%
};

struct Member {
  bool joined = false, alive = false;
  int level = 1, exp = 0;
  int hp = 0, maxhp = 0, mp = 0, maxmp = 0, atk = 0, def = 0, spd = 0;
  int weapon = -1;      // index into G.weapons, or -1: the starter in `starter`
  Weapon starter;
  uint8_t guard = 0;
  bool acted = false;
  float hitT = 9.0f, actT = 9.0f, deadT = 9.0f;
};

// --- enemies -----------------------------------------------------------------

enum EnemyKind : uint8_t { E_TROOPER, E_MARKSMAN, E_SHIELD, E_SAPPER, E_CAPTAIN, E_ASSESSOR, E_COUNT };
constexpr int MAX_ENEMIES = 24, MAX_GROUPS = 4;

struct Enemy {
  uint8_t kind = E_TROOPER, group = 0, slot = 0;
  int hp = 0, maxhp = 0, atk = 0, def = 0;
  uint8_t stun = 0, guarding = 0;
  bool alive = false;
  float hitT = 9.0f, deadT = 9.0f, actT = 9.0f;
  float yawOff = 0.0f, scale = 1.0f;
  int boss = 0, rally = 0, summonUsed = 0;
  uint8_t anim = 0;  // which action is playing during actT (see enemyAct)
};
int enemyExpValue(int kind);

struct Group {
  int start = 0, count = 0;
  int anchor = 0;
  bool alive = false;
  int acted = 0;
};

// --- stages (the campaign script) --------------------------------------------

enum NodeType : uint8_t { N_TEXT, N_BATTLE, N_BOSS, N_CAMP, N_ENDING };

struct GroupDef {
  uint8_t kind = E_TROOPER, count = 0;
};

struct StageDef {
  uint8_t type = N_TEXT;
  uint8_t chapter = 1;
  const char *speaker = "";
  const char *lines[4] = {nullptr, nullptr, nullptr, nullptr};
  uint8_t ngroups = 0;
  GroupDef groups[3];
  int gold = 0;
  const char *title = "";
};

// --- fx -----------------------------------------------------------------------

struct FloatText {
  float x = 0, y = 0, z = 0;
  char txt[14] = {};
  float t = 9.0f;
  uint8_t col = 0, big = 0;
};

struct SlashFx {
  float x = 0, z = 0, yaw = 0, t = 9.0f, size = 1;
  uint8_t kind = 0;  // 0 hero arc, 1 enemy hit, 2 overdrive, 3 explosion, 4 shot
};

// --- shop ---------------------------------------------------------------------

enum ShopKind : uint8_t { SHOP_RATION, SHOP_TONIC, SHOP_WEAPON, SHOP_RELIC };

struct ShopItem {
  uint8_t kind = SHOP_RATION;
  int price = 0;
  Weapon wpn;
  uint8_t relic = 0;
  bool sold = false;
};

// --- game ---------------------------------------------------------------------

enum Phase : uint8_t {
  PH_TITLE, PH_TEXT, PH_BATTLE, PH_ACT, PH_ENEMY, PH_VICTORY, PH_GAMEOVER, PH_CAMP, PH_SHOP, PH_EQUIP, PH_ENDING
};

enum BSub : uint8_t { BS_CMD, BS_SKILL, BS_ITEM, BS_GROUP, BS_ALLY };

constexpr int MAX_WEAPONS = 16;

struct Game {
  Rng rng;
  uint64_t seed = 0;
  float time = 0;
  Phase phase = PH_TITLE;
  float phaseT = 0;

  int stage = 0;
  int chapter = 1;

  Member party[R_COUNT];

  Enemy enemies[MAX_ENEMIES];
  int nEnemies = 0;
  Group groups[MAX_GROUPS];
  int nGroups = 0;

  Weapon weapons[MAX_WEAPONS];
  int nWeapons = 0;
  int relics[RL_COUNT] = {};
  int gold = 0;
  int items[2] = {2, 1};  // rations, tonics

  // battle flow
  int round = 1;
  int actor = 0;
  int bsub = BS_CMD;
  int cursor = 0;
  int targetGroup = 0;
  int targetAlly = 0;
  int pendingSkill = 0;
  int pendingItem = -1;
  int overdrive = 0;
  float actTime = 0;
  int actActor = 0;
  int actKind = 0;
  int actSkill = 0, actStance = 0, actAlly = -1, actItem = -1;
  int enemyG = 0, enemyI = 0;
  float enemyTimer = 0;
  float overdriveT = 9.0f;
  int hitCounter = 0;

  // dialogue
  int textLine = 0;
  float typeT = 0;

  // victory screen
  int vExp = 0, vGold = 0, vDropWeapon = -1, vDropRelic = -1, vLevelUps = 0;

  // camp / shop / equip
  int campSel = 0, campSub = 0;
  ShopItem shop[4];
  int shopCount = 0, shopSel = 0;
  int equipMember = 0, equipSel = 0, equipSide = 0;
  int restCount = 0;

  // fx
  FloatText ftxt[24];
  SlashFx fx[16];
  int nFx = 0;
  float shake = 0, flash = 0;
  char log[3][64];
  float logT[3];

  // input
  uint16_t btn = 0, btnPrev = 0, pressed = 0;

  // dev / attract
  bool bot = false, mash = false, god = false, trace = false;
  float botT = 0;
  int botStep = 0;
};

extern Game G;
extern Game checkpoint;

// --- logic (logic.cpp) ---------------------------------------------------------

void newGame(uint64_t seed);
void devAct(const char *name);  // preview helper: play one animation immediately
void updateGame(float dt);
void enterStage(int index);
void setupBattle(int stageIndex);
void logMsg(const char *fmt, ...);
float enX(int e);
float enZ(int e);
const Weapon &memberWeapon(int m);
int memberAtk(int m);
int memberCrit(int m);
int partyAlive();
int maxHpOf(int m);
int maxMpOf(int m);
int groupFirstAlive(int g);

// --- content (data.cpp) ---------------------------------------------------------

const char *stanceName(int s);
const char *attachName(int a);
const char *brandName(int b);
const char *rarityName(int r);
const char *relicName(int r);
const char *relicDesc(int r);
const char *enemyName(int e);
const char *roleName(int r);
const char *skillName(int s);
const char *skillDesc(int s);
int skillSp(int s);
int skillCountFor(int role);
int skillAt(int role, int i);
const char *chapterName(int c);
const StageDef &stageDef(int i);
int stageCount();
Weapon makeWeapon(Rng &rng, int chapter);
void initMember(int role);
void initEnemiesForStage(int stageIndex);
void buildSceneForChapter(int chapter);
void genShop();

// --- rendering (render.cpp) -------------------------------------------------------

void renderInit(int w, int h);
void renderBuild();
void renderFrame(g2::Graphics2D &g, int bandY);
void renderShutdown();

}  // namespace hf

#endif
