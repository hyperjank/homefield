// HOMEFIELD — rendering: the 3D field (PS1 dusk, textured) and the 2D overlay.
//
// No cel shading and no ink outlines here: the look is the late-90s one —
// dithered sky, painted backdrop, low-poly models with small procedural
// textures lit by a low sunset (Gouraud), chunky texels and no grid on the
// ground. The 2D overlay (HUD, markers, cards, screens) is drawn afterwards.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game.hpp"

#include "shapoco/gfx2d/fonts.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"

namespace hf {

namespace g3 = shapoco::gfx3d;
using g3::vec3f;
constexpr float PI = 3.14159265358979f;

static uint32_t hashU(unsigned x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}
static float hashF(int x, int y, int seed) {
  const unsigned h = hashU((unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)seed * 1442695041u);
  return (float)(h & 0xFFFFu) * (1.0f / 65535.0f);
}
static const int8_t BAYER4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
static inline int bayer4(int x, int y) { return BAYER4[(y & 3) * 4 + (x & 3)] - 8; }

static inline uint16_t pk565(float r, float g, float b) {
  int ri = (int)(r < 0 ? 0 : (r > 255 ? 255 : r));
  int gi = (int)(g < 0 ? 0 : (g > 255 ? 255 : g));
  int bi = (int)(b < 0 ? 0 : (b > 255 ? 255 : b));
  return (uint16_t)(ri >> 3 << 11 | gi >> 2 << 5 | bi >> 3);
}
// ARGB4444, native 0xARGB, a = 0..15
static inline uint16_t pk4444(int a, float r, float g, float b) {
  int ri = (int)(r < 0 ? 0 : (r > 255 ? 255 : r)) >> 4;
  int gi = (int)(g < 0 ? 0 : (g > 255 ? 255 : g)) >> 4;
  int bi = (int)(b < 0 ? 0 : (b > 255 ? 255 : b)) >> 4;
  return (uint16_t)((a & 15) << 12 | ri << 8 | gi << 4 | bi);
}

// ---------------------------------------------------------------------------
// Palette: each colour is a small procedural texture behind a lit material

enum Pal : uint8_t {
  C_SKIN, C_SHIRT, C_DENIM, C_STRAW, C_LEATHER, C_STEEL, C_DARK, C_RED, C_WHITE, C_UNI,
  C_HELMET, C_BOOT, C_YELLOW, C_ORANGE, C_WOOD, C_ROOF, C_SILO, C_METAL, C_BANNER, C_CORN,
  C_CORNDRY, C_HAY, C_TIRE, C_GLASS, C_PUMPKIN, C_BRICK, C_TEAL, C_SILVER, C_GREEN, C_NAVY,
  C_CLAY, C_PURPLE, C_GOLD, C_GREY, C_BARN, C_N
};
static const uint8_t PAL[C_N][3] = {
    {224, 172, 130},  // skin
    {214, 196, 146},  // shirt (cream gingham work shirt)
    {74, 92, 134},    // denim
    {222, 190, 104},  // straw
    {116, 74, 44},    // leather
    {140, 150, 160},  // steel
    {44, 40, 58},     // dark
    {172, 44, 40},    // red
    {226, 220, 204},  // white
    {92, 102, 78},    // uniform grey-green
    {66, 76, 68},     // helmet
    {58, 42, 34},     // boot
    {216, 178, 62},   // yellow
    {214, 116, 42},   // orange
    {132, 88, 52},    // wood
    {88, 60, 52},     // roof
    {168, 176, 180},  // silo
    {112, 120, 130},  // metal
    {178, 42, 38},    // banner red
    {122, 132, 58},   // corn
    {186, 158, 76},   // dry corn
    {204, 174, 90},   // hay
    {44, 42, 50},     // tire
    {120, 152, 172},  // glass
    {216, 132, 46},   // pumpkin
    {146, 82, 62},    // brick
    {64, 118, 114},   // teal truck
    {196, 200, 206},  // silver
    {56, 116, 60},    // green
    {38, 52, 88},     // navy
    {178, 102, 70},   // clay
    {120, 82, 140},   // purple
    {228, 194, 84},   // gold
    {122, 116, 116},  // grey
    {116, 66, 50},    // barn wood
};

enum Pat : uint8_t {
  PT_MOTTLE, PT_DENIM, PT_GINGHAM, PT_STRAW, PT_PLANK, PT_METAL, PT_SKIN, PT_STREAK, PT_HAY, PT_SHINGLE,
  PT_CLOTH, PT_BRICK
};
// one pattern per palette entry
static const uint8_t PAL_PAT[C_N] = {
    PT_SKIN,   /*skin*/    PT_GINGHAM, /*shirt*/   PT_DENIM,  /*denim*/   PT_STRAW, /*straw*/
    PT_MOTTLE, /*leather*/ PT_METAL,   /*steel*/   PT_MOTTLE, /*dark*/    PT_CLOTH, /*red*/
    PT_CLOTH,  /*white*/   PT_DENIM,   /*uni*/     PT_METAL,  /*helmet*/  PT_MOTTLE,/*boot*/
    PT_MOTTLE, /*yellow*/  PT_MOTTLE,  /*orange*/  PT_PLANK,  /*wood*/    PT_SHINGLE,/*roof*/
    PT_METAL,  /*silo*/    PT_METAL,   /*metal*/   PT_CLOTH,  /*banner*/  PT_STREAK,/*corn*/
    PT_STRAW,  /*corndry*/ PT_HAY,     /*hay*/     PT_MOTTLE, /*tire*/    PT_CLOTH, /*glass*/
    PT_MOTTLE, /*pumpkin*/ PT_BRICK,   /*brick*/   PT_METAL,  /*teal*/    PT_METAL, /*silver*/
    PT_MOTTLE, /*green*/   PT_CLOTH,   /*navy*/    PT_MOTTLE, /*clay*/    PT_MOTTLE,/*purple*/
    PT_METAL,  /*gold*/    PT_MOTTLE,  /*grey*/
};

static uint16_t palPix[C_N][32 * 32];
static g2::Texture palTex[C_N];
static g3::Material palMat[C_N];

static void genPalTex(int id) {
  const uint8_t *base = PAL[id];
  uint16_t *p = palPix[id];
  const float br = base[0], bg = base[1], bb = base[2];
  for (int y = 0; y < 32; y++) {
    for (int x = 0; x < 32; x++) {
      float v = 1.0f;
      float r = br, g = bg, b = bb;
      switch (PAL_PAT[id]) {
        case PT_MOTTLE:
          v = 0.80f + 0.30f * hashF(x, y, id * 7 + 1) + 0.12f * (hashF(x >> 1, y >> 1, id * 7 + 2) - 0.5f);
          break;
        case PT_SKIN:
          v = 0.92f + 0.10f * hashF(x, y, id * 7 + 3) - 0.06f * hashF(x >> 2, y >> 2, id * 7 + 4);
          break;
        case PT_DENIM: {  // twill weave
          const int w = ((x + ((y >> 2) & 1) * 2) & 3) < 2 ? 1 : 0;
          v = 0.84f + 0.20f * hashF(x, y, id * 7 + 5) + (w ? 0.12f : -0.08f);
          break;
        }
        case PT_GINGHAM: {  // two-tone checks
          const int cx2 = (x >> 2) & 1, cy2 = (y >> 2) & 1;
          const float mix = (cx2 + cy2 == 2) ? 0.74f : ((cx2 + cy2 == 1) ? 0.92f : 1.05f);
          v = mix * (0.93f + 0.10f * hashF(x, y, id * 7 + 6));
          break;
        }
        case PT_STRAW:  // horizontal straw streaks
          v = 0.74f + 0.46f * hashF(x, y >> 1, id * 7 + 7) + 0.2f * (hashF(x >> 1, y, id * 7 + 8) - 0.5f);
          break;
        case PT_PLANK: {  // vertical planks
          v = 0.84f + 0.26f * hashF(x, y >> 1, id * 7 + 9);
          if ((x & 7) == 0) v *= 0.52f;
          v *= 0.92f + 0.14f * hashF(x >> 3, y, id * 7 + 10);
          break;
        }
        case PT_METAL: {  // brushed metal, banded
          v = (0.86f + 0.22f * hashF(x, y >> 2, id * 7 + 11)) * (0.9f + 0.14f * hashF(x >> 1, y, id * 7 + 12));
          break;
        }
        case PT_STREAK: {  // corn stalks and leaves
          v = (x & 3) == 0 ? 0.58f : (0.92f + 0.34f * hashF(x, y >> 1, id * 7 + 13));
          if (hashF(x >> 1, y >> 2, id * 7 + 14) > 0.86f) {
            r += 26, g += 22, b -= 18;  // dry leaf flecks
          }
          break;
        }
        case PT_HAY:  // bale: streaks + twine
          v = 0.82f + 0.30f * hashF(x >> 1, y, id * 7 + 15);
          if (y == 0 || y == 16) v *= 0.58f;
          break;
        case PT_SHINGLE: {  // shingle rows
          const int row = y >> 3, off = (row & 1) * 4;
          v = 0.86f + 0.18f * hashF(x, y >> 1, id * 7 + 16);
          if ((y & 7) == 0 || ((x + off) & 7) == 0) v *= 0.60f;
          break;
        }
        case PT_CLOTH:
          v = 0.86f + 0.16f * hashF(x, y, id * 7 + 17) + 0.10f * (hashF(x >> 2, y >> 2, id * 7 + 18) - 0.5f);
          break;
        case PT_BRICK: {
          const int row = y >> 2, off = (row & 1) * 4;
          v = 0.86f + 0.18f * hashF(x >> 1, y >> 1, id * 7 + 19);
          if ((y & 3) == 0 || ((x + off) & 7) == 0) v *= 0.58f;
          break;
        }
      }
      // a whisper of ordered dither on every texel
      const float d = (float)bayer4(x, y) * 2.0f;
      p[y * 32 + x] = g2::bswap16(pk565(r * v + d, g * v + d, b * v + d));
    }
  }
}

// --- ground, far fields, backdrop, road / yard textures ---------------------

static uint16_t grassPix[256 * 256];
static g2::Texture grassTex = {g2::PixelFormat::RGB565_SWAPPED, 256, 256, 512, grassPix};
static g3::Material matGrass;

static uint16_t farPix[128 * 128];
static g2::Texture farTex = {g2::PixelFormat::RGB565_SWAPPED, 128, 128, 256, farPix};
static g3::Material matFar;

static uint16_t backPix[256 * 128];
static g2::Texture backTex = {g2::PixelFormat::RGB565_SWAPPED, 256, 128, 512, backPix};
static g3::Material matBack;

static uint16_t roadPix[128 * 32];
static g2::Texture roadTex = {g2::PixelFormat::ARGB4444, 128, 32, 256, roadPix};
static g3::Material matRoad;

static uint16_t dirtPix[64 * 64];
static g2::Texture dirtTex = {g2::PixelFormat::ARGB4444, 64, 64, 128, dirtPix};
static g3::Material matDirt;

static uint16_t concPix[128 * 128];
static g2::Texture concTex = {g2::PixelFormat::ARGB4444, 128, 128, 256, concPix};
static g3::Material matConc;

static uint16_t shadowPix[16 * 16];
static g2::Texture shadowTex = {g2::PixelFormat::ARGB4444, 16, 16, 32, shadowPix};
static g3::Material matShadow;

static void buildGroundTextures() {
  // the near ground: olive-khaki grass, mottled in big soft patches, dithered
  for (int y = 0; y < 256; y++) {
    for (int x = 0; x < 256; x++) {
      const float u = (float)x / 256.0f, v = (float)y / 256.0f;
      // tileable soft patches
      const float p1 = 0.5f + 0.5f * std::sin(2.0f * PI * (u * 2.0f + 0.28f * std::sin(2.0f * PI * v * 3.0f)));
      const float p2 = 0.5f + 0.5f * std::sin(2.0f * PI * (v * 3.0f + 0.22f * std::sin(2.0f * PI * u * 2.0f) + 0.4f));
      const float p3 = hashF(x >> 2, y >> 2, 31) - 0.5f;
      const float patch = 0.5f * p1 * p2 + 0.5f * (0.5f + 0.5f * std::sin(2.0f * PI * (u * 5.0f + v * 4.0f) + 1.3f));
      float r = 78, g = 82, b = 44;                             // greener dark
      const float t = std::min(1.0f, std::max(0.0f, patch + p3 * 0.35f));
      r += 38 * t, g += 22 * t, b += 20 * t;                    // drier olive patches
      const float sp = hashF(x, y, 41) - 0.5f;
      r += sp * 26 + 14 * (hashF(x >> 1, y, 43) - 0.5f);
      g += sp * 22 + 10 * (hashF(x >> 1, y, 45) - 0.5f);
      b += sp * 12;
      if (hashF(x, y >> 1, 47) > 0.988f) { r += 42; g += 34; b += 12; }  // dry tufts
      const float d = (float)bayer4(x, y) * 2.0f;
      grassPix[y * 256 + x] = g2::bswap16(pk565(r + d, g + d, b + d * 0.7f));
    }
  }
  // the far fields: patchwork strips of farmland beyond the fence line
  for (int y = 0; y < 128; y++) {
    const int strip = (y >> 4) & 7;
    const int h1 = (int)(hashF(strip, 3, 61) * 100);
    for (int x = 0; x < 128; x++) {
      const float furrow = ((x + strip * 5) & 3) < 2 ? 1.0f : 0.80f;
      float r, g, b;
      if (h1 < 25) r = 150, g = 128, b = 72;        // stubble
      else if (h1 < 50) r = 82, g = 100, b = 50;    // green strip
      else if (h1 < 75) r = 98, g = 72, b = 46;     // ploughed
      else r = 122, g = 100, b = 58;
      const float k = furrow * (0.86f + 0.28f * hashF(x, y, 63)) + 0.10f * (hashF(x >> 3, y >> 3, 65) - 0.5f);
      r *= k, g *= k, b *= k;
      if (hashF(x >> 2, y >> 1, 67) > 0.965f) { r = 56, g = 74, b = 46; }  // tree clump
      const float d = (float)bayer4(x, y) * 2.5f;
      farPix[y * 128 + x] = g2::bswap16(pk565(r + d, g + d, b + d));
    }
  }
  // the painted backdrop: dusk sky, clouds, hills, tree line, a windmill, barns
  {
    const int HZ = 119;  // horizon row in the 128-row texture
    auto mix3 = [](float &r, float &g, float &b, float tr, float tg, float tb, float t) {
      r = r + (tr - r) * t, g = g + (tg - g) * t, b = b + (tb - b) * t;
    };
    for (int y = 0; y < 128; y++) {
      for (int x = 0; x < 256; x++) {
        const float u = (float)x / 255.0f;
        float r, g, b;
        if (y >= HZ) {
          // below the horizon: dark haze (mostly hidden by the far fields)
          const float t = (float)(y - HZ) / 18.0f;
          r = 58 - 14 * t, g = 44 - 10 * t, b = 74 - 10 * t;
        } else {
          const float v = (float)y / (float)HZ;  // 0 top .. 1 horizon
          // sky gradient: deep indigo -> violet -> dusty rose -> orange band
          r = 36, g = 26, b = 64;
          mix3(r, g, b, 74, 46, 88, std::min(1.0f, v / 0.52f));
          mix3(r, g, b, 112, 62, 96, std::max(0.0f, (v - 0.52f) / 0.24f));
          mix3(r, g, b, 196, 104, 86, std::max(0.0f, (v - 0.76f) / 0.12f));
          mix3(r, g, b, 238, 146, 86, std::max(0.0f, (v - 0.88f) / 0.08f));
          // the sun, low behind the hills on the left third
          const float du = (u - 0.33f) * 1.6f, dv = (v - 0.97f);
          const float gl = std::max(0.0f, 1.0f - std::sqrt(du * du * 0.55f + dv * dv * 0.9f) / 0.42f);
          r += 70 * gl * gl, g += 52 * gl * gl, b += 18 * gl * gl;
          // cloud streaks: stretched noise, purple with lit undersides
          const float n = 0.5f + 0.5f * std::sin(v * 30.0f + 2.4f * std::sin(u * 8.0f + 1.1f) + 1.7f * std::sin(u * 19.0f + 0.6f));
          const float nn = n * n * n;
          const float band = nn * std::max(0.0f, 1.2f - v * 1.15f) * (0.55f + 0.45f * std::sin(u * 4.0f + 2.0f));
          const float w2 = band * 0.9f;
          mix3(r, g, b, 60, 38, 82, std::min(1.0f, w2 * 0.9f));         // dark cloud body
          const float lit = std::max(0.0f, band - 0.30f) * 1.6f;        // undersides catch the sun
          r += 44 * lit, g += 26 * lit, b += 10 * lit;
        }
        // ---- silhouettes ----
        const int hillTop = HZ - 8 - (int)(3.0f * std::sin(x * 0.055f + 0.7f) + 2.0f * std::sin(x * 0.13f + 2.1f));
        const int treeH = 3 + (int)(hashF(x >> 1, 3, 71) * 8.0f);
        const int treeTop = HZ - treeH - 1;
        if (y >= hillTop && y < HZ) {
          if (y >= treeTop) r = 30, g = 22, b = 44;            // near tree line
          else r = 52, g = 38, b = 66;                         // far hills
        }
        // a windmill silhouette at u = 0.35
        {
          const int wx = 90;
          const int towerTop = HZ - 32;
          if (y >= towerTop && y < HZ) {
            const float hw = 1.0f + (float)(y - towerTop) * 0.11f;
            if (std::fabs((float)(x - wx)) <= hw) r = 30, g = 22, b = 42;
            // cross braces
            if (std::fabs((float)(x - wx)) <= hw && (((y + x) % 7) == 0 || ((y - x + 700) % 7) == 0) && hw > 2.0f)
              r = 52, g = 38, b = 60;
          }
          const int wy = HZ - 42;
          const float dx = (float)(x - wx), dy = (float)(y - wy);
          const float rad = std::sqrt(dx * dx + dy * dy);
          if (y < HZ) {
            if (rad > 8.6f && rad < 10.2f) r = 30, g = 22, b = 42;  // rim
            for (int k = 0; k < 12; k++) {                          // blades
              const float a = (float)k * (PI / 6.0f) + 0.2f;
              const float bx2 = std::cos(a) * rad, by2 = std::sin(a) * rad;
              const float ax2 = dx * std::cos(a) + dy * std::sin(a);
              if (ax2 > 1.0f && ax2 < 9.0f && std::fabs(-dx * std::sin(a) + dy * std::cos(a)) < 0.75f) {
                (void)bx2, (void)by2;
                r = 30, g = 22, b = 42;
              }
            }
            if (dx > 9.0f && dx < 20.0f && std::fabs(dy) < 1.2f) r = 30, g = 22, b = 42;  // tail vane
          }
        }
        // distant barn and silo to the right
        {
          const int bx3 = 150;
          if (x >= bx3 && x <= bx3 + 26 && y >= HZ - 9 && y < HZ) {
            const float t = (float)(x - bx3) / 26.0f;
            const int roof = HZ - 9 - (int)(5.0f * (1.0f - std::fabs(t - 0.5f) * 2.0f));
            if (y >= roof) r = 36, g = 26, b = 46;
          }
          if (x >= 182 && x <= 190 && y >= HZ - 16 && y < HZ) r = 44, g = 32, b = 54;  // silo
          if (x >= 184 && x <= 188 && y >= HZ - 18 && y < HZ - 16) r = 44, g = 32, b = 54;
        }
        // dither it (the PS1 way)
        const float dith = (float)bayer4(x, y) * 4.0f;
        backPix[y * 256 + x] = g2::bswap16(pk565(r + dith, g + dith, b + dith));
      }
    }
  }
  // the dirt road (alpha at the long edges so it melts into the grass)
  for (int y = 0; y < 32; y++) {
    const float v = (float)y / 31.0f;
    for (int x = 0; x < 128; x++) {
      const float edge = std::min(v, 1.0f - v);
      float a = edge / 0.22f;
      a *= 0.72f + 0.28f * hashF(x >> 1, y, 91);
      a = a < 0 ? 0 : (a > 1 ? 1 : a);
      const float rut = std::exp(-((v - 0.30f) * (v - 0.30f)) / 0.006f) + std::exp(-((v - 0.70f) * (v - 0.70f)) / 0.006f);
      float r = 132, g = 106, b = 72;
      const float k = (1.0f - 0.32f * std::min(1.0f, rut)) * (0.86f + 0.28f * hashF(x, y, 93));
      r *= k, g *= k, b *= k;
      // grass creeping up the crown and the edges
      const float mid = std::exp(-((v - 0.5f) * (v - 0.5f)) / 0.004f) * (hashF(x >> 1, y, 95) > 0.45f ? 1.0f : 0.35f);
      r = r * (1 - mid * 0.6f) + 84 * mid * 0.6f;
      g = g * (1 - mid * 0.6f) + 86 * mid * 0.6f;
      b = b * (1 - mid * 0.6f) + 48 * mid * 0.6f;
      if (hashF(x, y, 97) > 0.985f) r += 30, g += 26, b += 16;  // pebbles
      const float d = (float)bayer4(x, y) * 3.0f;
      roadPix[y * 128 + x] = pk4444((int)(a * 15.0f), r + d, g + d, b + d);
    }
  }
  // the fairground dirt
  for (int y = 0; y < 64; y++) {
    for (int x = 0; x < 64; x++) {
      const float dx = std::min(std::min((float)x, 63.0f - x), std::min((float)y, 63.0f - y)) / 9.0f;
      float a = dx * (0.7f + 0.3f * hashF(x >> 1, y, 101));
      a = a < 0 ? 0 : (a > 1 ? 1 : a);
      float r = 140, g = 112, b = 76;
      const float k = 0.86f + 0.28f * hashF(x, y, 103);
      r *= k, g *= k, b *= k;
      if (hashF(x, y, 105) > 0.985f) r += 28, g += 24, b += 14;
      const float d = (float)bayer4(x, y) * 3.0f;
      dirtPix[y * 64 + x] = pk4444((int)(a * 15.0f), r + d, g + d, b + d);
    }
  }
  // the mill's concrete apron
  for (int y = 0; y < 128; y++) {
    for (int x = 0; x < 128; x++) {
      const float dx = std::min(std::min((float)x, 127.0f - x), std::min((float)y, 127.0f - y)) / 14.0f;
      float a = dx * (0.75f + 0.25f * hashF(x >> 2, y >> 2, 111));
      a = a < 0 ? 0 : (a > 1 ? 1 : a);
      float r = 136, g = 136, b = 132;
      const float k = 0.85f + 0.26f * hashF(x >> 1, y >> 1, 113) + 0.10f * (hashF(x >> 3, y >> 3, 115) - 0.5f);
      r *= k, g *= k, b *= k;
      if ((x & 31) == 0 || (y & 31) == 0) r *= 0.68f, g *= 0.68f, b *= 0.70f;  // slab joints
      if (hashF(x >> 2, y >> 2, 117) > 0.9f) r *= 0.86f, g *= 0.86f, b *= 0.88f;  // stains
      const float d = (float)bayer4(x, y) * 3.0f;
      concPix[y * 128 + x] = pk4444((int)(a * 15.0f), r + d, g + d, b + d);
    }
  }
  // the soft blob shadow
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 16; x++) {
      const float dx = ((float)x - 7.5f) / 7.5f, dy = ((float)y - 7.5f) / 7.5f;
      const float rr = std::sqrt(dx * dx + dy * dy);
      float a = 1.0f - rr;
      a = a < 0 ? 0 : a;
      a = a * a * (0.85f + 0.15f * (float)bayer4(x, y) * 0.25f + 0.1f);
      a = a < 0 ? 0 : (a > 1 ? 1 : a);
      shadowPix[y * 16 + x] = pk4444((int)(a * 10.0f), 0, 0, 0);
    }
  }
}

// ---------------------------------------------------------------------------
// Geometry: meshes with real UVs, textured

struct Mesh {
  float s = 0.55f;  // metres per texture tile
  g3::Vertex v[112];
  uint16_t idx[336];
  int nv = 0, ni = 0;
  int add(float x, float y, float z, float nx, float ny, float nz, float u, float vv) {
    if (nv >= 112) return 0;
    g3::Vertex &vt = v[nv];
    vt.position = {x, y, z};
    vt.normal = {nx, ny, nz};
    vt.uv = {u, vv};
    vt.color = g3::VERTEX_WHITE;
    return nv++;
  }
  void tri(int a, int b, int c) {
    if (ni + 3 > 336) return;
    idx[ni++] = (uint16_t)a, idx[ni++] = (uint16_t)b, idx[ni++] = (uint16_t)c;
  }
  void quad(int a, int b, int c, int d) { tri(a, b, c); tri(a, c, d); }
  void box(float cx, float cy, float cz, float hx, float hy, float hz) {
    const float x0 = cx - hx, x1 = cx + hx, y0 = cy - hy, y1 = cy + hy, z0 = cz - hz, z1 = cz + hz;
    const float ux = (x1 - x0) / s, uy = (y1 - y0) / s, uz = (z1 - z0) / s;
    int a;
    // +Z
    a = add(x0, y0, z1, 0, 0, 1, 0, uy), add(x1, y0, z1, 0, 0, 1, ux, uy), add(x1, y1, z1, 0, 0, 1, ux, 0),
    add(x0, y1, z1, 0, 0, 1, 0, 0);
    quad(a, a + 1, a + 2, a + 3);
    // -Z
    a = add(x1, y0, z0, 0, 0, -1, 0, uy), add(x0, y0, z0, 0, 0, -1, ux, uy), add(x0, y1, z0, 0, 0, -1, ux, 0),
    add(x1, y1, z0, 0, 0, -1, 0, 0);
    quad(a, a + 1, a + 2, a + 3);
    // +X
    a = add(x1, y0, z1, 1, 0, 0, 0, uy), add(x1, y0, z0, 1, 0, 0, uz, uy), add(x1, y1, z0, 1, 0, 0, uz, 0),
    add(x1, y1, z1, 1, 0, 0, 0, 0);
    quad(a, a + 1, a + 2, a + 3);
    // -X
    a = add(x0, y0, z0, -1, 0, 0, 0, uy), add(x0, y0, z1, -1, 0, 0, uz, uy), add(x0, y1, z1, -1, 0, 0, uz, 0),
    add(x0, y1, z0, -1, 0, 0, 0, 0);
    quad(a, a + 1, a + 2, a + 3);
    // +Y
    a = add(x0, y1, z1, 0, 1, 0, 0, 0), add(x1, y1, z1, 0, 1, 0, ux, 0), add(x1, y1, z0, 0, 1, 0, ux, uz),
    add(x0, y1, z0, 0, 1, 0, 0, uz);
    quad(a, a + 1, a + 2, a + 3);
    // -Y
    a = add(x0, y0, z0, 0, -1, 0, 0, 0), add(x1, y0, z0, 0, -1, 0, ux, 0), add(x1, y0, z1, 0, -1, 0, ux, uz),
    add(x0, y0, z1, 0, -1, 0, 0, uz);
    quad(a, a + 1, a + 2, a + 3);
  }
  void cyl(float cx, float y0, float cz, float r0, float r1, float h, int segs) {
    const float slope = (r0 - r1) / (h > 1e-4f ? h : 1e-4f);
    const float ny = slope;
    const float nl = 1.0f / std::sqrt(1.0f + ny * ny);
    const float rmax = r0 > r1 ? r0 : r1;
    const float uTotal = 2.0f * PI * (rmax > 0.05f ? rmax : 0.05f) / s;
    for (int i = 0; i < segs; i++) {
      const float a0 = 2.0f * PI * (float)i / (float)segs, a1 = 2.0f * PI * (float)(i + 1) / (float)segs;
      const float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
      const int a = nv;
      const float u0 = uTotal * (float)i / (float)segs, u1 = uTotal * (float)(i + 1) / (float)segs;
      const float vTop = h / s;
      add(cx + r0 * c0, y0, cz + r0 * s0, c0 * nl, ny * nl, s0 * nl, u0, vTop);
      add(cx + r0 * c1, y0, cz + r0 * s1, c1 * nl, ny * nl, s1 * nl, u1, vTop);
      add(cx + r1 * c1, y0 + h, cz + r1 * s1, c1 * nl, ny * nl, s1 * nl, u1, 0);
      add(cx + r1 * c0, y0 + h, cz + r1 * s0, c0 * nl, ny * nl, s0 * nl, u0, 0);
      quad(a, a + 3, a + 2, a + 1);  // outward winding
    }
    if (r1 > 0.02f) {
      const int a = nv;
      add(cx, y0 + h, cz, 0, 1, 0, 0.5f, 0.5f);
      for (int i = 0; i <= segs && nv < 112; i++) {
        const float an = 2.0f * PI * (float)i / (float)segs;
        const float cc = std::cos(an), ss = std::sin(an);
        add(cx + r1 * cc, y0 + h, cz + r1 * ss, 0, 1, 0, 0.5f + 0.5f * cc * r1 / s, 0.5f + 0.5f * ss * r1 / s);
      }
      for (int i = 0; i < segs && a + 2 + i < nv; i++) tri(a, a + 2 + i, a + 1 + i);
    }
  }
  void gable(float cx, float y0, float cz, float hw, float hd, float h) {
    const float xl = cx - hw, xr = cx + hw, zf = cz + hd, zb = cz - hd, yr = y0 + h;
    const float n = 1.0f / std::sqrt(hw * hw + h * h);
    const float sl = std::sqrt(hw * hw + h * h) / s, ln = (2.0f * hd) / s;
    int a;
    a = add(cx, yr, zf, h * n, hw * n, 0, 0, 0), add(xr, y0, zf, h * n, hw * n, 0, sl, 0),
    add(xr, y0, zb, h * n, hw * n, 0, sl, ln), add(cx, yr, zb, h * n, hw * n, 0, 0, ln);
    quad(a, a + 1, a + 2, a + 3);
    a = add(xl, y0, zf, -h * n, hw * n, 0, 0, 0), add(cx, yr, zf, -h * n, hw * n, 0, sl, 0),
    add(cx, yr, zb, -h * n, hw * n, 0, sl, ln), add(xl, y0, zb, -h * n, hw * n, 0, 0, ln);
    quad(a, a + 1, a + 2, a + 3);
    a = add(xl, y0, zf, 0, 0, 1, 0, h / s), add(xr, y0, zf, 0, 0, 1, 2 * hw / s, h / s), add(cx, yr, zf, 0, 0, 1, hw / s, 0);
    tri(a, a + 1, a + 2);
    a = add(xr, y0, zb, 0, 0, -1, 0, h / s), add(xl, y0, zb, 0, 0, -1, 2 * hw / s, h / s), add(cx, yr, zb, 0, 0, -1, hw / s, 0);
    tri(a, a + 1, a + 2);
  }
  // tapered box: bottom half-extents (hx0,hz0) at y0, top (hx1,hz1) at y0+h
  void frustum(float cx, float y0, float cz, float hx0, float hz0, float hx1, float hz1, float h) {
    const float y1 = y0 + h;
    const float xb0 = cx - hx0, xb1 = cx + hx0, zb0 = cz - hz0, zb1 = cz + hz0;
    const float xt0 = cx - hx1, xt1 = cx + hx1, zt0 = cz - hz1, zt1 = cz + hz1;
    auto face = [&](float ax, float ay, float az, float bx, float by, float bz, float qx, float qy, float qz,
                    float dx, float dy, float dz, float w) {
      const float e1x = bx - ax, e1y = by - ay, e1z = bz - az;
      const float e2x = qx - ax, e2y = qy - ay, e2z = qz - az;
      float nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x;
      const float l = std::sqrt(nx * nx + ny * ny + nz * nz);
      if (l > 1e-6f) nx /= l, ny /= l, nz /= l;
      const int i0 = nv;
      add(ax, ay, az, nx, ny, nz, 0, h / s);
      add(bx, by, bz, nx, ny, nz, w / s, h / s);
      add(qx, qy, qz, nx, ny, nz, w / s, 0);
      add(dx, dy, dz, nx, ny, nz, 0, 0);
      quad(i0, i0 + 1, i0 + 2, i0 + 3);
    };
    face(xb0, y0, zb1, xb1, y0, zb1, xt1, y1, zt1, xt0, y1, zt1, 2 * hx0);
    face(xb1, y0, zb0, xb0, y0, zb0, xt0, y1, zt0, xt1, y1, zt0, 2 * hx0);
    face(xb1, y0, zb1, xb1, y0, zb0, xt1, y1, zt0, xt1, y1, zt1, 2 * hz0);
    face(xb0, y0, zb0, xb0, y0, zb1, xt0, y1, zt1, xt0, y1, zt0, 2 * hz0);
    face(xt0, y1, zt1, xt1, y1, zt1, xt1, y1, zt0, xt0, y1, zt0, 2 * hx1);
    face(xb0, y0, zb0, xb1, y0, zb0, xb1, y0, zb1, xb0, y0, zb1, 2 * hx0);
  }
  void emit(g3::Graphics3D &r, int texId, int = 0) {
    if (nv < 3 || ni < 3) return;
    g3::VertexBuffer vb = {(uint16_t)nv, v};
    g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)ni, &vb, idx, &palMat[texId]};
    r.putPrimitive(p);
  }
};

static void bx(g3::Graphics3D &r, float cx, float cy, float cz, float hx, float hy, float hz, int tex, int = 1) {
  Mesh m;
  m.box(cx, cy, cz, hx, hy, hz);
  m.emit(r, tex);
}
static void cx3(g3::Graphics3D &r, float cx, float y0, float cz, float r0, float r1, float h, int segs, int tex,
                int = 1) {
  Mesh m;
  m.cyl(cx, y0, cz, r0, r1, h, segs);
  m.emit(r, tex);
}
static void bxRot(g3::Graphics3D &r, float cx, float cy, float cz, float hx, float hy, float hz, float yaw, float tilt,
                  int tex, int = 1) {
  r.pushState();
  r.translate(cx, cy, cz);
  if (yaw != 0.0f) r.rotate(yaw, 0.0f, 1.0f, 0.0f);
  if (tilt != 0.0f) r.rotate(tilt, 1.0f, 0.0f, 0.0f);
  Mesh m;
  m.box(0, 0, 0, hx, hy, hz);
  m.emit(r, tex);
  r.popState();
}


// ---------------------------------------------------------------------------
// Models: tapered, jointed low-poly figures (no boxes stacked like bricks)

static float yawDirD(float dx, float dz) { return std::atan2(dx, dz); }

// a tapered limb from a joint down: pitch rx (about X), roll rz (about Z)
static void bone(g3::Graphics3D &r, float px, float py, float pz, float rx, float rz, float len, float r0, float r1,
                 int tex, int segs = 6) {
  r.pushState();
  r.translate(px, py, pz);
  if (rx != 0.0f) r.rotate(rx, 1, 0, 0);
  if (rz != 0.0f) r.rotate(rz, 0, 0, 1);
  cx3(r, 0, -len, 0, r1, r0, len, segs, tex, 0);
  r.popState();
}
static void fru(g3::Graphics3D &r, float cx, float y0, float cz, float hx0, float hz0, float hx1, float hz1, float h,
                int tex) {
  Mesh m;
  m.frustum(cx, y0, cz, hx0, hz0, hx1, hz1, h);
  m.emit(r, tex);
}


// ---------------------------------------------------------------------------
// Action poses: every attack, skill, guard and item gets its own motion.
// The figure's world transform carries dx/dy/tilt/yawAdd; the model functions
// read gPose for the torso lean/twist and the tool pivot.

struct Pose {
  float dx = 0, dy = 0, tilt = 0, yawAdd = 0;
  float lean = 0, twist = 0;
  float toolPitch = 0, toolYaw = 0, toolRoll = 0, slide = 0, hide = 0;
};
static Pose gPose;

static float sstepf(float a, float b, float x) {
  if (x <= a) return 0.0f;
  if (x >= b) return 1.0f;
  const float t = (x - a) / (b - a);
  return t * t * (3.0f - 2.0f * t);
}
static float wnd(float a, float b, float c, float d, float x) { return sstepf(a, b, x) * (1.0f - sstepf(c, d, x)); }

static void computePartyPose(int m, Pose &p) {
  p = Pose();
  if (G.phase != PH_ACT || G.actActor != m) return;
  const float k = std::min(1.0f, G.actTime / 0.62f);
  const int stance = G.actStance;
  const bool gun = (m == R_MABEL || m == R_JOSIAH);
  switch (G.actKind) {
    case 0: {  // weapon attack, by stance
      if (stance == S_CLEAVE) {
        if (!gun) {  // scythe-like sweep
          const float wu = wnd(0.0f, 0.16f, 0.22f, 0.32f, k), st = wnd(0.28f, 0.40f, 0.50f, 0.78f, k);
          p.twist = -0.95f * wu + 1.15f * st;
          p.lean = 0.10f * wu + 0.26f * st;
          p.toolYaw = -1.1f * wu + 1.9f * st;
          p.toolPitch = -0.55f * wu + 0.2f * st;
          p.toolRoll = 0.35f * st;
          p.dx = 0.08f * wu + 0.55f * st;
          p.dy = 0.10f * wnd(0.30f, 0.40f, 0.46f, 0.62f, k);
        } else {  // shotgun sweep: load, blast, recover
          const float load = wnd(0.0f, 0.14f, 0.20f, 0.28f, k), rec = wnd(0.26f, 0.32f, 0.36f, 0.66f, k);
          p.toolPitch = -0.45f * load + 0.15f * rec;
          p.toolYaw = -0.8f * load + 0.8f * rec;
          p.twist = -0.7f * load + 0.45f * rec;
          p.lean = -0.16f * rec;
          p.dx = -0.16f * rec + 0.15f * wnd(0.30f, 0.45f, 0.50f, 0.70f, k);
        }
      } else if (stance == S_THRUST) {
        if (!gun) {  // the pitchfork jab
          const float wu = wnd(0.0f, 0.14f, 0.20f, 0.30f, k), st = wnd(0.30f, 0.40f, 0.46f, 0.76f, k);
          p.lean = -0.18f * wu + 0.36f * st;
          p.dx = -0.14f * wu + 0.80f * st;
          p.toolPitch = -0.55f * wu + 1.15f * st;
          p.slide = -0.10f * wu + 0.30f * st;
          p.dy = 0.05f * st;
        } else {  // quick-draw pistol / rifle snap shot
          const float aim = wnd(0.0f, 0.16f, 0.30f, 0.36f, k), rec = wnd(0.32f, 0.36f, 0.40f, 0.68f, k);
          p.toolPitch = -0.5f * aim - 0.35f * rec;
          p.toolYaw = -0.25f * aim;
          p.slide = 0.08f * aim;
          p.lean = -0.10f * rec;
          p.dx = -0.12f * rec;
          p.dy = 0.04f * rec;
        }
      } else if (stance == S_SPIN) {
        p.yawAdd = -6.2831853f * sstepf(0.12f, 0.56f, k);  // one full turn
        p.dx = 0.42f * wnd(0.10f, 0.30f, 0.50f, 0.85f, k);
        p.toolYaw = 1.3f * wnd(0.10f, 0.25f, 0.55f, 0.75f, k);
        p.dy = 0.06f * wnd(0.25f, 0.40f, 0.45f, 0.60f, k);
        p.lean = 0.12f;
      } else {  // LUNGE: wind up high, then a big overhead / heavy shot
        if (!gun) {
          const float wu = wnd(0.0f, 0.18f, 0.26f, 0.36f, k), st = wnd(0.34f, 0.44f, 0.52f, 0.86f, k);
          p.lean = -0.16f * wu + 0.42f * st;
          p.dy = -0.05f * wu + 0.26f * wnd(0.36f, 0.46f, 0.54f, 0.66f, k);
          p.dx = -0.10f * wu + 0.88f * st;
          p.toolPitch = -1.35f * wu + 1.25f * st;
          p.twist = -0.25f * wu + 0.30f * st;
        } else {
          const float st = wnd(0.10f, 0.28f, 0.32f, 0.40f, k), rec = wnd(0.30f, 0.36f, 0.40f, 0.70f, k);
          p.dx = 0.10f * st - 0.26f * rec;
          p.lean = -0.22f * rec;
          p.toolPitch = -0.7f * rec;
          p.dy = 0.12f * rec;
        }
      }
      break;
    }
    case 1: {  // skills
      switch (G.actSkill) {
        case SK_CUTS: {
          const float s1 = wnd(0.04f, 0.16f, 0.22f, 0.32f, k), s2 = wnd(0.34f, 0.46f, 0.52f, 0.72f, k);
          p.twist = -0.9f * s1 + 1.0f * s2;
          p.toolYaw = -1.2f * s1 + 1.8f * s2;
          p.toolPitch = -0.4f * s1 + 0.3f * s2;
          p.lean = 0.30f * (s1 + s2);
          p.dx = 0.28f * (s1 + s2);
          p.dy = 0.22f * wnd(0.18f, 0.32f, 0.38f, 0.56f, k);
          break;
        }
        case SK_HURL: {  // wind up behind the shoulder, throw
          const float wu = wnd(0.0f, 0.18f, 0.24f, 0.36f, k), th = wnd(0.38f, 0.46f, 0.50f, 0.72f, k);
          p.lean = -0.34f * wu + 0.42f * th;
          p.twist = -0.5f * wu + 0.6f * th;
          p.toolPitch = -1.5f * wu + 0.6f * th;
          p.dx = -0.22f * wu + 0.45f * th;
          p.hide = (k > 0.42f) ? 1.0f : 0.0f;
          break;
        }
        case SK_COVER: {  // four fast recoil kicks
          float rec = 0;
          for (int i = 0; i < 4; i++) {
            const float a = 0.10f + 0.11f * (float)i;
            rec = std::max(rec, wnd(a, a + 0.03f, a + 0.05f, a + 0.10f, k));
          }
          p.lean = -0.15f * rec;
          p.dx = -0.14f * rec;
          p.toolPitch = -0.6f * rec;
          p.toolYaw = -0.3f * rec;
          p.dy = 0.05f * rec;
          break;
        }
        case SK_FLASH: {  // underhand lob
          const float wu = wnd(0.0f, 0.20f, 0.26f, 0.36f, k), th = wnd(0.36f, 0.44f, 0.48f, 0.72f, k);
          p.lean = 0.18f * wu + 0.28f * th;
          p.toolPitch = 0.9f * wu - 1.2f * th;
          p.twist = 0.4f * wu - 0.5f * th;
          p.dx = 0.22f * th;
          p.hide = (k > 0.38f) ? 1.0f : 0.0f;
          break;
        }
        case SK_HANDS: {  // one arm raised in blessing
          const float up = wnd(0.08f, 0.26f, 0.62f, 0.86f, k);
          p.toolPitch = -1.9f * up;
          p.toolYaw = -0.5f * up;
          p.lean = -0.16f * up;
          p.dy = 0.04f * up;
          break;
        }
        case SK_HYMN: {  // both arms up, leaning back
          const float up = wnd(0.06f, 0.24f, 0.66f, 0.90f, k);
          p.toolPitch = -2.0f * up;
          p.toolYaw = -0.7f * up;
          p.lean = -0.28f * up;
          p.dy = 0.10f * up;
          p.slide = -0.05f * up;
          break;
        }
        default: break;
      }
      break;
    }
    case 2: {  // item: lift it and sip
      const float up = wnd(0.10f, 0.26f, 0.50f, 0.74f, k);
      p.toolPitch = -1.5f * up;
      p.toolYaw = -0.6f * up;
      p.lean = -0.08f * up;
      p.dy = 0.03f * up;
      break;
    }
    case 3: {  // guard: crouch, weapon across
      const float g0 = wnd(0.05f, 0.22f, 0.75f, 0.95f, k);
      p.dy = -0.07f * g0;
      p.lean = 0.14f * g0;
      p.toolPitch = -0.95f * g0;
      p.toolYaw = 0.55f * g0;
      p.twist = 0.30f * g0;
      break;
    }
    case 4: {  // overdrive: dash in, flurry, spring back
      const float dash = sstepf(0.02f, 0.34f, k) - sstepf(0.56f, 0.90f, k);
      p.dx = 1.9f * dash;
      float sw = 0;
      for (int i = 0; i < 4; i++) {
        const float a = 0.10f + 0.09f * (float)i;
        sw = std::max(sw, wnd(a, a + 0.04f, a + 0.06f, a + 0.10f, k));
      }
      p.twist = 0.9f * (wnd(0.10f, 0.16f, 0.20f, 0.26f, k) + wnd(0.28f, 0.34f, 0.38f, 0.44f, k) -
                        wnd(0.19f, 0.25f, 0.29f, 0.35f, k) - wnd(0.37f, 0.43f, 0.47f, 0.53f, k));
      p.toolYaw = p.twist * 1.6f;
      p.toolPitch = 0.25f * sw;
      p.lean = 0.24f * wnd(0.05f, 0.20f, 0.60f, 0.85f, k);
      p.dy = 0.14f * wnd(0.12f, 0.30f, 0.45f, 0.62f, k);
      break;
    }
    default: break;
  }
}

// enemies animate over 0.38 s (the gap between their turns is 0.40 s)
static void computeEnemyPose(int i, Pose &p) {
  p = Pose();
  const Enemy &e = G.enemies[i];
  if (!e.alive || e.actT >= 0.38f) return;
  const float k = e.actT / 0.38f;
  switch (e.anim) {
    case 1: {  // trooper bayonet step
      const float st = wnd(0.15f, 0.30f, 0.35f, 0.85f, k);
      p.dx = -0.42f * st;
      p.tilt = 0.26f * st;
      break;
    }
    case 2: {  // marksman: two kicks
      const float r1 = wnd(0.10f, 0.16f, 0.20f, 0.42f, k), r2 = wnd(0.52f, 0.58f, 0.62f, 0.86f, k);
      p.dx = 0.13f * (r1 + r2);
      p.tilt = -0.20f * (r1 + r2);
      break;
    }
    case 3: {  // shield: heft it up, slam
      const float up = wnd(0.05f, 0.20f, 0.30f, 0.42f, k), sl = wnd(0.40f, 0.52f, 0.56f, 0.86f, k);
      p.dx = -0.40f * sl;
      p.tilt = -0.18f * up + 0.34f * sl;
      p.dy = 0.08f * up;
      break;
    }
    case 4: {  // sapper lobbing
      const float wu = wnd(0.0f, 0.20f, 0.30f, 0.40f, k), th = wnd(0.42f, 0.52f, 0.56f, 0.86f, k);
      p.tilt = -0.30f * wu + 0.30f * th;
      p.dy = 0.10f * wnd(0.30f, 0.42f, 0.50f, 0.62f, k);
      p.dx = -0.15f * th;
      break;
    }
    case 5: {  // captain: rally, one arm high
      const float up = wnd(0.05f, 0.22f, 0.50f, 0.82f, k);
      p.dy = 0.12f * up;
      p.tilt = -0.22f * up;
      break;
    }
    case 6: {  // captain: saber charge
      const float st = wnd(0.15f, 0.30f, 0.40f, 0.86f, k);
      p.dx = -0.62f * st;
      p.tilt = 0.34f * st;
      p.dy = 0.05f * st;
      break;
    }
    case 7: {  // assessor: lights the beacon
      const float up = wnd(0.05f, 0.25f, 0.55f, 0.86f, k);
      p.dy = 0.16f * up;
      p.tilt = -0.16f * up;
      p.yawAdd = 0.15f * std::sin(k * 9.0f) * up;
      break;
    }
    case 8: {  // assessor: ledger of deaths
      const float up = wnd(0.05f, 0.22f, 0.50f, 0.86f, k);
      p.dy = 0.10f * up;
      p.tilt = -0.10f * up;
      p.yawAdd = 0.10f * std::sin(k * 14.0f) * up;
      break;
    }
    case 9: {  // assessor: verdict thrust
      const float st = wnd(0.15f, 0.32f, 0.40f, 0.86f, k);
      p.dx = -0.50f * st;
      p.tilt = 0.30f * st;
      break;
    }
    default: break;
  }
}

// --- the three hands ---------------------------------------------------------

static void drawFarmer(g3::Graphics3D &r) {
  // boots and legs, slightly splayed
  bone(r, -0.10f, 0.86f, 0.0f, 0.02f, 0.045f, 0.70f, 0.088f, 0.060f, C_DENIM);
  bone(r, 0.10f, 0.86f, 0.0f, -0.02f, -0.045f, 0.70f, 0.088f, 0.060f, C_DENIM);
  fru(r, -0.125f, 0.0f, 0.02f, 0.075f, 0.115f, 0.062f, 0.07f, 0.12f, C_BOOT);
  fru(r, 0.125f, 0.0f, 0.02f, 0.075f, 0.115f, 0.062f, 0.07f, 0.12f, C_BOOT);
  // upper body leans and twists from the hips
  r.pushState();
  r.translate(0.0f, 0.84f, 0.0f);
  if (gPose.lean != 0.0f) r.rotate(gPose.lean, 1, 0, 0);
  if (gPose.twist != 0.0f) r.rotate(gPose.twist, 0, 1, 0);
  r.translate(0.0f, -0.84f, 0.0f);
  // hips and torso: overalls below, work shirt above
  fru(r, 0.0f, 0.80f, 0.0f, 0.165f, 0.115f, 0.175f, 0.12f, 0.16f, C_DENIM);
  fru(r, 0.0f, 0.96f, 0.0f, 0.155f, 0.11f, 0.185f, 0.115f, 0.20f, C_DENIM);
  fru(r, 0.0f, 1.16f, 0.0f, 0.19f, 0.115f, 0.215f, 0.12f, 0.16f, C_SHIRT);
  fru(r, 0.0f, 1.32f, 0.0f, 0.22f, 0.12f, 0.13f, 0.085f, 0.09f, C_SHIRT);
  // bib and straps
  fru(r, 0.0f, 1.14f, 0.115f, 0.10f, 0.02f, 0.085f, 0.015f, 0.22f, C_DENIM);
  bone(r, -0.085f, 1.40f, 0.09f, 0.15f, 0.12f, 0.26f, 0.022f, 0.022f, C_DENIM, 4);
  bone(r, 0.085f, 1.40f, 0.09f, 0.15f, -0.12f, 0.26f, 0.022f, 0.022f, C_DENIM, 4);
  // neck, head, beard, hat
  cx3(r, 0.0f, 1.40f, 0.0f, 0.055f, 0.05f, 0.07f, 6, C_SKIN, 0);
  fru(r, 0.0f, 1.45f, 0.0f, 0.082f, 0.088f, 0.098f, 0.10f, 0.22f, C_SKIN);
  fru(r, 0.0f, 1.43f, 0.03f, 0.07f, 0.075f, 0.085f, 0.055f, 0.10f, C_LEATHER);  // beard
  cx3(r, 0.0f, 1.68f, 0.0f, 0.30f, 0.27f, 0.028f, 12, C_STRAW, 0);              // brim
  fru(r, 0.0f, 1.70f, 0.0f, 0.115f, 0.12f, 0.095f, 0.10f, 0.14f, C_STRAW);      // crown
  cx3(r, 0.0f, 1.71f, 0.0f, 0.117f, 0.113f, 0.035f, 12, C_LEATHER, 0);          // band
  // arms: left hangs, right holds the pitchfork
  bone(r, -0.225f, 1.36f, 0.0f, -0.25f, 0.28f, 0.32f, 0.068f, 0.055f, C_SHIRT);
  bone(r, -0.32f, 1.06f, 0.10f, -0.55f, 0.05f, 0.28f, 0.052f, 0.045f, C_SKIN);
  bone(r, 0.225f, 1.36f, 0.0f, -0.75f, -0.22f, 0.30f, 0.068f, 0.055f, C_SHIRT);
  bone(r, 0.33f, 1.16f, 0.21f, -1.25f, 0.0f, 0.26f, 0.052f, 0.045f, C_SKIN);
  r.popState();  // end of upper body
  // the gun-fork swings from the right hand
  r.pushState();
  r.translate(0.33f, 1.16f, 0.21f);
  r.translate(0.0f, 0.0f, gPose.slide);
  if (gPose.toolYaw != 0.0f) r.rotate(gPose.toolYaw, 0, 1, 0);
  if (gPose.toolPitch != 0.0f) r.rotate(gPose.toolPitch, 1, 0, 0);
  if (gPose.toolRoll != 0.0f) r.rotate(gPose.toolRoll, 0, 0, 1);
  r.translate(-0.33f, -1.16f, -0.21f);
  if (gPose.hide < 0.5f) {
  r.pushState();
  r.translate(0.34f, 0.0f, 0.36f);
  r.rotate(-0.10f, 1, 0, 0);
  cx3(r, 0, 0.12f, 0, 0.024f, 0.021f, 1.72f, 6, C_WOOD, 0);
  cx3(r, 0, 1.80f, 0, 0.03f, 0.03f, 0.06f, 6, C_STEEL, 0);
  for (int i = 0; i < 4; i++) {
    const float ox = -0.09f + 0.06f * (float)i;
    r.pushState();
    r.translate(ox, 1.84f, 0.0f);
    r.rotate(0.10f * (float)(i - 1), 0, 0, 1);
    cx3(r, 0, 0.0f, 0, 0.018f, 0.004f, 0.24f, 4, C_STEEL, 0);
    r.popState();
  }
  r.popState();
  }  // tool visible
  r.popState();
}

static void drawMabel(g3::Graphics3D &r) {
  // boots, denim legs
  bone(r, -0.095f, 0.80f, 0.0f, 0.02f, 0.05f, 0.65f, 0.080f, 0.056f, C_DENIM);
  bone(r, 0.095f, 0.80f, 0.0f, -0.02f, -0.05f, 0.65f, 0.080f, 0.056f, C_DENIM);
  fru(r, -0.115f, 0.0f, 0.02f, 0.068f, 0.105f, 0.056f, 0.065f, 0.11f, C_BOOT);
  fru(r, 0.115f, 0.0f, 0.02f, 0.068f, 0.105f, 0.056f, 0.065f, 0.11f, C_BOOT);
  // belt with star, tan shirt, short jacket
  fru(r, 0.0f, 0.74f, 0.0f, 0.15f, 0.105f, 0.155f, 0.105f, 0.12f, C_DENIM);
  cx3(r, 0.0f, 0.86f, 0.0f, 0.165f, 0.16f, 0.045f, 8, C_LEATHER, 0);
  bx(r, 0.02f, 0.87f, 0.16f, 0.025f, 0.025f, 0.012f, C_GOLD, 0);
  r.pushState();
  r.translate(0.0f, 0.80f, 0.0f);
  if (gPose.lean != 0.0f) r.rotate(gPose.lean, 1, 0, 0);
  if (gPose.twist != 0.0f) r.rotate(gPose.twist, 0, 1, 0);
  r.translate(0.0f, -0.80f, 0.0f);
  fru(r, 0.0f, 0.90f, 0.0f, 0.15f, 0.105f, 0.185f, 0.11f, 0.34f, C_STRAW);
  fru(r, 0.0f, 1.14f, 0.0f, 0.19f, 0.11f, 0.205f, 0.115f, 0.13f, C_STRAW);
  // neck, head, hair bun, campaign hat
  cx3(r, 0.0f, 1.26f, 0.0f, 0.05f, 0.045f, 0.06f, 6, C_SKIN, 0);
  fru(r, 0.0f, 1.30f, 0.0f, 0.075f, 0.082f, 0.092f, 0.094f, 0.21f, C_SKIN);
  fru(r, 0.0f, 1.32f, -0.04f, 0.07f, 0.06f, 0.08f, 0.07f, 0.22f, C_LEATHER);
  cx3(r, 0.0f, 1.50f, 0.0f, 0.25f, 0.23f, 0.024f, 12, C_LEATHER, 0);
  fru(r, 0.0f, 1.52f, 0.0f, 0.105f, 0.11f, 0.085f, 0.09f, 0.11f, C_LEATHER);
  // arms + revolver
  bone(r, -0.205f, 1.28f, 0.0f, -0.20f, 0.26f, 0.30f, 0.060f, 0.048f, C_STRAW);
  bone(r, -0.28f, 1.00f, 0.08f, -0.50f, 0.04f, 0.26f, 0.046f, 0.040f, C_SKIN);
  bone(r, 0.205f, 1.28f, 0.0f, -0.85f, -0.18f, 0.28f, 0.060f, 0.048f, C_STRAW);
  bone(r, 0.29f, 1.10f, 0.18f, -1.45f, 0.0f, 0.24f, 0.046f, 0.040f, C_SKIN);
  r.popState();
  r.pushState();
  r.translate(0.29f, 1.08f, 0.18f);
  r.translate(0.0f, 0.0f, gPose.slide);
  if (gPose.toolYaw != 0.0f) r.rotate(gPose.toolYaw, 0, 1, 0);
  if (gPose.toolPitch != 0.0f) r.rotate(gPose.toolPitch, 1, 0, 0);
  if (gPose.toolRoll != 0.0f) r.rotate(gPose.toolRoll, 0, 0, 1);
  r.translate(-0.29f, -1.08f, -0.18f);
  if (gPose.hide < 0.5f) {
  r.pushState();
  r.translate(0.30f, 1.03f, 0.34f);
  bx(r, 0.0f, 0.0f, 0.0f, 0.026f, 0.04f, 0.05f, C_DARK, 0);
  bx(r, 0.0f, 0.025f, 0.11f, 0.016f, 0.016f, 0.075f, C_STEEL, 0);
  cx3(r, 0.0f, 0.03f, 0.03f, 0.022f, 0.022f, 0.06f, 6, C_STEEL, 0);
  r.popState();
  }  // revolver visible
  r.popState();
}

static void drawJosiah(g3::Graphics3D &r) {
  // dark trousers, boots, flared black coat, white collar
  bone(r, -0.10f, 0.90f, 0.0f, 0.0f, 0.04f, 0.76f, 0.082f, 0.058f, C_DARK);
  bone(r, 0.10f, 0.90f, 0.0f, 0.0f, -0.04f, 0.76f, 0.082f, 0.058f, C_DARK);
  fru(r, -0.115f, 0.0f, 0.02f, 0.07f, 0.11f, 0.058f, 0.065f, 0.12f, C_BOOT);
  fru(r, 0.115f, 0.0f, 0.02f, 0.07f, 0.11f, 0.058f, 0.065f, 0.12f, C_BOOT);
  fru(r, 0.0f, 0.42f, 0.0f, 0.23f, 0.15f, 0.175f, 0.115f, 0.52f, C_DARK);   // coat skirt
  r.pushState();
  r.translate(0.0f, 0.88f, 0.0f);
  if (gPose.lean != 0.0f) r.rotate(gPose.lean, 1, 0, 0);
  if (gPose.twist != 0.0f) r.rotate(gPose.twist, 0, 1, 0);
  r.translate(0.0f, -0.88f, 0.0f);
  fru(r, 0.0f, 0.92f, 0.0f, 0.17f, 0.105f, 0.205f, 0.115f, 0.36f, C_DARK);  // coat body
  fru(r, 0.0f, 1.26f, 0.0f, 0.215f, 0.12f, 0.12f, 0.08f, 0.09f, C_DARK);
  fru(r, 0.0f, 1.33f, 0.03f, 0.055f, 0.05f, 0.05f, 0.045f, 0.06f, C_WHITE);  // collar
  // neck, long face, hair and beard
  cx3(r, 0.0f, 1.38f, 0.0f, 0.05f, 0.045f, 0.06f, 6, C_SKIN, 0);
  fru(r, 0.0f, 1.42f, 0.0f, 0.075f, 0.082f, 0.088f, 0.092f, 0.23f, C_SKIN);
  fru(r, 0.0f, 1.40f, 0.035f, 0.065f, 0.07f, 0.078f, 0.05f, 0.10f, C_GREY);
  fru(r, 0.0f, 1.52f, -0.03f, 0.078f, 0.07f, 0.082f, 0.082f, 0.13f, C_GREY);
  // arms + shotgun across the body
  bone(r, -0.215f, 1.30f, 0.0f, -0.55f, 0.24f, 0.30f, 0.066f, 0.054f, C_DARK);
  bone(r, -0.27f, 1.06f, 0.15f, -1.05f, 0.0f, 0.28f, 0.050f, 0.043f, C_SKIN);
  bone(r, 0.215f, 1.30f, 0.0f, -0.95f, -0.20f, 0.30f, 0.066f, 0.054f, C_DARK);
  bone(r, 0.28f, 1.14f, 0.18f, -1.45f, 0.0f, 0.26f, 0.050f, 0.043f, C_SKIN);
  r.popState();
  r.pushState();
  r.translate(0.14f, 1.10f, 0.18f);
  r.translate(0.0f, 0.0f, gPose.slide);
  if (gPose.toolYaw != 0.0f) r.rotate(gPose.toolYaw, 0, 1, 0);
  if (gPose.toolPitch != 0.0f) r.rotate(gPose.toolPitch, 1, 0, 0);
  if (gPose.toolRoll != 0.0f) r.rotate(gPose.toolRoll, 0, 0, 1);
  r.translate(-0.14f, -1.10f, -0.18f);
  if (gPose.hide < 0.5f) {
  r.pushState();
  r.translate(-0.10f, 1.02f, 0.34f);
  r.rotate(1.15f, 1, 0, 0);
  cx3(r, 0, -0.26f, 0, 0.030f, 0.034f, 0.42f, 6, C_WOOD, 0);
  cx3(r, 0, 0.14f, 0, 0.032f, 0.026f, 0.52f, 6, C_STEEL, 0);
  r.popState();
  }  // shotgun visible
  r.popState();
}

static void drawMemberModel(g3::Graphics3D &r, int role) {
  switch (role) {
    case R_EARL: drawFarmer(r); break;
    case R_MABEL: drawMabel(r); break;
    case R_JOSIAH: drawJosiah(r); break;
    default: break;
  }
}

// --- the Column ---------------------------------------------------------------

static void drawTrooperLike(g3::Graphics3D &r, float s) {
  // boots, trousers, tunic with sloped shoulders, webbing
  bone(r, -0.11f * s, 0.92f * s, 0.0f, 0.0f, 0.04f, 0.78f * s, 0.085f * s, 0.062f * s, C_UNI);
  bone(r, 0.11f * s, 0.92f * s, 0.0f, 0.0f, -0.04f, 0.78f * s, 0.085f * s, 0.062f * s, C_UNI);
  fru(r, -0.12f * s, 0.0f, 0.02f * s, 0.072f * s, 0.115f * s, 0.06f * s, 0.07f * s, 0.13f * s, C_BOOT);
  fru(r, 0.12f * s, 0.0f, 0.02f * s, 0.072f * s, 0.115f * s, 0.06f * s, 0.07f * s, 0.13f * s, C_BOOT);
  fru(r, 0.0f, 0.82f * s, 0.0f, 0.15f * s, 0.105f * s, 0.175f * s, 0.115f * s, 0.42f * s, C_UNI);
  fru(r, 0.0f, 1.24f * s, 0.0f, 0.205f * s, 0.115f * s, 0.13f * s, 0.085f * s, 0.10f * s, C_UNI);
  bx(r, 0.0f, 1.10f * s, 0.10f * s, 0.13f * s, 0.128f * s, 0.02f * s, C_DARK, 0);   // webbing
  cx3(r, 0.0f, 0.86f * s, 0.0f, 0.16f * s, 0.158f * s, 0.045f * s, 8, C_LEATHER, 0);
  // neck, head, mask snout, helmet dome + flare
  cx3(r, 0.0f, 1.33f * s, 0.0f, 0.05f * s, 0.048f * s, 0.06f * s, 6, C_SKIN, 0);
  fru(r, 0.0f, 1.38f * s, 0.0f, 0.098f * s, 0.10f * s, 0.10f * s, 0.10f * s, 0.19f * s, C_UNI);
  fru(r, 0.0f, 1.38f * s, 0.055f * s, 0.05f * s, 0.055f * s, 0.042f * s, 0.05f * s, 0.11f * s, C_DARK);  // gas mask
  bx(r, -0.04f * s, 1.53f * s, 0.10f * s, 0.026f * s, 0.022f * s, 0.01f * s, C_GLASS, 0);
  bx(r, 0.04f * s, 1.53f * s, 0.10f * s, 0.026f * s, 0.022f * s, 0.01f * s, C_GLASS, 0);
  cx3(r, 0.0f, 1.58f * s, 0.0f, 0.155f * s, 0.142f * s, 0.022f * s, 10, C_HELMET, 0);
  fru(r, 0.0f, 1.60f * s, 0.0f, 0.148f * s, 0.146f * s, 0.105f * s, 0.105f * s, 0.11f * s, C_HELMET);
  cx3(r, 0.0f, 1.70f * s, 0.0f, 0.107f * s, 0.06f * s, 0.03f * s, 8, C_HELMET, 0);
  // arms
  bone(r, -0.215f * s, 1.28f * s, 0.0f, -0.35f * s, 0.24f, 0.30f * s, 0.062f * s, 0.050f * s, C_UNI);
  bone(r, -0.27f * s, 1.02f * s, 0.10f * s, -0.85f, 0.0f, 0.26f * s, 0.05f * s, 0.042f * s, C_SKIN);
  bone(r, 0.215f * s, 1.28f * s, 0.0f, -0.85f, -0.18f, 0.30f * s, 0.062f * s, 0.050f * s, C_UNI);
  bone(r, 0.27f * s, 1.08f * s, 0.16f * s, -1.30f, 0.0f, 0.26f * s, 0.05f * s, 0.042f * s, C_SKIN);
}

static void drawTrooper(g3::Graphics3D &r) {
  drawTrooperLike(r, 0.95f);
  // rifle across the body, bayonet forward
  r.pushState();
  r.translate(0.34f, 1.02f, 0.30f);
  r.rotate(0.42f, 0, 1, 0);
  r.rotate(-0.18f, 1, 0, 0);
  fru(r, -0.16f, 0.0f, 0.0f, 0.026f, 0.042f, 0.028f, 0.048f, 0.22f, C_WOOD);
  fru(r, 0.18f, 0.0f, 0.0f, 0.022f, 0.034f, 0.02f, 0.026f, 0.44f, C_DARK);
  r.pushState();
  r.translate(0.60f, 0.0f, 0.0f);
  cx3(r, 0.0f, 0.0f, 0.0f, 0.016f, 0.014f, 0.30f, 5, C_STEEL, 0);
  r.popState();
  r.popState();
}

static void drawMarksman(g3::Graphics3D &r) {
  drawTrooperLike(r, 0.92f);
  // field cap and a long rifle at the shoulder
  cx3(r, 0.0f, 1.70f, 0.0f, 0.125f, 0.118f, 0.05f, 8, C_HELMET, 0);
  fru(r, 0.0f, 1.74f, 0.02f, 0.12f, 0.115f, 0.105f, 0.10f, 0.05f, C_HELMET);
  fru(r, 0.0f, 1.71f, 0.15f, 0.105f, 0.06f, 0.09f, 0.04f, 0.018f, C_DARK);  // visor
  r.pushState();
  r.translate(0.30f, 1.14f, 0.30f);
  r.rotate(0.20f, 0, 1, 0);
  r.rotate(-0.32f, 1, 0, 0);
  fru(r, -0.14f, 0.0f, 0.0f, 0.024f, 0.04f, 0.026f, 0.046f, 0.24f, C_WOOD);
  fru(r, 0.16f, 0.0f, 0.0f, 0.016f, 0.02f, 0.012f, 0.014f, 0.56f, C_DARK);
  bx(r, 0.10f, 0.055f, 0.0f, 0.09f, 0.02f, 0.02f, C_STEEL, 0);
  r.popState();
}

static void drawShield(g3::Graphics3D &r) {
  drawTrooperLike(r, 1.06f);
  // riot shield: tall, slightly tapered slab with slot and stripe
  r.pushState();
  r.translate(0.0f, 0.40f, 0.30f);
  fru(r, 0.0f, 0.0f, 0.0f, 0.30f, 0.035f, 0.26f, 0.028f, 0.86f, C_METAL);
  fru(r, 0.0f, 0.52f, 0.008f, 0.29f, 0.03f, 0.272f, 0.03f, 0.09f, C_RED);
  fru(r, 0.0f, 0.68f, 0.012f, 0.15f, 0.02f, 0.14f, 0.02f, 0.07f, C_GLASS);
  r.popState();
}

static void drawSapper(g3::Graphics3D &r) {
  drawTrooperLike(r, 0.92f);
  // twin tanks on the back with a hose, goggles, a charge in hand
  r.pushState();
  r.translate(0.0f, 0.86f, -0.18f);
  cx3(r, -0.085f, 0.0f, 0.0f, 0.075f, 0.075f, 0.44f, 8, C_YELLOW, 0);
  cx3(r, 0.085f, 0.0f, 0.0f, 0.075f, 0.075f, 0.44f, 8, C_YELLOW, 0);
  cx3(r, -0.085f, 0.44f, 0.0f, 0.04f, 0.03f, 0.06f, 6, C_STEEL, 0);
  cx3(r, 0.085f, 0.44f, 0.0f, 0.04f, 0.03f, 0.06f, 6, C_STEEL, 0);
  bx(r, 0.0f, 0.22f, 0.02f, 0.155f, 0.03f, 0.06f, C_DARK, 0);
  r.popState();
  bx(r, -0.045f, 1.55f, 0.105f, 0.03f, 0.026f, 0.012f, C_YELLOW, 0);
  bx(r, 0.045f, 1.55f, 0.105f, 0.03f, 0.026f, 0.012f, C_YELLOW, 0);
  cx3(r, 0.32f, 0.92f, 0.34f, 0.09f, 0.09f, 0.17f, 8, C_ORANGE, 0);
  cx3(r, 0.32f, 1.09f, 0.34f, 0.012f, 0.008f, 0.09f, 4, C_DARK, 0);
}

static void drawCaptain(g3::Graphics3D &r) {
  drawTrooperLike(r, 1.18f);
  // long coat skirt, sash, peaked cap, epaulettes, raised saber
  fru(r, 0.0f, 0.34f, 0.0f, 0.275f, 0.185f, 0.20f, 0.125f, 0.60f, C_DARK);
  fru(r, 0.0f, 0.94f, 0.135f, 0.05f, 0.02f, 0.02f, 0.015f, 0.50f, C_RED);
  fru(r, -0.27f, 1.50f, 0.0f, 0.085f, 0.085f, 0.07f, 0.07f, 0.05f, C_RED);
  fru(r, 0.27f, 1.50f, 0.0f, 0.085f, 0.085f, 0.07f, 0.07f, 0.05f, C_RED);
  fru(r, 0.0f, 1.235f, 0.0f, 0.155f, 0.15f, 0.14f, 0.135f, 0.06f, C_DARK);
  fru(r, 0.0f, 1.50f, 0.0f, 0.14f, 0.138f, 0.145f, 0.14f, 0.09f, C_DARK);
  fru(r, 0.0f, 1.585f, 0.0f, 0.15f, 0.14f, 0.12f, 0.115f, 0.04f, C_DARK);
  fru(r, 0.0f, 1.50f, 0.155f, 0.12f, 0.07f, 0.10f, 0.05f, 0.02f, C_DARK);
  bx(r, 0.0f, 1.53f, 0.15f, 0.05f, 0.03f, 0.012f, C_GOLD, 0);
  r.pushState();
  r.translate(0.42f, 1.30f, 0.28f);
  r.rotate(0.30f, 0, 0, 1);
  cx3(r, 0, 0.0f, 0, 0.022f, 0.018f, 0.20f, 5, C_DARK, 0);
  fru(r, 0.0f, 0.20f, 0.0f, 0.016f, 0.045f, 0.004f, 0.02f, 0.06f, C_GOLD);
  fru(r, 0.02f, 0.26f, 0.0f, 0.016f, 0.042f, 0.004f, 0.008f, 0.46f, C_STEEL);
  r.popState();
}

static void drawAssessor(g3::Graphics3D &r) {
  // very tall, long dark coat flaring to the ground, high collar, wide hat,
  // the ledger under one arm and the signal mast on his back
  bone(r, -0.13f, 1.02f, 0.0f, 0.0f, 0.03f, 0.90f, 0.09f, 0.065f, C_DARK);
  bone(r, 0.13f, 1.02f, 0.0f, 0.0f, -0.03f, 0.90f, 0.09f, 0.065f, C_DARK);
  fru(r, -0.15f, 0.0f, 0.03f, 0.08f, 0.14f, 0.065f, 0.075f, 0.14f, C_BOOT);
  fru(r, 0.15f, 0.0f, 0.03f, 0.08f, 0.14f, 0.065f, 0.075f, 0.14f, C_BOOT);
  fru(r, 0.0f, 0.14f, 0.0f, 0.40f, 0.27f, 0.24f, 0.16f, 0.86f, C_DARK);   // coat flare
  fru(r, 0.0f, 0.98f, 0.0f, 0.22f, 0.14f, 0.27f, 0.15f, 0.50f, C_DARK);   // coat body
  cx3(r, 0.0f, 1.48f, 0.0f, 0.185f, 0.175f, 0.075f, 10, C_DARK, 0);       // collar
  fru(r, 0.0f, 1.24f, 0.145f, 0.06f, 0.02f, 0.03f, 0.012f, 0.42f, C_RED); // sash
  // head, eyes, hat
  cx3(r, 0.0f, 1.52f, 0.0f, 0.055f, 0.05f, 0.08f, 6, C_SKIN, 0);
  fru(r, 0.0f, 1.58f, 0.0f, 0.095f, 0.10f, 0.11f, 0.11f, 0.24f, C_SKIN);
  fru(r, 0.0f, 1.56f, 0.04f, 0.075f, 0.075f, 0.09f, 0.06f, 0.10f, C_DARK);  // moustache/beard
  bx(r, -0.045f, 1.75f, 0.11f, 0.024f, 0.018f, 0.012f, C_GOLD, 0);
  bx(r, 0.045f, 1.75f, 0.11f, 0.024f, 0.018f, 0.012f, C_GOLD, 0);
  cx3(r, 0.0f, 1.83f, 0.0f, 0.38f, 0.34f, 0.03f, 12, C_DARK, 0);
  fru(r, 0.0f, 1.85f, 0.0f, 0.145f, 0.15f, 0.115f, 0.12f, 0.16f, C_DARK);
  cx3(r, 0.0f, 1.87f, 0.0f, 0.148f, 0.143f, 0.04f, 12, C_RED, 0);
  // arms: the ledger cradled, the other hand raised
  bone(r, -0.29f, 1.42f, 0.0f, -0.50f, 0.25f, 0.34f, 0.07f, 0.055f, C_DARK);
  bone(r, -0.36f, 1.16f, 0.16f, -1.25f, 0.0f, 0.30f, 0.052f, 0.044f, C_DARK);
  bone(r, 0.29f, 1.42f, 0.0f, -0.90f, -0.25f, 0.34f, 0.07f, 0.055f, C_DARK);
  bone(r, 0.40f, 1.22f, 0.22f, -1.60f, 0.0f, 0.30f, 0.052f, 0.044f, C_SKIN);
  r.pushState();
  r.translate(-0.44f, 1.02f, 0.30f);
  r.rotate(0.25f, 0, 1, 0);
  r.rotate(0.35f, 1, 0, 0);
  bx(r, 0.0f, 0.0f, 0.0f, 0.17f, 0.22f, 0.03f, C_LEATHER, 0);
  bx(r, 0.0f, 0.0f, 0.035f, 0.15f, 0.20f, 0.01f, C_WHITE, 0);
  bx(r, 0.0f, 0.0f, 0.045f, 0.012f, 0.20f, 0.006f, C_DARK, 0);
  r.popState();
  // the signal mast and its banner
  r.pushState();
  r.translate(0.18f, 1.10f, -0.24f);
  cx3(r, 0.0f, 0.0f, 0.0f, 0.028f, 0.02f, 1.20f, 5, C_METAL, 0);
  bx(r, 0.16f, 1.05f, 0.0f, 0.18f, 0.14f, 0.012f, C_BANNER, 0);
  bx(r, 0.16f, 1.05f, 0.012f, 0.07f, 0.07f, 0.008f, C_DARK, 0);
  cx3(r, 0.0f, 1.20f, 0.0f, 0.035f, 0.035f, 0.07f, 6, C_STEEL, 0);
  r.popState();
}

static void drawEnemyModel(g3::Graphics3D &r, int kind) {
  switch (kind) {
    case E_TROOPER: drawTrooper(r); break;
    case E_MARKSMAN: drawMarksman(r); break;
    case E_SHIELD: drawShield(r); break;
    case E_SAPPER: drawSapper(r); break;
    case E_CAPTAIN: drawCaptain(r); break;
    case E_ASSESSOR: drawAssessor(r); break;
    default: break;
  }
}

static void drawPropModel(g3::Graphics3D &r, const Prop &p) {
  const float hw = (float)p.bw, hd = (float)p.bh;  // footprint in tiles (1 or 2)
  switch (p.kind) {
    case P_BARN: {
      bx(r, 0, 1.05f * hd, 0, 0.92f * hw, 1.05f * hd, 0.92f * hd, C_BARN, 2);
      Mesh m;
      m.gable(0, 2.10f * hd, 0, 1.02f * hw, 1.0f * hd, 0.85f * hd);
      m.emit(r, C_ROOF, 2);
      bx(r, 0, 0.75f, 0.93f * hd, 0.42f, 0.75f, 0.03f, C_WOOD, 1);      // door
      bx(r, 0, 0.75f, 0.97f * hd, 0.05f, 0.73f, 0.01f, C_WHITE, 0);     // door cross
      bx(r, 0, 1.4f, 0.97f * hd, 0.42f, 0.05f, 0.01f, C_WHITE, 0);
      bx(r, 0, 2.2f * hd + 0.5f * hd, 0.3f * hd, 0.16f, 0.26f, 0.16f, C_WHITE, 1);  // cupola
      Mesh m2;
      m2.gable(0, 2.2f * hd + 0.76f * hd, 0.3f * hd, 0.24f, 0.24f, 0.20f);
      m2.emit(r, C_ROOF, 0);
      break;
    }
    case P_SILO: {
      cx3(r, 0, 0, 0, 0.42f, 0.42f, 2.6f, 10, C_SILO, 2);
      cx3(r, 0, 2.6f, 0, 0.44f, 0.05f, 0.38f, 10, C_ROOF, 1);
      cx3(r, 0, 0.8f, 0, 0.43f, 0.43f, 0.06f, 10, C_METAL, 0);
      cx3(r, 0, 1.7f, 0, 0.43f, 0.43f, 0.06f, 10, C_METAL, 0);
      break;
    }
    case P_ELEVATOR: {
      bx(r, 0, 2.2f, 0, 0.82f * hw, 2.2f, 0.82f, C_SILVER, 2);
      bx(r, 0, 4.75f, 0, 0.6f * hw, 0.5f, 0.6f, C_ROOF, 2);
      bx(r, 0.55f * hw, 5.35f, 0.3f, 0.08f, 0.2f, 0.08f, C_METAL);  // vent stack
      bx(r, 0, 3.4f, 0.83f, 0.28f, 0.35f, 0.02f, C_DARK, 0);        // windows
      bx(r, 0, 1.6f, 0.83f, 0.3f, 0.45f, 0.02f, C_DARK, 0);
      bx(r, 0, 0.5f, 0.83f, 0.5f, 0.5f, 0.02f, C_WOOD, 0);          // loading door
      // conveyor running up to the side
      bxRot(r, 0.95f * hw, 2.6f, 0.0f, 0.28f, 0.09f, 1.9f, 0.0f, 0.0f, C_ROOF, 1);
      bxRot(r, 0.95f * hw, 2.6f, 0.0f, 0.09f, 0.5f, 0.09f, 0.0f, 0.56f, C_METAL, 0);
      break;
    }
    case P_RAILCAR: {
      bx(r, 0, 0.30f, 0, 0.42f * hw, 0.14f, 0.34f, C_DARK, 1);
      bx(r, 0, 0.86f, 0, 0.46f * hw, 0.42f, 0.42f, C_ROOF, 2);
      bx(r, -0.25f, 0.82f, 0, 0.20f, 0.30f, 0.44f, C_WOOD, 0);     // door
      bx(r, 0.0f, 1.28f, 0, 0.46f * hw, 0.05f, 0.44f, C_WHITE, 0);  // white stripe
      break;
    }
    case P_TENT: {
      cx3(r, 0, 0, 0, 0.72f, 0.02f, 1.05f, 6, C_WHITE, 2);
      cx3(r, 0, 0.55f, 0, 0.47f, 0.33f, 0.01f, 6, C_RED, 0);  // stripe
      cx3(r, 0, 1.05f, 0, 0.03f, 0.02f, 0.35f, 5, C_METAL, 0);
      break;
    }
    case P_WHEEL: {
      // the wheel of the fair: a slow turning iron ring on A-frame legs
      bxRot(r, -0.55f, 0.9f, 0, 0.06f, 0.95f, 0.06f, 0, 0.42f, C_METAL);
      bxRot(r, 0.55f, 0.9f, 0, 0.06f, 0.95f, 0.06f, 0, -0.42f, C_METAL);
      bx(r, 0, 1.8f, 0, 0.10f, 0.10f, 0.12f, C_STEEL);
      const float ang = p.phase * 6.283f + G.time * 0.35f;
      for (int i = 0; i < 6; i++) {
        const float a = ang + (float)i * (PI / 3.0f);
        const float c = std::cos(a), s = std::sin(a);
        // spoke (thin box along the radius in the XY plane: yaw 0, tilt about Z = -a)
        r.pushState();
        r.translate(0, 1.8f, 0);
        r.rotate(a, 0, 0, 1);
        bx(r, 0, 0.62f, 0, 0.025f, 0.62f, 0.025f, C_STEEL, 0);
        bx(r, 0, 1.22f, 0, 0.13f, 0.11f, 0.08f, (i & 1) ? C_RED : C_YELLOW, 1);  // gondola
        r.popState();
        (void)c, (void)s;
      }
      cx3(r, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 3, C_METAL, 0);  // no-op placeholder
      break;
    }
    case P_POLE: {
      cx3(r, 0, 0, 0, 0.075f, 0.06f, 4.3f, 6, C_WOOD, 2);
      bx(r, 0, 3.75f, 0, 0.55f, 0.045f, 0.045f, C_WOOD, 1);
      bx(r, 0, 3.35f, 0, 0.40f, 0.04f, 0.04f, C_WOOD, 1);
      bx(r, -0.48f, 3.83f, 0, 0.04f, 0.06f, 0.04f, C_SILVER, 0);
      bx(r, 0.48f, 3.83f, 0, 0.04f, 0.06f, 0.04f, C_SILVER, 0);
      break;
    }
    case P_FENCE: {
      bx(r, -0.38f, 0.32f, 0, 0.045f, 0.32f, 0.045f, C_WOOD);
      bx(r, 0.38f, 0.32f, 0, 0.045f, 0.32f, 0.045f, C_WOOD);
      bx(r, 0, 0.46f, 0, 0.5f, 0.04f, 0.03f, C_WOOD, 0);
      bx(r, 0, 0.24f, 0, 0.5f, 0.04f, 0.03f, C_WOOD, 0);
      break;
    }
    case P_MAILBOX: {
      bx(r, 0, 0.42f, 0, 0.035f, 0.42f, 0.035f, C_WOOD, 1);
      bx(r, 0, 0.93f, 0, 0.10f, 0.09f, 0.19f, C_METAL, 1);
      bx(r, 0.02f, 1.06f, 0, 0.015f, 0.07f, 0.02f, C_RED, 0);
      break;
    }
    case P_TRUCK: {
      bx(r, -0.22f * hw, 0.42f, 0, 0.48f * hw, 0.13f, 0.34f, C_TIRE, 1);
      bx(r, 0.15f * hw, 0.42f, 0, 0.30f, 0.13f, 0.34f, C_TIRE, 1);
      bx(r, -0.20f * hw, 0.62f, 0, 0.45f * hw, 0.13f, 0.36f, C_TEAL, 2);  // bed
      bx(r, 0.18f * hw, 0.64f, 0, 0.28f, 0.15f, 0.34f, C_TEAL, 2);        // cab
      bx(r, 0.18f * hw, 0.76f, 0.10f, 0.20f, 0.05f, 0.25f, C_TEAL, 1);    // roof
      bx(r, 0.18f * hw + 0.0f, 0.86f, 0.0f, 0.22f, 0.03f, 0.30f, C_TEAL, 1);
      bx(r, 0.18f * hw, 0.68f, 0.345f, 0.20f, 0.06f, 0.01f, C_GLASS, 0);  // windshield
      bx(r, 0.16f * hw, 0.60f, -0.36f, 0.14f, 0.06f, 0.01f, C_WHITE, 0);  // tailgate
      break;
    }
    case P_HAYBALE: {
      r.pushState();
      r.translate(0, 0.34f, 0);
      r.rotate(PI * 0.5f, 0, 0, 1);
      cx3(r, 0, -0.4f, 0, 0.34f, 0.34f, 0.8f, 9, C_HAY, 1);
      r.popState();
      break;
    }
    case P_CRATE: {
      bx(r, 0, 0.28f, 0, 0.3f, 0.28f, 0.3f, C_WOOD, 1);
      bx(r, 0, 0.28f, 0, 0.31f, 0.05f, 0.31f, C_LEATHER, 0);
      bx(r, 0, 0.28f, 0, 0.05f, 0.31f, 0.31f, C_LEATHER, 0);
      break;
    }
    case P_TRACTOR: {
      bx(r, 0, 0.42f, 0, 0.34f, 0.10f, 0.52f, C_TEAL, 1);
      bx(r, 0, 0.62f, 0.30f, 0.22f, 0.14f, 0.22f, C_TEAL, 1);          // hood
      bx(r, 0, 0.78f, 0.30f, 0.05f, 0.10f, 0.05f, C_DARK, 0);          // stack
      bx(r, 0, 0.72f, -0.22f, 0.12f, 0.18f, 0.08f, C_DARK, 0);         // seat
      r.pushState();
      r.translate(-0.36f, 0.44f, -0.18f);
      r.rotate(PI * 0.5f, 0, 0, 1);
      cx3(r, 0, -0.07f, 0, 0.42f, 0.42f, 0.14f, 10, C_TIRE, 1);
      r.popState();
      r.pushState();
      r.translate(0.36f, 0.44f, -0.18f);
      r.rotate(PI * 0.5f, 0, 0, 1);
      cx3(r, 0, -0.07f, 0, 0.42f, 0.42f, 0.14f, 10, C_TIRE, 1);
      r.popState();
      r.pushState();
      r.translate(-0.30f, 0.26f, 0.34f);
      r.rotate(PI * 0.5f, 0, 0, 1);
      cx3(r, 0, -0.06f, 0, 0.24f, 0.24f, 0.12f, 8, C_TIRE, 1);
      r.popState();
      r.pushState();
      r.translate(0.30f, 0.26f, 0.34f);
      r.rotate(PI * 0.5f, 0, 0, 1);
      cx3(r, 0, -0.06f, 0, 0.24f, 0.24f, 0.12f, 8, C_TIRE, 1);
      r.popState();
      break;
    }
    default: break;
  }
}



// ---------------------------------------------------------------------------
// Camera and projection

float partyPX(int m);
float partyPZ(int m);

struct Cam {
  vec3f eye, at, fwd, right, up;
  float tanV, tanH;
};
static Cam cam;

static void setCamera(const vec3f &eye, const vec3f &at, float fov) {
  cam.eye = eye;
  cam.at = at;
  vec3f f = {at.x - eye.x, at.y - eye.y, at.z - eye.z};
  const float fl = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
  cam.fwd = {f.x / fl, f.y / fl, f.z / fl};
  vec3f rgt = {-cam.fwd.z, 0.0f, cam.fwd.x};
  const float rl = std::sqrt(rgt.x * rgt.x + rgt.z * rgt.z);
  cam.right = {rgt.x / rl, 0.0f, rgt.z / rl};
  cam.up = {cam.right.y * cam.fwd.z - cam.right.z * cam.fwd.y, cam.right.z * cam.fwd.x - cam.right.x * cam.fwd.z,
            cam.right.x * cam.fwd.y - cam.right.y * cam.fwd.x};
  cam.tanV = std::tan(fov * 0.5f);
  cam.tanH = cam.tanV * (float)W / (float)H;
}

static bool project(float x, float y, float z, float &sx, float &sy) {
  const float vx = x - cam.eye.x, vy = y - cam.eye.y, vz = z - cam.eye.z;
  const float cz = vx * cam.fwd.x + vy * cam.fwd.y + vz * cam.fwd.z;
  if (cz < 0.1f) return false;
  const float cx = vx * cam.right.x + vy * cam.right.y + vz * cam.right.z;
  const float cy = vx * cam.up.x + vy * cam.up.y + vz * cam.up.z;
  sx = (float)W * 0.5f + cx / (cz * cam.tanH) * ((float)W * 0.5f);
  sy = (float)H * 0.5f - cy / (cz * cam.tanV) * ((float)H * 0.5f);
  return true;
}

static inline float wX(int tx) { return (float)tx - 7.0f; }
static inline float wZ(int ty) { return (float)ty - 5.0f; }

// ---------------------------------------------------------------------------
// Graphics3D state

static constexpr size_t ARENA_BYTES = 1100 * 1024;
static uint8_t arena[ARENA_BYTES];
static g3::Graphics3D g3d;
static bool rendering_ = false;
static const vec3f SUN_TO = {-0.42f, 0.62f, 0.66f};

static void initMat(g3::Material &m, const g2::Texture *t, bool blend) {
  m = g3::Material();
  m.diffuse = {1.0f, 1.0f, 1.0f, 1.0f};
  m.ambient = {1.0f, 1.0f, 1.0f, 1.0f};
  m.texture = t;
  m.flags = g3::MaterialFlags::TEXTURE;
  if (blend) m.blendMode = g2::BlendMode::ALPHA;
}

void renderInit(int w, int h) {
  (void)w, (void)h;
  g3d.init((int16_t)W, (int16_t)H, arena, ARENA_BYTES);
  for (int i = 0; i < C_N; i++) {
    genPalTex(i);
    palTex[i] = {g2::PixelFormat::RGB565_SWAPPED, 32, 32, 64, palPix[i]};
    initMat(palMat[i], &palTex[i], false);
  }
  buildGroundTextures();
  initMat(matGrass, &grassTex, false);
  initMat(matFar, &farTex, false);
  initMat(matBack, &backTex, false);
  initMat(matRoad, &roadTex, true);
  initMat(matDirt, &dirtTex, true);
  initMat(matConc, &concTex, true);
  initMat(matShadow, &shadowTex, true);
}

static void putXZQuad(const g3::Material &m, float x0, float x1, float z0, float z1, float y, float u0, float u1,
                      float v0, float v1) {
  g3::Vertex v[4] = {
      {{x0, y, z1}, {0, 1, 0}, {u0, v1}, g3::VERTEX_WHITE},
      {{x1, y, z1}, {0, 1, 0}, {u1, v1}, g3::VERTEX_WHITE},
      {{x1, y, z0}, {0, 1, 0}, {u1, v0}, g3::VERTEX_WHITE},
      {{x0, y, z0}, {0, 1, 0}, {u0, v0}, g3::VERTEX_WHITE},
  };
  const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
  g3::VertexBuffer vb = {4, v};
  g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx, &m};
  g3d.putPrimitive(p);
}
static void putBackQuad(const g3::Material &m, float x0, float x1, float y0, float y1, float z) {
  g3::Vertex v[4] = {
      {{x0, y0, z}, {0, 0, 1}, {0, 1}, g3::VERTEX_WHITE},
      {{x1, y0, z}, {0, 0, 1}, {1, 1}, g3::VERTEX_WHITE},
      {{x1, y1, z}, {0, 0, 1}, {1, 0}, g3::VERTEX_WHITE},
      {{x0, y1, z}, {0, 0, 1}, {0, 0}, g3::VERTEX_WHITE},
  };
  const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
  g3::VertexBuffer vb = {4, v};
  g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, 6, &vb, idx, &m};
  g3d.putPrimitive(p);
}

// ---------------------------------------------------------------------------
// Scene building

static void buildDiorama() {
  putXZQuad(matGrass, -26.0f, 26.0f, -6.5f, 9.5f, 0.0f, 0.0f, 52.0f / 6.0f, 0.0f, 16.0f / 6.0f);
  if (G.chapter == 1) {
    putXZQuad(matRoad, -26.0f, 26.0f, -0.95f, 1.95f, 0.02f, 0.0f, 52.0f / 2.2f, 0.0f, 1.0f);
  } else if (G.chapter == 2) {
    putXZQuad(matConc, 0.15f, 7.85f, -4.85f, 2.85f, 0.02f, 0.0f, 7.7f / 3.2f, 0.0f, 7.7f / 3.2f);
    putXZQuad(matDirt, -8.0f, 0.4f, -5.0f, 5.0f, 0.015f, 0.0f, 8.4f / 2.6f, 0.0f, 10.0f / 2.6f);
  } else {
    putXZQuad(matDirt, -26.0f, 26.0f, -0.95f, 0.95f, 0.02f, 0.0f, 52.0f / 2.6f, 0.0f, 1.0f);
    putXZQuad(matDirt, -6.0f, 6.0f, -5.4f, 5.4f, 0.016f, 0.0f, 12.0f / 2.6f, 0.0f, 10.8f / 2.6f);
  }
  const float t = G.time;
  for (int ty = 0; ty < GH; ty++) {
    for (int tx = 0; tx < GW; tx++) {
      if (S.ground[ty * GW + tx] != G_CORN) continue;
      const float x = wX(tx), z = wZ(ty);
      for (int i = 0; i < 4; i++) {
        const float ox = ((i == 0) ? -0.26f : (i == 1 ? 0.24f : (i == 2 ? -0.02f : 0.06f)));
        const float oz = ((i == 0) ? 0.22f : (i == 1 ? -0.24f : (i == 2 ? 0.26f : -0.28f)));
        const float h = 1.15f + 0.32f * hashF(tx * 7 + i, ty * 5, 3);
        const float sway = 0.035f * std::sin(t * 1.5f + (float)(tx + ty) + i);
        cx3(g3d, x + ox + sway, 0, z + oz, 0.062f, 0.022f, h, 5, i == 3 ? C_CORNDRY : C_CORN, 0);
      }
    }
  }
  for (int i = 0; i < S.nProps; i++) {
    const Prop &p = S.props[i];
    if (p.kind == P_NONE) continue;
    g3d.pushState();
    g3d.translate(wX(p.x) + (float)(p.bw - 1) * 0.5f, 0, wZ(p.y) + (float)(p.bh - 1) * 0.5f);
    drawPropModel(g3d, p);
    g3d.popState();
  }
}

static void buildWorld() {
  const float t = G.time;
  vec3f eye, at;
  float fov = 0.82f;
  const bool title = G.phase == PH_TITLE;
  const bool od = G.overdriveT < 1.1f;
  float shakeX = 0, shakeY = 0;
  if (G.shake > 0.01f) {
    shakeX = (hashF((int)(t * 60.0f), 1, 3) - 0.5f) * G.shake * 0.5f;
    shakeY = (hashF((int)(t * 60.0f), 2, 4) - 0.5f) * G.shake * 0.4f;
  }
  if (title) {
    const float pan = std::sin(t * 0.16f) * 2.0f;
    eye = {-4.2f + pan, 2.15f + 0.06f * std::sin(t * 0.5f), 10.6f};
    at = {0.2f + pan * 0.4f, 2.95f, -12.0f};
    fov = 0.78f;
  } else if (od) {
    eye = {0.4f, 6.4f, 8.6f};
    at = {0.3f, 0.35f, -0.6f};
    fov = 0.74f;
  } else {
    const float cx = -0.4f;
    eye = {cx, 4.1f, 9.2f};
    at = {cx * 0.55f + 0.35f, 1.55f, -2.0f};
    fov = 0.78f;
  }
  eye.x += shakeX;
  eye.y += shakeY;
  setCamera(eye, at, fov);

  g3d.beginScene();
  g3d.setClearColor({0.10f, 0.07f, 0.16f, 1.0f});
  g3d.setPerspectiveProjection(fov, (float)W / (float)H, 0.1f, 90.0f);
  g3d.loadIdentity();
  g3d.lookAt(eye, at);

  g3d.beginLayer();
  g3d.disableParallelLight();
  g3d.disableEnvironmentLight();
  putBackQuad(matBack, -60.0f, 60.0f, 0.0f, 40.0f, -45.0f);
  putXZQuad(matFar, -100.0f, 100.0f, -70.0f, -6.2f, -0.02f, 0.0f, 200.0f / 14.0f, 0.0f, 63.8f / 14.0f);

  g3d.beginLayer();
  g3d.enableParallelLight({-SUN_TO.x, -SUN_TO.y, -SUN_TO.z}, {1.0f, 0.80f, 0.58f, 1.0f});
  g3d.enableEnvironmentLight({0.46f, 0.40f, 0.58f, 1.0f});

  buildDiorama();

  if (title) {
    // Earl on his porch step, looking out at the road
    g3d.pushState();
    g3d.translate(-1.6f + 0.4f * std::sin(t * 0.3f), 0.0f, -1.4f);
    g3d.rotate(0.5f, 0, 1, 0);
    g3d.scale(1.6f, 1.6f, 1.6f);
    gPose = Pose();
    drawFarmer(g3d);
    g3d.popState();
  } else {
    // the party
    for (int m = 0; m < R_COUNT; m++) {
      const Member &mb = G.party[m];
      if (!mb.joined) continue;
      const float px = partyPX(m), pz = partyPZ(m);
      if (!mb.alive) {
        if (mb.deadT > 1.2f) continue;
        const float k = std::min(1.0f, mb.deadT / 0.4f);
        g3d.pushState();
        g3d.translate(px, 0.08f * k, pz);
        g3d.rotate(PI * 0.5f - 0.2f, 0, 1, 0);
        g3d.rotate(-1.35f * k, 1, 0, 0);
        g3d.scale(1.65f, 1.65f, 1.65f);
        gPose = Pose();
        drawMemberModel(g3d, m);
        g3d.popState();
        continue;
      }
      const float bob = 0.012f * std::sin(t * 2.2f + (float)m * 1.7f);
      float s = 1.65f;
      if (mb.hitT < 0.14f) s *= 1.0f + 0.08f * (1.0f - mb.hitT / 0.14f);
      Pose pose;
      computePartyPose(m, pose);
      float flinch = 0.0f;
      if (mb.hitT < 0.24f) flinch = 1.0f - mb.hitT / 0.24f;
      const float tilt = pose.tilt - 0.30f * flinch;
      const float dx = pose.dx - 0.10f * flinch;
      g3d.pushState();
      g3d.translate(px + dx, bob + pose.dy, pz);
      g3d.rotate(PI * 0.5f + 0.12f + pose.yawAdd, 0, 1, 0);
      if (tilt != 0.0f) g3d.rotate(tilt, 1, 0, 0);
      g3d.scale(s, s, s);
      gPose = pose;
      drawMemberModel(g3d, m);
      g3d.popState();
    }
    // the Column
    for (int i = 0; i < G.nEnemies; i++) {
      const Enemy &e = G.enemies[i];
      if (!e.alive) {
        if (e.deadT > 0.5f) continue;
        const float k = e.deadT / 0.5f;
        g3d.pushState();
        g3d.translate(enX(i), -0.3f * k * k, enZ(i));
        g3d.rotate(-PI * 0.5f + e.yawOff, 0, 1, 0);
        g3d.rotate(1.35f * k, 1, 0, 0);
        const float sk = (1.0f - 0.2f * k) * 1.65f * e.scale;
        g3d.scale(sk, sk, sk);
        drawEnemyModel(g3d, e.kind);
        g3d.popState();
        continue;
      }
      const float bob = 0.014f * std::sin(t * 2.0f + (float)i * 1.3f);
      float s = 1.65f * e.scale * (e.boss ? 1.16f : 1.0f);
      float jx = 0, jz = 0;
      if (e.hitT < 0.14f) {
        const float k = 1.0f - e.hitT / 0.14f;
        jx = std::sin(e.hitT * 110.0f) * 0.06f * k;
        jz = std::cos(e.hitT * 100.0f) * 0.05f * k;
      }
      Pose pose;
      computeEnemyPose(i, pose);
      float flinch = 0.0f;
      if (e.hitT < 0.24f) flinch = 1.0f - e.hitT / 0.24f;
      const float tilt = pose.tilt - 0.32f * flinch;
      g3d.pushState();
      g3d.translate(enX(i) + jx + pose.dx + 0.10f * flinch, bob + pose.dy, enZ(i) + jz);
      g3d.rotate(-PI * 0.5f + e.yawOff + pose.yawAdd, 0, 1, 0);
      if (tilt != 0.0f) g3d.rotate(tilt, 1, 0, 0);
      g3d.scale(s, s, s);
      drawEnemyModel(g3d, e.kind);
      g3d.popState();
    }
  }
  g3d.endScene();
}

void renderBuild() {
  if (rendering_) {
    g3d.endRender();
    rendering_ = false;
  }
  buildWorld();
  g3d.beginRender();
  rendering_ = true;
}


// ---------------------------------------------------------------------------
// 2D overlay: JRPG windows, party HUD, menus, dialogue, fx

static inline g2::Color rgb(int r, int g, int b, int a = 255) { return g2::makeColor(r, g, b, a); }

enum FontI { F_S05, F_S07, F_S08, F_S12, F_S21, F_S27, F_MONO };
static void setFontI(g2::Graphics2D &g, int fi) {
  switch (fi) {
    case F_S05: g.setFont(&g2::ShapoSansP_s05); break;
    case F_S07: g.setFont(&g2::ShapoSansP_s07c05a01); break;
    case F_S08: g.setFont(&g2::ShapoSansP_s08c07); break;
    case F_S12: g.setFont(&g2::ShapoSansP_s12c09a01w02); break;
    case F_S21: g.setFont(&g2::ShapoSansP_s21c16a01w03); break;
    case F_S27: g.setFont(&g2::ShapoSansP_s27c22a01w04); break;
    default: g.setFont(&g2::ShapoSansMono_s08c07); break;
  }
}
static void txt(g2::Graphics2D &g, int fi, int x, int y, const char *s, g2::Color col, g2::Color oc = 0, int ow = 0,
                int align = 0) {
  setFontI(g, fi);
  g.setTextColor(col);
  g.setTextOutline(oc, ow);
  g.setTextAlign(align == 1 ? g2::TextAlign::CENTER : (align == 2 ? g2::TextAlign::RIGHT : g2::TextAlign::LEFT));
  g.drawString(x, y, s);
  g.setTextAlign(g2::TextAlign::LEFT);
}
static int strw(int fi, const char *s) {
  switch (fi) {
    case F_S05: return (int)std::strlen(s) * 4;
    case F_S07: return (int)std::strlen(s) * 5;
    case F_S08: return (int)std::strlen(s) * 6;
    case F_S12: return (int)std::strlen(s) * 8;
    case F_S21: return (int)std::strlen(s) * 13;
    case F_S27: return (int)std::strlen(s) * 16;
    default: return (int)std::strlen(s) * 6;
  }
}

// the PS1 menu window: deep blue with a pale frame
static void win(g2::Graphics2D &g, int x, int y, int w, int h) {
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.setBlend(g2::BlendMode::NONE, 255);
  g.fillRect(x + 2, y + 2, w, h, rgb(6, 5, 12));
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.fillRect(x, y, w, h, rgb(20, 34, 88, 226));
  g.fillRect(x, y, w, std::min(12, h), rgb(34, 54, 122, 226));
  g.fillRect(x + 2, y + h - 4, w - 4, 2, rgb(10, 16, 44, 200));
  g.drawRect(x, y, w, h, rgb(206, 214, 238));
  g.drawRect(x + 1, y + 1, w - 2, h - 2, rgb(92, 112, 180));
}
static void dim(g2::Graphics2D &g, int a) {
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.fillRect(0, 0, W, H, rgb(8, 6, 16, a));
}

static void drawShadows(g2::Graphics2D &g) {
  g.setBlend(g2::BlendMode::ALPHA, 255);
  auto sh = [&](float wx_, float wz_, float r) {
    float sx, sy, sx2, sy2;
    if (!project(wx_, 0.02f, wz_, sx, sy)) return;
    if (!project(wx_ + r, 0.02f, wz_, sx2, sy2)) return;
    int rp = (int)std::fabs(sx2 - sx);
    if (rp < 2) rp = 2;
    if (rp > 70) rp = 70;
    g.fillEllipse((int)(sx - rp * 0.8f), (int)(sy - rp * 0.42f), (int)(rp * 2.3f), (int)(rp * 1.05f), rgb(8, 6, 16, 84));
  };
  for (int i = 0; i < S.nProps; i++) {
    const Prop &p = S.props[i];
    if (p.kind == P_NONE) continue;
    const float cx0 = wX(p.x) + (float)(p.bw - 1) * 0.5f, cz0 = wZ(p.y) + (float)(p.bh - 1) * 0.5f;
    float r = 0.35f * (float)std::max(p.bw, p.bh) + 0.08f;
    switch (p.kind) {
      case P_BARN: r = 1.8f; break;
      case P_SILO: r = 0.75f; break;
      case P_ELEVATOR: r = 1.6f; break;
      case P_POLE: r = 0.2f; break;
      case P_FENCE: r = 0.55f; break;
      case P_TRUCK: r = 1.2f; break;
      case P_TRACTOR: r = 0.75f; break;
      case P_HAYBALE: r = 0.5f; break;
      case P_TENT: r = 0.9f; break;
      case P_WHEEL: r = 1.1f; break;
      case P_RAILCAR: r = 1.5f; break;
      default: break;
    }
    sh(cx0, cz0, r);
  }
  if (G.phase != PH_TITLE) {
    for (int m = 0; m < R_COUNT; m++) {
      if (G.party[m].joined && G.party[m].alive) sh(partyPX(m), partyPZ(m), 0.36f);
    }
    for (int i = 0; i < G.nEnemies; i++) {
      const Enemy &e = G.enemies[i];
      if (e.alive) sh(enX(i), enZ(i), 0.34f * e.scale * (e.boss ? 1.3f : 1.0f));
    }
  }
}

static void drawSlashFx(g2::Graphics2D &g) {
  for (int i = 0; i < G.nFx; i++) {
    const SlashFx &s = G.fx[i];
    if (s.t >= 1.0f) continue;
    float sx, sy;
    if (!project(s.x, 0.55f, s.z, sx, sy)) continue;
    const float k = s.t;
    const int a = (int)(235.0f * (1.0f - k * k));
    if (a <= 4) continue;
    if (s.kind == 0) {  // slash arc
      const float rad = 10.0f + 5.0f * s.size + 16.0f * k;
      g.setBlend(g2::BlendMode::ADD, a);
      for (int pass = 0; pass < 3; pass++) {
        const float off = (float)(pass - 1) * 2.0f;
        g.drawLine((int)(sx - rad), (int)(sy - rad * 0.5f + off), (int)(sx + rad), (int)(sy + rad * 0.5f + off),
                   rgb(255, 236, 190));
      }
      g.setBlend(g2::BlendMode::ALPHA, 255);
    } else if (s.kind == 1) {  // small hit star
      const float r = 6.0f + 5.0f * s.size + 10.0f * k;
      g.setBlend(g2::BlendMode::ALPHA, 255);
      for (int q = 0; q < 6; q++) {
        const float an = (float)q * PI / 3.0f + 0.4f;
        g.drawLine((int)sx, (int)sy, (int)(sx + std::cos(an) * r), (int)(sy + std::sin(an) * r * 0.7f),
                   rgb(240, 80, 56, a));
      }
    } else if (s.kind == 2) {  // the big golden cuts
      const float rad = 16.0f + 6.0f * s.size + 18.0f * k;
      g.setBlend(g2::BlendMode::ADD, a);
      for (int pass = 0; pass < 3; pass++) {
        const float off = (float)(pass - 1) * 2.4f;
        for (int p2 = 0; p2 < 3; p2++) {
          const float off2 = (float)(p2 - 1) * 2.4f;
          g.drawLine((int)(sx - rad + off), (int)(sy - rad * 0.55f + off2), (int)(sx + rad + off),
                     (int)(sy + rad * 0.55f + off2), rgb(255, 226, 150));
          g.drawLine((int)(sx + rad + off), (int)(sy - rad * 0.55f + off2), (int)(sx - rad + off),
                     (int)(sy + rad * 0.55f + off2), rgb(255, 245, 210));
        }
      }
      g.setBlend(g2::BlendMode::ALPHA, 255);
    } else if (s.kind == 3) {  // mortar / flashbang burst: ring of rays and a hot core
      const float r = 8.0f + 18.0f * s.size + 26.0f * k;
      g.setBlend(g2::BlendMode::ADD, a);
      for (int q = 0; q < 14; q++) {
        const float an = (float)q * (PI / 7.0f) + 0.17f;
        const float r0 = r * (0.35f + 0.25f * std::sin((float)q * 2.3f + 1.0f));
        g.drawLine((int)(sx + std::cos(an) * r0), (int)(sy + std::sin(an) * r0 * 0.62f), (int)(sx + std::cos(an) * r),
                   (int)(sy + std::sin(an) * r * 0.62f), rgb(255, 196, 110));
      }
      g.setBlend(g2::BlendMode::ALPHA, 255);
      g.fillCircle((int)sx, (int)sy, (int)(r * 0.34f), rgb(255, 224, 150, 150));
      g.fillCircle((int)sx, (int)sy, (int)(r * 0.16f), rgb(255, 248, 226, 220));
    } else if (s.kind == 4) {  // tracer
      const float len = 8.0f + 6.0f * s.size;
      g.setBlend(g2::BlendMode::ADD, a);
      g.drawLine((int)(sx - len), (int)sy, (int)(sx + len), (int)sy, rgb(255, 240, 160));
      g.setBlend(g2::BlendMode::ALPHA, 255);
    } else if (s.kind == 5) {  // stab streak: a pointed lance of light
      const float reach = 10.0f + 8.0f * s.size + 20.0f * k;
      g.setBlend(g2::BlendMode::ADD, a);
      g.drawLine((int)(sx - reach), (int)sy, (int)(sx + reach), (int)sy, rgb(255, 246, 214));
      g.drawLine((int)(sx - reach * 0.55f), (int)(sy - 3), (int)(sx + reach * 0.8f), (int)(sy - 1), rgb(255, 232, 180));
      g.drawLine((int)(sx - reach * 0.55f), (int)(sy + 3), (int)(sx + reach * 0.8f), (int)(sy + 1), rgb(255, 232, 180));
      g.drawLine((int)(sx + reach), (int)sy, (int)(sx + reach - 6), (int)(sy - 4), rgb(255, 250, 230));
      g.drawLine((int)(sx + reach), (int)sy, (int)(sx + reach - 6), (int)(sy + 4), rgb(255, 250, 230));
      g.setBlend(g2::BlendMode::ALPHA, 255);
    }
  }
}


static void drawMuzzle(g2::Graphics2D &g, float sx, float sy, float k) {
  const int a = (int)(235.0f * (1.0f - k));
  if (a <= 4) return;
  g.setBlend(g2::BlendMode::ADD, a);
  const float r = 6.0f + 8.0f * k;
  g.drawLine((int)(sx - r), (int)sy, (int)(sx + r), (int)sy, rgb(255, 240, 190));
  g.drawLine((int)sx, (int)(sy - r * 0.8f), (int)sx, (int)(sy + r * 0.8f), rgb(255, 240, 190));
  g.drawLine((int)(sx - r * 0.6f), (int)(sy - r * 0.6f), (int)(sx + r * 0.6f), (int)(sy + r * 0.6f), rgb(255, 220, 150));
  g.drawLine((int)(sx - r * 0.6f), (int)(sy + r * 0.6f), (int)(sx + r * 0.6f), (int)(sy - r * 0.6f), rgb(255, 220, 150));
  g.setBlend(g2::BlendMode::ALPHA, 255);
}

// 2D action flourishes tied to the acting figure's pose (projectiles, light, arcs)
static void drawActFx(g2::Graphics2D &g) {
  if (G.phase != PH_ACT) return;
  const int m = G.actActor;
  if (m < 0 || m >= R_COUNT || !G.party[m].joined) return;
  const float k = std::min(1.0f, G.actTime / 0.62f);
  const float ax = partyPX(m), az = partyPZ(m);
  float hx = 0, hy = 0;
  const bool hok = project(ax + 0.34f, 1.52f, az, hx, hy);
  int ti = -1;
  {
    const int g0 = (G.targetGroup >= 0 && G.targetGroup < G.nGroups && G.groups[G.targetGroup].count) ? G.targetGroup : 0;
    for (int i = G.groups[g0].start; i < G.groups[g0].start + G.groups[g0].count && ti < 0; i++)
      if (G.enemies[i].alive) ti = i;
    for (int i = 0; i < G.nEnemies && ti < 0; i++)
      if (G.enemies[i].alive) ti = i;
  }
  const bool gun = (m == R_MABEL || m == R_JOSIAH);
  // --- gun play: muzzle flashes at the beat of each shot
  if (G.actKind == 0 && gun && hok) {
    const int st = G.actStance;
    if (st == S_THRUST) {
      const float t = (k - 0.33f) / 0.12f;
      if (t >= 0.0f && t <= 1.0f) drawMuzzle(g, hx, hy, t);
    } else if (st == S_CLEAVE) {
      const float t = (k - 0.27f) / 0.16f;
      if (t >= 0.0f && t <= 1.0f) drawMuzzle(g, hx, hy, t);
    } else if (st == S_LUNGE) {
      const float t = (k - 0.30f) / 0.18f;
      if (t >= 0.0f && t <= 1.0f) drawMuzzle(g, hx, hy, t);
    } else if (st == S_SPIN) {
      for (int q = 0; q < 2; q++) {
        const float t = (k - 0.22f - 0.16f * (float)q) / 0.14f;
        if (t >= 0.0f && t <= 1.0f) drawMuzzle(g, hx, hy, t);
      }
    }
  }
  if (G.actKind == 1 && G.actSkill == SK_COVER && hok) {
    for (int q = 0; q < 4; q++) {
      const float t = (k - (0.10f + 0.11f * (float)q)) / 0.10f;
      if (t >= 0.0f && t <= 1.0f) drawMuzzle(g, hx, hy, t);
    }
  }
  // --- HURL: the thrown fork on its arc
  if (G.actKind == 1 && G.actSkill == SK_HURL && ti >= 0) {
    const float t = (k - 0.36f) / 0.26f;
    if (t >= 0.0f && t <= 1.0f) {
      const float x = (ax + 0.45f) + (enX(ti) - (ax + 0.45f)) * t;
      const float z = az + (enZ(ti) - az) * t;
      const float y = 1.55f + (1.15f - 1.55f) * t + std::sin(PI * t) * 1.55f;
      float px, py;
      if (project(x, y, z, px, py)) {
        const float ang = t * 15.0f;
        const float cs = std::cos(ang), sn = std::sin(ang);
        g.setBlend(g2::BlendMode::ALPHA, 255);
        auto L = [&](float x0, float y0, float x1, float y1, g2::Color c) {
          g.drawLine((int)(px + x0), (int)(py + y0), (int)(px + x1), (int)(py + y1), c);
          g.drawLine((int)(px + x0) + 1, (int)(py + y0), (int)(px + x1) + 1, (int)(py + y1), c);
        };
        const g2::Color stl = rgb(226, 230, 240), dk = rgb(30, 26, 40);
        L(-13 * cs + 1, -13 * sn + 1, 15 * cs + 1, 15 * sn + 1, dk);
        L(-13 * cs, -13 * sn, 15 * cs, 15 * sn, stl);
        for (int q = -1; q <= 1; q++) {
          const float bx2 = 15 * cs, by2 = 15 * sn;
          const float ox = -sn * 4.0f * (float)q, oy = cs * 4.0f * (float)q;
          L(bx2, by2, bx2 + ox + 6 * cs, by2 + oy + 6 * sn, q == 0 ? stl : rgb(200, 206, 220));
        }
      }
    }
  }
  // --- FLASH: lobbed canister
  if (G.actKind == 1 && G.actSkill == SK_FLASH && ti >= 0) {
    const float t = (k - 0.34f) / 0.18f;
    if (t >= 0.0f && t <= 1.0f) {
      const float x = (ax + 0.3f) + (enX(ti) - (ax + 0.3f)) * t;
      const float z = az + (enZ(ti) - az) * t;
      const float y = 1.45f + (1.2f - 1.45f) * t + std::sin(PI * t) * 1.1f;
      float px, py;
      if (project(x, y, z, px, py)) {
        g.setBlend(g2::BlendMode::ALPHA, 255);
        g.fillCircle((int)px, (int)py, 4, rgb(220, 224, 232));
        g.fillCircle((int)px, (int)py, 2, rgb(255, 230, 130));
        g.drawRect((int)px - 3, (int)py - 3, 7, 7, rgb(36, 30, 48));
      }
    }
  }
  // --- HANDS: a rise of green light on the healed ally
  if (G.actKind == 1 && G.actSkill == SK_HANDS) {
    const int a2 = (G.actAlly >= 0 && G.actAlly < R_COUNT && G.party[G.actAlly].joined) ? G.actAlly : m;
    float gx, gy;
    if (project(partyPX(a2), 0.05f, partyPZ(a2), gx, gy)) {
      const float a = std::max(0.0f, 1.0f - k * 0.7f);
      g.setBlend(g2::BlendMode::ADD, 210);
      for (int q = 0; q < 5; q++) {
        const float ph = (k * 1.6f + 0.2f * (float)q);
        const float hgt = 46.0f + 12.0f * std::sin(ph * 6.0f);
        g.fillRect((int)gx - 12 + q * 6, (int)(gy - hgt), 2, (int)hgt, rgb(120, 220, 150));
      }
      g.fillEllipse((int)gx - 26, (int)gy - 10, 52, 16, rgb(90, 200, 130));
      g.setBlend(g2::BlendMode::ALPHA, 255);
      for (int q = 0; q < 5; q++) {
        const float ph = k * 1.4f + 0.23f * (float)q;
        const int yy = (int)(gy - 18 - 30.0f * ph);
        const int xx = (int)gx + (q - 2) * 9 + (int)(4.0f * std::sin(ph * 8.0f));
        const int al = (int)(235.0f * a);
        g.drawLine(xx - 2, yy, xx + 2, yy, rgb(190, 255, 200, al));
        g.drawLine(xx, yy - 2, xx, yy + 2, rgb(190, 255, 200, al));
      }
    }
  }
  if (G.actKind == 2) {
    const int a2 = (G.actAlly >= 0 && G.actAlly < R_COUNT && G.party[G.actAlly].joined) ? G.actAlly : m;
    float gx, gy;
    if (project(partyPX(a2), 0.9f, partyPZ(a2), gx, gy)) {
      g.setBlend(g2::BlendMode::ALPHA, 255);
      for (int q = 0; q < 4; q++) {
        const float ph = k * 1.3f + 0.25f * (float)q;
        const int yy = (int)(gy - 6 - 26.0f * ph);
        const int xx = (int)gx + (int)((float)(q - 1.5f) * 7.0f) + (int)(3.0f * std::sin(ph * 9.0f));
        const int al = (int)(240.0f * std::max(0.0f, 1.0f - ph * 0.8f));
        g.drawLine(xx - 2, yy, xx + 2, yy, rgb(190, 255, 200, al));
        g.drawLine(xx, yy - 2, xx, yy + 2, rgb(190, 255, 200, al));
      }
    }
  }
  // --- HYMN: light falling on every foe
  if (G.actKind == 1 && G.actSkill == SK_HYMN) {
    const int a = (int)(150.0f * std::max(0.0f, 1.0f - k * 0.7f));
    if (a > 4) {
      g.setBlend(g2::BlendMode::ADD, 230);
      for (int i = 0; i < G.nEnemies; i++) {
        if (!G.enemies[i].alive) continue;
        float ex, ey;
        if (!project(enX(i), 0.05f, enZ(i), ex, ey)) continue;
        g.fillRect((int)ex - 3, 0, 2, (int)ey, rgb(a, a * 7 / 10, a / 2));
        g.fillRect((int)ex + 3, 0, 2, (int)ey, rgb(a, a * 7 / 10, a / 2));
        g.fillEllipse((int)ex - 16, (int)ey - 6, 32, 10, rgb(a, a * 7 / 10, a / 2));
      }
      g.setBlend(g2::BlendMode::ALPHA, 255);
    }
  }
  // --- CUTS: crossing slashes on the target group
  if (G.actKind == 1 && G.actSkill == SK_CUTS && k > 0.08f) {
    const int a = (int)(235.0f * (1.0f - sstepf(0.55f, 1.0f, k)));
    if (a > 4) {
      g.setBlend(g2::BlendMode::ADD, a);
      const int g0 = (G.targetGroup >= 0 && G.targetGroup < G.nGroups) ? G.targetGroup : 0;
      for (int i = G.groups[g0].start; i < G.groups[g0].start + G.groups[g0].count; i++) {
        if (!G.enemies[i].alive) continue;
        float ex, ey;
        if (!project(enX(i), 1.25f, enZ(i), ex, ey)) continue;
        const float r = 14.0f + 12.0f * sstepf(0.08f, 0.4f, k);
        g.drawLine((int)(ex - r), (int)(ey - r * 0.6f), (int)(ex + r), (int)(ey + r * 0.6f), rgb(255, 240, 190));
        g.drawLine((int)(ex - r), (int)(ey + r * 0.6f), (int)(ex + r), (int)(ey - r * 0.6f), rgb(255, 240, 190));
        g.drawLine((int)(ex - r) + 2, (int)(ey - r * 0.6f), (int)(ex + r) + 2, (int)(ey + r * 0.6f), rgb(255, 214, 140));
      }
      g.setBlend(g2::BlendMode::ALPHA, 255);
    }
  }
  // --- GUARD: a pale arc held up in front
  if (G.actKind == 3) {
    const float a = sstepf(0.08f, 0.25f, k) * (1.0f - sstepf(0.75f, 1.0f, k));
    if (a > 0.05f) {
      float gx, gy;
      if (project(ax + 0.25f, 1.15f, az, gx, gy)) {
        g.setBlend(g2::BlendMode::ADD, (int)(150.0f * a));
        const float r = 34.0f;
        for (int pass = 0; pass < 2; pass++) {
          const float rr = r + 4.0f * (float)pass;
          for (int s2 = 0; s2 < 10; s2++) {
            const float a0 = -0.9f + 0.18f * (float)s2, a1 = a0 + 0.18f;
            g.drawLine((int)(gx + std::cos(a0) * rr), (int)(gy + std::sin(a0) * rr * 1.1f), (int)(gx + std::cos(a1) * rr),
                       (int)(gy + std::sin(a1) * rr * 1.1f), rgb(150, 210, 255));
          }
        }
        g.setBlend(g2::BlendMode::ALPHA, 255);
      }
    }
  }
  // --- OVERDRIVE: speed streaks along the dash
  if (G.actKind == 4) {
    const float w = wnd(0.04f, 0.16f, 0.34f, 0.55f, k);
    if (w > 0.02f) {
      g.setBlend(g2::BlendMode::ADD, (int)(200.0f * w));
      for (int q = 0; q < 10; q++) {
        const float yy = 118.0f + 10.0f * (float)q + 6.0f * std::sin(k * 30.0f + (float)q);
        const float ln = 40.0f + 30.0f * hashF(q, 3, 7);
        const float xx = 120.0f + 240.0f * hashF(q, 5, 9) - 60.0f * k;
        g.drawLine((int)xx, (int)yy, (int)(xx + ln), (int)yy, rgb(255, 226, 160));
      }
      g.setBlend(g2::BlendMode::ALPHA, 255);
    }
  }
}

static void drawFloatTexts(g2::Graphics2D &g) {
  for (int i = 0; i < 24; i++) {
    const FloatText &f = G.ftxt[i];
    if (f.t >= 1.0f || f.txt[0] == 0) continue;
    float sx, sy;
    if (!project(f.x, f.y + f.t * 0.7f, f.z, sx, sy)) continue;
    const int a = (int)(255.0f * (1.0f - f.t * f.t));
    g2::Color c = f.col == 1 ? rgb(255, 224, 120, a) : f.col == 2 ? rgb(255, 90, 70, a)
                  : f.col == 3 ? rgb(150, 240, 140, a) : f.col == 4 ? rgb(255, 176, 90, a)
                                                                    : rgb(250, 246, 232, a);
    txt(g, f.big ? F_S12 : F_S08, (int)sx, (int)sy, f.txt, c, rgb(24, 14, 26, a), 1, 1);
  }
}

static void hpBar(g2::Graphics2D &g, int x, int y, int w, int cur, int mx, g2::Color fill) {
  g.setBlend(g2::BlendMode::NONE, 255);
  g.fillRect(x - 1, y - 1, w + 2, 6, rgb(10, 8, 18));
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.fillRect(x, y, w, 4, rgb(58, 52, 74));
  int fw = mx > 0 ? w * cur / mx : 0;
  if (fw < 0) fw = 0;
  if (fw > w) fw = w;
  g.fillRect(x, y, fw, 4, fill);
}

// --- title ---------------------------------------------------------------------

static void drawTitle(g2::Graphics2D &g) {
  dim(g, 48);
  txt(g, F_S27, W / 2, 30, "HOMEFIELD", rgb(255, 228, 160), rgb(60, 22, 18), 3, 1);
  txt(g, F_S12, W / 2, 62, "A  R U R A L  T A L E  O F  T H E  C O L U M N", rgb(255, 168, 110), rgb(36, 14, 20), 1, 1);
  win(g, W / 2 - 170, 108, 340, 74);
  txt(g, F_S08, W / 2, 118, "October, 1997. The Column came up Route 9 at sundown", rgb(236, 228, 208), 0, 0, 1);
  txt(g, F_S08, W / 2, 132, "and called the harvest a police action.", rgb(236, 228, 208), 0, 0, 1);
  txt(g, F_S07, W / 2, 150, "a PS1-era rural role-playing game in three chapters", rgb(170, 182, 216), 0, 0, 1);
  txt(g, F_S07, W / 2, 164, "party battles, generated farm tools, a peddler and a long night", rgb(150, 162, 196), 0, 0, 1);
  const int blink = (int)(120 + 120 * std::abs(std::sin(G.time * 2.2f)));
  txt(g, F_S12, W / 2, 208, "PRESS  SPACE  TO  BEGIN", rgb(255, 226, 140, blink), rgb(46, 18, 14), 1, 1);
  txt(g, F_S07, W / 2, 240, "ARROWS/WASD move the cursor   SPACE confirm   X cancel", rgb(206, 200, 190), rgb(16, 10, 16), 1, 1);
  txt(g, F_S07, W / 2, 254, "in battle: ATTACK / SKILL / ITEM / GUARD / THOUSAND CUTS", rgb(176, 172, 184), rgb(16, 10, 16), 1, 1);
  txt(g, F_S07, W / 2, 286, "seed 20261221  -  your corn, your county, your problem", rgb(140, 132, 160), rgb(16, 10, 16), 1, 1);
}

// --- dialogue ---------------------------------------------------------------------

static void drawText(g2::Graphics2D &g) {
  const StageDef &st = stageDef(G.stage);
  dim(g, 46);
  // chapter card at the start of a chapter
  if (G.textLine == 0 && G.phaseT < 1.5f) {
    const int a = G.phaseT < 0.25f ? (int)(255 * G.phaseT / 0.25f)
                                   : (G.phaseT > 1.1f ? (int)(255 * std::max(0.0f, 1.0f - (G.phaseT - 1.1f) / 0.4f)) : 255);
    g.setBlend(g2::BlendMode::ALPHA, 255);
    g.fillRect(0, 54, W, 40, rgb(10, 8, 18, a * 3 / 4));
    g.fillRect(0, 54, W, 1, rgb(255, 226, 150, a));
    g.fillRect(0, 93, W, 1, rgb(255, 226, 150, a));
    txt(g, F_S12, W / 2, 68, chapterName(st.chapter), rgb(255, 236, 190, a), rgb(40, 18, 16, a), 1, 1);
  }
  int lines = 0;
  for (int i = 0; i < 4; i++)
    if (st.lines[i]) lines++;
  win(g, 14, 204, 452, 106);
  if (st.speaker[0]) {
    const int sw = strw(F_S08, st.speaker) + 20;
    win(g, 24, 184, sw, 22);
    txt(g, F_S08, 34, 190, st.speaker, rgb(255, 226, 150), rgb(24, 16, 30), 1, 0);
  }
  const char *line = G.textLine < lines ? st.lines[G.textLine] : "";
  const int n = (int)std::strlen(line);
  int shown = (int)(G.typeT * 48.0f);
  if (shown > n) shown = n;
  char buf[80];
  const int cut = shown < 79 ? shown : 79;
  std::memcpy(buf, line, (size_t)cut);
  buf[cut] = 0;
  txt(g, F_S08, 30, 224, buf, rgb(240, 234, 220), rgb(16, 10, 22), 1, 0);
  txt(g, F_S07, 30, 242, G.bot ? "" : "SPACE: next", rgb(150, 160, 190), 0, 0, 0);
  if (shown >= n) {
    const int blink = (int)(110 + 110 * std::abs(std::sin(G.time * 4.0f)));
    txt(g, F_S08, W - 26, 290, ">", rgb(255, 226, 140, blink), 0, 0, 2);
  }
  txt(g, F_S07, W - 26, 290, "", rgb(0, 0, 0), 0, 0, 2);
}

// --- battle ---------------------------------------------------------------------

static const char *groupName(int g) {
  for (int i = G.groups[g].start; i < G.groups[g].start + G.groups[g].count; i++)
    if (G.enemies[i].alive) return enemyName(G.enemies[i].kind);
  return "?";
}

// compact battle HUD: slim top chips, one-line party list, 3x2 command grid
static void drawBattleHud(g2::Graphics2D &g) {
  const StageDef &st = stageDef(G.stage);
  const bool choosingGroup = (G.phase == PH_BATTLE && G.bsub == BS_GROUP);
  const bool choosingAlly = (G.phase == PH_BATTLE && G.bsub == BS_ALLY);
  char buf[64];

  // ---- top-left: stage title + round
  {
    const int w = strw(F_S07, st.title) + 40;
    win(g, 4, 3, w, 16);
    txt(g, F_S07, 9, 7, st.title, rgb(255, 226, 150), 0, 0, 0);
    std::snprintf(buf, sizeof(buf), "R%d", G.round);
    txt(g, F_S07, w + 1, 7, buf, rgb(200, 208, 232), 0, 0, 2);
  }
  // ---- top-right: purse + overdrive
  {
    win(g, W - 132, 3, 128, 16);
    std::snprintf(buf, sizeof(buf), "$%d", G.gold);
    txt(g, F_S07, W - 9, 7, buf, rgb(255, 220, 110), 0, 0, 2);
    txt(g, F_S05, W - 127, 8, "CUTS", G.overdrive >= 100 ? rgb(255, 232, 150) : rgb(170, 180, 214), 0, 0, 0);
    g.setBlend(g2::BlendMode::NONE, 255);
    g.fillRect(W - 104, 9, 62, 5, rgb(10, 8, 18));
    g.setBlend(g2::BlendMode::ALPHA, 255);
    g.fillRect(W - 103, 10, 60, 3, rgb(56, 48, 70));
    const int fw = (W - 103) + 60 * G.overdrive / 100;
    g.fillRect(W - 103, 10, 60 * G.overdrive / 100 - 0, 3, G.overdrive >= 100 ? rgb(255, 210, 80) : rgb(226, 120, 60));
    (void)fw;
  }
  // ---- last battle message, centred on the top edge
  if (G.log[0][0] && G.logT[0] < 4.0f) {
    txt(g, F_S07, W / 2, 20, G.log[0], rgb(250, 240, 216), rgb(22, 12, 24), 1, 1);
  }
  // ---- boss bar
  for (int i = 0; i < G.nEnemies; i++) {
    const Enemy &e = G.enemies[i];
    if (!e.alive || !e.boss) continue;
    win(g, W / 2 - 84, 28, 168, 17);
    txt(g, F_S07, W / 2 - 79, 33, enemyName(e.kind), rgb(255, 226, 170), 0, 0, 0);
    std::snprintf(buf, sizeof(buf), "%d/%d", e.hp, e.maxhp);
    txt(g, F_S05, W / 2 + 79, 34, buf, rgb(228, 216, 228), 0, 0, 2);
    g.setBlend(g2::BlendMode::NONE, 255);
    g.fillRect(W / 2 - 40, 37, 82, 4, rgb(10, 8, 18));
    g.setBlend(g2::BlendMode::ALPHA, 255);
    g.fillRect(W / 2 - 39, 38, 80, 2, rgb(70, 30, 30));
    g.fillRect(W / 2 - 39, 38, 80 * e.hp / std::max(1, e.maxhp), 2, rgb(232, 78, 60));
    break;
  }

  // ---- group chips over the Column
  for (int gr = 0; gr < G.nGroups; gr++) {
    int cnt = 0;
    float ax = 0, az = 0;
    for (int i = G.groups[gr].start; i < G.groups[gr].start + G.groups[gr].count; i++) {
      if (!G.enemies[i].alive) continue;
      cnt++;
      ax += enX(i), az += enZ(i);
    }
    if (!cnt) continue;
    ax /= (float)cnt, az /= (float)cnt;
    float sx, sy;
    if (!project(ax, 3.35f + (gr == 1 ? 0.28f : 0.0f), az, sx, sy)) continue;
    std::snprintf(buf, sizeof(buf), "%s x%d", groupName(gr), cnt);
    const int w = strw(F_S05, buf) + 6;
    const bool sel = choosingGroup && G.targetGroup == gr;
    const int x = (int)sx - w / 2, y = (int)sy - 6;
    g.setBlend(g2::BlendMode::ALPHA, 255);
    g.fillRect(x, y, w, 9, sel ? rgb(96, 72, 30, 235) : rgb(14, 12, 26, 200));
    if (sel) g.drawRect(x, y, w, 9, rgb(255, 226, 130));
    txt(g, F_S05, (int)sx, y + 2, buf, sel ? rgb(255, 242, 190) : rgb(226, 226, 236), 0, 0, 1);
    if (sel) {
      const float bob = 2.0f * std::abs(std::sin(G.time * 7.0f));
      g.fillTriangle(x + w / 2 - 4, y + 10, x + w / 2 + 4, y + 10, x + w / 2, (int)(y + 14 + bob), rgb(255, 226, 130));
    }
  }
  // minor enemy hp bars, only when hurt
  for (int i = 0; i < G.nEnemies; i++) {
    const Enemy &e = G.enemies[i];
    if (!e.alive || e.boss || e.hp >= e.maxhp) continue;
    float sx, sy;
    if (!project(enX(i), 2.95f * e.scale, enZ(i), sx, sy)) continue;
    g.setBlend(g2::BlendMode::NONE, 255);
    g.fillRect((int)sx - 7, (int)sy, 14, 4, rgb(10, 8, 18));
    g.setBlend(g2::BlendMode::ALPHA, 255);
    g.fillRect((int)sx - 6, (int)sy + 1, 12 * e.hp / std::max(1, e.maxhp), 2, rgb(232, 96, 70));
  }
  if (choosingAlly) {
    const int m = G.targetAlly;
    float sx, sy;
    if (project(partyPX(m), 3.4f, partyPZ(m), sx, sy)) {
      const float bob = 2.0f * std::abs(std::sin(G.time * 7.0f));
      g.setBlend(g2::BlendMode::ALPHA, 255);
      g.fillTriangle((int)sx - 5, (int)(sy - bob), (int)sx + 5, (int)(sy - bob), (int)sx, (int)(sy + 5 - bob),
                     rgb(150, 240, 150));
    }
  }

  // ---- bottom bar (48 px tall)
  g.setBlend(g2::BlendMode::NONE, 255);
  g.fillRect(0, 270, W, 2, rgb(4, 4, 10));
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.fillRect(0, 272, W, 48, rgb(14, 24, 62, 236));
  g.fillRect(0, 272, W, 1, rgb(120, 140, 205));
  g.fillRect(0, 273, W, 1, rgb(48, 62, 118));
  g.fillRect(0, 274, W, 1, rgb(26, 38, 84));

  // party rows (one line each)
  for (int m = 0; m < R_COUNT; m++) {
    const Member &mb = G.party[m];
    if (!mb.joined) continue;
    const int y = 278 + m * 14;
    const bool active = (G.phase == PH_BATTLE || G.phase == PH_ACT) && G.actor == m && mb.alive;
    if (active) txt(g, F_S07, 4, y, ">", rgb(255, 226, 130), 0, 0, 0);
    txt(g, F_S07, 12, y, roleName(m), mb.alive ? (active ? rgb(255, 238, 186) : rgb(232, 228, 220)) : rgb(130, 124, 140),
        0, 0, 0);
    if (!mb.alive) {
      txt(g, F_S07, 74, y, "DOWN", rgb(236, 92, 74), rgb(20, 10, 20), 1, 0);
      continue;
    }
    hpBar(g, 79, y + 2, 40, mb.hp, maxHpOf(m), mb.hp * 3 < maxHpOf(m) ? rgb(240, 150, 60) : rgb(110, 220, 120));
    std::snprintf(buf, sizeof(buf), "%d/%d", mb.hp, maxHpOf(m));
    txt(g, F_S05, 122, y + 1, buf, rgb(236, 232, 226), 0, 0, 0);
    hpBar(g, 151, y + 2, 22, mb.mp, maxMpOf(m), rgb(110, 160, 250));
    std::snprintf(buf, sizeof(buf), "%d/%d", mb.mp, maxMpOf(m));
    txt(g, F_S05, 176, y + 1, buf, rgb(196, 206, 232), 0, 0, 0);
    if (mb.guard) txt(g, F_S05, 207, y + 1, "GUARD", rgb(150, 210, 250), 0, 0, 0);
  }

  // command grid
  g.fillRect(292, 276, 1, 40, rgb(66, 86, 150));
  {
    static const char *CMDS[5] = {"ATTACK", "SKILL", "ITEM", "GUARD", "CUTS"};
    const int n = 4 + (G.overdrive >= 100 ? 1 : 0);
    int sel = -1;
    if (G.phase == PH_BATTLE) {
      switch (G.bsub) {
        case BS_CMD: sel = G.cursor; break;
        case BS_SKILL: sel = 1; break;
        case BS_ITEM: sel = 2; break;
        case BS_ALLY: sel = G.pendingItem >= 0 ? 2 : 1; break;
        case BS_GROUP: sel = G.pendingSkill != SK_NONE ? 1 : 0; break;
      }
    } else if (G.phase == PH_ENEMY) {
      sel = -1;
    }
    for (int i = 0; i < n && G.phase != PH_ENEMY; i++) {
      const int cx = 300 + (i % 3) * 58, cy = 282 + (i / 3) * 12;
      const bool od = (i == 4);
      if (i == sel) {
        g.fillRect(cx - 2, cy - 2, strw(F_S07, CMDS[i]) + 4, 10, rgb(96, 74, 32, 235));
        g.drawRect(cx - 2, cy - 2, strw(F_S07, CMDS[i]) + 4, 10, rgb(255, 226, 130));
      }
      txt(g, F_S07, cx, cy, CMDS[i], od ? (G.overdrive >= 100 ? rgb(255, 220, 110) : rgb(140, 130, 120))
                                       : (i == sel ? rgb(255, 242, 190) : rgb(236, 230, 216)),
          0, 0, 0);
    }
    if (G.phase == PH_ENEMY) txt(g, F_S07, 300, 286, "THE COLUMN ACTS", rgb(240, 160, 130), 0, 0, 0);
  }

  // ---- submenu hint window floating above the bar, right side
  const int hx = 314, hy = 222, hw = 162, hh = 46;
  if (G.phase == PH_BATTLE && G.bsub == BS_SKILL) {
    win(g, hx, hy, hw, hh);
    for (int i = 0; i < 2; i++) {
      const int sk = skillAt(G.actor, i);
      std::snprintf(buf, sizeof(buf), "%s  %d", skillName(sk), skillSp(sk));
      const bool ok = G.party[G.actor].mp >= skillSp(sk);
      txt(g, F_S07, hx + 14, hy + 5 + i * 10, buf, ok ? (G.cursor == i ? rgb(255, 242, 190) : rgb(236, 230, 216)) : rgb(120, 116, 134),
          ok ? (G.cursor == i ? rgb(108, 82, 34) : 0) : 0, 0, 0);
      if (G.cursor == i) txt(g, F_S07, hx + 5, hy + 5 + i * 10, ">", rgb(255, 226, 130), 0, 0, 0);
    }
    txt(g, F_S05, hx + 5, hy + 27, skillDesc(skillAt(G.actor, G.cursor)), rgb(180, 196, 232), 0, 0, 0);
    txt(g, F_S05, hx + 5, hy + 37, "SPACE use   X back", rgb(150, 156, 186), 0, 0, 0);
  } else if (G.phase == PH_BATTLE && G.bsub == BS_ITEM) {
    win(g, hx, hy, hw, hh);
    std::snprintf(buf, sizeof(buf), "RATIONS  x%d", G.items[0]);
    txt(g, F_S07, hx + 14, hy + 5, buf, G.items[0] > 0 ? rgb(236, 230, 216) : rgb(120, 116, 134), 0, 0, 0);
    std::snprintf(buf, sizeof(buf), "TONICS   x%d", G.items[1]);
    txt(g, F_S07, hx + 14, hy + 15, buf, G.items[1] > 0 ? rgb(236, 230, 216) : rgb(120, 116, 134), 0, 0, 0);
    txt(g, F_S07, hx + 5, hy + 5 + G.cursor * 10, ">", rgb(255, 226, 130), 0, 0, 0);
    txt(g, F_S05, hx + 5, hy + 27, "ration +14 HP, tonic +8 SP", rgb(180, 196, 232), 0, 0, 0);
    txt(g, F_S05, hx + 5, hy + 37, "SPACE use   X back", rgb(150, 156, 186), 0, 0, 0);
  } else if (G.phase == PH_BATTLE && G.bsub == BS_GROUP) {
    win(g, hx, 246, hw, 22);
    txt(g, F_S07, hx + 5, 250, "TARGET GROUP  < >", rgb(255, 230, 160), 0, 0, 0);
    txt(g, F_S05, hx + 5, 259, "SPACE strike   X back", rgb(160, 166, 196), 0, 0, 0);
  } else if (G.phase == PH_BATTLE && G.bsub == BS_ALLY) {
    win(g, hx, 246, hw, 22);
    txt(g, F_S07, hx + 5, 250, G.pendingSkill == SK_HANDS ? "HEAL WHOM?  < >" : "USE ON WHOM?  < >", rgb(255, 230, 160), 0, 0, 0);
    txt(g, F_S05, hx + 5, 259, "SPACE use   X back", rgb(160, 166, 196), 0, 0, 0);
  }
}

static void drawOverdriveBars(g2::Graphics2D &g) {
  if (G.overdriveT >= 1.1f) return;
  g.setBlend(g2::BlendMode::NONE, 255);
  g.fillRect(0, 0, W, 20, rgb(8, 5, 12));
  g.fillRect(0, H - 20, W, 20, rgb(8, 5, 12));
  g.setBlend(g2::BlendMode::ALPHA, 255);
  const int a = G.overdriveT < 0.7f ? 255 : (int)(255 * std::max(0.0f, 1.0f - (G.overdriveT - 0.7f) / 0.4f));
  txt(g, F_S12, W / 2, H - 17, "THE  THOUSAND  CUTS", rgb(255, 220, 130, a), rgb(60, 20, 10, a), 1, 1);
}

// --- victory --------------------------------------------------------------------

static void drawVictory(g2::Graphics2D &g) {
  dim(g, 90);
  win(g, 70, 54, 340, 212);
  txt(g, F_S21, W / 2, 62, "VICTORY", rgb(255, 224, 130), rgb(60, 26, 16), 2, 1);
  char buf[80];
  int y = 92;
  std::snprintf(buf, sizeof(buf), "EXPERIENCE  +%d", G.vExp);
  txt(g, F_S08, 92, y, buf, rgb(236, 232, 220), 0, 0, 0);
  std::snprintf(buf, sizeof(buf), "GOLD  +%d", G.vGold);
  txt(g, F_S08, 300, y, buf, rgb(255, 220, 110), 0, 0, 0);
  y += 16;
  std::snprintf(buf, sizeof(buf), "PURSE  $%d", G.gold);
  txt(g, F_S07, 92, y, buf, rgb(190, 200, 226), 0, 0, 0);
  y += 18;
  if (G.vDropWeapon >= 0) {
    const Weapon &w = G.weapons[G.vDropWeapon];
    txt(g, F_S07, 92, y, "FOUND A WEAPON", rgb(255, 196, 110), 0, 0, 0);
    y += 13;
    txt(g, F_S08, 92, y, w.name, rgb(255, 240, 200), rgb(28, 16, 22), 1, 0);
    y += 13;
    std::snprintf(buf, sizeof(buf), "%s  %s  %s  ATK+%d", rarityName(w.rarity), stanceName(w.stance), attachName(w.attach),
                  w.atk);
    txt(g, F_S07, 92, y, buf, rgb(180, 196, 232), 0, 0, 0);
    y += 16;
  }
  if (G.vDropRelic >= 0) {
    txt(g, F_S07, 92, y, "FOUND A KEEPSAKE", rgb(255, 196, 110), 0, 0, 0);
    y += 13;
    txt(g, F_S08, 92, y, relicName(G.vDropRelic), rgb(170, 240, 220), rgb(20, 16, 24), 1, 0);
    y += 13;
    txt(g, F_S07, 92, y, relicDesc(G.vDropRelic), rgb(180, 196, 232), 0, 0, 0);
    y += 16;
  }
  if (G.vLevelUps > 0) {
    const int blink = (int)(140 + 110 * std::abs(std::sin(G.time * 5.0f)));
    txt(g, F_S12, 92, y, "LEVEL UP!", rgb(255, 232, 140, blink), rgb(50, 24, 16), 1, 0);
    y += 18;
  }
  const int blink = (int)(140 + 110 * std::abs(std::sin(G.time * 4.0f)));
  txt(g, F_S08, W / 2, 248, "SPACE >", rgb(255, 226, 140, blink), 0, 0, 1);
}

// --- camp, shop, equip --------------------------------------------------------------

static void drawCamp(g2::Graphics2D &g) {
  dim(g, 70);
  win(g, 22, 16, 436, 76);
  txt(g, F_S12, W / 2, 24, "THE PEDDLER'S WAGON", rgb(255, 226, 150), rgb(30, 16, 24), 1, 1);
  txt(g, F_S08, W / 2, 44, "A fire, a kettle, and a cart that sells things it should not have.", rgb(230, 226, 212), 0, 0, 1);
  txt(g, F_S07, W / 2, 60, "the Column is camped across the county. rest while the kettle is hot.", rgb(170, 178, 212), 0, 0, 1);
  txt(g, F_S07, W / 2, 74, "checkpoint reached", rgb(150, 210, 160), 0, 0, 1);
  win(g, 118, 106, 180, 100);
  static const char *OPTS[4] = {"REST", "SHOP", "EQUIP", "TRAVEL"};
  for (int i = 0; i < 4; i++) {
    txt(g, F_S12, 164, 116 + i * 21, OPTS[i], i == G.campSel ? rgb(255, 240, 180) : rgb(224, 222, 228), 0, 0, 0);
    if (i == G.campSel) txt(g, F_S12, 144, 116 + i * 21, ">", rgb(255, 226, 130), 0, 0, 0);
  }
  win(g, 310, 106, 148, 100);
  char buf[64];
  std::snprintf(buf, sizeof(buf), "$%d", G.gold);
  txt(g, F_S08, 322, 112, "PURSE", rgb(170, 180, 210), 0, 0, 0);
  txt(g, F_S08, 446, 112, buf, rgb(255, 220, 110), 0, 0, 2);
  std::snprintf(buf, sizeof(buf), "RATIONS  x%d", G.items[0]);
  txt(g, F_S07, 322, 128, buf, rgb(220, 216, 210), 0, 0, 0);
  std::snprintf(buf, sizeof(buf), "TONICS   x%d", G.items[1]);
  txt(g, F_S07, 322, 140, buf, rgb(220, 216, 210), 0, 0, 0);
  int ry = 156;
  for (int r = 0; r < RL_COUNT; r++) {
    if (G.relics[r] <= 0) continue;
    std::snprintf(buf, sizeof(buf), "%s%s x%d", relicName(r), "", G.relics[r]);
    txt(g, F_S05, 322, ry, buf, rgb(160, 220, 206), 0, 0, 0);
    ry += 10;
    if (ry > 200) break;
  }
  win(g, 22, 216, 436, 82);
  for (int m = 0; m < R_COUNT; m++) {
    const Member &mb = G.party[m];
    if (!mb.joined) continue;
    const int y = 224 + m * 22;
    txt(g, F_S08, 32, y, roleName(m), rgb(236, 232, 220), 0, 0, 0);
    std::snprintf(buf, sizeof(buf), "LV %d   HP %d/%d   SP %d/%d", mb.level, mb.hp, maxHpOf(m), mb.mp, maxMpOf(m));
    txt(g, F_S07, 140, y + 1, buf, rgb(190, 200, 226), 0, 0, 0);
    txt(g, F_S07, 448, y + 1, memberWeapon(m).name, rgb(220, 206, 170), 0, 0, 2);
  }
}

static void drawShop(g2::Graphics2D &g) {
  dim(g, 90);
  win(g, 60, 40, 360, 230);
  txt(g, F_S12, W / 2, 48, "THE PEDDLER'S CART", rgb(255, 226, 150), rgb(30, 16, 24), 1, 1);
  char buf[80];
  std::snprintf(buf, sizeof(buf), "\"cash or trade\"   -   you have $%d", G.gold);
  txt(g, F_S07, W / 2, 66, buf, rgb(190, 200, 226), 0, 0, 1);
  for (int i = 0; i < G.shopCount; i++) {
    const ShopItem &it = G.shop[i];
    const int y = 84 + i * 40;
    const bool sel = i == G.shopSel;
    g.setBlend(g2::BlendMode::ALPHA, 255);
    g.fillRect(74, y, 332, 34, sel ? rgb(60, 74, 140, 230) : rgb(26, 36, 84, 210));
    g.drawRect(74, y, 332, 34, sel ? rgb(255, 226, 130) : rgb(84, 100, 160), 1);
    const g2::Color tc = it.sold ? rgb(120, 118, 136) : rgb(244, 238, 222);
    if (it.kind == SHOP_WEAPON) {
      txt(g, F_S08, 84, y + 4, it.wpn.name, tc, 0, 0, 0);
      std::snprintf(buf, sizeof(buf), "%s %s %s  ATK+%d", rarityName(it.wpn.rarity), stanceName(it.wpn.stance),
                    attachName(it.wpn.attach), it.wpn.atk);
      txt(g, F_S07, 84, y + 17, buf, it.sold ? tc : rgb(206, 200, 176), 0, 0, 0);
    } else if (it.kind == SHOP_RELIC) {
      txt(g, F_S08, 84, y + 4, relicName(it.relic), tc, 0, 0, 0);
      txt(g, F_S07, 84, y + 17, relicDesc(it.relic), it.sold ? tc : rgb(170, 216, 208), 0, 0, 0);
    } else if (it.kind == SHOP_RATION) {
      txt(g, F_S08, 84, y + 4, "RATION", tc, 0, 0, 0);
      txt(g, F_S07, 84, y + 17, "heals 16 HP to one hand", it.sold ? tc : rgb(170, 216, 208), 0, 0, 0);
    } else {
      txt(g, F_S08, 84, y + 4, "TONIC", tc, 0, 0, 0);
      txt(g, F_S07, 84, y + 17, "restores 8 SP to one hand", it.sold ? tc : rgb(170, 216, 208), 0, 0, 0);
    }
    std::snprintf(buf, sizeof(buf), it.sold ? "SOLD" : "$%d", it.price);
    txt(g, F_S12, 396, y + 8, buf, it.sold ? rgb(120, 118, 136) : (G.gold >= it.price ? rgb(255, 220, 110) : rgb(228, 110, 100)),
        0, 0, 2);
  }
  txt(g, F_S08, W / 2, 252, "UP/DOWN choose   SPACE buy   X leave", rgb(255, 226, 140), 0, 0, 1);
}

static void drawEquip(g2::Graphics2D &g) {
  dim(g, 90);
  win(g, 10, 12, 230, 268);
  win(g, 244, 12, 226, 268);
  txt(g, F_S08, 20, 18, "THE HANDS", rgb(255, 226, 150), 0, 0, 0);
  for (int m = 0; m < R_COUNT; m++) {
    const Member &mb = G.party[m];
    if (!mb.joined) continue;
    const int y = 36 + m * 52;
    const bool foc = G.equipSide == 0 && G.equipMember == m;
    if (foc) g.drawRect(14, y - 4, 222, 46, rgb(255, 226, 130));
    txt(g, F_S08, 22, y, roleName(m), rgb(240, 236, 224), 0, 0, 0);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "LV %d  HP %d/%d  SP %d/%d", mb.level, mb.hp, maxHpOf(m), mb.mp, maxMpOf(m));
    txt(g, F_S07, 22, y + 12, buf, rgb(190, 200, 226), 0, 0, 0);
    std::snprintf(buf, sizeof(buf), "ATK %d  DEF %d", memberAtk(m), mb.def);
    txt(g, F_S07, 22, y + 23, buf, rgb(190, 200, 226), 0, 0, 0);
    txt(g, F_S07, 22, y + 34, memberWeapon(m).name, rgb(230, 214, 170), 0, 0, 0);
  }
  txt(g, F_S08, 254, 18, "THE ARMS", rgb(255, 226, 150), 0, 0, 0);
  if (G.nWeapons == 0) txt(g, F_S07, 254, 36, "(nothing owned yet)", rgb(150, 154, 180), 0, 0, 0);
  for (int i = 0; i < G.nWeapons; i++) {
    const Weapon &w = G.weapons[i];
    const int y = 36 + i * 26;
    const bool foc = G.equipSide == 1 && G.equipSel == i;
    if (foc) g.drawRect(248, y - 3, 218, 24, rgb(255, 226, 130));
    txt(g, F_S07, 254, y, w.name, rgb(240, 234, 220), 0, 0, 0);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s %s %s +%d", rarityName(w.rarity), stanceName(w.stance), attachName(w.attach), w.atk);
    txt(g, F_S07, 254, y + 10, buf, rgb(170, 184, 220), 0, 0, 0);
    for (int m = 0; m < R_COUNT; m++)
      if (G.party[m].joined && G.party[m].weapon == i)
        txt(g, F_S05, 460, y, roleName(m), rgb(150, 220, 170), 0, 0, 2);
  }
  txt(g, F_S07, W / 2, 288, "UP/DOWN choose   LEFT/RIGHT column   SPACE equip   X back", rgb(226, 220, 190), rgb(16, 10, 20), 1, 1);
}

static void drawGameOver(g2::Graphics2D &g) {
  dim(g, 150);
  txt(g, F_S27, W / 2, 78, "THE FIELD IS LOST", rgb(255, 88, 70), rgb(36, 10, 14), 3, 1);
  win(g, 90, 140, 300, 84);
  txt(g, F_S12, W / 2, 150, "GAME OVER", rgb(240, 230, 214), rgb(20, 12, 24), 1, 1);
  txt(g, F_S07, W / 2, 170, "the Column's records show you were never here.", rgb(190, 190, 210), 0, 0, 1);
  const int blink = (int)(130 + 110 * std::abs(std::sin(G.time * 3.0f)));
  txt(g, F_S08, W / 2, 196, "SPACE: RETURN TO THE LAST SAVE", rgb(255, 226, 140, blink), 0, 0, 1);
}

static void drawEnding(g2::Graphics2D &g) {
  dim(g, 110);
  win(g, 50, 40, 380, 232);
  txt(g, F_S21, W / 2, 52, "THE HOME PLACE ENDURES", rgb(255, 224, 130), rgb(60, 26, 16), 2, 1);
  txt(g, F_S08, W / 2, 86, "The mast comes down. The ferris wheel stops turning backwards.", rgb(236, 228, 208), 0, 0, 1);
  txt(g, F_S08, W / 2, 102, "At dawn the county is only a county again.", rgb(236, 228, 208), 0, 0, 1);
  char buf[64];
  int y = 128;
  for (int m = 0; m < R_COUNT; m++) {
    if (!G.party[m].joined) continue;
    std::snprintf(buf, sizeof(buf), "%s  -  level %d", roleName(m), G.party[m].level);
    txt(g, F_S07, 78, y, buf, rgb(190, 200, 226), 0, 0, 0);
    y += 12;
  }
  std::snprintf(buf, sizeof(buf), "purse  $%d", G.gold);
  txt(g, F_S07, 78, y + 6, buf, rgb(190, 200, 226), 0, 0, 0);
  txt(g, F_S07, W / 2, 218, "HOMEFIELD  -  a thousand cuts", rgb(255, 196, 110), 0, 0, 1);
  const int blink = (int)(130 + 110 * std::abs(std::sin(G.time * 3.0f)));
  txt(g, F_S12, W / 2, 242, "SPACE: A NEW TALE", rgb(255, 226, 140, blink), rgb(40, 20, 20), 1, 1);
}

// --- frame ------------------------------------------------------------------------

void renderFrame(g2::Graphics2D &g, int bandY) {
  (void)bandY;
  const g2::Surface &target = g.target();
  if (rendering_ && g3d.isInitialized()) {
    g3d.render(0, 0, 0, (int16_t)W, (int16_t)target.height, target, 0, 0);
  }
  g.resetTransform();
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.setAntialias(false);

  drawShadows(g);
  if (G.phase != PH_TITLE && G.phase != PH_CAMP && G.phase != PH_SHOP && G.phase != PH_EQUIP && G.phase != PH_TEXT) {
    drawSlashFx(g);
    drawActFx(g);
    drawFloatTexts(g);
  }

  switch (G.phase) {
    case PH_TITLE: drawTitle(g); break;
    case PH_TEXT: drawText(g); break;
    case PH_BATTLE:
    case PH_ACT:
    case PH_ENEMY:
      drawBattleHud(g);
      drawOverdriveBars(g);
      break;
    case PH_VICTORY:
      drawVictory(g);
      break;
    case PH_GAMEOVER: drawGameOver(g); break;
    case PH_CAMP: drawCamp(g); break;
    case PH_SHOP: drawShop(g); break;
    case PH_EQUIP: drawEquip(g); break;
    case PH_ENDING: drawEnding(g); break;
  }
  // white flash and edge vignette
  if (G.flash > 0.02f) {
    const int a = (int)(std::min(1.0f, G.flash) * 150.0f);
    g.setBlend(g2::BlendMode::ADD, 255);
    g.fillRect(0, 0, W, H, rgb(a, a, a * 9 / 10, 255));
  }
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.fillRect(0, 0, W, 1, rgb(0, 0, 0, 90));
  g.fillRect(0, H - 1, W, 1, rgb(0, 0, 0, 90));
  g.fillRect(0, 0, 1, H, rgb(0, 0, 0, 90));
  g.fillRect(W - 1, 0, 1, H, rgb(0, 0, 0, 90));
}

void renderShutdown() {}

}  // namespace hf
