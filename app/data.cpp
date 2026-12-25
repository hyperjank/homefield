// HOMEFIELD — content: names, the campaign script, weapons, relics, the
// diorama layouts of the three chapters, enemy line-ups and the peddler's stock.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game.hpp"

namespace hf {

Scene S;

// --- names ------------------------------------------------------------------

const char *stanceName(int s) {
  switch (s) {
    case S_CLEAVE: return "CLEAVE";
    case S_THRUST: return "THRUST";
    case S_SPIN: return "SPIN";
    case S_LUNGE: return "LUNGE";
  }
  return "?";
}
const char *attachName(int a) {
  switch (a) {
    case AT_NONE: return "PLAIN";
    case AT_VOLLEY: return "VOLLEY";
    case AT_CHAIN: return "CHAIN";
    case AT_SCATTER: return "SCATTER";
    case AT_THUNDER: return "THUNDER";
  }
  return "?";
}
const char *brandName(int b) {
  switch (b) {
    case B_HANKS: return "HANK'S FEED & HARDWARE";
    case B_WHITFIELD: return "J.C. WHITFIELD & SONS";
    case B_COOP: return "BEULAH CREEK CO-OP";
    case B_PEARLS: return "OLD MAN PEARL'S";
    case B_LONESTAR: return "LONE STAR IRONWORKS";
  }
  return "?";
}
const char *rarityName(int r) {
  switch (r) {
    case R_JUNK: return "JUNK";
    case R_COMMON: return "COMMON";
    case R_FINE: return "FINE";
    case R_HEIRLOOM: return "HEIRLOOM";
  }
  return "?";
}
const char *relicName(int r) {
  switch (r) {
    case RL_IRON: return "CAST-IRON SKILLET";
    case RL_FEATHER: return "TURKEY FEATHER";
    case RL_CLOVER: return "FOUR-LEAF CLOVER";
    case RL_COFFEE: return "DINER COFFEE";
    case RL_TWINE: return "BALING TWINE";
    case RL_DIVIDEND: return "CO-OP DIVIDEND";
    case RL_BARREL: return "BURN BARREL";
    case RL_LIGHTNING: return "JAR OF LIGHTNING";
    case RL_GAS: return "GALLON OF GAS";
    case RL_GOODBOOK: return "THE GOOD BOOK";
  }
  return "?";
}
const char *relicDesc(int r) {
  switch (r) {
    case RL_IRON: return "+8 max HP to every hand";
    case RL_FEATHER: return "+3 max SP to every hand";
    case RL_CLOVER: return "+8% critical chance";
    case RL_COFFEE: return "+1 ATK to every hand";
    case RL_TWINE: return "attackers take 2 damage";
    case RL_DIVIDEND: return "+3 gold per foe felled";
    case RL_BARREL: return "kills scorch the rest of their group";
    case RL_LIGHTNING: return "every 4th blow zaps all foes for 8";
    case RL_GAS: return "+25% overdrive gain";
    case RL_GOODBOOK: return "once, the party rises at half strength";
  }
  return "";
}
const char *enemyName(int e) {
  switch (e) {
    case E_TROOPER: return "TROOPER";
    case E_MARKSMAN: return "MARKSMAN";
    case E_SHIELD: return "SHIELD BEARER";
    case E_SAPPER: return "SAPPER";
    case E_CAPTAIN: return "CAPTAIN";
    case E_ASSESSOR: return "THE ASSESSOR";
  }
  return "?";
}
const char *roleName(int r) {
  switch (r) {
    case R_EARL: return "EARL WEXLEY";
    case R_MABEL: return "DEPUTY MABEL";
    case R_JOSIAH: return "REV. JOSIAH";
  }
  return "?";
}
const char *chapterName(int c) {
  switch (c) {
    case 1: return "CHAPTER I  -  COUNTY ROAD 9";
    case 2: return "CHAPTER II  -  THE FEED MILL";
    case 3: return "CHAPTER III  -  BEULAH CREEK FAIRGROUNDS";
  }
  return "THE LONG NIGHT";
}

// --- skills -------------------------------------------------------------------

static const uint8_t ROLE_SKILLS[R_COUNT][2] = {
    {SK_CUTS, SK_HURL}, {SK_COVER, SK_FLASH}, {SK_HANDS, SK_HYMN}};

int skillCountFor(int role) { return role >= 0 && role < R_COUNT ? 2 : 0; }
int skillAt(int role, int i) { return (role >= 0 && role < R_COUNT && i >= 0 && i < 2) ? ROLE_SKILLS[role][i] : SK_NONE; }
const char *skillName(int s) {
  switch (s) {
    case SK_CUTS: return "THOUSAND CUTS";
    case SK_HURL: return "FORK HURL";
    case SK_COVER: return "COVER FIRE";
    case SK_FLASH: return "FLASHBANG";
    case SK_HANDS: return "LAYING ON OF HANDS";
    case SK_HYMN: return "HYMN OF RUIN";
  }
  return "?";
}
const char *skillDesc(int s) {
  switch (s) {
    case SK_CUTS: return "the whole group, 115%";
    case SK_HURL: return "two foes, 150%";
    case SK_COVER: return "four shots, any foes";
    case SK_FLASH: return "a group, 35% and stunned";
    case SK_HANDS: return "heal one ally, 12 + 2 a level";
    case SK_HYMN: return "all foes, 70%";
  }
  return "";
}
int skillSp(int s) {
  switch (s) {
    case SK_CUTS: return 6;
    case SK_HURL: return 6;
    case SK_COVER: return 5;
    case SK_FLASH: return 6;
    case SK_HANDS: return 5;
    case SK_HYMN: return 8;
  }
  return 0;
}

// --- weapons ----------------------------------------------------------------

static const char *TOOL_NOUNS[S_COUNT][4] = {
    {"Scythe", "Machete", "Corn Knife", "Brush Hog"},
    {"Pitchfork", "Hay Fork", "Spading Fork", "Tater Fork"},
    {"Flail", "Thresher", "Brush Beater", "Bee Swatter"},
    {"Sledge", "Post Maul", "Fence Ram", "Anvil"},
};
static const char *JUNK_PREFIX[] = {"Rusty", "Bent", "Cracked", "Wobbly", "Stolen"};
static const char *COMMON_PREFIX[] = {"Plain", "Trusty", "Loaner", "Hand-Me-Down"};
static const char *FINE_PREFIX[] = {"Well-Oiled", "Honest", "Balanced", "County-Fair"};
static const char *HEIRLOOM_NAMES[] = {"The Morning Greeter", "Old Painless", "The Widow's Thresher",
                                       "Granddad's Reckoning", "Beulah Creek's Best", "The Reaper's Sunday Best"};

int weaponScore(const Weapon &w) {
  return w.atk * 10 + (int)w.rarity * 6 + (w.attach != AT_NONE ? 8 : 0) + w.crit / 4;
}

Weapon makeWeapon(Rng &rng, int chapter) {
  Weapon w = {};
  w.stance = (uint8_t)rng.range(S_COUNT);
  // attachments get commoner deeper in
  const int roll = rng.range(100);
  const int attachChance = std::min(85, 42 + chapter * 10);
  if (roll >= attachChance) {
    w.attach = AT_NONE;
  } else {
    const int a = rng.range(100);
    if (a < 32) w.attach = AT_VOLLEY;
    else if (a < 64) w.attach = AT_CHAIN;
    else if (a < 88) w.attach = AT_SCATTER;
    else w.attach = AT_THUNDER;
  }
  const int rr = rng.range(100) - (chapter - 1) * 6;
  if (rr < 0) w.rarity = R_HEIRLOOM;
  else if (rr < 10 + chapter * 5) w.rarity = R_FINE;
  else if (rr < 45 + chapter * 5) w.rarity = R_COMMON;
  else w.rarity = R_JUNK;
  w.brand = (uint8_t)rng.range(B_COUNT);
  static const int BASE_ATK[S_COUNT] = {2, 2, 1, 2};
  w.atk = BASE_ATK[w.stance] + (int)w.rarity;
  if (w.brand == B_HANKS) w.atk += 1;
  if (w.brand == B_WHITFIELD && w.atk > 1) w.atk -= 1;
  w.crit = 5 + (int)w.rarity * 3 + (w.brand == B_PEARLS ? 12 : 0);
  char buf[44];
  if (w.rarity == R_HEIRLOOM) {
    std::snprintf(buf, sizeof(buf), "%s", HEIRLOOM_NAMES[rng.range(6)]);
  } else {
    const char *prefix = w.rarity == R_JUNK ? JUNK_PREFIX[rng.range(5)]
                         : w.rarity == R_COMMON ? COMMON_PREFIX[rng.range(4)]
                                                : FINE_PREFIX[rng.range(4)];
    std::snprintf(buf, sizeof(buf), "%s %s", prefix, TOOL_NOUNS[w.stance][rng.range(4)]);
  }
  static const char *SUF[AT_COUNT] = {"", " of Volleys", " of Arcs", " of Shrapnel", " of Thunder"};
  if (w.attach != AT_NONE) {
    const size_t l = std::strlen(buf);
    std::snprintf(buf + l, sizeof(buf) - l, "%s", SUF[w.attach]);
  }
  std::strncpy(w.name, buf, sizeof(w.name) - 1);
  w.name[sizeof(w.name) - 1] = 0;
  return w;
}

// --- party ------------------------------------------------------------------

void initMember(int role) {
  Member &m = G.party[role];
  const bool joined = m.joined;
  m = Member();
  m.joined = joined;
  m.alive = true;
  switch (role) {
    case R_EARL:
      m.maxhp = 34, m.maxmp = 10, m.atk = 10, m.def = 6, m.spd = 6;
      m.starter.stance = S_THRUST, m.starter.atk = 2, m.starter.crit = 6, m.starter.brand = B_WHITFIELD;
      std::strncpy(m.starter.name, "Rusty Pitchfork", sizeof(m.starter.name) - 1);
      break;
    case R_MABEL:
      m.maxhp = 24, m.maxmp = 12, m.atk = 8, m.def = 4, m.spd = 8;
      m.starter.stance = S_THRUST, m.starter.atk = 1, m.starter.crit = 10, m.starter.brand = B_PEARLS;
      std::strncpy(m.starter.name, "Service Revolver", sizeof(m.starter.name) - 1);
      break;
    case R_JOSIAH:
      m.maxhp = 26, m.maxmp = 14, m.atk = 8, m.def = 5, m.spd = 5;
      m.starter.stance = S_CLEAVE, m.starter.atk = 2, m.starter.crit = 5, m.starter.brand = B_COOP;
      std::strncpy(m.starter.name, "Twelve-Gauge", sizeof(m.starter.name) - 1);
      break;
  }
  m.hp = m.maxhp, m.mp = m.maxmp;
}

// --- enemies ----------------------------------------------------------------

static const int ENEMY_BASE[E_COUNT][3] = {
    // hp, atk, def
    {11, 6, 4},    // trooper
    {10, 7, 2},    // marksman
    {24, 6, 9},    // shield
    {12, 6, 3},    // sapper
    {66, 11, 6},   // captain
    {190, 15, 8},  // assessor
};
static const int ENEMY_EXP[E_COUNT] = {14, 16, 26, 16, 90, 300};

int enemyExpValue(int kind) { return kind >= 0 && kind < E_COUNT ? ENEMY_EXP[kind] : 0; }

// --- the campaign script ------------------------------------------------------

static StageDef makeText(uint8_t ch, const char *speaker, const char *l0, const char *l1 = nullptr,
                         const char *l2 = nullptr) {
  StageDef s = {};
  s.type = N_TEXT;
  s.chapter = ch;
  s.speaker = speaker;
  s.lines[0] = l0, s.lines[1] = l1, s.lines[2] = l2;
  return s;
}
static StageDef makeBattle(uint8_t type, uint8_t ch, const char *title, int gold, uint8_t n, GroupDef a, GroupDef b,
                           GroupDef c) {
  StageDef s = {};
  s.type = type;
  s.chapter = ch;
  s.title = title;
  s.gold = gold;
  s.ngroups = n;
  s.groups[0] = a, s.groups[1] = b, s.groups[2] = c;
  return s;
}
static StageDef makeCamp(uint8_t ch) {
  StageDef s = {};
  s.type = N_CAMP;
  s.chapter = ch;
  s.title = "THE PEDDLER'S WAGON";
  return s;
}

static const StageDef STAGES[] = {
    // ---- Chapter I: County Road 9 ----
    makeText(1, "",
             "October, 1997. The Column came up Route 9 before sundown,",
             "hanging its red signal banners in the corn and calling it a",
             "police action. Earl Wexley heard the trucks from his porch."),
    makeBattle(N_BATTLE, 1, "SCOUTING PARTY", 16, 2, {E_TROOPER, 2}, {E_MARKSMAN, 1}, {}),
    makeText(1, "DEPUTY MABEL ORTIZ",
             "Earl? Mabel. Half the county called in a strange column of trucks.",
             "I can't raise the sheriff. But I've got a revolver and a bad",
             "feeling. Mind if I ride along?"),
    makeBattle(N_BATTLE, 1, "THE ROAD GANG", 22, 3, {E_SHIELD, 1}, {E_TROOPER, 3}, {E_SAPPER, 1}),
    makeText(1, "", "A grey staff car idles at the crossroads. Its driver has medals.", nullptr, nullptr),
    makeBattle(N_BOSS, 1, "SERGEANT HODGE", 45, 3, {E_CAPTAIN, 1}, {E_TROOPER, 2}, {E_MARKSMAN, 2}),
    makeText(1, "SERGEANT HODGE",
             "You folk are obstructing a lawful adjustment of the county.",
             "The Assessor will hear of this. He is already at the fairgrounds.",
             nullptr),
    makeCamp(1),
    // ---- Chapter II: The Feed Mill ----
    makeText(2, "",
             "THE FEED MILL. The Column has taken the elevator and the silos.",
             "Crop reports are being 'adjusted' at bayonet point. A preacher",
             "is holed up by the railcar with a shotgun and no patience."),
    makeBattle(N_BATTLE, 2, "MILL YARD", 26, 3, {E_SAPPER, 2}, {E_TROOPER, 3}, {E_MARKSMAN, 2}),
    makeText(2, "REV. JOSIAH",
             "I have buried men who brought paperwork to a harvest.",
             "My hymn is loud and my shotgun is louder. Stand beside me, Earl.",
             nullptr),
    makeBattle(N_BATTLE, 2, "THE APRON", 32, 3, {E_SHIELD, 2}, {E_TROOPER, 3}, {E_SAPPER, 1}),
    makeBattle(N_BOSS, 2, "CAPTAIN KESSLER", 55, 3, {E_CAPTAIN, 1}, {E_SHIELD, 1}, {E_MARKSMAN, 2}),
    makeText(2, "CAPTAIN KESSLER",
             "You cannot stop an assessment. It is arithmetic.",
             "The Assessor signs off at midnight, corn or no corn.", nullptr),
    makeCamp(2),
    // ---- Chapter III: Beulah Creek Fairgrounds ----
    makeText(3, "",
             "BEULAH CREEK FAIRGROUNDS. The ferris wheel turns backwards,",
             "the tents have been turned over to the Column, and at the heart",
             "of the midway stands the Assessor and his signal mast."),
    makeBattle(N_BATTLE, 3, "THE SIDESHOW", 36, 3, {E_SHIELD, 2}, {E_TROOPER, 3}, {E_MARKSMAN, 2}),
    makeBattle(N_BATTLE, 3, "THE MIDWAY", 38, 3, {E_SAPPER, 2}, {E_TROOPER, 3}, {E_SHIELD, 1}),
    makeText(3, "THE ASSESSOR",
             "Mr. Wexley. Your acreage has been recalculated.",
             "Please remain still. This will only hurt until it stops.", nullptr),
    makeBattle(N_BOSS, 3, "THE ASSESSOR", 120, 3, {E_ASSESSOR, 1}, {E_MARKSMAN, 2}, {E_TROOPER, 2}),
    makeText(3, "",
             "The mast comes down. The ferris wheel stops turning backwards.",
             "At dawn the county is only a county again: corn, gravel, and",
             "three tired people who do not intend to be assessed."),
    {N_ENDING, 3, "", {nullptr, nullptr, nullptr}, 0, {}, 0, "THE HOME PLACE ENDURES"},
};
int stageCount() { return (int)(sizeof(STAGES) / sizeof(STAGES[0])); }
const StageDef &stageDef(int i) {
  if (i < 0) i = 0;
  if (i >= stageCount()) i = stageCount() - 1;
  return STAGES[i];
}

// --- enemy line-ups -----------------------------------------------------------

void initEnemiesForStage(int stageIndex) {
  const StageDef &st = stageDef(stageIndex);
  G.nEnemies = 0;
  G.nGroups = 0;
  const int ch = st.chapter;
  for (int g = 0; g < st.ngroups && G.nGroups < MAX_GROUPS; g++) {
    Group &gr = G.groups[G.nGroups];
    gr = Group();
    gr.start = G.nEnemies;
    gr.anchor = g;
    gr.alive = true;
    for (int i = 0; i < st.groups[g].count && G.nEnemies < MAX_ENEMIES; i++) {
      const int kind = st.groups[g].kind;
      Enemy &e = G.enemies[G.nEnemies];
      e = Enemy();
      e.kind = (uint8_t)kind;
      e.group = (uint8_t)g;
      e.slot = (uint8_t)i;
      const int k = kind < E_COUNT ? kind : 0;
      const int hp = ENEMY_BASE[k][0] * (100 + 65 * (ch - 1)) / 100;
      const int atk = ENEMY_BASE[k][1] + 3 * (ch - 1);
      const int def = ENEMY_BASE[k][2] + (ch - 1);
      e.maxhp = e.hp = hp;
      e.atk = atk;
      e.def = def;
      e.alive = true;
      e.boss = (kind == E_CAPTAIN || kind == E_ASSESSOR) ? 1 : 0;
      e.yawOff = (float)(G.rng.range(-100, 100)) / 600.0f;
      e.scale = 1.0f + (float)(G.rng.range(-8, 8)) / 100.0f;
      G.nEnemies++;
      gr.count++;
    }
    if (gr.count > 0) G.nGroups++;
  }
}

// --- the dioramas -------------------------------------------------------------

static void setGround(int x, int y, int g) {
  if (x >= 0 && y >= 0 && x < GW && y < GH) S.ground[y * GW + x] = (uint8_t)g;
}
static void setRect(int x0, int y0, int x1, int y1, int g) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) setGround(x, y, g);
}
static void addProp(int kind, int x, int y, int bw = 1, int bh = 1) {
  if (S.nProps >= MAX_PROPS) return;
  Prop &p = S.props[S.nProps++];
  p = Prop();
  p.kind = (uint8_t)kind;
  p.x = (int8_t)x, p.y = (int8_t)y;
  p.bw = (uint8_t)bw, p.bh = (uint8_t)bh;
  p.phase = (float)G.rng.range(1000) * 0.001f;
}

void buildSceneForChapter(int chapter) {
  for (int i = 0; i < GW * GH; i++) S.ground[i] = G_GRASS;
  S.nProps = 0;
  if (chapter == 1) {
    setRect(0, 5, 14, 6, G_ROAD);
    setRect(0, 0, 3, 2, G_CORN);
    setRect(6, 0, 8, 1, G_CORN);
    setRect(10, 8, 12, 9, G_CORN);
    addProp(P_BARN, 11, 0, 2, 2);
    addProp(P_SILO, 13, 0, 1, 2);
    addProp(P_MAILBOX, 1, 4);
    addProp(P_POLE, 3, 7);
    addProp(P_POLE, 7, 7);
    addProp(P_POLE, 11, 7);
    addProp(P_FENCE, 2, 10);
    addProp(P_FENCE, 3, 10);
    addProp(P_FENCE, 4, 10);
    addProp(P_FENCE, 12, 10);
    addProp(P_HAYBALE, 5, 7);
    addProp(P_HAYBALE, 6, 8);
    addProp(P_TRUCK, 8, 9, 2, 1);
    addProp(P_TRACTOR, 2, 3);
    addProp(P_CRATE, 4, 6);
    addProp(P_CRATE, 9, 6);
    addProp(P_CRATE, 2, 8);
  } else if (chapter == 2) {
    setRect(8, 1, 14, 7, G_CONCRETE);
    setRect(0, 8, 2, 9, G_CORN);
    addProp(P_ELEVATOR, 11, 1, 2, 2);
    addProp(P_SILO, 14, 2, 1, 1);
    addProp(P_SILO, 13, 1, 1, 1);
    addProp(P_RAILCAR, 2, 1, 3, 1);
    addProp(P_POLE, 7, 6);
    addProp(P_POLE, 12, 5);
    addProp(P_HAYBALE, 3, 8);
    addProp(P_HAYBALE, 4, 8);
    addProp(P_TRUCK, 5, 9, 2, 1);
    addProp(P_FENCE, 0, 4);
    addProp(P_FENCE, 0, 6);
    addProp(P_CRATE, 5, 7);
    addProp(P_CRATE, 10, 5);
    addProp(P_CRATE, 4, 4);
    addProp(P_CRATE, 9, 7);
    addProp(P_CRATE, 11, 8);
  } else {
    setRect(0, 5, 14, 5, G_DIRT);
    addProp(P_WHEEL, 7, 1, 2, 2);
    addProp(P_TENT, 3, 2);
    addProp(P_TENT, 12, 2);
    addProp(P_TENT, 4, 8);
    addProp(P_TENT, 11, 8);
    addProp(P_POLE, 2, 1);
    addProp(P_POLE, 13, 1);
    addProp(P_POLE, 2, 9);
    addProp(P_POLE, 13, 9);
    addProp(P_HAYBALE, 6, 9);
    addProp(P_HAYBALE, 2, 7);
    addProp(P_TRUCK, 0, 3, 2, 1);
    addProp(P_CRATE, 4, 4);
    addProp(P_CRATE, 9, 5);
    addProp(P_CRATE, 8, 7);
    addProp(P_CRATE, 12, 6);
  }
}

// --- shop ---------------------------------------------------------------------

void genShop() {
  G.shopCount = 0;
  ShopItem a = {};
  a.kind = SHOP_RATION, a.price = 8;
  G.shop[G.shopCount++] = a;
  ShopItem b = {};
  b.kind = SHOP_TONIC, b.price = 12;
  G.shop[G.shopCount++] = b;
  ShopItem w = {};
  w.kind = SHOP_WEAPON;
  w.wpn = makeWeapon(G.rng, G.chapter);
  w.price = 14 + weaponScore(w.wpn) * 2;
  if (w.price > 90) w.price = 90;
  G.shop[G.shopCount++] = w;
  if (G.rng.chance(70)) {
    ShopItem r = {};
    r.kind = SHOP_RELIC;
    r.relic = (uint8_t)G.rng.range(RL_COUNT);
    if (r.relic == RL_GOODBOOK) r.price = 70;
    else r.price = 24 + G.rng.range(14);
    G.shop[G.shopCount++] = r;
  }
}

}  // namespace hf
