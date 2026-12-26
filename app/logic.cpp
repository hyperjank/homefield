// HOMEFIELD — the rules: the campaign runner, party turns, generated weapons,
// relics, the peddler, and the little bot that plays the attract mode.

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "game.hpp"

namespace hf {

constexpr float PI = 3.14159265358979f;
Game G;
Game checkpoint;

// --- logging & fx -----------------------------------------------------------

void logMsg(const char *fmt, ...) {
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  for (int i = 2; i >= 1; i--) {
    std::strncpy(G.log[i], G.log[i - 1], 63);
    G.log[i][63] = 0;
    G.logT[i] = G.logT[i - 1];
  }
  std::strncpy(G.log[0], buf, 63);
  G.log[0][63] = 0;
  G.logT[0] = 0;
}

static void addFtxt(float x, float y, float z, const char *txt, int col, bool big) {
  for (int i = 0; i < 24; i++) {
    FloatText &f = G.ftxt[i];
    if (f.t >= 1.0f) {
      f.x = x, f.y = y, f.z = z;
      std::strncpy(f.txt, txt, sizeof(f.txt) - 1);
      f.txt[sizeof(f.txt) - 1] = 0;
      f.t = 0;
      f.col = (uint8_t)col;
      f.big = big ? 1 : 0;
      return;
    }
  }
}

static void addFx(float x, float z, float yaw, int kind, float size) {
  if (G.nFx >= 16) G.nFx = 0;
  SlashFx &s = G.fx[G.nFx++];
  s.x = x, s.z = z, s.yaw = yaw, s.t = 0, s.kind = (uint8_t)kind, s.size = size;
}

// --- positions ---------------------------------------------------------------

static const float PARTY_POS[R_COUNT][2] = {{-3.3f, -1.3f}, {-4.5f, -2.4f}, {-3.3f, -3.5f}};
static const float ANCHOR[3][2] = {{0.9f, -1.5f}, {2.5f, -2.7f}, {-0.3f, -4.2f}};
static const float SLOT_OFF[6][2] = {{-0.62f, 0.05f}, {0.32f, 0.50f}, {0.0f, -0.38f}, {0.74f, -0.02f}, {-0.34f, -0.50f}, {0.55f, 0.62f}};

float partyPX(int m) { return PARTY_POS[m][0]; }
float partyPZ(int m) { return PARTY_POS[m][1]; }

float enX(int e) {
  const Enemy &en = G.enemies[e];
  const int a = en.group < 3 ? en.group : 0;
  const float off = SLOT_OFF[en.slot % 6][0];
  const float lunge = en.actT < 0.5f ? -0.5f * std::sin(en.actT / 0.5f * PI) : 0.0f;
  return ANCHOR[a][0] + off + lunge;
}
float enZ(int e) {
  const Enemy &en = G.enemies[e];
  const int a = en.group < 3 ? en.group : 0;
  return ANCHOR[a][1] + SLOT_OFF[en.slot % 6][1];
}

// --- party derived stats -----------------------------------------------------

const Weapon &memberWeapon(int m) {
  const Member &mb = G.party[m];
  if (mb.weapon >= 0 && mb.weapon < G.nWeapons) return G.weapons[mb.weapon];
  return mb.starter;
}
int maxHpOf(int m) { return G.party[m].maxhp + G.relics[RL_IRON] * 8; }
int maxMpOf(int m) { return G.party[m].maxmp + G.relics[RL_FEATHER] * 3; }
int memberAtk(int m) { return G.party[m].atk + memberWeapon(m).atk + G.relics[RL_COFFEE]; }
int memberCrit(int m) { return 3 + memberWeapon(m).crit + G.relics[RL_CLOVER] * 8; }
int partyAlive() {
  int c = 0;
  for (int i = 0; i < R_COUNT; i++)
    if (G.party[i].joined && G.party[i].alive) c++;
  return c;
}
static int aliveInGroup(int g) {
  int c = 0;
  for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count; i++)
    if (G.enemies[i].alive) c++;
  return c;
}
int groupFirstAlive(int g) {
  for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count; i++)
    if (G.enemies[i].alive) return i;
  return -1;
}
static int totalAliveEnemies() {
  int c = 0;
  for (int i = 0; i < G.nEnemies; i++)
    if (G.enemies[i].alive) c++;
  return c;
}
static int aliveGroupCount() {
  int c = 0;
  for (int g = 0; g < G.nGroups; g++)
    if (aliveInGroup(g) > 0) c++;
  return c;
}

// --- overdrive / relics helpers ------------------------------------------------

static void overdriveGain(int n) {
  const int pct = 100 + G.relics[RL_GAS] * 25;
  G.overdrive = std::min(100, G.overdrive + n * pct / 100);
}

static void recalcHp() {
  for (int m = 0; m < R_COUNT; m++) {
    if (!G.party[m].joined) continue;
    if (G.party[m].hp > maxHpOf(m)) G.party[m].hp = maxHpOf(m);
    if (G.party[m].mp > maxMpOf(m)) G.party[m].mp = maxMpOf(m);
  }
}

static int levelNeed(int lvl) { return 40 + (lvl - 1) * 38; }

static void gainExp(int amount) {
  if (amount <= 0) return;
  for (int m = 0; m < R_COUNT; m++) {
    Member &mb = G.party[m];
    if (!mb.joined) continue;
    mb.exp += amount;
    while (mb.exp >= levelNeed(mb.level)) {
      mb.exp -= levelNeed(mb.level);
      mb.level++;
      G.vLevelUps++;
      switch (m) {
        case R_EARL: mb.maxhp += 7, mb.maxmp += 1, mb.atk += 2, mb.def += 1; break;
        case R_MABEL: mb.maxhp += 5, mb.maxmp += 2, mb.atk += 2, mb.def += 1; break;
        case R_JOSIAH: mb.maxhp += 6, mb.maxmp += 3, mb.atk += 1, mb.def += 1; break;
      }
      mb.hp = maxHpOf(m);
      mb.mp = maxMpOf(m);
      logMsg("%s REACHED LEVEL %d!", roleName(m), mb.level);
    }
  }
}

// --- damage ------------------------------------------------------------------

static int rollCrit(int critPct) { return G.rng.range(100) < critPct; }

static void damageEnemy(int ei, float mult, int actor, int color);

static void killEnemy(int ei, int actor) {
  Enemy &e = G.enemies[ei];
  if (!e.alive) return;
  e.alive = false;
  e.deadT = 0;
  e.hp = 0;
  G.vExp += enemyExpValue(e.kind);
  const int gold = 2 + G.chapter + G.relics[RL_DIVIDEND] * 3;
  G.vGold += gold;
  logMsg("%s FELLED (+%dG)", enemyName(e.kind), gold);
  // relic hooks
  if (G.relics[RL_BARREL] > 0) {
    for (int j = G.groups[e.group].start; j < G.groups[e.group].start + G.groups[e.group].count; j++) {
      if (j == ei || !G.enemies[j].alive) continue;
      damageEnemy(j, 0.0f, -3, 4);  // flat 3 (mult <= 0)
    }
  }
  if (++G.hitCounter % 4 == 0 && G.relics[RL_LIGHTNING] > 0) {
    logMsg("A JAR OF LIGHTNING BREAKS!");
    for (int j = 0; j < G.nEnemies; j++) {
      if (!G.enemies[j].alive) continue;
      G.enemies[j].hp -= 8;
      G.enemies[j].hitT = 0;
      if (G.enemies[j].hp <= 0) killEnemy(j, actor);
    }
  }
  overdriveGain(6 + (actor >= 0 ? 1 : 0));
}

static void damageEnemy(int ei, float mult, int actor, int color) {
  Enemy &e = G.enemies[ei];
  if (!e.alive) return;
  int dmg;
  if (mult <= 0.0f) {
    dmg = 3;  // flat burn
  } else {
    const int atk = actor >= 0 ? memberAtk(actor) : 10;
    const int crit = actor >= 0 ? memberCrit(actor) : 0;
    float raw = (float)atk * mult * 100.0f / (100.0f + (float)e.def * 4.0f);
    bool isCrit = actor >= 0 && rollCrit(crit);
    if (isCrit) raw *= 1.6f;
    dmg = (int)(raw + 0.5f);
    if (dmg < 1) dmg = 1;
    if (e.guarding) dmg = std::max(1, dmg / 2);
    char buf[14];
    std::snprintf(buf, sizeof(buf), isCrit ? "%d!" : "%d", dmg);
    addFtxt(enX(ei), 1.3f, enZ(ei), buf, isCrit ? 1 : 0, isCrit);
  }
  e.hp -= dmg;
  e.hitT = 0;
  e.guarding = 0;
  G.shake = std::max(G.shake, 0.35f);
  if (e.hp <= 0) killEnemy(ei, actor);
}

static void partyWipeCheck();

static void hitParty(int mi, float mult, int srcEnemy, int color) {
  Member &mb = G.party[mi];
  if (!mb.alive) return;
  const Enemy *se = srcEnemy >= 0 ? &G.enemies[srcEnemy] : nullptr;
  float dmgF = 0.0f;
  if (se) {
    dmgF = (float)(se->atk + (se->rally ? 2 : 0)) * mult * 100.0f / (100.0f + (float)mb.def * 4.0f);
  } else {
    dmgF = mult;
  }
  int dmg = (int)(dmgF + 0.5f);
  if (dmg < 1) dmg = 1;
  if (mb.guard) dmg = std::max(1, dmg / 2);
  if (G.god) dmg = 0;
  mb.hp -= dmg;
  mb.hitT = 0;
  char buf[14];
  std::snprintf(buf, sizeof(buf), "%d", dmg);
  addFtxt(partyPX(mi), 1.4f, partyPZ(mi), buf, 2, true);
  if (dmg > 0) G.shake = std::max(G.shake, 0.45f);
  // baling twine: attacker takes 2
  if (se && dmg > 0 && G.relics[RL_TWINE] > 0 && srcEnemy >= 0) {
    Enemy &ae = G.enemies[srcEnemy];
    ae.hp -= 2;
    ae.hitT = 0;
    addFtxt(enX(srcEnemy), 1.1f, enZ(srcEnemy), "2", 4, false);
    if (ae.hp <= 0) killEnemy(srcEnemy, -2);
  }
  overdriveGain(4);
  if (mb.hp <= 0) {
    mb.hp = 0;
    mb.alive = false;
    mb.deadT = 0;
    logMsg("%s IS DOWN!", roleName(mi));
    partyWipeCheck();
  }
}

static bool goodBookUsedThisBattle = false;

static void partyWipeCheck() {
  if (partyAlive() > 0) return;
  if (G.relics[RL_GOODBOOK] > 0 && !goodBookUsedThisBattle) {
    goodBookUsedThisBattle = true;
    G.relics[RL_GOODBOOK]--;
    logMsg("THE GOOD BOOK OPENS. THE PARTY RISES!");
    for (int m = 0; m < R_COUNT; m++) {
      Member &mb = G.party[m];
      if (!mb.joined) continue;
      mb.alive = true;
      mb.hp = std::max(1, maxHpOf(m) / 2);
      mb.deadT = 9.0f;
    }
    return;
  }
  G.phase = PH_GAMEOVER;
  G.phaseT = 0;
}

// --- actions ------------------------------------------------------------------

static void afterPartyAction() {
  G.party[G.actActor].acted = true;
  G.actor = G.actActor;
  // find the next hand to act
  for (int m = G.actor; m < R_COUNT; m++) {
    if (G.party[m].joined && G.party[m].alive && !G.party[m].acted) {
      G.actor = m;
      G.bsub = BS_CMD;
      G.cursor = 0;
      G.phase = PH_BATTLE;
      G.botT = 0;
      return;
    }
  }
  // enemy phase
  G.enemyG = 0, G.enemyI = 0;
  G.enemyTimer = 0.35f;
  for (int g = 0; g < G.nGroups; g++) G.groups[g].acted = 0;
  G.phase = PH_ENEMY;
}

static void startAct(int kind) {
  G.actActor = G.actor;
  G.actKind = kind;
  G.actTime = 0;
  G.party[G.actor].actT = 0;
  G.phase = PH_ACT;
}

static void dealStanceHit(int actor) {
  const Weapon &w = memberWeapon(actor);
  int g = G.targetGroup;
  if (g < 0 || g >= G.nGroups || aliveInGroup(g) == 0) {
    for (int i = 0; i < G.nGroups; i++)
      if (aliveInGroup(i) > 0) { g = i; break; }
  }
  auto firstAlive = [&]() { return groupFirstAlive(g); };
  auto randomAlive = [&]() {
    int idx[8], n = 0;
    for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count && n < 8; i++)
      if (G.enemies[i].alive) idx[n++] = i;
    return n ? idx[G.rng.range(n)] : -1;
  };
  const int fx = firstAlive();
  const bool melee = (actor == R_EARL || actor == R_JOSIAH);
  if (fx >= 0) {
    if (!melee) addFx(enX(fx), enZ(fx), 0, 4, w.stance == S_LUNGE ? 1.3f : 1.0f);
    else if (w.stance == S_CLEAVE) addFx(enX(fx), enZ(fx), 0, 0, 1.0f);
    else if (w.stance == S_THRUST) addFx(enX(fx), enZ(fx), 0, 5, 1.0f);
    else if (w.stance == S_SPIN) addFx(enX(fx), enZ(fx), 0, 0, 0.8f);
    else addFx(enX(fx), enZ(fx), 0, 2, 0.6f);
  }
  int hits = 0;
  switch (w.stance) {
    case S_CLEAVE: {
      int done = 0;
      for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count && done < 3; i++) {
        if (!G.enemies[i].alive) continue;
        damageEnemy(i, done == 0 ? 1.00f : 0.35f, actor, 0);
        done++;
        hits++;
      }
      break;
    }
    case S_THRUST: {
      int done = 0;
      for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count && done < 2; i++) {
        if (!G.enemies[i].alive) continue;
        damageEnemy(i, done == 0 ? 1.25f : 0.55f, actor, 0);
        done++;
        hits++;
      }
      break;
    }
    case S_SPIN: {
      int idx[8], n = 0;
      for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count && n < 8; i++)
        if (G.enemies[i].alive) idx[n++] = i;
      for (int k = 0; k < 3 && n > 0; k++) {
        const int ei = idx[G.rng.range(n)];
        damageEnemy(ei, 0.55f, actor, 0);
        hits++;
      }
      break;
    }
    case S_LUNGE: {
      if (fx >= 0) {
        damageEnemy(fx, 1.65f, actor, 0);
        hits++;
      }
      break;
    }
  }
  // attachment procs
  switch (w.attach) {
    case AT_VOLLEY: {
      const int ei = randomAlive();
      if (ei >= 0) {
        addFx(enX(ei), enZ(ei), 0, 4, 0.8f);
        damageEnemy(ei, 0.45f, actor, 0);
      }
      break;
    }
    case AT_SCATTER: {
      int done = 0;
      for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count && done < 2; i++) {
        if (!G.enemies[i].alive) continue;
        damageEnemy(i, 0.40f, actor, 0);
        done++;
      }
      break;
    }
    case AT_CHAIN: {
      if (G.rng.chance(35)) {
        for (int i = 0; i < G.nEnemies; i++) {
          if (!G.enemies[i].alive || G.enemies[i].group == (uint8_t)g) continue;
          addFx(enX(i), enZ(i), 0, 1, 0.8f);
          damageEnemy(i, 0.55f, actor, 0);
          logMsg("THE ARCS FIND ANOTHER TARGET!");
          break;
        }
      }
      break;
    }
    case AT_THUNDER: {
      const int ei = fx >= 0 && G.enemies[fx].alive ? fx : randomAlive();
      if (ei >= 0 && G.rng.chance(30)) {
        G.enemies[ei].stun = 1;
        addFtxt(enX(ei), 1.7f, enZ(ei), "STUN", 1, false);
      }
      break;
    }
    default: break;
  }
  if (w.brand == B_LONESTAR) {
    Member &mb = G.party[actor];
    mb.mp = std::min(maxMpOf(actor), mb.mp + 1);
  }
  overdriveGain(5 + hits);
  (void)fx;
}

static void actionSkill(int actor, int skill, int group, int ally) {
  Member &mb = G.party[actor];
  G.actSkill = skill;
  G.actAlly = ally;
  G.actStance = 0;
  mb.mp -= skillSp(skill);
  overdriveGain(5);
  switch (skill) {
    case SK_CUTS: {
      const int g = group;
      for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count; i++) {
        if (!G.enemies[i].alive) continue;
        addFx(enX(i), enZ(i), 0, 0, 1.2f);
        damageEnemy(i, 1.15f, actor, 1);
      }
      if (G.nGroups > g && G.groups[g].count) addFx(ANCHOR[g][0], ANCHOR[g][1], 0, 2, 1.0f);
      logMsg("%s: THOUSAND CUTS!", roleName(actor));
      break;
    }
    case SK_HURL: {
      const int g = group;
      for (int k = 0; k < 2; k++) {
        int idx[8], n = 0;
        for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count && n < 8; i++)
          if (G.enemies[i].alive) idx[n++] = i;
        if (!n) break;
        const int ei = idx[G.rng.range(n)];
        addFx(enX(ei), enZ(ei), 0, 4, 1.0f);
        damageEnemy(ei, 1.50f, actor, 1);
      }
      logMsg("%s: FORK HURL!", roleName(actor));
      break;
    }
    case SK_COVER: {
      for (int k = 0; k < 4; k++) {
        int idx[24], n = 0;
        for (int i = 0; i < G.nEnemies && n < 24; i++)
          if (G.enemies[i].alive) idx[n++] = i;
        if (!n) break;
        const int ei = idx[G.rng.range(n)];
        addFx(enX(ei), enZ(ei), 0, 4, 0.7f);
        damageEnemy(ei, 0.60f, actor, 1);
      }
      logMsg("%s: COVER FIRE!", roleName(actor));
      break;
    }
    case SK_FLASH: {
      const int g = group;
      for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count; i++) {
        if (!G.enemies[i].alive) continue;
        addFtxt(enX(i), 1.7f, enZ(i), "STUN", 1, false);
        G.enemies[i].stun = 1;
        damageEnemy(i, 0.35f, actor, 1);
      }
      addFx(ANCHOR[g][0], ANCHOR[g][1], 0, 3, 1.4f);
      logMsg("%s: FLASHBANG!", roleName(actor));
      break;
    }
    case SK_HANDS: {
      Member &t = G.party[ally];
      const int amt = 12 + 2 * mb.level;
      t.hp = std::min(maxHpOf(ally), t.hp + amt);
      addFtxt(partyPX(ally), 1.6f, partyPZ(ally), "+HEAL", 3, true);
      logMsg("%s: LAYING ON OF HANDS!", roleName(actor));
      break;
    }
    case SK_HYMN: {
      for (int i = 0; i < G.nEnemies; i++) {
        if (!G.enemies[i].alive) continue;
        addFx(enX(i), enZ(i), 0, 2, 0.9f);
        damageEnemy(i, 0.70f, actor, 1);
      }
      G.flash = std::max(G.flash, 0.6f);
      logMsg("%s: HYMN OF RUIN!", roleName(actor));
      break;
    }
    default: break;
  }
}

static void actionAttack(int actor) {
  G.actStance = memberWeapon(actor).stance;
  G.actSkill = 0;
  dealStanceHit(actor);
}
static void actionGuard(int actor) {
  G.actSkill = 0;
  G.actStance = 0;
  G.party[actor].guard = 1;
  overdriveGain(5);
  addFtxt(partyPX(actor), 1.4f, partyPZ(actor), "GUARD", 1, false);
  logMsg("%s GUARDS.", roleName(actor));
}
static void actionOverdrive(int actor) {
  G.actSkill = 0;
  G.actStance = 0;
  G.overdrive = 0;
  G.overdriveT = 0;
  logMsg("%s: THE THOUSAND CUTS!", roleName(actor));
  G.flash = 0.9f;
  for (int i = 0; i < G.nEnemies; i++) {
    if (!G.enemies[i].alive) continue;
    addFx(enX(i), enZ(i), 0, 2, 1.4f + 0.3f * (float)G.enemies[i].slot);
    G.enemies[i].guarding = 0;
    damageEnemy(i, 1.60f, actor, 1);
  }
}
static void actionItem(int actor, int item, int ally) {
  Member &t = G.party[ally];
  G.actSkill = 0;
  G.actItem = item;
  G.actAlly = ally;
  if (item == 0) {  // ration
    if (G.items[0] <= 0) return;
    G.items[0]--;
    t.hp = std::min(maxHpOf(ally), t.hp + 14);
    addFtxt(partyPX(ally), 1.6f, partyPZ(ally), "+14", 3, true);
    logMsg("%s: RATION.", roleName(actor));
  } else {  // tonic
    if (G.items[1] <= 0) return;
    G.items[1]--;
    t.mp = std::min(maxMpOf(ally), t.mp + 8);
    addFtxt(partyPX(ally), 1.6f, partyPZ(ally), "+8 SP", 3, true);
    logMsg("%s: TONIC.", roleName(actor));
  }
}

// --- victory ---------------------------------------------------------------------

static void resolveVictory() {
  goodBookUsedThisBattle = false;
  G.phase = PH_VICTORY;
  G.phaseT = 0;
  const StageDef &st = stageDef(G.stage);
  const bool boss = (st.type == N_BOSS);
  G.vGold += st.gold;
  G.gold += G.vGold;
  G.vDropWeapon = -1;
  G.vDropRelic = -1;
  if (G.nWeapons < MAX_WEAPONS && (boss || G.rng.chance(50))) {
    Weapon w = makeWeapon(G.rng, G.chapter);
    G.weapons[G.nWeapons] = w;
    G.vDropWeapon = G.nWeapons++;
  }
  if (boss || G.rng.chance(25)) {
    const uint8_t r = (uint8_t)G.rng.range(RL_COUNT);
    G.relics[r]++;
    G.vDropRelic = r;
    recalcHp();
  }
  // level ups after battle (level-up log lines)
  gainExp(G.vExp);
  if (G.trace) {
    std::fprintf(stderr, "  battle cleared: exp %d gold %d drop %d relic %d levels %d\n", G.vExp, G.vGold, G.vDropWeapon,
                 G.vDropRelic, G.vLevelUps);
  }
}

static void checkVictory() {
  if (totalAliveEnemies() == 0 && (G.phase == PH_ACT || G.phase == PH_BATTLE)) resolveVictory();
}

// --- enemy actions -----------------------------------------------------------------

static void enemyAct(int ei) {
  Enemy &e = G.enemies[ei];
  e.actT = 0;
  const int a = G.actor;
  (void)a;
  // pick a random living target
  auto randomTarget = [&]() {
    int idx[R_COUNT], n = 0;
    for (int m = 0; m < R_COUNT; m++)
      if (G.party[m].joined && G.party[m].alive) idx[n++] = m;
    return n ? idx[G.rng.range(n)] : -1;
  };
  switch (e.kind) {
    case E_TROOPER: {
      e.anim = 1;
      const int t = randomTarget();
      if (t >= 0) {
        addFx(partyPX(t), partyPZ(t), 0, 1, 0.5f);
        logMsg("TROOPER STABS %s", roleName(t));
        hitParty(t, 1.00f, ei, 2);
      }
      break;
    }
    case E_MARKSMAN: {
      e.anim = 2;
      for (int k = 0; k < 2; k++) {
        const int t = randomTarget();
        if (t < 0) break;
        addFx(partyPX(t), partyPZ(t), 0, 4, 0.6f);
        logMsg("MARKSMAN FIRES AT %s", roleName(t));
        hitParty(t, 0.62f, ei, 2);
      }
      break;
    }
    case E_SHIELD: {
      e.anim = 3;
      const int t = randomTarget();
      e.guarding = 1;
      if (t >= 0) {
        addFx(partyPX(t), partyPZ(t), 0, 0, 0.7f);
        logMsg("SHIELD BEARER SLAMS %s", roleName(t));
        hitParty(t, 1.10f, ei, 2);
      }
      break;
    }
    case E_SAPPER: {
      e.anim = 4;
      logMsg("SAPPER: MORTAR!");
      addFx(0, 0, 0, 3, 1.6f);
      G.shake = std::max(G.shake, 0.6f);
      for (int m = 0; m < R_COUNT; m++) {
        if (G.party[m].joined && G.party[m].alive) hitParty(m, 0.80f, ei, 2);
      }
      break;
    }
    case E_CAPTAIN: {
      e.anim = !e.rally ? 5 : 6;
      if (!e.rally) {
        e.rally = 1;
        for (int i = G.groups[e.group].start; i < G.groups[e.group].start + G.groups[e.group].count; i++) {
          if (G.enemies[i].alive) G.enemies[i].rally = 1;
        }
        addFtxt(enX(ei), 1.9f, enZ(ei), "RALLY!", 4, true);
        logMsg("CAPTAIN: RALLY! THE LINE HOLDS.");
      } else {
        const int t = randomTarget();
        if (t >= 0) {
          addFx(partyPX(t), partyPZ(t), 0, 0, 1.0f);
          logMsg("CAPTAIN: SABER ON %s", roleName(t));
          hitParty(t, 1.40f, ei, 2);
        }
      }
      break;
    }
    case E_ASSESSOR: {
      const int step = (G.round + e.slot) % 3;
      if (!e.summonUsed && e.hp * 2 < e.maxhp) {
        e.anim = 7;
        e.summonUsed = 1;
        e.hp = std::min(e.maxhp, e.hp + 40);
        e.guarding = 1;
        addFtxt(enX(ei), 1.9f, enZ(ei), "SIGNAL BEACON", 1, true);
        logMsg("THE ASSESSOR LIGHTS HIS BEACON. HE STEELS.");
      } else if (step == 0) {
        e.anim = 8;
        logMsg("THE ASSESSOR: LEDGER OF DEATHS");
        for (int m = 0; m < R_COUNT; m++)
          if (G.party[m].joined && G.party[m].alive) hitParty(m, 0.70f, ei, 2);
        addFx(-3, 0, 0, 2, 1.8f);
        G.flash = std::max(G.flash, 0.5f);
      } else {
        e.anim = 9;
        const int t = randomTarget();
        if (t >= 0) {
          addFx(partyPX(t), partyPZ(t), 0, 1, 1.1f);
          logMsg("THE ASSESSOR: VERDICT ON %s", roleName(t));
          hitParty(t, 1.70f, ei, 2);
        }
      }
      break;
    }
    default: break;
  }
}

// --- turn flow ------------------------------------------------------------------

void setupBattle(int stageIndex) {
  initEnemiesForStage(stageIndex);
  G.round = 1;
  G.overdrive = 0;
  G.actor = 0;
  G.bsub = BS_CMD;
  G.cursor = 0;
  G.targetGroup = 0;
  G.targetAlly = 0;
  G.nFx = 0;
  G.vExp = 0, G.vGold = 0, G.vLevelUps = 0, G.vDropWeapon = -1, G.vDropRelic = -1;
  goodBookUsedThisBattle = false;
  for (int m = 0; m < R_COUNT; m++) {
    Member &mb = G.party[m];
    mb.guard = 0;
    mb.acted = false;
    mb.hitT = mb.actT = 9.0f;
  }
  for (int i = 0; i < G.nEnemies; i++) {
    G.enemies[i].stun = 0, G.enemies[i].guarding = 0, G.enemies[i].hitT = 9.0f, G.enemies[i].deadT = 9.0f,
        G.enemies[i].actT = 9.0f;
  }
  G.log[0][0] = G.log[1][0] = G.log[2][0] = 0;
  G.logT[0] = G.logT[1] = G.logT[2] = 9.0f;
  // first hand
  int first = -1;
  for (int m = 0; m < R_COUNT; m++)
    if (G.party[m].joined && G.party[m].alive) {
      first = m;
      break;
    }
  G.actor = first >= 0 ? first : 0;
  G.phase = PH_BATTLE;
  G.phaseT = 0;
  G.botT = 0;
  const StageDef &st = stageDef(stageIndex);
  if (G.trace) std::fprintf(stderr, "t=%6.2f BATTLE %s (%d groups)\n", (double)G.time, st.title, G.nGroups);
}

static void beginEnemyPhaseEnd() {
  if (G.trace) {
    std::fprintf(stderr, "  t=%6.2f r%d end: p0=%d p1=%d p2=%d en=%d\n", (double)G.time, G.round, G.party[0].hp,
                 G.party[1].hp, G.party[2].hp, totalAliveEnemies());
  }
  // round wrap: reset guards/flags, new party round
  G.round++;
  for (int m = 0; m < R_COUNT; m++) {
    G.party[m].guard = 0;
    G.party[m].acted = false;
  }
  for (int i = 0; i < G.nEnemies; i++) G.enemies[i].guarding = 0;
  int first = -1;
  for (int m = 0; m < R_COUNT; m++)
    if (G.party[m].joined && G.party[m].alive) {
      G.party[m].mp = std::min(maxMpOf(m), G.party[m].mp + 1);
      if (first < 0) first = m;
    }
  if (first < 0) return;
  G.actor = first;
  G.bsub = BS_CMD;
  G.cursor = 0;
  G.phase = PH_BATTLE;
  G.botT = 0;
}

static void campRest() {
  for (int m = 0; m < R_COUNT; m++) {
    Member &mb = G.party[m];
    if (!mb.joined) continue;
    mb.alive = true;
    if (mb.hp < maxHpOf(m)) mb.hp = std::min(maxHpOf(m), mb.hp + maxHpOf(m) / 2 + 2);
    mb.mp = maxMpOf(m);
    mb.guard = 0;
    mb.acted = false;
    mb.deadT = 9.0f;
  }
  G.restCount++;
  logMsg("THE PARTY RESTS BY THE WHEELS. HALF HEALED, SP FULL.");
}

// --- stages ---------------------------------------------------------------------

void enterStage(int index) {
  if (index >= stageCount()) index = stageCount() - 1;
  G.stage = index;
  const StageDef &st = stageDef(index);
  const int prevChapter = G.chapter;
  G.chapter = st.chapter;
  if (st.chapter != prevChapter) buildSceneForChapter(st.chapter);
  if (G.trace) std::fprintf(stderr, "t=%6.2f STAGE %d ch%d type %d %s\n", (double)G.time, index, (int)st.chapter,
                            (int)st.type, st.title);
  switch (st.type) {
    case N_TEXT: {
      // recruits join as their scene opens
      if (index == 2 && !G.party[R_MABEL].joined) {
        G.party[R_MABEL].joined = true;
        initMember(R_MABEL);
      }
      if (index == 10 && !G.party[R_JOSIAH].joined) {
        G.party[R_JOSIAH].joined = true;
        initMember(R_JOSIAH);
      }
      G.phase = PH_TEXT;
      G.phaseT = 0;
      G.textLine = 0;
      G.typeT = 0;
      checkpoint = G;
      if (st.speaker[0] == 0 || !G.party[0].joined) {
        // chapter openings double as the save point
      }
      break;
    }
    case N_BATTLE:
    case N_BOSS:
      setupBattle(index);
      break;
    case N_CAMP:
      genShop();
      G.campSel = 0;
      G.restCount = 0;
      G.phase = PH_CAMP;
      G.phaseT = 0;
      checkpoint = G;
      break;
    case N_ENDING:
      G.phase = PH_ENDING;
      G.phaseT = 0;
      break;
  }
}

static void advanceText() {
  const StageDef &st = stageDef(G.stage);
  int lines = 0;
  for (int i = 0; i < 4; i++)
    if (st.lines[i]) lines++;
  if (G.textLine < lines) {
    G.textLine++;
    G.typeT = 0;
    if (G.textLine >= lines) {
      // finished the node
      enterStage(G.stage + 1);
    }
  }
}


// preview helper: set up the first battle and play one named action at once
void devAct(const char *name) {
  newGame(20261221ull);
  enterStage(1);
  G.party[R_MABEL].joined = true;
  initMember(R_MABEL);
  G.party[R_JOSIAH].joined = true;
  initMember(R_JOSIAH);
  int m = R_EARL;
  if (!std::strcmp(name, "cover") || !std::strcmp(name, "flash") || !std::strcmp(name, "thrust_gun") ||
      !std::strcmp(name, "cleave_gun") || !std::strcmp(name, "spin_gun") || !std::strcmp(name, "lunge_gun"))
    m = R_MABEL;
  else if (!std::strcmp(name, "hands") || !std::strcmp(name, "hymn")) m = R_JOSIAH;
  G.actor = m;
  G.phase = PH_BATTLE;
  G.bsub = BS_CMD;
  auto stanceOf = [&](const char *n) {
    if (std::strstr(n, "cleave")) return S_CLEAVE;
    if (std::strstr(n, "spin")) return S_SPIN;
    if (std::strstr(n, "lunge")) return S_LUNGE;
    return S_THRUST;
  };
  if (!std::strcmp(name, "thrust") || !std::strcmp(name, "cleave") || !std::strcmp(name, "spin") ||
      !std::strcmp(name, "lunge") || !std::strcmp(name, "thrust_gun") || !std::strcmp(name, "cleave_gun") ||
      !std::strcmp(name, "spin_gun") || !std::strcmp(name, "lunge_gun")) {
    actionAttack(m);
    G.actStance = stanceOf(name);
    startAct(0);
  } else if (!std::strcmp(name, "hurl")) {
    G.targetGroup = 0;
    actionSkill(m, SK_HURL, 0, 0);
    startAct(1);
  } else if (!std::strcmp(name, "cuts")) {
    G.targetGroup = 0;
    actionSkill(m, SK_CUTS, 0, 0);
    startAct(1);
  } else if (!std::strcmp(name, "cover")) {
    actionSkill(m, SK_COVER, 0, 0);
    startAct(1);
  } else if (!std::strcmp(name, "flash")) {
    G.targetGroup = 0;
    actionSkill(m, SK_FLASH, 0, 0);
    startAct(1);
  } else if (!std::strcmp(name, "hands")) {
    actionSkill(m, SK_HANDS, 0, R_EARL);
    startAct(1);
  } else if (!std::strcmp(name, "hymn")) {
    actionSkill(m, SK_HYMN, 0, 0);
    startAct(1);
  } else if (!std::strcmp(name, "guard")) {
    actionGuard(m);
    startAct(3);
  } else if (!std::strcmp(name, "item")) {
    actionItem(m, 0, m);
    startAct(2);
  } else if (!std::strcmp(name, "overdrive")) {
    G.overdrive = 100;
    actionOverdrive(m);
    startAct(4);
  }
  G.phaseT = 0;
}

void newGame(uint64_t seed) {
  G = Game();
  G.seed = seed;
  G.rng.s = seed * 6364136223846793005ull + 1442695040888963407ull;
  buildSceneForChapter(1);
  G.party[R_EARL].joined = true;
  initMember(R_EARL);
  G.gold = 12;
  G.items[0] = 2, G.items[1] = 1;
  G.overdrive = 0;
  enterStage(0);
  checkpoint = G;
}

// --- bot ----------------------------------------------------------------------

static void botChooseAndAct();

static void updateBot(float dt) {
  G.botT += dt;
  switch (G.phase) {
    case PH_TITLE:
      if (G.botT >= 0.5f) {
        const bool mashF = G.mash, godF = G.god, trF = G.trace;
        newGame(20261221ull);
        G.bot = true, G.mash = mashF, G.god = godF, G.trace = trF;
        G.botT = 0;
      }
      break;
    case PH_TEXT:
      if (G.botT >= 0.75f) {
        G.botT = 0;
        advanceText();
      }
      break;
    case PH_BATTLE:
      if (G.botT >= 0.55f && G.bsub == BS_CMD) {
        G.botT = 0;
        botChooseAndAct();
      }
      break;
    case PH_VICTORY:
      if (G.botT >= 1.4f) {
        G.botT = 0;
        enterStage(G.stage + 1);
      }
      break;
    case PH_CAMP:
      if (G.botT >= 0.6f) {
        G.botT = 0;
        if (G.restCount == 0) {
          campRest();
          checkpoint = G;
        } else if (G.mash) {
          enterStage(G.stage + 1);
        } else if (G.botStep == 0) {
          G.shopSel = 0;
          G.phase = PH_SHOP;
          G.phaseT = 0;
          G.botStep = 1;
        } else if (G.botStep == 1) {
          G.equipMember = 0;
          G.equipSel = -1;
          G.equipSide = 1;
          G.phase = PH_EQUIP;
          G.phaseT = 0;
          G.botStep = 2;
        } else {
          G.botStep = 0;
          enterStage(G.stage + 1);
        }
      }
      break;
    case PH_SHOP:
      if (G.botT >= 0.5f) {
        G.botT = 0;
        // buy rations while affordable, then leave
        if (G.gold >= 8 && G.items[0] < 6) {
          G.gold -= 8;
          G.items[0]++;
        } else {
          G.phase = PH_CAMP;
          G.phaseT = 0;
        }
      }
      break;
    case PH_EQUIP:
      if (G.botT >= 0.7f) {
        G.botT = 0;
        // equip the best weapon to each hand that lacks one
        for (int m = 0; m < R_COUNT; m++) {
          if (!G.party[m].joined) continue;
          int best = -1, bestScore = -1;
          for (int i = 0; i < G.nWeapons; i++) {
            bool taken = false;
            for (int o = 0; o < R_COUNT; o++)
              if (o != m && G.party[o].joined && G.party[o].weapon == i) taken = true;
            if (!taken && weaponScore(G.weapons[i]) > bestScore) bestScore = weaponScore(G.weapons[i]), best = i;
          }
          if (best >= 0 && (G.party[m].weapon < 0 || weaponScore(G.weapons[best]) > weaponScore(memberWeapon(m))))
            G.party[m].weapon = best;
        }
        G.phase = PH_CAMP;
        G.phaseT = 0;
      }
      break;
    case PH_GAMEOVER:
      if (G.botT >= 1.5f) {
        const bool botF = G.bot, mashF = G.mash, godF = G.god, trF = G.trace;
        G = checkpoint;
        G.bot = botF, G.mash = mashF, G.god = godF, G.trace = trF;
        for (int m = 0; m < R_COUNT; m++) {
          if (!G.party[m].joined) continue;
          G.party[m].alive = true;
          G.party[m].hp = maxHpOf(m);
          G.party[m].mp = maxMpOf(m);
          G.party[m].guard = 0;
          G.party[m].acted = false;
        }
        G.phaseT = 0;
      }
      break;
    default: break;
  }
}

static int firstAliveGroup() {
  for (int g = 0; g < G.nGroups; g++)
    if (aliveInGroup(g) > 0) return g;
  return -1;
}

static int weakestAlly() {
  int w = -1;
  for (int m = 0; m < R_COUNT; m++) {
    const Member &t = G.party[m];
    if (!t.joined || !t.alive) continue;
    if (w < 0 || t.hp * 100 / maxHpOf(m) < G.party[w].hp * 100 / maxHpOf(w)) w = m;
  }
  return w;
}

static float groupThreat(int g) {
  const int cnt = aliveInGroup(g);
  if (cnt <= 0) return -1.0f;
  float t = 0;
  int tot = 0;
  bool allStun = true;
  for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count; i++) {
    const Enemy &e = G.enemies[i];
    if (!e.alive) continue;
    if (!e.stun) allStun = false;
    tot += e.hp;
    switch (e.kind) {
      case E_ASSESSOR: t += 5.0f; break;
      case E_CAPTAIN: t += 3.0f; break;
      case E_SAPPER: t += 3.2f; break;
      case E_MARKSMAN: t += 2.4f; break;
      case E_TROOPER: t += 1.2f; break;
      case E_SHIELD: t += 1.0f; break;
      default: break;
    }
  }
  t += 0.5f * (float)cnt;
  if (tot <= 16) t += 1.4f;  // finishable
  if (allStun) t *= 0.2f;
  return t;
}

static int bestGroup() {
  int best = -1;
  float bt = -1;
  for (int g = 0; g < G.nGroups; g++) {
    const float t = groupThreat(g);
    if (t > bt) bt = t, best = g;
  }
  return best;
}

static void botChooseAndAct() {
  if (G.bsub != BS_CMD) return;
  const int m = G.actor;
  Member &mb = G.party[m];
  if (!mb.joined || !mb.alive) return;
  if (G.trace) {
    std::fprintf(stderr, "  t=%6.2f r%d m%d hp=%d/%d mp=%d od=%d en=%d\n", (double)G.time, G.round, m, mb.hp, maxHpOf(m),
                 mb.mp, G.overdrive, totalAliveEnemies());
  }
  // the button masher: always ATTACK, first living group
  if (G.mash) {
    const int g = firstAliveGroup();
    if (g < 0) return;
    G.targetGroup = g;
    actionAttack(m);
    startAct(0);
    return;
  }
  const int gBest = bestGroup();
  if (gBest < 0) return;
  bool anyBoss = false;
  for (int i = 0; i < G.nEnemies; i++)
    if (G.enemies[i].alive && G.enemies[i].boss) anyBoss = true;
  // overdrive when ready and worth it
  if (G.overdrive >= 100 && (totalAliveEnemies() >= 2 || anyBoss)) {
    actionOverdrive(m);
    startAct(4);
    return;
  }
  const int weak = weakestAlly();
  const bool lowAlly = weak >= 0 && G.party[weak].hp * 100 < maxHpOf(weak) * 42;
  const bool josiahHeals = G.party[R_JOSIAH].joined && G.party[R_JOSIAH].alive &&
                           G.party[R_JOSIAH].mp >= skillSp(SK_HANDS);
  // spend a ration when someone is in trouble and no one can heal
  if (lowAlly && !josiahHeals && G.items[0] > 0 && weak != -1) {
    actionItem(m, 0, weak);
    startAct(2);
    return;
  }
  if (m == R_JOSIAH) {
    if (weak >= 0 && G.party[weak].hp * 100 < maxHpOf(weak) * 55 && mb.mp >= skillSp(SK_HANDS)) {
      actionSkill(m, SK_HANDS, 0, weak);
      startAct(1);
      return;
    }
    if (totalAliveEnemies() >= 3 && mb.mp >= skillSp(SK_HYMN)) {
      actionSkill(m, SK_HYMN, 0, 0);
      startAct(1);
      return;
    }
  } else if (m == R_EARL) {
    if (mb.hp * 100 < maxHpOf(m) * 22 && G.items[0] > 0) {
      actionItem(m, 0, m);
      startAct(2);
      return;
    }
    // estimate kills: cuts (whole group, 1.15) vs hurl (two random, 1.5)
    const float A = (float)memberAtk(m) * 100.0f;
    int cutsKills = 0, cutsAlive = 0;
    for (int i = G.groups[gBest].start; i < G.groups[gBest].start + G.groups[gBest].count; i++) {
      const Enemy &e = G.enemies[i];
      if (!e.alive) continue;
      cutsAlive++;
      if ((int)(A * 1.15f / (100.0f + (float)e.def * 4.0f)) >= e.hp) cutsKills++;
    }
    int hurlKills = 0;
    for (int i = G.groups[gBest].start; i < G.groups[gBest].start + G.groups[gBest].count && hurlKills < 2; i++) {
      const Enemy &e = G.enemies[i];
      if (!e.alive) continue;
      if ((int)(A * 1.50f / (100.0f + (float)e.def * 4.0f)) >= e.hp) hurlKills++;
    }
    int hul = hurlKills > 2 ? 2 : hurlKills;
    if (mb.mp >= skillSp(SK_CUTS) && (cutsKills >= 2 || (cutsKills >= 1 && cutsAlive >= 3))) {
      G.targetGroup = gBest;
      actionSkill(m, SK_CUTS, gBest, 0);
      startAct(1);
      return;
    }
    if (mb.mp >= skillSp(SK_HURL) && hul >= 1) {
      G.targetGroup = gBest;
      actionSkill(m, SK_HURL, gBest, 0);
      startAct(1);
      return;
    }
    if (mb.mp >= skillSp(SK_CUTS) && cutsAlive >= 2) {
      G.targetGroup = gBest;
      actionSkill(m, SK_CUTS, gBest, 0);
      startAct(1);
      return;
    }
    if (mb.mp >= skillSp(SK_HURL)) {
      G.targetGroup = gBest;
      actionSkill(m, SK_HURL, gBest, 0);
      startAct(1);
      return;
    }
  } else if (m == R_MABEL) {
    if (mb.mp >= skillSp(SK_FLASH) && aliveInGroup(gBest) >= 2) {
      G.targetGroup = gBest;
      actionSkill(m, SK_FLASH, gBest, 0);
      startAct(1);
      return;
    }
    if (mb.mp >= skillSp(SK_COVER) && totalAliveEnemies() >= 3) {
      actionSkill(m, SK_COVER, 0, 0);
      startAct(1);
      return;
    }
  }
  // guard if badly hurt and nothing else helps
  if (mb.hp * 100 < maxHpOf(m) * 20 && G.items[0] == 0) {
    actionGuard(m);
    startAct(3);
    return;
  }
  // plain attack, aiming at the group with a live target
  G.targetGroup = gBest;
  G.cursor = 0;
  actionAttack(m);
  startAct(0);
}

// --- input ---------------------------------------------------------------------

static int cmdCount() {
  const Member &mb = G.party[G.actor];
  int n = 4;  // attack, skill, item, guard
  if (G.overdrive >= 100) n++;
  (void)mb;
  return n;
}

static void trySkill(int idx, int *cost) {
  const int sk = skillAt(G.actor, idx);
  *cost = skillSp(sk);
}

static void finishActPhase() {
  // called when the action beat is over
  if (G.phase != PH_ACT) return;
  if (totalAliveEnemies() == 0) {
    resolveVictory();
    return;
  }
  if (partyAlive() == 0) return;  // gameover already set
  afterPartyAction();
}

static void confirmCommand(int idx) {
  Member &mb = G.party[G.actor];
  const int hasOD = G.overdrive >= 100 ? 1 : 0;
  // command order: 0 attack, 1 skill, 2 item, 3 guard, [4 overdrive]
  if (idx == 0) {
    G.pendingSkill = SK_NONE;
    G.bsub = BS_GROUP;
    G.targetGroup = 0;
    for (int g = 0; g < G.nGroups; g++)
      if (aliveInGroup(g) > 0) {
        G.targetGroup = g;
        break;
      }
  } else if (idx == 1) {
    G.bsub = BS_SKILL;
    G.cursor = 0;
  } else if (idx == 2) {
    G.bsub = BS_ITEM;
    G.cursor = 0;
  } else if (idx == 3) {
    actionGuard(G.actor);
    startAct(3);
  } else if (hasOD && idx == 4) {
    actionOverdrive(G.actor);
    startAct(4);
  }
  (void)mb;
}

static void confirmSkill(int idx) {
  Member &mb = G.party[G.actor];
  const int sk = skillAt(G.actor, idx);
  if (mb.mp < skillSp(sk)) return;
  G.pendingSkill = sk;
  if (sk == SK_HANDS) {
    G.bsub = BS_ALLY;
    G.targetAlly = 0;
    for (int m = 0; m < R_COUNT; m++)
      if (G.party[m].joined && G.party[m].alive) {
        G.targetAlly = m;
        break;
      }
  } else {
    G.bsub = BS_GROUP;
    G.targetGroup = 0;
    for (int g = 0; g < G.nGroups; g++)
      if (aliveInGroup(g) > 0) {
        G.targetGroup = g;
        break;
      }
  }
}

static void confirmTarget() {
  const int m = G.actor;
  if (G.bsub == BS_GROUP) {
    if (aliveInGroup(G.targetGroup) == 0) return;
    const int sk = G.pendingSkill;
    if (sk != SK_NONE && G.party[m].mp >= skillSp(sk)) {
      actionSkill(m, sk, G.targetGroup, 0);
      G.pendingSkill = SK_NONE;
      startAct(1);
    } else {
      actionAttack(m);
      startAct(0);
    }
  } else if (G.bsub == BS_ALLY) {
    const int sk = G.pendingSkill;
    if (sk == SK_HANDS) {
      if (G.party[m].mp < skillSp(sk)) return;
      actionSkill(m, sk, 0, G.targetAlly);
      G.pendingSkill = SK_NONE;
      startAct(1);
    } else if (sk == SK_NONE && G.pendingItem >= 0) {
      actionItem(m, G.pendingItem, G.targetAlly);
      G.pendingItem = -1;
      startAct(2);
    }
  }
}

static void cycleGroup(int dir) {
  for (int k = 0; k < G.nGroups; k++) {
    G.targetGroup = (G.targetGroup + dir + G.nGroups) % G.nGroups;
    if (aliveInGroup(G.targetGroup) > 0) return;
  }
}

static void cycleAlly(int dir) {
  for (int k = 0; k < R_COUNT; k++) {
    G.targetAlly = (G.targetAlly + dir + R_COUNT) % R_COUNT;
    if (G.party[G.targetAlly].joined && G.party[G.targetAlly].alive) return;
  }
}

static void handleBattleInput() {
  switch (G.bsub) {
    case BS_CMD: {
      const int n = cmdCount();
      if (G.pressed & (1u << 0)) G.cursor = (G.cursor + n - 1) % n;   // up
      if (G.pressed & (1u << 1)) G.cursor = (G.cursor + 1) % n;       // down
      if (G.pressed & (1u << 4)) confirmCommand(G.cursor);
      break;
    }
    case BS_SKILL: {
      if (G.pressed & (1u << 0)) G.cursor = (G.cursor + 1) % 2;
      if (G.pressed & (1u << 1)) G.cursor = (G.cursor + 1) % 2;
      if (G.pressed & (1u << 4)) confirmSkill(G.cursor);
      if (G.pressed & (1u << 5)) G.bsub = BS_CMD;
      break;
    }
    case BS_ITEM: {
      if (G.pressed & ((1u << 0) | (1u << 1))) G.cursor = (G.cursor + 1) % 2;
      if (G.pressed & (1u << 4)) {
        if (G.items[G.cursor] > 0) {
          G.pendingItem = G.cursor;
          G.pendingSkill = SK_NONE;
          G.bsub = BS_ALLY;
          G.targetAlly = 0;
          for (int m = 0; m < R_COUNT; m++)
            if (G.party[m].joined && G.party[m].alive) {
              G.targetAlly = m;
              break;
            }
        }
      }
      if (G.pressed & (1u << 5)) G.bsub = BS_CMD;
      break;
    }
    case BS_GROUP: {
      if (G.pressed & ((1u << 0) | (1u << 2))) cycleGroup(-1);
      if (G.pressed & ((1u << 1) | (1u << 3))) cycleGroup(1);
      if (G.pressed & (1u << 4)) confirmTarget();
      if (G.pressed & (1u << 5)) {
        if (G.pendingSkill != SK_NONE) {
          G.pendingSkill = SK_NONE;
          G.bsub = BS_SKILL;
        } else {
          G.bsub = BS_CMD;
        }
      }
      break;
    }
    case BS_ALLY: {
      if (G.pressed & ((1u << 0) | (1u << 2))) cycleAlly(-1);
      if (G.pressed & ((1u << 1) | (1u << 3))) cycleAlly(1);
      if (G.pressed & (1u << 4)) confirmTarget();
      if (G.pressed & (1u << 5)) {
        if (G.pendingSkill != SK_NONE) {
          G.pendingSkill = SK_NONE;
          G.bsub = BS_SKILL;
        } else {
          G.bsub = BS_ITEM;
        }
      }
      break;
    }
  }
}

static void handleCampInput() {
  const int n = 4;
  if (G.pressed & (1u << 0)) G.campSel = (G.campSel + n - 1) % n;
  if (G.pressed & (1u << 1)) G.campSel = (G.campSel + 1) % n;
  if (G.pressed & (1u << 4)) {
    switch (G.campSel) {
      case 0:
        campRest();
        break;
      case 1:
        G.shopSel = 0;
        G.phase = PH_SHOP;
        G.phaseT = 0;
        break;
      case 2:
        G.equipMember = 0;
        G.equipSel = -1;  // -1 = the starter row
        G.equipSide = 0;
        G.phase = PH_EQUIP;
        G.phaseT = 0;
        break;
      case 3:
        enterStage(G.stage + 1);
        break;
    }
  }
}

static void handleShopInput() {
  if (G.pressed & (1u << 0)) G.shopSel = (G.shopSel + G.shopCount - 1) % std::max(1, G.shopCount);
  if (G.pressed & (1u << 1)) G.shopSel = (G.shopSel + 1) % std::max(1, G.shopCount);
  if (G.pressed & (1u << 4)) {
    ShopItem &it = G.shop[G.shopSel];
    if (!it.sold && G.gold >= it.price) {
      bool ok = true;
      if (it.kind == SHOP_WEAPON) {
        if (G.nWeapons >= MAX_WEAPONS) ok = false;
        else {
          G.weapons[G.nWeapons++] = it.wpn;
        }
      } else if (it.kind == SHOP_RELIC) {
        G.relics[it.relic]++;
        recalcHp();
      } else if (it.kind == SHOP_RATION) {
        G.items[0]++;
      } else if (it.kind == SHOP_TONIC) {
        G.items[1]++;
      }
      if (ok) {
        G.gold -= it.price;
        it.sold = true;
      }
    }
  }
  if (G.pressed & (1u << 5)) {
    G.phase = PH_CAMP;
    G.phaseT = 0;
  }
}

static void handleEquipInput() {
  Member &mb = G.party[G.equipMember];
  if (G.pressed & (1u << 2)) G.equipSide = 0;
  if (G.pressed & (1u << 3)) G.equipSide = 1;
  if (G.pressed & (1u << 0)) {
    if (G.equipSide == 0) {
      do {
        G.equipMember = (G.equipMember + R_COUNT - 1) % R_COUNT;
      } while (!G.party[G.equipMember].joined);
    } else {
      if (G.equipSel > -1) G.equipSel--;
    }
  }
  if (G.pressed & (1u << 1)) {
    if (G.equipSide == 0) {
      do {
        G.equipMember = (G.equipMember + 1) % R_COUNT;
      } while (!G.party[G.equipMember].joined);
    } else {
      if (G.equipSel < G.nWeapons - 1) G.equipSel++;
    }
  }
  if (G.pressed & (1u << 4)) {
    if (G.equipSide == 1) {
      // equip G.equipSel to member (steal from another if needed)
      for (int m = 0; m < R_COUNT; m++) {
        if (m != G.equipMember && G.party[m].weapon == G.equipSel) G.party[m].weapon = -1;
      }
      G.party[G.equipMember].weapon = G.equipSel;
    }
  }
  if (G.pressed & (1u << 5)) {
    G.phase = PH_CAMP;
    G.phaseT = 0;
  }
  (void)mb;
}

// --- main update -------------------------------------------------------------------

static void enemyPhaseTick(float dt) {
  // walk groups and members, acting one every 0.45 s
  G.enemyTimer -= dt;
  if (G.enemyTimer > 0) return;
  // find the next living enemy that has not acted
  while (G.enemyG < G.nGroups) {
    Group &gr = G.groups[G.enemyG];
    while (G.enemyI < gr.count) {
      const int ei = gr.start + G.enemyI;
      Enemy &e = G.enemies[ei];
      if (e.alive) {
        if (e.stun) {
          e.stun--;
          addFtxt(enX(ei), 1.7f, enZ(ei), "STUNNED", 1, false);
          G.enemyI++;
          G.enemyTimer = 0.22f;
          return;
        }
        // every living enemy acts once a round
        G.enemyI++;
        enemyAct(ei);
        G.enemyTimer = 0.40f;
        // party wiped?
        if (G.phase == PH_GAMEOVER) return;
        return;
      }
      G.enemyI++;
    }
    G.enemyG++;
    G.enemyI = 0;
  }
  // everyone acted: next round
  G.enemyTimer = 0.25f;
  if (partyAlive() > 0) beginEnemyPhaseEnd();
}

static void tickFx(float dt) {
  G.shake = std::max(0.0f, G.shake - dt * 2.5f);
  G.flash = std::max(0.0f, G.flash - dt * 2.2f);
  for (int i = 0; i < 24; i++)
    if (G.ftxt[i].t < 1.0f) G.ftxt[i].t += dt * 1.5f;
  for (int i = 0; i < G.nFx; i++)
    if (G.fx[i].t < 1.0f) G.fx[i].t += dt * 2.4f;
  for (int i = 0; i < 3; i++) G.logT[i] += dt;
  for (int m = 0; m < R_COUNT; m++) {
    Member &mb = G.party[m];
    if (mb.hitT < 9.0f) mb.hitT += dt;
    if (mb.actT < 9.0f) mb.actT += dt;
    if (mb.deadT < 9.0f) mb.deadT += dt;
  }
  for (int i = 0; i < G.nEnemies; i++) {
    Enemy &e = G.enemies[i];
    if (e.hitT < 9.0f) e.hitT += dt;
    if (e.actT < 9.0f) e.actT += dt;
    if (e.deadT < 9.0f) e.deadT += dt;
  }
}

void updateGame(float dt) {
  static Phase logPhase = PH_TITLE;
  if (G.trace && G.phase != logPhase) {
    std::fprintf(stderr, "t=%6.2f phase %d -> %d  stage %d gold %d\n", (double)G.time, (int)logPhase, (int)G.phase,
                 G.stage, G.gold);
  }
  logPhase = G.phase;

  G.time += dt;
  G.phaseT += dt;
  if (G.phase == PH_TEXT) G.typeT += dt;
  tickFx(dt);

  G.pressed = (uint16_t)(G.btn & ~G.btnPrev);
  G.btnPrev = G.btn;

  if (G.bot) {
    updateBot(dt);
  } else {
    switch (G.phase) {
      case PH_TITLE:
        if (G.pressed & (1u << 4)) {
          const bool godF = G.god, trF = G.trace;
          newGame(20261221ull);
          G.god = godF, G.trace = trF;
        }
        break;
      case PH_TEXT:
        if (G.pressed & (1u << 4)) advanceText();
        break;
      case PH_BATTLE:
        handleBattleInput();
        break;
      case PH_ACT:
        break;
      case PH_VICTORY:
        if (G.phaseT > 0.5f && (G.pressed & (1u << 4))) enterStage(G.stage + 1);
        break;
      case PH_GAMEOVER:
        if (G.phaseT > 1.0f && (G.pressed & (1u << 4))) {
          const bool b0 = G.bot, m0 = G.mash, g0 = G.god, tr0 = G.trace;
          G = checkpoint;
          G.bot = b0, G.mash = m0, G.god = g0, G.trace = tr0;
          for (int m = 0; m < R_COUNT; m++) {
            if (!G.party[m].joined) continue;
            G.party[m].alive = true;
            G.party[m].hp = maxHpOf(m);
            G.party[m].mp = maxMpOf(m);
            G.party[m].guard = 0;
            G.party[m].acted = false;
          }
          G.phaseT = 0;
        }
        break;
      case PH_CAMP:
        handleCampInput();
        break;
      case PH_SHOP:
        handleShopInput();
        break;
      case PH_EQUIP:
        handleEquipInput();
        break;
      case PH_ENDING:
        if (G.phaseT > 2.0f && (G.pressed & (1u << 4))) {
          newGame(G.seed + 1);
        }
        break;
      default: break;
    }
  }

  // timed states run for both player and bot
  switch (G.phase) {
    case PH_ACT: {
      G.actTime += dt;
      if (G.actTime >= 0.62f) finishActPhase();
      break;
    }
    case PH_ENEMY:
      enemyPhaseTick(dt);
      break;
    default: break;
  }
  if (G.overdriveT < 9.0f) G.overdriveT += dt;
  // clamp
  recalcHp();
}

}  // namespace hf
