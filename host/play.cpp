// HOMEFIELD — the playable build on X11: a 2x window, the keyboard, and the
// same app/ code as the preview and the web page.
//
//   ./homefield-play                 # play (needs a display: X11 or Xvfb)
//   ./homefield-play --shot out.ppm  # run 90 frames headless and write a PPM
//   ./homefield-play --auto          # let the bot play (attract mode)
//
// Keys: arrows/WASD move & bump-strike, Space strike, Q musou, E ration,
// R swap weapon, Tab end turn, H help, Esc quit.

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "app.hpp"
#include "game.hpp"

namespace g2 = shapoco::gfx2d;

// the platform the application expects (see app.hpp)
void *platform::alloc(size_t bytes, Memory) { return std::aligned_alloc(16, (bytes + 15) & ~(size_t)15); }
bool platform::localTime(std::tm &out) {
  const std::time_t now = std::time(nullptr);
  localtime_r(&now, &out);
  return true;
}
void platform::drawFrame() {}

static constexpr int W = SCREEN_W, H = SCREEN_H;

static uint16_t fb[W * H];
static g2::Graphics2D gfx;
static uint16_t buttons = 0;
static float appTime = 0.0f, prevTime = 0.0f;
static bool first = true;

static void drawFrame() {
  g2::Surface target = {};
  target.format = g2::PixelFormat::RGB565_SWAPPED;
  target.width = (int16_t)W;
  target.height = (int16_t)H;
  target.stride = (uint32_t)(W * 2);
  target.pixels = fb;
  gfx.setTarget(target);
  gfx.resetTransform();
  gfx.translate(0, 0);
  app::draw(gfx, 0, H, 0);
}

static void stepFrame(float dt) {
  appTime += dt;
  app::Frame frame = {appTime, first ? 0.0f : dt, {false, 0, 0, false}, buttons};
  app::update(frame);
  first = false;
  drawFrame();
}

static uint16_t keyToButton(KeySym k) {
  switch (k) {
    case XK_Up: case XK_w: case XK_W: return 1u << 0;
    case XK_Down: case XK_s: case XK_S: return 1u << 1;
    case XK_Left: case XK_a: case XK_A: return 1u << 2;
    case XK_Right: case XK_d: case XK_D: return 1u << 3;
    case XK_space: case XK_Return: case XK_j: case XK_J: case XK_z: case XK_Z: return 1u << 4;
    case XK_q: case XK_Q: case XK_b: case XK_B: return 1u << 5;
    case XK_x: case XK_X: return 1u << 6;
    case XK_Tab: return 1u << 8;
    case XK_e: case XK_E: return 1u << 9;
    case XK_r: case XK_R: return 1u << 10;
    case XK_h: case XK_H: case XK_slash: case XK_question: return 1u << 11;
    default: return 0;
  }
}

static void writePPM(const char *path) {
  FILE *f = std::fopen(path, "wb");
  if (!f) return;
  std::fprintf(f, "P6\n%d %d\n255\n", W, H);
  static uint8_t row[W * 3];
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const uint16_t v = g2::bswap16(fb[y * W + x]);
      const int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
      row[x * 3 + 0] = (uint8_t)(r << 3 | r >> 2);
      row[x * 3 + 1] = (uint8_t)(g << 2 | g >> 4);
      row[x * 3 + 2] = (uint8_t)(b << 3 | b >> 2);
    }
    std::fwrite(row, 1, W * 3, f);
  }
  std::fclose(f);
  std::printf("wrote %s\n", path);
}

int main(int argc, char **argv) {
  const char *shotPath = nullptr;
  bool autoPlay = false;
  float autoSeconds = 6.0f;
  int scale = 2;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) shotPath = argv[++i];
    else if (!std::strcmp(argv[i], "--auto")) autoPlay = true;
    else if (!std::strcmp(argv[i], "--at") && i + 1 < argc) autoSeconds = (float)std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) scale = std::atoi(argv[++i]);
  }

  const size_t gbytes = g2::Graphics2D::arenaBytes(65536);
  gfx.init(platform::alloc(gbytes, platform::Memory::FAST), gbytes);
  app::setup(W, H);
  if (autoPlay && app::hooks.command) app::hooks.command("auto");

  if (shotPath) {
    // headless: run to the requested time, then dump the frame
    while (appTime < autoSeconds) stepFrame(1.0f / 30.0f);
    drawFrame();
    writePPM(shotPath);
    return 0;
  }

  Display *dpy = XOpenDisplay(nullptr);
  if (!dpy) {
    std::fprintf(stderr, "cannot open display (set DISPLAY, or use --shot)\n");
    return 1;
  }
  const int SW = W * scale, SH = H * scale;
  Window win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), 0, 0, (unsigned)SW, (unsigned)SH, 0, 0, 0);
  XSelectInput(dpy, win, KeyPressMask | KeyReleaseMask | ExposureMask | StructureNotifyMask);
  XStoreName(dpy, win, "HOMEFIELD - a thousand cuts");
  // simple WM_DELETE protocol
  Atom wmDelete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(dpy, win, &wmDelete, 1);
  XMapWindow(dpy, win);

  Visual *visual = DefaultVisual(dpy, 0);
  const int depth = DefaultDepth(dpy, 0);
  const int bpp = 32;
  std::vector<uint32_t> out((size_t)SW * SH, 0);
  XImage *img = XCreateImage(dpy, visual, (unsigned)depth, ZPixmap, 0, (char *)out.data(), (unsigned)SW, (unsigned)SH,
                             bpp, SW * 4);
  GC gc = XCreateGC(dpy, win, 0, nullptr);

  bool running = true;
  auto last = std::chrono::steady_clock::now();
  float acc = 0;
  while (running) {
    while (XPending(dpy)) {
      XEvent ev;
      XNextEvent(dpy, &ev);
      if (ev.type == KeyPress) {
        const KeySym k = XLookupKeysym(&ev.xkey, 0);
        if (k == XK_Escape) running = false;
        buttons |= keyToButton(k);
      } else if (ev.type == KeyRelease) {
        // ignore auto-repeat releases
        if (XEventsQueued(dpy, QueuedAfterReading) && XPending(dpy) &&
            XPeekEvent(dpy, &ev) && ev.type == KeyPress && ev.xkey.keycode == ev.xkey.keycode) {
          // next event is a repeat of this key: keep it held
        } else {
          const KeySym k = XLookupKeysym(&ev.xkey, 0);
          buttons &= (uint16_t)~keyToButton(k);
        }
      } else if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == wmDelete) {
        running = false;
      }
    }
    const auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - last).count();
    last = now;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 1.0f / 60.0f) {
      std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    acc += dt;
    if (acc >= 1.0f / 30.0f) {
      stepFrame(1.0f / 30.0f);
      acc = 0;
      // blit scaled
      for (int y = 0; y < H; y++) {
        const uint32_t *srcRow = out.data() + (size_t)(y * scale) * SW;
        (void)srcRow;
        for (int x = 0; x < W; x++) {
          const uint16_t v = g2::bswap16(fb[y * W + x]);
          const int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
          const uint32_t px = (uint32_t)((r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2));
          for (int sy = 0; sy < scale; sy++) {
            uint32_t *dst = out.data() + (size_t)(y * scale + sy) * SW + x * scale;
            for (int sx = 0; sx < scale; sx++) dst[sx] = px;
          }
        }
      }
      XPutImage(dpy, win, gc, img, 0, 0, 0, 0, (unsigned)SW, (unsigned)SH);
      XFlush(dpy);
    }
  }
  XCloseDisplay(dpy);
  return 0;
}
