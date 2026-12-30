#include <csignal>
#include <unistd.h>
#include <array>
#include <algorithm>
#include <set>
#include <map>
#include <chrono>
#include "../runtime/sound.h"
#ifdef __APPLE__
#include <malloc/malloc.h>
#else
#include <malloc.h>
struct malloc_statistics_t {
  size_t size_in_use;
  unsigned blocks_in_use;
};
static inline void malloc_zone_statistics(void*, malloc_statistics_t* m) {
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
  static_assert(sizeof(struct mallinfo2) >= sizeof(size_t));
  struct mallinfo2 i = mallinfo2();
  m->size_in_use = i.uordblks;
  m->blocks_in_use = 0;
#else
  m->size_in_use = 0;
  m->blocks_in_use = 0;
#endif
}
#endif
// The game on the Mac.  hm <pack> --script file --out dir [--quiet]   (no window)   |   hm <pack> --play  (window, with
// SDL2) Script lines: <step> down KEY | up KEY | tap KEY | mouse X Y | press N | release N | goto ROOM | shot NAME |
// info | end      KEY: letter or code number
#include "../runtime/engine.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#ifdef HM_SDL
#include <SDL2/SDL.h>
#endif
static void shot(const std::string& f) {
  FILE* h = fopen(f.c_str(), "wb");
  if (!h)
    return;
  fprintf(h, "P6 %d %d 255\n", CANVAS_W, CANVAS_H);
  const uint32_t* p = canvas();
  for (int i = 0; i < CANVAS_W * CANVAS_H; i++)
    fwrite(p + i, 1, 3, h);
  fclose(h);
}
extern bool paintScreen;
// ---- a simple player for tests: walks to the nearest enemy, hits, finishes it, restarts on death, then follows the
// exit arrows
static int R_(const char* n) {
  for (int i = 0; i < NOBJECTS; i++)
    if (!strcmp(OBJECTS[i].name, n))
      return i;
  return -1;
}
static std::map<Instance*, int> unreach;
static int botTick; // targets with no route are left alone for a while
static Instance* near(float x, float y, std::initializer_list<const char*> names) {
  Instance* b = nullptr;
  float d = 1e9;
  for (auto* n : names)
    for (auto* i : rt_group((float)R_(n)))
      if (!i->dead && !(unreach.count(i) && unreach[i] > botTick)) {
        float e = point_distance(x, y, i->x, i->y);
        if (e < d)
          d = e, b = i;
      }
  return b;
}
static int act = -1;   // recorded with the step, see replay.h
static int clearAfter; // --clear N: enemies vanish N steps after a room is entered, so a chapter can run its course
struct Bot {
  float enterX = 0, enterY = 0;
  int since = 0, deaths = 0, stuck = 0, tick = 0;
  float lx = 0, ly = 0;
  bool dead = false;
  int rooms = 0, room = -1;
};
static void bot(Bot& b, Input& in) {
  for (auto& k : in.key)
    k = false;
  in.button[1] = in.button[2] = false;
  b.tick++;
  botTick = b.tick;
  if (b.tick % 600 == 0)
    unreach.clear();
  b.since++;
  if ((int)R.room != b.room)
    b.room = (int)R.room, b.rooms++, b.since = 0;
  Instance* me = near(0, 0, {"objPlayer"});
  bool plain = me && (strstr(OBJECTS[(int)me->object_index].name, "Mouse") ||
                      !strcmp(OBJECTS[(int)me->object_index].name, "objPlayerBiker"));
  if (clearAfter && plain && b.since >= clearAfter && b.since % 60 == 0)
    act = -2;
  auto key = [&](int k) {
    in.key[k] = b.tick % 8 < 3;
  };
  Instance* p = near(0, 0, {"objPlayer"});
  if (near(0, 0, {"objPhoneConversation"})) {
    key(32);
    in.button[1] = b.tick % 8 < 3;
    return;
  }
  if (near(0, 0, {"objMaskMenu"})) {
    key(13);
    return;
  }
  if (p && b.since == 1)
    b.enterX = p->x, b.enterY = p->y;
  if (!p && !near(0, 0, {"objPlayerDead"})) {
    b.dead = false;
    if (b.tick / 40 % 2)
      key(13);
    else
      in.button[1] = b.tick % 8 < 3;
    return;
  } // score, unlock and story screens
  if (!p || near(0, 0, {"objPlayerDead"})) {
    if (!b.dead)
      b.deaths++;
    b.dead = true;
    key('R');
    return;
  }
  b.dead = false;
  Instance* foe =
      near(p->x, p->y, {"objEnemy", "objEnemyIdle", "objBoss", "objEHideM16", "objESubwayStatic", "objHobo"});
  Instance* down = near(p->x, p->y, {"objKnockedOut", "objECrawl", "objHoboKnockedOut"});
  Instance* gun = near(p->x, p->y, {"objWeapon"});
  Instance* go = foe;
  if (down && (!foe || (b.deaths % 2 ? point_distance(p->x, p->y, foe->x, foe->y) > 140
                                     : point_distance(p->x, p->y, down->x, down->y) <
                                           point_distance(p->x, p->y, foe->x, foe->y))))
    go = down;
  bool exit_ = false;
  const char* look = p->sprite_index >= 0 ? NAMES_sprite[(int)p->sprite_index] : "";
  bool bare = strstr(look, "Unarmed");
  bool fetch = false;
  if (foe && go == foe && bare && gun && b.deaths % 4 != 3 &&
      point_distance(p->x, p->y, gun->x, gun->y) < point_distance(p->x, p->y, foe->x, foe->y))
    go = gun, fetch = true;
  if (!go) {
    go = near(p->x, p->y, {"objTransitioner", "objPlayerCarEnter", "objTeleporter"});
    exit_ = true;
    {
      static int came = -1, inRoom = -1;
      static bool fresh;
      if (b.since < 40 || inRoom != (int)R.room) {
        fresh = true;
        inRoom = (int)R.room;
      } // leave by another way than the one we came by
      std::vector<Instance*> ways;
      for (auto* n : {"objTeleporter", "objTransitioner"})
        for (auto* i : rt_group((float)R_(n)))
          if (!i->dead)
            ways.push_back(i);
      if (fresh) {
        fresh = false;
        came = -1;
        float best = 60;
        for (auto* i : ways) {
          float e = point_distance(b.enterX, b.enterY, i->x, i->y);
          if (e < best)
            best = e, came = (int)i->id;
        }
      }
      Instance* back = nullptr;
      go = near(p->x, p->y, {"objPlayerCarEnter"});
      bool found = false;
      for (auto* i : ways)
        if (T(i->visible)) {
          if ((int)i->id == came)
            back = i;
          else if (!found || point_distance(p->x, p->y, i->x, i->y) < point_distance(p->x, p->y, go->x, go->y))
            go = i, found = true;
        }
      if (!found && back)
        go = back;
      if (!go)
        go = near(p->x, p->y, {"objTransitioner", "objTeleporter"});
    }
    if (!T(G.v_done))
      if (Instance* lift = near(p->x, p->y, {"objElevator"}))
        if (!go || !strcmp(OBJECTS[(int)go->object_index].name, "objPlayerCarEnter"))
          go = lift;
    if (T(G.v_done))
      if (Instance* car = near(p->x, p->y, {"objPlayerCarEnter"}))
        go = car;
    if (!T(G.v_done))
      if (Instance* m = near(p->x, p->y, {"objAnsweringMachine", "objPhone"})) {
        go = m;
        if (point_distance(p->x, p->y, m->x, m->y) < 40)
          in.button[1] = in.button[2] = b.tick % 8 < 3;
      } // the car stays locked until the message is heard
    bool bag = p->sprite_index >= 0 && strstr(NAMES_sprite[(int)p->sprite_index], "Bag");
    Instance* dump = near(p->x, p->y, {"objDumpster"});
    if (Instance* c = near(p->x, p->y, {"objBriefcase"})) {
      go = c;
      if (point_distance(p->x, p->y, c->x, c->y) < 14)
        in.button[2] = b.tick % 8 < 3;
    } else if (bag && dump) {
      go = dump;
      if (point_distance(p->x, p->y, dump->x + 32, dump->y + 60) < 14)
        in.button[1] = true;
    }
  }
  if (go && exit_ && clearAfter && b.since > clearAfter + 500 && b.since % 200 == 0) {
    auto& all = rt_all();
    act = -10 - (int)(std::find(all.begin(), all.end(), go) - all.begin());
  } // could not walk there
  if (!go)
    return;
  float gx = exit_ ? (go->bbox_left() + go->bbox_right()) / 2 : go->x,
        gy = exit_ ? (go->bbox_top() + go->bbox_bottom()) / 2 : go->y, d = point_distance(p->x, p->y, gx, gy);
  if (!strcmp(OBJECTS[(int)go->object_index].name, "objDumpster"))
    gx = go->x + 32, gy = go->y + 60, d = point_distance(p->x, p->y, gx, gy);
  if (!strcmp(OBJECTS[(int)go->object_index].name, "objPlayerCarEnter")) {
    static int bump;
    if (b.stuck > 30)
      bump = (bump + 1) % 5;
    float o = 4.f + 5 * bump, r = go->image_angle * 3.14159f / 180;
    gx = go->x + o * std::cos(r);
    gy = go->y - o * std::sin(r);
    d = point_distance(p->x, p->y, gx, gy);
  } // the door, not the middle
  static float grid = -1;
  static int gridRoom = -1, walls = -1, when = 0;
  int w = (int)instance_number((float)R_("objSolid"));
  extern void botGrid(float grid, Instance* p);
  extern bool botStep(float grid, float x, float y, float gx, float gy, float& tx, float& ty);
  if (gridRoom != (int)R.room || w != walls || b.tick - when > 600) {
    gridRoom = (int)R.room;
    walls = w;
    when = b.tick;
    grid = mp_grid_create(0, 0, R.room_width / 8, R.room_height / 8, 8, 8);
    std::vector<Instance*> doors;
    for (auto* i : rt_group((float)R_("objSolid")))
      if (T(i->solid) && (strstr(OBJECTS[(int)i->object_index].name, "Door") || i == go)) {
        i->solid = 0;
        doors.push_back(i);
      }
    float gs = go->solid;
    go->solid = 0;
    botGrid(grid, p);
    go->solid = gs;
    for (auto* i : doors)
      i->solid = 1;
  }
  float tx = gx, ty = gy;
  if (d > 8 && !botStep(grid, p->x, p->y, gx, gy, tx, ty) && !exit_ && d > 40)
    unreach[go] = b.tick + 240;
  if (getenv("BOTDEBUG") && b.tick % 60 == 0)
    printf("bot %d: %s at %.0f %.0f -> %s at %.0f %.0f (d %.0f) next %.0f %.0f stuck %d\n", frameNo,
           OBJECTS[(int)p->object_index].name, p->x, p->y, OBJECTS[(int)go->object_index].name, gx, gy, d, tx, ty,
           b.stuck);
  if (tx > p->x + 1.5f)
    in.key['D'] = true;
  if (tx < p->x - 1.5f)
    in.key['A'] = true;
  if (ty > p->y + 1.5f)
    in.key['S'] = true;
  if (ty < p->y - 1.5f)
    in.key['W'] = true;
  if (point_distance(p->x, p->y, b.lx, b.ly) < .2f)
    b.stuck++;
  else
    b.stuck = 0;
  b.lx = p->x;
  b.ly = p->y;
  if (b.stuck > 40) {
    int k = "WASD"[rt_rand() % 4];
    in.key['W'] = in.key['A'] = in.key['S'] = in.key['D'] = false;
    in.key[k] = true;
    if (b.stuck > 70)
      b.stuck = 0;
  }
  if (go == foe && foe && !bare && b.deaths % 3 != 2 && d < 110 && T(foe->speed > 1.5f) &&
      !T((collision_line(p, p, p->x, p->y, gx, gy, (float)R_("objSolid"), 0, 0) > 0)))
    in.key['W'] = in.key['A'] = in.key['S'] = in.key['D'] = false; // let a charging enemy come
  float a = point_direction(p->x, p->y, gx, gy);
  if (!strcmp(OBJECTS[(int)go->object_index].name, "objDumpster"))
    a = 90;
  in.mx = 720 + 300 * std::cos(a * 3.14159f / 180);
  in.my = 405 - 300 * std::sin(a * 3.14159f / 180);
  if (!strstr(OBJECTS[(int)p->object_index].name, "objPlayerMouse"))
    in.button[1] = b.tick % 6 < 3;
  else if (go == down && d < 24)
    key(32);
  else if (!exit_ && !fetch && d < 30 + b.deaths % 6 * 4)
    in.button[1] = b.tick % 4 < 2;
  if (gun && foe && bare && point_distance(p->x, p->y, gun->x, gun->y) < 20 && b.tick % 10 < 3)
    in.button[2] = true;
}
static void info() {
  std::map<std::string, int> n;
  for (auto* i : rt_all())
    n[OBJECTS[(int)i->object_index].name]++;
  printf("step %d room %s, %zu instances, hash %08x\n", frameNo, NAMES_room[(int)R.room], rt_all().size(), stateHash());
  for (auto* i : rt_all())
    if (strstr(OBJECTS[(int)i->object_index].name, "objPlayer"))
      printf("  player %s at %.2f %.2f sprite %s\n", OBJECTS[(int)i->object_index].name, i->x, i->y,
             i->sprite_index >= 0 ? sprite_get_name(i->sprite_index).c() : "-");
  for (auto* n : {"objTransitioner", "objPlayerCarEnter", "objTrain", "objPlayer", "objEnemy", "objWeapon"})
    for (auto* i : rt_group((float)R_(n)))
      printf("  %s id %.0f box %.0f %.0f %.0f %.0f solid %g visible %g persistent %g speed %g path %g\n", n, i->id,
             i->bbox_left(), i->bbox_top(), i->bbox_right(), i->bbox_bottom(), i->solid, i->visible, i->persistent,
             i->speed, i->path_index);
}
#ifdef HM_SDL
static int code(SDL_Keycode k) {
  if (k >= 'a' && k <= 'z')
    return k - 32;
  if (k >= '0' && k <= '9')
    return k;
  switch (k) {
  case SDLK_LEFT:
    return 37;
  case SDLK_UP:
    return 38;
  case SDLK_RIGHT:
    return 39;
  case SDLK_DOWN:
    return 40;
  case SDLK_RETURN:
    return 13;
  case SDLK_ESCAPE:
    return 27;
  case SDLK_SPACE:
    return 32;
  case SDLK_LSHIFT:
  case SDLK_RSHIFT:
    return 16;
  case SDLK_LCTRL:
  case SDLK_RCTRL:
    return 17;
  }
  return 0;
}
static void play() {
  SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
  SDL_AudioSpec as{};
  as.freq = 44100;
  as.format = AUDIO_S16SYS;
  as.channels = 2;
  as.samples = 512;
  as.callback = [](void*, Uint8* o, int n) {
    sndMix((int16_t*)o, n / 4);
  };
  if (sndOn && !SDL_OpenAudio(&as, nullptr))
    SDL_PauseAudio(0);
  SDL_Window* w = SDL_CreateWindow("Hotline port (Mac test build)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   DISPLAY_W, DISPLAY_H, SDL_WINDOW_RESIZABLE);
  SDL_Renderer* r = SDL_CreateRenderer(w, -1, 0);
  SDL_RenderSetLogicalSize(r, DISPLAY_W, DISPLAY_H);
  SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, CANVAS_W, CANVAS_H);
  SDL_ShowCursor(0);
  Input in;
  double next = SDL_GetTicks();
  for (bool run = true; run;) {
    in.wheel = 0;
    for (SDL_Event e; SDL_PollEvent(&e);) {
      if (e.type == SDL_QUIT)
        run = false;
      if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP)
        if (int k = code(e.key.keysym.sym))
          in.key[k] = e.type == SDL_KEYDOWN;
      if (e.type == SDL_MOUSEMOTION) {
        in.mx = e.motion.x;
        in.my = e.motion.y;
      }
      if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
        int b = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 3;
        in.button[b] = e.type == SDL_MOUSEBUTTONDOWN;
      }
      if (e.type == SDL_MOUSEWHEEL)
        in.wheel = e.wheel.y;
    }
    if (!gameStep(in))
      run = false;
    SDL_UpdateTexture(t, nullptr, canvas(), CANVAS_W * 4);
    SDL_RenderClear(r);
    SDL_RenderCopy(r, t, nullptr, nullptr);
    SDL_RenderPresent(r);
    next += 1000.0 / 60;
    double now = SDL_GetTicks();
    if (next > now)
      SDL_Delay((int)(next - now));
    else if (now - next > 200)
      next = now;
  }
  SDL_Quit();
}
#endif
#include "../runtime/replay.h"
#include "../runtime/controls.h"
// --wav file: what the effects sound like, one step = 735 samples (the Mac does not decode music, it prints the song
// changes)
static FILE* wav;
static void hear() {
  if (!wav)
    return;
  int16_t b[735 * 2];
  sndMix(b, 735);
  fwrite(b, 4, 735, wav);
  static int last = -9, g = -1;
  if (musWant != last) {
    last = musWant;
    printf("song at step %d in %s: %s\n", frameNo, NAMES_room[(int)R.room], musSong < 0 ? "-" : songs[musSong].name);
  }
  if (musGain != g) {
    if (getenv("GAINS"))
      printf("volume at step %d: %d\n", frameNo, musGain);
    g = musGain;
  }
}
static void wavEnd() {
  if (!wav)
    return;
  uint32_t n = ftell(wav) - 44,
           h[11] = {0x46464952, n + 36, 0x45564157, 0x20746d66, 16, 0x20001, 44100, 176400, 0x100004, 0x61746164, n};
  rewind(wav);
  fwrite(h, 4, 11, wav);
  fclose(wav);
  printf("sound: %d started, up to %d at once, %d cut short, %d turned down, %d clipped\n", sndStat.started,
         sndStat.most, sndStat.stolen, sndStat.limited, sndStat.clipped);
}
static std::string saveTo;
static bool journal = getenv("JOURNAL");
static void keep() {
  static int ver = -1;
  if (saveTo.empty() || ver == filesVer)
    return;
  ver = filesVer;
  std::ofstream(saveTo, std::ios::binary) << saveText();
}
static Instance* player();
static std::string progress() {
  std::string s;
  char b[60];
  for (int k = 0; k < 20; k++)
    s += G.v_levels.get(k) ? '1' : '0';
  s += " m";
  for (int k = 0; k < 26; k++)
    s += G.v_masks.get(k) ? '1' : '0';
  s += " g";
  for (int k = 0; k < 16; k++)
    s += G.v_newgun.get(k) ? '1' : '0';
  s += " l";
  for (int k = 0; k < 16; k++)
    s += G.v_letter.get(k) ? '1' : '0';
  s += " high";
  for (int k = 0; k < 20; k++) {
    snprintf(b, 60, " %g/%g", G.v_highscore.get(k), G.v_grade.get(k));
    s += b;
  }
  snprintf(b, 60, " total %g puzzle %g", (float)G.v_totalscore, (float)G.v_puzzledone);
  return s + b;
}
static void journalStep(int& r) {
  static std::string was;
  if (r != (int)R.room) {
    r = (int)R.room;
    std::string l = frameNo > 2 ? std::string(G.v_pretitle.c()) + "|" + G.v_title.c() : "", m = "";
    for (auto& c : l)
      if (c == '\n')
        c = ' ';
    printf("ROOM %d %s | seq %s cur %g [%s] mask %g on %g my %g done %g song %s\n", frameNo, NAMES_room[r],
           (int)G.v_sequence >= 0 && (int)G.v_sequence < N_room ? NAMES_room[(int)G.v_sequence] : "?",
           (float)G.v_currentlevel, l.c_str(), G.v_maskindex.num(), (float)G.v_maskon, (float)G.v_myscore,
           (float)G.v_done, musSong < 0 || !wav ? "-" : songs[musSong].name);
  }
  static float mo = -1, mi = -1, dn = -1;
  static bool dd;
  bool dead = instance_number((float)R_("objPlayerDead")) > 0;
  if (mo != (float)G.v_maskon || mi != G.v_maskindex.num() || dn != (float)G.v_done || dead != dd) {
    mo = G.v_maskon;
    mi = G.v_maskindex.num();
    dn = G.v_done;
    dd = dead;
    Instance* p = player();
    printf("STATE %d %s mask %g on %g done %g %s %s\n", frameNo, NAMES_room[(int)R.room], mi, mo, dn,
           dead ? "DEAD" : "", p ? OBJECTS[(int)p->object_index].name : "nobody");
  }
  if (frameNo > 2) {
    std::string p = progress();
    if (p != was) {
      printf("PROG %d %s\n", frameNo, p.c_str());
      was = p;
    }
  }
}
static Recorder rec;
static std::string recTo;
static int jump = -1;
// is the middle of the player inside a wall or a piece of furniture? A shot fired there never ended (scrHearPlayer)
static Instance* player();
static void inSolid() {
  static int n, last = -9;
  static const bool on = getenv("INSOLID");
  if (!on)
    return;
  static const int MOUSE =
                       [] {
                         for (int i = 0; i < NOBJECTS; i++)
                           if (!strcmp(OBJECTS[i].name, "objPlayer"))
                             return i;
                         return -1;
                       }(),
                   SOLID = [] {
                     for (int i = 0; i < NOBJECTS; i++)
                       if (!strcmp(OBJECTS[i].name, "objSolid"))
                         return i;
                     return -1;
                   }();
  for (auto* p : rt_group((float)MOUSE))
    if (!p->dead && T(collision_line(p, p, p->x, p->y, p->x, p->y, (float)SOLID, 1, 1))) {
      static int kind;
      if (frameNo > last + 1 || kind != (int)p->object_index)
        kind = (int)p->object_index,
        printf("IN SOLID %d: %s step %d in %s at %.1f %.1f %s ammo %g, before %.1f %.1f\n", ++n,
               OBJECTS[(int)p->object_index].name, frameNo, NAMES_room[(int)R.room], p->x, p->y,
               NAMES_sprite[(int)p->sprite_index], (float)p->v_ammo, p->xprevious, p->yprevious),
        [&] {
          for (auto* i : rt_group((float)SOLID))
            if (!i->dead && i->active && i != p && p->x >= i->bbox_left() && p->x <= i->bbox_right() + 1 &&
                p->y >= i->bbox_top() && p->y <= i->bbox_bottom() + 1)
              printf("    in %s %g,%g solid %g\n", OBJECTS[(int)i->object_index].name, i->x, i->y, (float)i->solid);
        }();
      last = frameNo;
    }
}
static bool step(Input& in) {
  in.mx = std::nearbyint(in.mx);
  in.my = std::nearbyint(in.my);
  if (!recTo.empty())
    rec.step(in, jump >= 0 ? jump : act);
  if (jump >= 0)
    gotoRoom(jump), jump = -1;
  else if (act != -1)
    replayAct(act);
  act = -1;
  bool ok = gameStep(in);
  inSolid();
  hear();
  keep();
  if (journal) {
    static int r = -1;
    journalStep(r);
  }
  if (!recTo.empty())
    rec.after();
  return ok;
}
#include "thumbs.h"
// --slow MS: steps whose logic took longer, with the events that cost most in them (Mac times, about a fifth of the
// PSP's)
static double slowMs;
static std::map<std::pair<int, int>, double> evT;
static std::vector<std::pair<int, int>> evS;
static std::vector<double> evAt, evIn;
static double nowUs() {
  return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void evProf(int o, int t, bool enter) {
  double n = nowUs();
  if (enter) {
    evS.push_back({o, t & 15});
    evAt.push_back(n);
    evIn.push_back(0);
    return;
  }
  if (evS.empty())
    return;
  double all = n - evAt.back(), own = all - evIn.back();
  evT[evS.back()] += own;
  evS.pop_back();
  evAt.pop_back();
  evIn.pop_back();
  if (!evIn.empty())
    evIn.back() += all;
}
static std::map<std::pair<int, int>, double> evSum;
static std::vector<double> logicUs;
static void slowSum() {
  if (logicUs.empty())
    return;
  std::sort(logicUs.begin(), logicUs.end());
  double s = 0;
  for (double x : logicUs)
    s += x;
  printf("logic over %zu steps: avg %.3f, 99%% %.3f, worst %.3f ms\n", logicUs.size(), s / logicUs.size() / 1000,
         logicUs[logicUs.size() * 99 / 100] / 1000, logicUs.back() / 1000);
  std::vector<std::pair<double, std::pair<int, int>>> v;
  for (auto& e : evSum)
    if (e.first.second != 8)
      v.push_back({e.second, e.first});
  std::sort(v.rbegin(), v.rend());
  for (size_t i = 0; i < v.size() && i < 12; i++)
    printf("  %7.4f ms per step  %s/%d\n", v[i].first / logicUs.size() / 1000, OBJECTS[v[i].second.first].name,
           v[i].second.second);
}
static void slowReport(double) {
  double us = tLogic;
  if (slowMs && getenv("ROOM") && !strcmp(getenv("ROOM"), NAMES_room[(int)R.room])) {
    logicUs.push_back(us);
    for (auto& e : evT)
      evSum[e.first] += e.second;
  }
  if (!slowMs || us < slowMs * 1000)
    return;
  std::vector<std::pair<double, std::pair<int, int>>> v;
  for (auto& e : evT)
    if (e.first.second != 8)
      v.push_back({e.second, e.first});
  std::sort(v.rbegin(), v.rend());
  extern int touchN, touchLen;
  printf("step %d in %s: %.2f ms (questions %d, on sight lines looked at %d);", frameNo, NAMES_room[(int)R.room],
         us / 1000, touchN, touchLen);
  for (size_t i = 0; i < v.size() && i < 4; i++)
    printf(" %s/%d %.2f", OBJECTS[v[i].second.first].name, v[i].second.second, v[i].first / 1000);
  printf("\n");
}
static bool padOn;
static unsigned padK;
static int padX = 128, padY = 128; // script lines "layout" and "pad"
// patrol N: play N steps with the player out of the game's sight and tell what every enemy did
struct Beat {
  float x0, y0, minx, maxx, miny, maxy, lx, ly, ld, way = 0, turned = 0;
  int alarmed = 0, still = 0, most = 0, inWall = 0, n = 0, spin = 0, mostSpin = 0;
  std::string name;
  std::map<int, int> cells;
};
static void patrol(int n, Input& in, bool leave) {
  std::map<int, Beat> b;
  for (int k = 0; k < n; k++) {
    paintScreen = false;
    if (Instance* p = player(); p && leave)
      p->put(-60, -60);
    if (!step(in))
      return;
    for (auto* i : rt_group((float)R_("objEnemy")))
      if (!i->dead) {
        auto it = b.find((int)i->id);
        if (it == b.end()) {
          Beat q;
          q.x0 = q.minx = q.maxx = q.lx = i->x;
          q.y0 = q.miny = q.maxy = q.ly = i->y;
          q.ld = i->direction;
          q.name = OBJECTS[(int)i->object_index].name;
          it = b.emplace((int)i->id, q).first;
        }
        Beat& q = it->second;
        q.n++;
        q.alarmed += i->v_alert > 0;
        float d = point_distance(q.lx, q.ly, i->x, i->y), t = std::fabs(i->direction - q.ld);
        if (t > 180)
          t = 360 - t;
        q.way += d;
        q.turned += t;
        if (d < .05f)
          q.still++, q.most = std::max(q.most, q.still);
        else
          q.still = 0;
        if (t > 1)
          q.spin++, q.mostSpin = std::max(q.mostSpin, q.spin);
        else
          q.spin = 0;
        if (place_meeting(i, i, i->x, i->y, (float)R_("objWallHeavyH")) ||
            place_meeting(i, i, i->x, i->y, (float)R_("objWallBrickH")) ||
            place_meeting(i, i, i->x, i->y, (float)R_("objWallBrickV")) ||
            place_meeting(i, i, i->x, i->y, (float)R_("objWallHeavyV")))
          q.inWall++;
        q.minx = std::min(q.minx, i->x);
        q.maxx = std::max(q.maxx, i->x);
        q.miny = std::min(q.miny, i->y);
        q.maxy = std::max(q.maxy, i->y);
        q.lx = i->x;
        q.ly = i->y;
        q.ld = i->direction;
      }
  }
  for (auto& e : b) {
    Beat& q = e.second;
    bool out = q.minx < -8 || q.miny < -8 || q.maxx > R.room_width + 8 || q.maxy > R.room_height + 8;
    printf("BEAT %s %d %s from %.0f,%.0f to %.0f,%.0f area %.0f-%.0f x %.0f-%.0f way %.0f turned %.0f longest still %d "
           "longest spin %d in wall %d of %d alarmed %d%s\n",
           NAMES_room[(int)R.room], e.first, q.name.c_str(), q.x0, q.y0, q.lx, q.ly, q.minx, q.maxx, q.miny, q.maxy,
           q.way, q.turned, q.most, q.mostSpin, q.inWall, q.n, q.alarmed, out ? " OUTSIDE" : "");
  }
}
// trace N: play N steps, one line for every step in which the player, the number of a kind of thing (blood and other
// dust apart) or the score changes
static std::string traceP;
static std::map<std::string, int> traceC;
static float traceK = -1, traceS;
static void trace(int n, Input& in) {
  static const std::set<std::string> dust = {"objBloodDrop",   "objBloodSmoke", "objBloodSplat", "objBloodSplatSmall",
                                             "objBloodSquirt", "objBloodHit",   "objBloodSpurt", "objShell",
                                             "objScore",       "objSmoke",      "objSmokeHit",   "objGlassPiece",
                                             "objBloodDrop2",  "objBloodSmoke2"};
  for (int k = 0; k <= n; k++) {
    std::string pl = "nobody";
    char b[200];
    if (Instance* p = player()) {
      snprintf(b, sizeof b, "%s/%s ammo %g", OBJECTS[(int)p->object_index].name,
               p->sprite_index >= 0 ? NAMES_sprite[(int)p->sprite_index] : "-", (float)p->v_ammo);
      pl = b;
    }
    std::map<std::string, int> c;
    for (auto* i : rt_all())
      if (!i->dead) {
        std::string o = OBJECTS[(int)i->object_index].name;
        if (!dust.count(o))
          c[o]++;
      }
    std::string s;
    for (auto& e : c)
      if (traceC[e.first] != e.second)
        s += " " + e.first + ":" + std::to_string(traceC[e.first]) + ">" + std::to_string(e.second);
    for (auto& e : traceC)
      if (e.second && !c.count(e.first))
        s += " " + e.first + ":" + std::to_string(e.second) + ">0";
    if (k && (pl != traceP || s.size() || traceK != (float)G.v_kills || traceS != (float)G.v_myscore))
      printf("%d %s |%s | kills %g score %g\n", frameNo, pl.c_str(), s.c_str(), (float)G.v_kills, (float)G.v_myscore);
    traceP = pl;
    traceC = c;
    traceK = G.v_kills;
    traceS = G.v_myscore;
    if (k < n && !step(in))
      return;
  }
}
static float any_bamount() {
  for (auto* i : rt_group((float)R_("objEffector")))
    if (!i->dead)
      return i->image_index;
  return -1;
}
// throws N SEED: N throws from free places a player's box fits in, as the player throws; tells of every weapon that
// comes to rest where the game's pick-up (a box of the player's within reach) can not get it
static void throws(int n, unsigned seed, Input& in) {
  auto rnd = [&](int m) {
    seed = seed * 1103515245u + 12345u;
    return (int)((seed >> 16) % (unsigned)m);
  };
  Instance* p = player();
  if (!p)
    return;
  int bad = 0, out = 0, wall = 0, done = 0, never = 0;
  paintScreen = false;
  float S = (float)R_("objSolid");
  // where the player can get to: a flood from the starting place in steps of 8, walls only (doors open, glass breaks)
  int W = (int)R.room_width / 8 + 1, H = (int)R.room_height / 8 + 1;
  std::vector<char> can(W * H, 0);
  std::vector<int> q;
  float ox = p->x, oy = p->y;
  int s0 = (int)(oy / 8) * W + (int)(ox / 8);
  can[s0] = 1;
  q.push_back(s0);
  while (!q.empty()) {
    int c = q.back();
    q.pop_back();
    int cx = c % W, cy = c / W;
    for (int k = 0; k < 4; k++) {
      int nx = cx + (k == 0) - (k == 1), ny = cy + (k == 2) - (k == 3);
      if (nx < 0 || ny < 0 || nx >= W || ny >= H || can[ny * W + nx])
        continue;
      if (place_meeting(p, p, nx * 8, ny * 8, S) || !place_free(p, p, nx * 8, ny * 8))
        continue;
      can[ny * W + nx] = 1;
      q.push_back(ny * W + nx);
    }
  }
  std::vector<int> free;
  for (int i = 0; i < W * H; i++)
    if (can[i])
      free.push_back(i);
  std::vector<Instance*> k0;
  for (int t = 0; t < n; t += 20) {
    std::map<int, std::array<float, 3>> from;
    for (int j = 0; j < 20; j++) {
      int c = free[rnd((int)free.size())];
      float x = (c % W) * 8, y = (c / W) * 8, d = rnd(360);
      float id = instance_create(x, y, (float)R_("objWeaponThrow"));
      Instance* i = find_inst(id, nullptr, nullptr);
      move_contact_solid(i, i, d, 12);
      i->set_direction(d);
      i->set_speed(8);
      i->set_image_index((float)rnd(7));
      i->v_ammo = 5;
    }
    std::set<int> old;
    for (auto* i : rt_group((float)R_("objWeapon")))
      old.insert((int)i->id);
    for (int k = 0; k < 160; k++)
      if (!step(in))
        return;
    for (auto* i : rt_group((float)R_("objWeaponThrow")))
      if (!i->dead) {
        never++;
        i->dead = true;
      }
    std::vector<Instance*> land;
    for (auto* i : rt_group((float)R_("objWeapon")))
      if (!i->dead && !old.count((int)i->id))
        land.push_back(i);
    for (auto* i : land) {
      done++;
      bool o = i->x < 0 || i->y < 0 || i->x > R.room_width || i->y > R.room_height, get = false;
      out += o;
      wall += place_meeting(i, i, i->x, i->y, S) != 0;
      for (int c : free) {
        float dx = (c % W) * 8 - i->x, dy = (c / W) * 8 - i->y;
        if (dx * dx + dy * dy < 32 * 32) {
          get = true;
          break;
        }
      }
      if (!get) {
        bad++;
        if (bad <= 6)
          printf("  lost at %.0f %.0f%s\n", i->x, i->y, o ? " OUTSIDE" : "");
      }
      i->dead = true;
    }
    extern void rt_set_live(const std::vector<Instance*>&, int);
    std::vector<Instance*> k;
    for (auto* i : rt_all())
      if (!i->dead)
        k.push_back(i);
    rt_set_live(k, 0);
  }
  printf("THROWS %s: %d landed, %d still flying, %d outside, %d touching a wall, %d out of reach (%d cells)\n",
         NAMES_room[(int)R.room], done, never, out, wall, bad, (int)free.size());
}
static int replay(const char* f, const std::string& out, bool fast, int every) {
  Replay r;
  if (!r.open(f)) {
    fprintf(stderr, "cannot read %s\n", f);
    return 1;
  }
  Input in;
  uint32_t want;
  int bad = 0;
  while (r.next(in)) {
    bool s = every && r.n % every == 0;
    paintScreen = !fast || s;
    evT.clear();
    {
      extern int touchN, touchLen;
      extern bool rt_countTouch;
      touchN = touchLen = 0;
      rt_countTouch = slowMs > 0;
    }
    rt_profile = slowMs ? evProf : nullptr;
    double t0 = nowUs();
    if (!gameStep(in))
      break;
    slowReport(nowUs() - t0);
    hear();
    if (r.check(want) && want != stateHash() && !bad++)
      printf("first difference at step %d\n", r.n);
    if (s) {
      char n[64];
      snprintf(n, 64, "/r%05d.ppm", r.n);
      shot(out + n);
    }
  }
  slowSum();
  printf("replay: %d steps, %d of %d checksums differ\n", r.n, bad, r.n / 60);
  return bad != 0;
}
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>
// as on a real PSP: invalid operations, division by zero and overflow stop the program (PPSSPP and a normal Mac run let
// them pass)
static void trapped(int n) {
  void* b[24];
  int k = backtrace(b, 24);
  fprintf(stderr, "FPU TRAP (signal %d) at step %d\n", n, frameNo);
  backtrace_symbols_fd(b, k, 2);
  _exit(99);
}
static void strictFpu() {
  signal(SIGILL, trapped);
  signal(SIGFPE, trapped);
#if defined(__aarch64__)
  uint64_t r;
  asm volatile("mrs %0, fpcr" : "=r"(r));
  r |= 7 << 8;
  asm volatile("msr fpcr, %0" : : "r"(r));
#endif
}
static float spriteNo(const std::string& w) {
  for (int i = 0; i < N_sprite; i++)
    if (w == NAMES_sprite[i])
      return i;
  return -1;
}
static void setf(Instance* i, const std::string& f, float v) {
  if (f == "x")
    i->set_x(v);
  else if (f == "y")
    i->set_y(v);
  else if (f == "direction")
    i->set_direction(v);
  else if (f == "speed")
    i->set_speed(v);
  else if (f == "sprite")
    i->set_sprite_index(v);
  else if (f == "alert")
    i->v_alert = v;
  else if (f == "ammo")
    i->v_ammo = v;
  else if (f == "image_index")
    i->set_image_index(v);
  else if (f == "energie")
    i->v_energie = v;
  else if (f == "checkreload")
    i->v_checkreload = v;
  else if (f == "alarm0")
    i->alarm[0] = v;
  else if (f == "angle")
    i->set_image_angle(v);
  else if (f == "visible")
    i->set_visible(v);
  else if (f == "throwindex")
    i->v_throwindex = v;
  else if (f == "swingspeed")
    i->v_swingspeed = v;
  else if (f == "alertwait")
    i->v_alertwait = v;
  else if (f == "energie")
    i->v_energie = v;
  else if (f == "type")
    i->v_type.fill(Var(v));
  else if (f == "image_speed")
    i->set_image_speed(v);
  else if (f == "combotime")
    G.v_combotime = Var(v).num();
  else if (f == "combo")
    G.v_combo = Var(v).num();
  else if (f == "reload")
    i->v_reload = v;
  else
    printf("? %s\n", f.c_str());
}
static void watch(const std::string& a) {
  std::istringstream q(a);
  std::string o;
  while (std::getline(q, o, ','))
    for (auto* i : rt_group((float)R_(o.c_str())))
      if (!i->dead)
        printf("%d %s %.0f at %.2f %.2f dir %.1f speed %.2f path %g pos %.3f alert %g spr %s img %.2f ammo %g energie "
               "%g ang %.1f\n",
               frameNo, OBJECTS[(int)i->object_index].name, i->id, i->x, i->y, i->direction, i->speed, i->path_index,
               i->path_position, i->v_alert, i->sprite_index >= 0 ? sprite_get_name(i->sprite_index).c() : "-",
               i->image_index, i->v_ammo, i->v_energie, i->image_angle);
  if (a.find("GLOBALS") != std::string::npos) {
    float n[2] = {instance_number((float)R_("objEnemy")), instance_number((float)R_("objKnockedOut"))};
    printf("%d GLOBALS combotime %.2f combo %g score %g kills %g view %.1f %.1f enemies %g down %g dead %g player %g\n",
           frameNo, (float)G.v_combotime, (float)G.v_combo, (float)G.v_myscore, (float)G.v_kills, R.view_xview[0],
           R.view_yview[0], n[0], n[1], instance_number((float)R_("objDeadBody")),
           instance_number((float)R_("objPlayer")));
  }
}
// tests of fights, with the PSP's buttons only (a layout must be set). talk N: closes talks. hunt OBJECT REACH N HOW:
// goes to the nearest one and, within REACH, does HOW (r: taps attack, h: holds it, l: taps L, d: taps DOWN, u: UP
// once, n: nothing; + also keep away inside REACH). until OBJECT 0|1 N: waits until there is none / one. state OBJECTS:
// what they are doing
static bool hasObj(const char* o) {
  for (auto* i : rt_group((float)R_(o)))
    if (!i->dead)
      return true;
  return false;
}
static void stateOf(const std::string& a) {
  std::istringstream q(a);
  std::string o;
  while (std::getline(q, o, ','))
    for (auto* i : rt_group((float)R_(o.c_str())))
      if (!i->dead)
        printf("  %d %s %.0f at %.1f %.1f state %g wait %g spr %s img %.2f energie %g ammo %g alert %g speed %.2f\n",
               frameNo, OBJECTS[(int)i->object_index].name, i->id, i->x, i->y, (float)i->v_state, (float)i->v_wait,
               i->sprite_index >= 0 ? NAMES_sprite[(int)i->sprite_index] : "-", i->image_index, (float)i->v_energie,
               (float)i->v_ammo, (float)i->v_alert, i->speed);
}
static unsigned faceTo(float a) {
  int o = ((int)std::floor(a / 45 + .5f) + 8) % 8;
  return (o == 0 || o == 1 || o == 7 ? 0x2000 : 0) | (o >= 1 && o <= 3 ? 0x1000 : 0) | (o >= 3 && o <= 5 ? 0x8000 : 0) |
         (o >= 5 && o <= 7 ? 0x4000 : 0);
}
static void stickTo(float gx, float gy, unsigned b, Input& in, int k) {
  extern void botGrid(float grid, Instance* p);
  extern bool botStep(float grid, float x, float y, float gx, float gy, float& tx, float& ty);
  static float grid = -1;
  static int room = -1;
  Instance* p = player();
  int lx = 128, ly = 128;
  if (p) {
    if (grid < 0 || room != (int)R.room || k % 60 == 0) {
      room = (int)R.room;
      grid = mp_grid_create(0, 0, R.room_width / 8, R.room_height / 8, 8, 8);
      std::vector<Instance*> open;
      for (auto* i : rt_group((float)R_("objSolid")))
        if (T(i->solid) && (strstr(OBJECTS[(int)i->object_index].name, "Door") ||
                            strstr(OBJECTS[(int)i->object_index].name, "Elevator"))) {
          i->solid = 0;
          open.push_back(i);
        }
      botGrid(grid, p);
      for (auto* i : open)
        i->solid = 1;
    }
    float tx = gx, ty = gy;
    if (!(b & 0x40000) && point_distance(p->x, p->y, gx, gy) > 10)
      botStep(grid, p->x, p->y, gx, gy, tx, ty);
    b &= ~0x40000;
    float d = std::max(.01f, point_distance(p->x, p->y, tx, ty));
    lx = 128 + (int)(127 * (tx - p->x) / d);
    ly = 128 + (int)(127 * (ty - p->y) / d);
  }
  if (padLayout == DPAD) {
    int o = ((int)std::floor(std::atan2(128.f - ly, lx - 128.f) * 4 / 3.14159265f + .5f) + 8) % 8;
    if (lx != 128 || ly != 128)
      b |= (o == 0 || o == 1 || o == 7 ? 0x20 : 0) | (o >= 1 && o <= 3 ? 0x10 : 0) | (o >= 3 && o <= 5 ? 0x80 : 0) |
           (o >= 5 && o <= 7 ? 0x40 : 0);
    lx = ly = 128;
    if (b & 0x10000)
      b &= ~0x10000, ly = 248;
    if (b & 0x20000)
      b &= ~0x20000, ly = 8;
  } else {
    if (b & 0x10000)
      b |= 0x40;
    if (b & 0x20000)
      b |= 0x10;
    b &= 0xffff;
  }
  padToInput(b, lx, ly, in);
} // 10000: DOWN, 20000: UP of the layout
static int hunt(const std::string& o, float reach, int n, const std::string& how, Input& in) {
  int k = 0, room = (int)R.room, near_ = 0;
  for (; k < n && hasObj(o.c_str()); k++) {
    Instance* p = player();
    if (!p || (int)R.room != room)
      break;
    Instance* t = near(p->x, p->y, {o.c_str()});
    if (!t)
      break;
    float d = point_distance(p->x, p->y, t->x, t->y);
    unsigned b = faceTo(point_direction(p->x, p->y, t->x, t->y));
    float gx = t->x, gy = t->y;
    bool in_ = d < reach;
    if (how.find('b') != std::string::npos && t->v_state == 3) {
      in_ = false;
      float s = d < 60 ? 1 : 0;
      gx = p->x + s * (p->x - t->x);
      gy = p->y + s * (p->y - t->y);
      b |= 0x40000;
    }
    if (in_) {
      near_++;
      bool on = near_ % 8 < 3;
      for (char c : how) {
        if (c == 'r' && on)
          b |= P_R;
        if (c == 'h')
          b |= P_R;
        if (c == 'l' && on)
          b |= P_L;
        if (c == 'd' && on)
          b |= 0x10000;
        if (c == 'u' && (near_ < 3 || padLayout == CLASSIC))
          b |= 0x20000;
        if (c == '+')
          gx = p->x + p->x - t->x, gy = p->y + p->y - t->y;
        if (c == '.')
          gx = p->x, gy = p->y;
      }
    }
    stickTo(gx, gy, b, in, k);
    paintScreen = false;
    if (!step(in))
      break;
    if (how.find('v') != std::string::npos) {
      stateOf(o);
      if (Instance* p = player())
        printf("     me %.1f %.1f %s %.1f\n", p->x, p->y, NAMES_sprite[(int)p->sprite_index], p->image_index);
    }
  }
  padToInput(0, 128, 128, in);
  padK = 0;
  padX = padY = 128;
  Instance* p = player();
  printf("%d hunt %s: %d steps, %s %s at %.0f %.0f, left %.0f, dead %.0f\n", frameNo, o.c_str(), k,
         p ? OBJECTS[(int)p->object_index].name : "nobody",
         p && p->sprite_index >= 0 ? NAMES_sprite[(int)p->sprite_index] : "-", p ? p->x : 0, p ? p->y : 0,
         instance_number((float)R_(o.c_str())), instance_number((float)R_("objPlayerDead")));
  return k;
}
static void hung(int) {
  Instance* p = player();
  printf("HUNG step %d in %s", frameNo, NAMES_room[(int)R.room]);
  if (p) {
    float S = (float)R_("objSolid");
    printf(" player %s %.3f %.3f %s ammo %g; line hits:", OBJECTS[(int)p->object_index].name, p->x, p->y,
           NAMES_sprite[(int)p->sprite_index], (float)p->v_ammo);
    for (int a = 0; a < 16; a++) {
      float x = p->x + 40 * std::cos(a * .3927f), y = p->y - 40 * std::sin(a * .3927f);
      printf(" %d", (int)T(collision_line(p, p, p->x, p->y, x, y, S, 1, 1)));
    }
    printf(" point:");
    for (auto* i : rt_group(S))
      if (!i->dead && i->active && p->x >= i->bbox_left() - 2 && p->x <= i->bbox_right() + 3 &&
          p->y >= i->bbox_top() - 2 && p->y <= i->bbox_bottom() + 3)
        printf(" %s %g,%g box %g-%g x %g-%g", OBJECTS[(int)i->object_index].name, i->x, i->y, (float)i->bbox_left(),
               (float)i->bbox_right(), (float)i->bbox_top(), (float)i->bbox_bottom());
  }
  printf("\n");
  fflush(stdout);
  _exit(3);
}
// pano FILE: the whole room as one picture (the view moved over it), without playing on
extern std::vector<Tile> tiles;
static void pano(const std::string& f, bool gui) {
  float vx = R.view_xview[0], vy = R.view_yview[0], va = R.view_angle[0];
  float w = R.view_wview[0], h = R.view_hview[0];
  bool on = T(R.view_enabled);
  int W = on ? (int)R.room_width : (int)w, H = on ? (int)R.room_height : (int)h;
  float k = CANVAS_W / w;
  int OW = (int)(W * k), OH = (int)(H * k);
  std::vector<uint32_t> o(OW * OH, 0xff00ffu);
  bool ps = paintScreen;
  paintScreen = true;
  R.view_angle[0] = 0;
  float half = h / 2;
  for (float y = 0; y < H; y += half)
    for (float x = 0; x < W; x += w) {
      R.view_xview[0] = x;
      R.view_yview[0] = y - h / 4;
      drawFrame();
      const uint32_t* c = canvas();
      for (int j = 0; j < CANVAS_H / 2; j++)
        for (int i = 0; i < CANVAS_W; i++) {
          int X = (int)(x * k) + i, Y = (int)(y * k) + j;
          if (X < OW && Y < OH)
            o[Y * OW + X] = c[(j + CANVAS_H / 4) * CANVAS_W + i];
        }
    }
  R.view_xview[0] = vx;
  R.view_yview[0] = vy;
  R.view_angle[0] = va;
  paintScreen = ps;
  FILE* q = fopen(f.c_str(), "wb");
  fprintf(q, "P6 %d %d 255\n", OW, OH);
  for (auto p : o)
    fwrite(&p, 1, 3, q);
  fclose(q);
}
// dump: every thing in the room, one line each
static void dumpAll(const std::string& tag) {
  for (auto* i : rt_all())
    if (!i->dead)
      printf("D %s %.0f %s %.1f %.1f spr %s img %.1f ang %.0f vis %d sol %d act %d dep %.0f ammo %g\n", tag.c_str(),
             i->id, OBJECTS[(int)i->object_index].name, i->x, i->y,
             i->sprite_index >= 0 ? NAMES_sprite[(int)i->sprite_index] : "-", i->image_index, i->image_angle,
             T(i->visible), T(i->solid), i->active, i->depth, (float)i->v_ammo);
  printf("D %s tiles %zu\n", tag.c_str(), tiles.size());
}
int main(int c, char** v) {
  setvbuf(stdout, nullptr, _IOLBF, 0);
  if (const char* s = getenv("HUNG"))
    signal(SIGALRM, hung), alarm(atoi(s));
  std::string script, out = ".", rep;
  int every = 0;
  bool window = false, fast = false;
  for (int i = 2; i < c; i++) {
    std::string a = v[i];
    if (a == "--script" && i + 1 < c)
      script = v[++i];
    else if (a == "--out" && i + 1 < c)
      out = v[++i];
    else if (a == "--fast")
      fast = true;
    else if (a == "--strict")
      strictFpu();
    else if (a == "--trace")
      rt_log = [](const char* w) {
        void* b[14];
        int k = backtrace(b, 14);
        fprintf(stderr, "[warn] step %d in %s: %s\n", frameNo, NAMES_room[(int)R.room], w);
        if (!strstr(w, "leaving") && !strstr(w, "now in"))
          backtrace_symbols_fd(b + 2, k - 2, 2);
      };
    else if (a == "--record" && i + 1 < c)
      recTo = v[++i];
    else if (a == "--replay" && i + 1 < c)
      rep = v[++i];
    else if (a == "--every" && i + 1 < c)
      every = atoi(v[++i]);
    else if (a == "--play")
      window = true;
    else if (a == "--clear" && i + 1 < c)
      clearAfter = atoi(v[++i]);
    else if (a == "--slow" && i + 1 < c) {
      slowMs = atof(v[++i]);
      rt_clock = [] {
        return (uint32_t)(uint64_t)nowUs();
      };
    } else if (a == "--save" && i + 1 < c)
      saveTo = v[++i];
    else if (a == "--unlock")
      unlockAll();
    else if (a == "--letters")
      unlockAll(true);
    else if (a == "--wav" && i + 1 < c) {
      wav = fopen(v[++i], "wb");
      if (wav)
        fseek(wav, 44, SEEK_SET);
      atexit(wavEnd);
    }
  }
  if (c < 2 || !loadPack(v[1])) {
    fprintf(stderr, "cannot read the asset pack\n");
    return 1;
  }
  smallMemory = getenv("HM_SMALL") != nullptr;
  if ((wav || window) && !sndLoad(getenv("SOUND") ? getenv("SOUND") : "data/psp"))
    fprintf(stderr, "no sound: data/psp/sound.z is missing (tools/sounds.py)\n");
  if (!saveTo.empty()) {
    std::ifstream f(saveTo, std::ios::binary);
    std::string b((std::istreambuf_iterator<char>(f)), {});
    printf("save file: %s\n", b.empty() ? "none" : saveRestore(b) ? "loaded" : "refused");
  }
  files["steamoff"] = "";
  files["skip"] = "";
  gameStart();
  if (window) {
#ifdef HM_SDL
    play();
    return 0;
#else
    fprintf(stderr, "built without a window\n");
    return 1;
#endif
  }
  if (!rep.empty())
    return replay(rep.c_str(), out, fast, every);
  std::ifstream file(script);
  std::istream& f = script == "-" ? std::cin : file;
  Input in;
  std::string line;
  paintScreen = !fast;
  std::vector<int> taps;
  auto key = [](const std::string& s) {
    return s.size() == 1 && isalpha(s[0]) ? toupper(s[0]) : atoi(s.c_str());
  };
  while (std::getline(f, line)) {
    std::istringstream s(line);
    int at;
    std::string cmd, a;
    if (!(s >> at >> cmd))
      continue;
    if (line[0] == '+')
      at += frameNo; // +N: N steps after the last
    while (frameNo < at) {
      paintScreen = !fast || frameNo >= at - 2;
      if (padOn)
        padToInput(padK, padX, padY, in);
      bool ok = step(in);
      for (int k : taps)
        in.key[k] = false;
      taps.clear();
      in.wheel = 0;
      if (!ok) {
        printf("game ended at %d\n", frameNo);
        return 0;
      }
    }
    if (cmd == "slay") {
      int n = 999;
      s >> n;
      s.clear();
      std::string o = "objEnemy";
      s >> o;
      std::vector<Instance*> v = rt_group((float)R_(o.c_str()));
      v.erase(std::remove_if(v.begin(), v.end(),
                             [](Instance* i) {
                               return i->dead;
                             }),
              v.end());
      if (n < (int)v.size())
        std::rotate(v.begin(), v.begin() + frameNo % v.size(), v.end());
      for (auto* e : v)
        if (!e->dead && n-- > 0) {
          float dd = (float)((int)e->id * 67 % 360 + frameNo % 7 * 50) * 3.14159f / 180;
          if (strstr(o.c_str(), "PanelH"))
            dd = 1.5708f;
          if (strstr(o.c_str(), "PanelV"))
            dd = 0;
          float ex = o == "objEnemy" ? e->x : (e->bbox_left() + e->bbox_right()) / 2,
                ey = o == "objEnemy" ? e->y : (e->bbox_top() + e->bbox_bottom()) / 2;
          float id = instance_create(ex - 15 * std::cos(dd), ey + 15 * std::sin(dd), (float)R_("objBullet"));
          Instance* b = find_inst(id, nullptr, nullptr);
          b->set_direction(dd * 180 / 3.14159f);
          b->set_speed(16);
        }
    } // a player's bullet inside every (or the first N) enemies
    else if (cmd == "die") {
      if (Instance* p = player())
        for (int k = 0; k < 3; k++) {
          float id = instance_create(p->x, p->y, (float)R_("objEBullet"));
          Instance* b = find_inst(id, nullptr, nullptr);
          b->set_direction(270);
          b->set_speed(.1f);
        }
    } else if (cmd == "via") {
      s >> a;
      bool ok = false;
      for (auto* n : {"objTeleporter", "objTransitioner", "objElevator"})
        for (auto* i : rt_group((float)R_(n)))
          if (!i->dead && !ok && i->v_nextroom >= 0 && a == NAMES_room[(int)(float)i->v_nextroom])
            if (Instance* p = player()) {
              p->put(i->x, i->y);
              ok = true;
              printf("%d via %s at %.0f %.0f vis %d\n", frameNo, n, i->x, i->y, T(i->visible));
            }
      if (!ok)
        printf("%d no way to %s\n", frameNo, a.c_str());
    } // stand on the stairs or lift that lead to this room
    else if (cmd == "pano") {
      s >> a;
      pano(out + "/" + a + ".ppm", false);
    } else if (cmd == "dump") {
      s >> a;
      dumpAll(a);
    } else if (cmd == "solids") {
      if (Instance* p = player()) {
        printf("%d   touching:", frameNo);
        for (auto* i : rt_all())
          if (!i->dead && i->active && i->solid && i != p) {
            float s = i->solid;
            if (place_meeting(p, p, p->x, p->y, (float)i->id))
              printf(" %s@%g,%g", OBJECTS[(int)i->object_index].name, i->x, i->y);
            (void)s;
          }
        printf("  free here %d mask %g\n", place_free(p, p, p->x, p->y) != 0, (float)p->mask_index);
      }
    } else if (cmd == "padoff") {
      padOn = false;
    } else if (cmd == "where") {
      if (Instance* p = player()) {
        float S = (float)R_("objSolid"), D = (float)R_("objDoorV");
        printf("%d WHERE %s/%s ammo %g at %.1f %.1f inwall %d door %d free RLUD %d%d%d%d\n", frameNo,
               OBJECTS[(int)p->object_index].name, p->sprite_index >= 0 ? NAMES_sprite[(int)p->sprite_index] : "-",
               (float)p->v_ammo, p->x, p->y, place_meeting(p, p, p->x, p->y, S) != 0,
               place_meeting(p, p, p->x, p->y, D) != 0, place_free(p, p, p->x + 3, p->y),
               place_free(p, p, p->x - 3, p->y), place_free(p, p, p->x, p->y - 3), place_free(p, p, p->x, p->y + 3));
      } else
        printf("%d WHERE nobody\n", frameNo);
    } else if (cmd == "layout") {
      s >> a;
      int as = 0;
      padStick = 0;
      s >> as >> padStick;
      layout_set(a[0] == 'm' ? MODERN : a[0] == 'd' ? DPAD : CLASSIC, as);
      scheme = schemeOf(padLayout, padAssist);
      s.clear();
      for (std::string k, v; s >> k >> v;)
        if (!schemeBind(k.c_str(), v.c_str()))
          printf("? %s %s\n", k.c_str(), v.c_str());
      padOn = true;
    } else if (cmd == "pad") {
      padX = padY = 128;
      s >> std::hex >> padK >> std::dec >> padX >> padY;
    } // "layout modern 1", then "pad BUTTONS(hex) [X Y]": from here on the PSP's buttons play
    else if (cmd == "make") {
      float dx = 0, dy = 0;
      s >> a >> dx >> dy;
      if (Instance* p = player())
        instance_create(p->x + dx, p->y + dy, (float)R_(a.c_str()));
    } else if (cmd == "hold") {
      int n = 0;
      s >> a >> n;
      if (Instance* p = player()) {
        for (int i = 0; i < N_sprite; i++)
          if ("sprPWalk" + a == NAMES_sprite[i])
            p->set_sprite_index((float)i);
        p->v_ammo = n;
        p->v_reload = 0;
      }
    } else if (cmd == "at") {
      float x, y;
      s >> x >> y;
      if (Instance* p = player())
        p->put(x, y);
    } else if (cmd == "say") {
      float m = 0;
      s >> m;
      auto v = rt_group((float)R_("objPhoneConversation"));
      for (auto* i : v)
        if (!i->dead)
          instance_destroy(i, i);
      s_scrGetMessage(player(), player(), m);
    } else if (cmd == "mask") {
      float m = 0;
      s >> m;
      G.v_maskindex = Var(m);
      G.v_maskon = m > 0;
    } else if (cmd == "who") {
      Instance* p = player();
      printf("%d %s: %s %s at %.1f %.1f dir %.0f ammo %.0f reload %.0f view %.0f %.0f | in b%d%d%d sp%d sh%d R%d esc%d "
             "m %.0f %.0f\n",
             frameNo, NAMES_room[(int)R.room], p ? OBJECTS[(int)p->object_index].name : "nobody",
             p && p->sprite_index >= 0 ? NAMES_sprite[(int)p->sprite_index] : "-", p ? p->x : 0, p ? p->y : 0,
             p ? (float)p->v_dir : 0, p ? (float)p->v_ammo : 0, p ? (float)p->v_reload : 0, R.view_xview[0],
             R.view_yview[0], in.button[1], in.button[2], in.button[3], in.key[32], in.key[16], in.key['R'], in.key[27],
             in.mx, in.my);
    } else if (cmd == "down") {
      s >> a;
      in.key[key(a)] = true;
    } else if (cmd == "up") {
      s >> a;
      in.key[key(a)] = false;
    } else if (cmd == "tap") {
      s >> a;
      in.key[key(a)] = true;
      taps.push_back(key(a));
    } else if (cmd == "mouse")
      s >> in.mx >> in.my;
    else if (cmd == "press") {
      int b;
      s >> b;
      in.button[b & 3] = true;
    } else if (cmd == "release") {
      int b;
      s >> b;
      in.button[b & 3] = false;
    } else if (cmd == "bot") { // <step> bot STEPS: let the test player play
      int n, every = 80;
      s >> n;
      if (int q; s >> q)
        every = q;
      static int hold = 0;
      static Bot b;
      static int room = -1;
      uint32_t rand = rs;
      for (int k = 0; k < n; k++) {
        uint32_t keep = rs;
        bot(b, in);
        rs = keep;
        if (hold > 0) {
          hold--;
          for (auto& q : in.key)
            q = false;
          in.button[1] = in.button[2] = false;
        }
        if ((int)R.room != room) {
          room = (int)R.room;
          printf("bot: step %d enters %s, score %.0f, deaths %d\n", frameNo, NAMES_room[room], G.v_myscore, b.deaths);
        }
        paintScreen = !fast || k >= n - 2;
        if (!step(in))
          break;
        {
          extern int stashed();
          static int most;
          if (stashed() > most)
            printf("bot: %d things kept in other rooms\n", most = stashed());
        }
        if (k % 1200 == 0)
          printf("bot: step %d enemies %.0f down %.0f deaths %d\n", frameNo,
                 instance_number((float)R_("objEnemy")) + instance_number((float)R_("objEnemyIdle")),
                 instance_number((float)R_("objKnockedOut")), b.deaths);
      }
      printf("bot: done at step %d, %d deaths\n", frameNo, b.deaths);
      for (auto& k : in.key)
        k = false;
      in.button[1] = in.button[2] = false;
    } else if (cmd == "duel" || cmd == "rooms") {
      std::string r;
      int n;
      uint32_t seed;
      s >> r >> n >> seed;
      paintScreen = false;
      if (cmd == "duel") {
        std::string w, how;
        int foes;
        s >> w >> how >> foes;
        duels(r, n, seed, w, how, foes, in);
      } else
        roomRuns(r, n, seed, in);
    } else if (cmd == "tour") { // <step> tour STEPS [EVERY]: the test player plays, every 80 steps one foe gets a real
                                // bullet, and when nothing is left and it finds no way on it is put on stairs to a room
                                // not seen yet, or at the car
      int n, every = 80;
      s >> n;
      if (int q; s >> q)
        every = q;
      static int hold = 0;
      static Bot b;
      static std::set<int> seen;
      static int room = -1, idle = 0, tries = 0;
      uint32_t sd = 77;
      auto rnd = [&](int m) {
        sd = sd * 1664525u + 1013904223u;
        return (int)((sd >> 12) % m);
      };
      for (int k = 0; k < n; k++) {
        uint32_t keep = rs;
        bot(b, in);
        rs = keep;
        if (hold > 0) {
          hold--;
          for (auto& q : in.key)
            q = false;
          in.button[1] = in.button[2] = false;
        }
        if ((int)R.room != room) {
          room = (int)R.room;
          if (!seen.count(room))
            idle = 0;
          if (strstr(NAMES_room[room], "Chapter"))
            seen.clear(), tries = 0;
          seen.insert(room);
          printf("bot: step %d enters %s, score %.0f, deaths %d\n", frameNo, NAMES_room[room], G.v_myscore, b.deaths);
        }
        std::vector<Instance*> foes;
        for (auto* o : {"objEnemy", "objEHideM16", "objFatmanEating", "objFatmanTelephone", "objFatmanShit", "objBoss",
                        "objEnemyIdle", "objESubwayStatic", "objKnockedOut", "objECrawl", "objMiscEnemy"})
          for (auto* i : rt_group((float)R_(o)))
            if (!i->dead && !(i->sprite_index >= 0 && (strstr(NAMES_sprite[(int)i->sprite_index], "Die") ||
                                                       strstr(NAMES_sprite[(int)i->sprite_index], "Dead"))))
              foes.push_back(i);
        Instance* p = player();
        if (p && every && k % every == 0 && foes.size() && near(0, 0, {"objPlayerMouse", "objPlayerBiker"})) {
          Instance* e = foes[rnd((int)foes.size())];
          float dd = rnd(360) * 3.14159f / 180;
          float id = instance_create(e->x - 15 * std::cos(dd), e->y + 15 * std::sin(dd), (float)R_("objBullet"));
          Instance* q = find_inst(id, nullptr, nullptr);
          q->set_direction(dd * 180 / 3.14159f);
          q->set_speed(16);
        }
        if (p && foes.empty() && !near(0, 0, {"objPhoneConversation"}))
          idle++;
        else
          idle = 0;
        if (idle > 100 && near(0, 0, {"objPlayerShieldMouse"}))
          in.button[2] = k % 20 < 3;
        if (idle > 200 && p)
          if (Instance* f = near(p->x, p->y, {"objFiles"})) {
            if (idle % 40 == 0)
              p->put(f->x + 6, f->y + 6);
            in.button[2] = idle % 40 > 4 && idle % 40 < 8;
          }
        if (idle > 700 && idle % 400 == 0 && p) {
          Instance* go = nullptr;
          for (auto* o : {"objTransitioner", "objTeleporter", "objElevator"})
            for (auto* i : rt_group((float)R_(o)))
              if (!i->dead && !go && i->v_nextroom >= 0 && !seen.count((int)(float)i->v_nextroom))
                go = i;
          if (!go)
            go = near(p->x, p->y, {"objPlayerCarEnter", "objMCBike"});
          if (!go || tries++ % 3 == 2)
            for (auto* o : {"objTransitioner", "objTeleporter", "objElevator"})
              for (auto* i : rt_group((float)R_(o)))
                if (!i->dead && (!go || rnd(2)))
                  go = i;
          if (T(G.v_done))
            if (Instance* c = near(p->x, p->y, {"objMCBike"}))
              go = c;
          if (go) {
            hold = 200;
            p->put(go->x, go->y);
            printf("tour: step %d put on %s\n", frameNo, OBJECTS[(int)go->object_index].name);
          }
        }
        paintScreen = !fast || k >= n - 2;
        if (!step(in))
          break;
      }
      for (auto& q : in.key)
        q = false;
      in.button[1] = in.button[2] = false;
    } else if (cmd == "padbot") {
      int n;
      s >> n;
      padbot(n, in, fast);
    } else if (cmd == "hand")
      handTest(in);
    else if (cmd == "monkey") { // <step> monkey STEPS SEED: random PSP-like input, held for random times
      int n;
      uint32_t seed;
      s >> n >> seed;
      auto rnd = [&](int m) {
        seed = seed * 1664525u + 1013904223u;
        return (int)((seed >> 12) % m);
      };
      static const int KEYS[] = {'W', 'A', 'S', 'D', 'W', 'A', 'S', 'D', 32, 13, 'R', 16, 27};
      int keep[13] = {}, mb[4] = {};
      float a = 0;
      std::map<int, int> seen;
      for (int k = 0; k < n; k++) {
        for (auto& q : in.key)
          q = false;
        for (int q = 0; q < 13; q++) {
          if (keep[q] > 0) {
            keep[q]--;
            in.key[KEYS[q]] = true;
          } else if (!rnd(q == 12 ? 900 : q > 7 ? 120 : 60))
            keep[q] = 2 + rnd(q > 7 ? 6 : 40);
        }
        for (int q = 1; q < 4; q++) {
          in.button[q] = mb[q] > 0;
          if (mb[q] > 0)
            mb[q]--;
          else if (!rnd(40))
            mb[q] = 2 + rnd(q == 2 ? 20 : 12);
        }
        a += (rnd(200) - 100) * .15f;
        in.mx = 720 + 300 * std::cos(a * 3.14159f / 180);
        in.my = 405 - 300 * std::sin(a * 3.14159f / 180);
        if (padOn) {
          static const unsigned B[] = {P_SELECT, P_START, P_UP,       P_RIGHT,  P_DOWN,  P_LEFT,
                                       P_L,      P_R,     P_TRIANGLE, P_CIRCLE, P_CROSS, P_SQUARE};
          static int pk[12], sx = 128, sy = 128;
          unsigned u = 0;
          for (int q = 0; q < 12; q++) {
            if (pk[q] > 0)
              pk[q]--, u |= B[q];
            else if (!rnd(q < 2 ? 700 : q < 6 ? 60 : 25))
              pk[q] = 1 + rnd(q == 0 ? 60 : 30);
          }
          if (!rnd(40))
            sx = rnd(256), sy = rnd(256);
          padToInput(u, sx, sy, in);
        } // after a line "layout": the PSP's buttons
        if (!seen[(int)R.room]++)
          printf("monkey: step %d in %s\n", frameNo, NAMES_room[(int)R.room]);
        paintScreen = !fast || k % 40 == 0;
        if (!step(in)) {
          printf("monkey: game ended\n");
          return 0;
        }
      }
      for (auto& k : in.key)
        k = false;
      in.button[1] = in.button[2] = in.button[3] = false;
      malloc_statistics_t m;
      malloc_zone_statistics(nullptr, &m);
      printf("monkey: done, %zu instances, %.2f MB\n", rt_all().size(), m.size_in_use / 1048576.0);
    } else if (cmd == "goto") {
      s >> a;
      for (int i = 0; i < N_room; i++)
        if (a == NAMES_room[i])
          jump = i;
    } else if (cmd == "clear")
      act = -3;
    else if (cmd == "done")
      act = -4;
    else if (cmd == "list") {
      std::map<std::string, int> c;
      for (auto* i : rt_all())
        if (!i->dead)
          c[OBJECTS[(int)i->object_index].name]++;
      printf("step %d list:", frameNo);
      for (auto& k : c)
        printf(" %s %d", k.first.c_str(), k.second);
      printf("\n");
    } else if (cmd == "on") { // "on objElevator 1": the player stands on the second one
      int nth = 0, n = 0;
      s >> a >> nth;
      for (auto* i : rt_all()) {
        if (a == OBJECTS[(int)i->object_index].name && !i->dead && nth-- == 0)
          act = -10 - n, printf("stands on thing %d\n", n);
        n++;
      }
    } else if (cmd == "spawn") {
      float x, y;
      s >> a >> x >> y;
      float id = instance_create(x, y, (float)R_(a.c_str()));
      std::string f;
      float v;
      Instance* i = find_inst(id, nullptr, nullptr);
      while (s >> f) {
        s >> v;
        setf(i, f, v);
      }
      printf("made %s %.0f\n", a.c_str(), id);
    } else if (cmd == "set") {
      int n;
      s >> a >> n;
      std::string f, w;
      for (auto* i : rt_group((float)R_(a.c_str())))
        if (!i->dead && n-- == 0) {
          std::istringstream q(line.substr(0));
          q >> f >> f >> f >> f;
          while (q >> f >> w) {
            float v = isalpha(w[0]) ? spriteNo(w) : atof(w.c_str());
            setf(i, f, v);
          }
        }
    } else if (cmd == "grid") {
      float X, Y, w, h;
      extern bool gridBlocked(float, int, int, float&, float&, float&, float&);
      extern int gridW(float), gridH(float);
      for (int y = 0; y < gridH(G.v_grid); y++) {
        for (int x = 0; x < gridW(G.v_grid); x++)
          putchar(gridBlocked(G.v_grid, x, y, X, Y, w, h) ? '#' : '.');
        printf(" %d\n", y * 16);
      }
    } else if (cmd == "wear") {
      float m, on;
      s >> m >> on;
      G.v_maskindex = Var(m);
      G.v_maskon = on;
      if (Instance* p = player())
        p->v_maskindex = Var(m), p->v_maskon = on;
    } else if (cmd == "walk") {
      float gx, gy;
      int n;
      s >> gx >> gy >> n;
      int room0 = (int)R.room, k = 0;
      for (; k < n; k++) {
        Instance* p = player();
        if (!p || (int)R.room != room0 || point_distance(p->x, p->y, gx, gy) < 5)
          break;
        stickTo(gx, gy, 0, in, k);
        paintScreen = !fast;
        if (!step(in))
          break;
      }
      in = Input();
      padK = 0;
      padX = padY = 128;
      Instance* p = player();
      printf("%d walk: %d steps, %s at %.0f %.0f in %s\n", frameNo, k,
             p ? sprite_get_name(p->sprite_index).c() : "nobody", p ? p->x : 0, p ? p->y : 0, NAMES_room[(int)R.room]);
    } else if (cmd == "hunt") {
      float r;
      int n;
      std::string how;
      s >> a >> r >> n >> how;
      hunt(a, r, n, how, in);
      in = Input();
    } else if (cmd == "talk") {
      int n, k = 0, idle = 0, id_ = 20;
      s >> n >> id_;
      if (!s)
        id_ = 20;
      for (; k < n && idle < id_; k++) {
        idle = hasObj("objPhoneConversation") ? 0 : idle + 1;
        padToInput(!idle && k % 10 < 3 ? P_CROSS : 0, 128, 128, in);
        paintScreen = !fast;
        if (!step(in))
          break;
      }
      printf("%d talk: %d steps\n", frameNo, k);
    } else if (cmd == "until") {
      int w, n, k = 0;
      s >> a >> w >> n;
      for (; k < n && hasObj(a.c_str()) != (w != 0); k++) {
        if (padOn)
          padToInput(padK, padX, padY, in);
        paintScreen = !fast;
        if (!step(in))
          break;
      }
      printf("%d until %s %d: %d steps%s\n", frameNo, a.c_str(), w, k, k == n ? " NEVER" : "");
    } else if (cmd == "taps") {
      unsigned u;
      int w, n, k = 0;
      s >> std::hex >> u >> std::dec >> a >> w >> n;
      for (; k < n && hasObj(a.c_str()) != (w != 0); k++) {
        padToInput(k % 10 < 3 ? u : 0, 128, 128, in);
        paintScreen = !fast;
        if (!step(in))
          break;
      }
      printf("%d taps until %s %d: %d steps%s\n", frameNo, a.c_str(), w, k, k == n ? " NEVER" : "");
      in = Input();
    } else if (cmd == "take") {
      int im, n, k = 0, tries = 0;
      s >> im >> n;
      int room = (int)R.room;
      for (; k < n; k++) {
        Instance* p = player();
        if (!p || (int)R.room != room ||
            !strstr(NAMES_sprite[(int)p->sprite_index], "Unarmed") &&
                !strstr(NAMES_sprite[(int)p->sprite_index], "Punch"))
          break;
        Instance* w = nullptr;
        float bd = 1e9;
        for (const char* o : {"objWeapon", "objSpecificWeapon", "objRandomWeapon"})
          for (auto* i : rt_group((float)R_(o)))
            if (!i->dead && (int)i->image_index == im) {
              float d = point_distance(p->x, p->y, i->x, i->y);
              if (d < bd)
                bd = d, w = i;
            }
        if (!w)
          break;
        if (bd < 14)
          tries++;
        stickTo(w->x, w->y, bd < 14 && tries % 40 < 3 ? P_L : 0, in, k);
        paintScreen = false;
        if (!step(in))
          break;
      }
      in = Input();
      padK = 0;
      padX = padY = 128;
      Instance* p = player();
      printf("%d take %d: %d steps, %s at %.0f %.0f\n", frameNo, im, k,
             p ? NAMES_sprite[(int)p->sprite_index] : "nobody", p ? p->x : 0, p ? p->y : 0);
    } else if (cmd == "snap" || cmd == "cmp") {
      static std::map<std::string, std::map<std::string, int>> snaps;
      static const std::set<std::string> dust = {"objBloodDrop", "objBloodSmoke", "objGlimmer",  "objShell",
                                                 "objScore",     "objDebris",     "objEffector", "objEffectorHouse",
                                                 "objGame",      "objWallShadow", "objSmokeHit", "objSteam",
                                                 "objBubble",    "objBloodSplat"};
      s >> a;
      std::map<std::string, int> m;
      for (auto* i : rt_all())
        if (!i->dead) {
          std::string o = OBJECTS[(int)i->object_index].name;
          if (dust.count(o))
            continue;
          char b[200];
          snprintf(b, sizeof b, "%s %.0f,%.0f %s state %g solid %d", o.c_str(), std::round(i->x / 6) * 6,
                   std::round(i->y / 6) * 6, i->sprite_index >= 0 ? NAMES_sprite[(int)i->sprite_index] : "-",
                   (float)i->v_state, T(i->solid));
          m[b]++;
        }
      {
        char b[200];
        snprintf(b, sizeof b, "room %s maskon %g done %g", NAMES_room[(int)R.room], (float)G.v_maskon, (float)G.v_done);
        m[b] = 1;
      }
      if (cmd == "snap")
        snaps[a] = m;
      else {
        auto& w = snaps[a];
        int n = 0;
        for (auto& e : w)
          if (!m.count(e.first) || m[e.first] != e.second)
            n++, printf("   gone: %s\n", e.first.c_str());
        for (auto& e : m)
          if (!w.count(e.first))
            n++, printf("   new:  %s\n", e.first.c_str());
        printf("%d cmp %s: %d differences\n", frameNo, a.c_str(), n);
      }
    } else if (cmd == "die") {
      int k = 0;
      for (; k < 60 && player(); k++) {
        if (k % 3 == 0) {
          Instance* p = player();
          float id = instance_create(p->x - 6, p->y, (float)R_("objEBullet"));
          if (Instance* i = find_inst(id, nullptr, nullptr))
            i->set_direction(0), i->set_speed(8);
        }
        if (!step(in))
          break;
      }
      printf("%d die: %d steps, body %d\n", frameNo, k, hasObj("objPlayerDead"));
    } else if (cmd == "keep") {
      int n;
      s >> n;
      std::vector<Instance*> l;
      for (auto* i : rt_group((float)R_("objEnemy")))
        if (!i->dead)
          l.push_back(i);
      for (int k = 0; k + n < (int)l.size(); k++)
        instance_destroy(l[k], l[k]);
    } else if (cmd == "state") {
      s >> a;
      stateOf(a);
    } else if (cmd == "rest") {
      int n;
      s >> n;
      for (int k = 0; k < n; k++) {
        if (padOn)
          padToInput(padK, padX, padY, in);
        paintScreen = !fast || k >= n - 2;
        if (!step(in))
          break;
        for (int q : taps)
          in.key[q] = false;
        taps.clear();
      }
    } else if (cmd == "playing") {
      printf("%d playing:", frameNo);
      for (int i = 0; i < N_sound; i++)
        if (T(audio_is_playing((float)i)))
          printf(" %s", NAMES_sound[i]);
      printf("\n");
    } else if (cmd == "seed") {
      s >> rs;
    } else if (cmd == "say:") {
      printf("# %s\n", line.c_str());
    } else if (cmd == "trace") {
      int n;
      s >> n;
      trace(n, in);
    } else if (cmd == "dirs") {
      s >> a;
      float d = 0;
      int n = 0;
      for (auto* i : rt_group((float)R_(a.c_str())))
        if (!i->dead)
          n++, d += (float)i->v_dir;
      printf("%d %s: %d %s, dir sum %g, bamount %g mask %g on %g\n", frameNo, NAMES_room[(int)R.room], n, a.c_str(), d,
             any_bamount(), G.v_maskindex.num(), (float)G.v_maskon);
    } else if (cmd == "throws") {
      int n;
      unsigned sd;
      s >> n >> sd;
      throws(n, sd, in);
    } else if (cmd == "patrol") {
      int n;
      float l = 1;
      s >> n >> l;
      patrol(n, in, l != 0);
    } else if (cmd == "kill") {
      s >> a;
      std::vector<Instance*> l = rt_group((float)R_(a.c_str()));
      for (auto* i : l)
        if (!i->dead)
          i->dead = true;
      std::vector<Instance*> k;
      for (auto* i : rt_all())
        if (!i->dead)
          k.push_back(i);
      extern void rt_set_live(const std::vector<Instance*>&, int);
      rt_set_live(k, 0);
    } else if (cmd == "watch") {
      int n;
      s >> n >> a;
      for (int k = 0; k < n; k++) {
        if (!step(in))
          break;
        watch(a);
      }
    } else if (cmd == "sel") {
      for (auto* n : {"objLevelSelect", "objTitleUpdated", "objPauseUpdated", "objMaskMenu"})
        for (auto* i : rt_group((float)R_(n)))
          if (!i->dead)
            printf("SEL %d %s %g state %g\n", frameNo, n, i->v_select.num(), (float)i->v_state);
    } else if (cmd == "echo") {
      std::string w;
      std::getline(s, w);
      printf("@%s\n", w.c_str());
    } else if (cmd == "mash") {
      unsigned k;
      int n, on = 4, off = 8;
      s >> std::hex >> k >> std::dec >> n >> on >> off;
      int r0 = (int)R.room;
      for (int j = 0; j < n && (int)R.room == r0; j++) {
        padToInput(j % (on + off) < on ? k : 0, 128, 128, in);
        paintScreen = !fast;
        if (!step(in)) {
          printf("game ended at %d\n", frameNo);
          return 0;
        }
      }
      padToInput(0, 128, 128, in);
      padOn = true;
      padK = 0;
      padX = padY = 128;
      printf("mash: now %d in %s\n", frameNo, NAMES_room[(int)R.room]);
    } else if (cmd == "waitroom") {
      int n;
      s >> n;
      int r0 = (int)R.room;
      for (int j = 0; j < n && (int)R.room == r0; j++) {
        if (padOn)
          padToInput(padK, padX, padY, in);
        paintScreen = !fast;
        if (!step(in)) {
          printf("game ended at %d\n", frameNo);
          return 0;
        }
      }
      printf("waitroom: now %d in %s\n", frameNo, NAMES_room[(int)R.room]);
    } else if (cmd == "savetext") {
      std::string f;
      s >> f;
      std::ofstream(f, std::ios::binary) << saveText();
      printf("saved %s\n", f.c_str());
    } else if (cmd == "files") {
      for (auto& f : files) {
        std::string d = f.second;
        for (auto& c : d)
          if (c == '\n')
            c = '|';
        printf("FILE %s [%s]\n", f.first.c_str(), d.c_str());
      }
    } else if (cmd == "st") {
      printf("ST %d %s seq %s level %s cur %g title [%s|%s] my %g total %g done %g mask %g on %g puzzle %g newguns %g "
             "| levels ",
             frameNo, NAMES_room[(int)R.room],
             (int)G.v_sequence >= 0 && (int)G.v_sequence < N_room ? NAMES_room[(int)G.v_sequence] : "?",
             (int)G.v_level >= 0 && (int)G.v_level < N_room ? NAMES_room[(int)G.v_level] : "?", (float)G.v_currentlevel,
             G.v_pretitle.c(), G.v_title.c(), (float)G.v_myscore, (float)G.v_totalscore, (float)G.v_done,
             G.v_maskindex.num(), (float)G.v_maskon, (float)G.v_puzzledone, (float)G.v_newguns);
      for (int k = 0; k < 20; k++)
        printf("%g", G.v_levels.get(k));
      printf(" masks ");
      for (int k = 0; k < 26; k++)
        printf("%g", G.v_masks.get(k));
      printf(" guns ");
      for (int k = 0; k < 16; k++)
        printf("%g", G.v_newgun.get(k));
      printf(" letters ");
      for (int k = 0; k < 16; k++)
        printf("%g", G.v_letter.get(k));
      printf(" high");
      for (int k = 0; k < 20; k++)
        printf(" %g", G.v_highscore.get(k));
      printf(" grade");
      for (int k = 0; k < 20; k++)
        printf(" %g", G.v_grade.get(k));
      printf("\n");
    } else if (cmd == "pieces") {
      printf("MOUSE %g %g\n", (float)R.mouse_x, (float)R.mouse_y);
      for (const char* o : {"objLetter", "objLetterSocket", "objLetterDone"})
        for (auto* i : rt_group((float)R_(o)))
          if (!i->dead)
            printf("%s %g %g %g %g\n", o, (float)i->x, (float)i->y, (float)i->image_index, 0.0f);
    } else if (cmd == "shot") {
      s >> a;
      shot(out + "/" + a + ".ppm");
    } else if (cmd == "info") {
      info();
      malloc_statistics_t m;
      malloc_zone_statistics(nullptr, &m);
      printf("memory %.2f MB in %u blocks\n", m.size_in_use / 1048576.0, m.blocks_in_use);
    } else if (cmd == "end")
      break;
  }
  if (!recTo.empty())
    rec.save(recTo.c_str());
}
