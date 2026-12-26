// HOMEFIELD — the ShapoGFX application glue.

#include <cstdlib>
#include <cstring>

#include "app.hpp"

#include "game.hpp"

namespace hf {
void appSetup(int w, int h) {
  renderInit(w, h);
  newGame(20261221ull);
  G.phase = PH_TITLE;
  G.phaseT = 0;
  checkpoint = G;
}
void appUpdate(const app::Frame &frame) {
  G.btn = frame.buttons;
  updateGame(frame.dt);
  renderBuild();
}
}  // namespace hf

namespace app {
namespace {
void command(const char *line) {
  using namespace hf;
  if (!std::strcmp(line, "auto")) {
    G.bot = true;
    G.botT = 0;
  } else if (!std::strcmp(line, "mash")) {
    G.bot = true;
    G.mash = true;
    G.botT = 0;
  } else if (!std::strcmp(line, "god")) {
    G.god = true;
  } else if (!std::strcmp(line, "trace")) {
    G.trace = true;
  } else if (!std::strncmp(line, "act ", 4)) {
    devAct(line + 4);
  } else if (!std::strncmp(line, "pose ", 5)) {
    newGame(20261221ull);
    enterStage(1);
    const char *w = line + 5;
    if (!std::strcmp(w, "skill")) {
      G.bsub = BS_SKILL;
      G.cursor = 0;
    } else if (!std::strcmp(w, "item")) {
      G.bsub = BS_ITEM;
      G.cursor = 1;
    } else if (!std::strcmp(w, "group")) {
      G.bsub = BS_GROUP;
      G.targetGroup = 1;
    } else if (!std::strcmp(w, "ally")) {
      G.bsub = BS_ALLY;
      G.pendingSkill = SK_HANDS;
      G.pendingItem = -1;
      G.targetAlly = R_EARL;
    }
    G.phaseT = 0;
  } else if (!std::strncmp(line, "seed ", 5)) {
    const uint64_t sd = std::strtoull(line + 5, nullptr, 10);
    const bool b = G.bot, ms = G.mash, g = G.god, t = G.trace;
    newGame(sd ? sd : 1ull);
    G.bot = b, G.mash = ms, G.god = g, G.trace = t;
  } else if (!std::strncmp(line, "chapter ", 8)) {
    const int ch = std::atoi(line + 8);
    const bool b = G.bot, ms = G.mash, g = G.god, t = G.trace;
    newGame(20261221ull);
    G.bot = b, G.mash = ms, G.god = g, G.trace = t;
    if (ch >= 2) {
      G.party[R_MABEL].joined = true;
      initMember(R_MABEL);
      G.party[R_MABEL].level = 3;
      G.party[R_MABEL].maxhp += 10, G.party[R_MABEL].maxmp += 4, G.party[R_MABEL].atk += 4, G.party[R_MABEL].def += 2;
      G.party[R_MABEL].hp = G.party[R_MABEL].maxhp, G.party[R_MABEL].mp = G.party[R_MABEL].maxmp;
      G.party[R_EARL].level = 3;
      G.party[R_EARL].maxhp += 14, G.party[R_EARL].maxmp += 2, G.party[R_EARL].atk += 4, G.party[R_EARL].def += 2;
      G.party[R_EARL].hp = G.party[R_EARL].maxhp, G.party[R_EARL].mp = G.party[R_EARL].maxmp;
      G.gold = 40;
      enterStage(8);
    }
    if (ch >= 3) {
      G.party[R_JOSIAH].joined = true;
      initMember(R_JOSIAH);
      G.party[R_JOSIAH].level = 5;
      G.party[R_JOSIAH].maxhp += 24, G.party[R_JOSIAH].maxmp += 12, G.party[R_JOSIAH].atk += 4, G.party[R_JOSIAH].def += 4;
      G.party[R_JOSIAH].hp = G.party[R_JOSIAH].maxhp, G.party[R_JOSIAH].mp = G.party[R_JOSIAH].maxmp;
      for (int m = 0; m < 2; m++) {
        G.party[m].level = 5;
        G.party[m].maxhp += 14, G.party[m].maxmp += 2, G.party[m].atk += 4, G.party[m].def += 2;
        G.party[m].hp = G.party[m].maxhp, G.party[m].mp = G.party[m].maxmp;
      }
      for (int i = 0; i < 3; i++) {
        G.weapons[G.nWeapons] = makeWeapon(G.rng, 3);
        G.nWeapons++;
      }
      G.gold = 90;
      enterStage(15);
    }
  }
}
}  // namespace

void setup(int width, int height) {
  hf::appSetup(width, height);
  hooks.command = command;
}
void update(const Frame &frame) { hf::appUpdate(frame); }
void draw(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core) {
  (void)rows, (void)core;
  hf::renderFrame(g, y);
}
}  // namespace app
