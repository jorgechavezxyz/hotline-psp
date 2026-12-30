// PSP buttons -> keys and pointer of the game. Knows nothing of the PSP's system, so the Mac tests can play with the
// same buttons (tests/hm.cpp). The layouts are chosen on the Controls page (layout.h). controls.txt next to the EBOOT:
// "layout modern" to start with one, or single settings, one a line ("assist 15")
#pragma once
#include "engine.h"
#include "rt_inst.h"
#include "layout.h"
#include <algorithm>
#include <cmath>
#include <string>
enum {
  P_SELECT = 1,
  P_START = 8,
  P_UP = 0x10,
  P_RIGHT = 0x20,
  P_DOWN = 0x40,
  P_LEFT = 0x80,
  P_L = 0x100,
  P_R = 0x200,
  P_TRIANGLE = 0x1000,
  P_CIRCLE = 0x2000,
  P_CROSS = 0x4000,
  P_SQUARE = 0x8000
}; // as in pspctrl.h
struct Scheme {
  int assist = 0, nub = 0; // the aim bends to an enemy in sight up to this many degrees off: aim from the face buttons,
                           // from the stick (only while R is down)
  int wait = 0;            // the first shot waits up to this many steps until the player has turned
  int snap = 0;            // the stick turns the aim at once when it is this many degrees or more off
  int keep = 0;            // DOWN and L pressed during a swing count for this many steps
  int finish = 0; // R finishes a downed enemy underfoot (not with a loaded gun, not with a standing enemy this near)
  int hold = 0; // L: a tap picks up or throws, held for longer than this many steps looks ahead; the aim stays while it
                // is down (strafe)
  int lock = 0; // UP: a tap toggles the original gamepad lock-on: nearest enemy to the cursor, hard aim
  int full = 0; // the stick steers in all directions
  int swap = 0; // the D-pad walks and the analog stick aims (the D-pad preset)
  int dead = 45, rest = 45; // the stick counts from here, and until it is back within this
  int stickAim = 1;         // moving the stick also turns the aim
  int stick = 0; // the stick aims at any angle; the buttons that aimed walk. For the PSP demo presets (iso) the stick
                 // and the D-pad change over
  int iso = 0; // the PSP demo's main preset: the analog stick walks, the D-pad aims, Cross interacts, Square holds the
               // aim, Circle skips dialogue
  unsigned btnFire = P_R, btnPick = P_L, btnLock = P_UP, btnFinish = P_DOWN, btnLook = P_LEFT,
           btnSkip = 0, // custom bindings from controls.txt, saved presets or the in-game editor (one or more buttons
                        // with + or ,); btnSkip 0: btnPick also skips (the older layouts)
      aimL = P_SQUARE, aimR = P_CIRCLE, aimU = P_TRIANGLE, aimD = P_CROSS;
};
Scheme schemeOf(int layout, bool assist); // layout: a built-in layout or a custom preset index (controls.cpp)
inline Scheme scheme;
// The bindings the in-game editor can change, and the buttons it offers (order used by the editor page).
enum {
  ACT_FIRE,
  ACT_PICK,
  ACT_LOOK,
  ACT_LOCK,
  ACT_FINISH,
  ACT_AIM_UP,
  ACT_AIM_DOWN,
  ACT_AIM_LEFT,
  ACT_AIM_RIGHT,
  ACT_COUNT
};
enum {
  BTN_UP,
  BTN_DOWN,
  BTN_LEFT,
  BTN_RIGHT,
  BTN_L,
  BTN_R,
  BTN_TRIANGLE,
  BTN_CIRCLE,
  BTN_CROSS,
  BTN_SQUARE,
  BTN_START,
  BTN_SELECT,
  BTN_COUNT
};
unsigned schemeActionGet(int action);
void schemeActionSet(int action, unsigned mask);
unsigned schemeButtonMask(int button);
void controlsLoad();                 // read the custom presets and bindings from files["controls.dat"]
void controlsSave();                 // keep the current preset's bindings and every custom preset
void controlsReset();                // back to the base layout's preset bindings
float bind_newpreset();              // copy the current bindings into a new custom preset
float bind_deletepreset();           // delete the current custom preset and return to its base
float bind_setname(const Str& name); // set the current custom preset's name
float bind_rename();                // ask the platform to rename the current custom preset (system keyboard on the PSP)
bool presetRenameWanted(int& slot); // true while the system keyboard is requested for this custom slot
std::string presetRenameInitial(int slot);         // text the system keyboard starts with
void presetRenameDone(int slot, const char* name); // name null: cancelled
void presetRenameCancel();
inline int schemeButtonBit(const char* t) {
  static const struct {
    const char* n;
    int b;
  } B[] = {{"up", P_UP},         {"right", P_RIGHT},       {"down", P_DOWN},     {"left", P_LEFT},   {"l", P_L},
           {"r", P_R},           {"triangle", P_TRIANGLE}, {"circle", P_CIRCLE}, {"cross", P_CROSS}, {"x", P_CROSS},
           {"square", P_SQUARE}, {"select", P_SELECT},     {"start", P_START},   {"none", 0}};
  for (auto& q : B)
    if (!strcmp(q.n, t))
      return q.b;
  return -1;
}
inline bool schemeBind(const char* k, const char* v) {
  const char* p = v;
  unsigned m = 0;
  bool any = false;
  while (*p) {
    while (*p == ',' || *p == '+' || *p == ' ' || *p == '\t')
      p++;
    if (!*p)
      break;
    char t[16];
    int n = 0;
    while (*p && *p != ',' && *p != '+' && *p != ' ' && *p != '\t') {
      char c = *p++;
      if (c >= 'A' && c <= 'Z')
        c |= 32;
      if (n < 15)
        t[n++] = c;
    }
    t[n] = 0;
    int b = schemeButtonBit(t);
    if (b < 0)
      return false;
    m |= (unsigned)b;
    any = true;
  }
  if (!any)
    return false;
  struct {
    const char* n;
    unsigned* p;
  } a[] = {{"lock", &scheme.btnLock},      {"fire", &scheme.btnFire},  {"attack", &scheme.btnFire},
           {"shoot", &scheme.btnFire},     {"pick", &scheme.btnPick},  {"throw", &scheme.btnPick},
           {"grab", &scheme.btnPick},      {"use", &scheme.btnPick},   {"finish", &scheme.btnFinish},
           {"execute", &scheme.btnFinish}, {"look", &scheme.btnLook},  {"skip", &scheme.btnSkip},
           {"aim_up", &scheme.aimU},       {"aimup", &scheme.aimU},    {"aim_down", &scheme.aimD},
           {"aimdown", &scheme.aimD},      {"aim_left", &scheme.aimL}, {"aimleft", &scheme.aimL},
           {"aim_right", &scheme.aimR},    {"aimright", &scheme.aimR}};
  for (auto& q : a)
    if (!strcmp(q.n, k)) {
      *q.p = m;
      return true;
    }
  return false;
}
inline bool schemeLine(const char* k, int v) {
  if (!strcmp(k, "aimstick")) {
    scheme.stick = v != 0;
    if (scheme.iso)
      scheme.swap = scheme.stick;
    return true;
  }
  struct {
    const char* n;
    int* p;
  } a[] = {{"assist", &scheme.assist}, {"nub", &scheme.nub},       {"wait", &scheme.wait}, {"snap", &scheme.snap},
           {"keep", &scheme.keep},     {"finish", &scheme.finish}, {"hold", &scheme.hold}, {"lock", &scheme.lock},
           {"full", &scheme.full},     {"swap", &scheme.swap},     {"dead", &scheme.dead}, {"rest", &scheme.rest}};
  static const int MOST[] = {90, 90, 20, 180, 60, 200, 60, 1, 1, 1, 110, 110};
  int n = 0;
  for (auto& q : a) {
    if (!strcmp(q.n, k)) {
      *q.p = std::min(std::max(v, n > 9 ? 10 : 0), MOST[n]);
      return true;
    }
    n++;
  }
  return false; // never outside what works: "dead 200" made him stand still
}
inline bool schemeSplit(char* line, char k[32],
                        char v[32]) { // "name value" or "name = value" on a line of its own; notes and empty lines are
                                      // left out and do not shift the lines after them
  char* s = strncmp(line, "\xEF\xBB\xBF", 3) ? line : line + 3;
  for (char* c = s; *c; c++)
    if (*c == '=' || *c == ':')
      *c = ' ';
    else if (*c >= 'A' && *c <= 'Z')
      *c |= 32;
  return sscanf(s, " %31s %31s", k, v) == 2 && k[0] >= 'a' && k[0] <= 'z';
}
static int obj(const char* n) {
  for (int i = 0; i < NOBJECTS; i++)
    if (!strcmp(OBJECTS[i].name, n))
      return i;
  return -1;
}
static Instance* any(int o) {
  for (auto* i : rt_group((float)o))
    if (!i->dead && i->active)
      return i;
  return nullptr;
}
static float turn(float a, float b) {
  return std::fmod(a - b + 900, 360.0f) - 180;
} // from b to a, -180..180
inline float aimNow = 90;
inline void aimReset(float a) {
  aimNow = a;
} // the direction the player last asked for
static int pauseSoon; // just back from sleep: the game pauses after so many steps (the pause menu shows the last
                      // picture, so there has to be one), as soon as he can be hurt again. In a talk, a menu or with
                      // nobody to play there is nothing to pause
static void padToInput(unsigned buttons, int lx, int ly, Input& in) {
  static const int PLAYER = obj("objPlayer"), DEAD = obj("objPlayerDead"), MASK = obj("objMaskMenu"),
                   TALK = obj("objPhoneConversation"), PAUSE = obj("objPause"), PAUSE2 = obj("objPauseUpdated"),
                   LEVELS = obj("objLevelSelect"), ASK = obj("objFinalDialogue"), ASK2 = obj("objFinalDialogue2"),
                   PUZZLE = obj("objPuzzle"), MOUSE = obj("objPlayerMouse"), BIKER = obj("objPlayerBiker"),
                   DOWNED = obj("objKnockedOut"), CRAWL = obj("objECrawl"), HOBO = obj("objHoboKnockedOut"),
                   SOLID = obj("objSolid"),
                   ENEMY[8] = {obj("objEnemy"),      obj("objEnemyIdle"), obj("objBoss"),
                               obj("objEHideM16"),   obj("objPanther"),   obj("objMiscEnemy"),
                               obj("objPlayerBoss"), obj("objJanitor")}; // the last two: whom the biker fights at the
                                                                         // end of his chapters
  // no enemies for the game, but to be shot or beaten all the same: only while that is possible, and they do not stand
  // in the way of a finisher
  static const int SWAT = obj("objSwat"), PRISONER = obj("objPrisoner"),
                   FAT[3] = {obj("objFatmanEating"), obj("objFatmanTelephone"), obj("objFatmanShit")};
  static const int TUTORIAL = obj("objTutorialLight"), LIGHTING = obj("objLightingEngine");
  const Scheme& S = scheme;
  float& aim = aimNow;
  static int mode = -1;
  static unsigned mute, last;
  static bool going;
  in = Input();
  auto b = [&](int k) {
    return (buttons & k) != 0;
  };
  static const int MOVER = obj("objPlayer");
  const int nx = lx - 128, ny = ly - 128;
  const bool stickAim = S.stick && !S.iso && any(MOVER) && !any(TALK) && !any(ASK) && !any(ASK2) && !any(PAUSE) &&
                        !any(PAUSE2) && !any(MASK) && !any(PUZZLE); // only while he can walk: talks and menus keep
                                                                    // their buttons
  if (stickAim) {
    int x = b(S.aimR) - b(S.aimL), y = b(S.aimD) - b(S.aimU);
    if (S.swap) {
      unsigned d = buttons & (P_UP | P_DOWN | P_LEFT | P_RIGHT);
      buttons &= ~d;
      if (y < 0)
        buttons |= P_UP;
      if (y > 0)
        buttons |= P_DOWN;
      if (x < 0)
        buttons |= P_LEFT;
      if (x > 0)
        buttons |= P_RIGHT;
      x = ((d & P_RIGHT) != 0) - ((d & P_LEFT) != 0);
      y = ((d & P_DOWN) != 0) - ((d & P_UP) != 0);
    }
    lx = 128 + 120 * x;
    ly = 128 + 120 * y;
  } else if (S.swap && any(MOVER)) { // D-pad walks, the stick aims: swap the two inputs before anything else looks
    int x = lx - 128, y = ly - 128;
    unsigned d = buttons & (P_UP | P_DOWN | P_LEFT | P_RIGHT);
    buttons &= ~(P_UP | P_DOWN | P_LEFT | P_RIGHT);
    static int aimX, aimY;
    auto axis = [&](int v, int& held) {
      int on = held ? std::max(20, S.rest) : std::max(30, S.dead), off = std::max(15, S.rest);
      if (v > on)
        held = 1;
      else if (v < -on)
        held = -1;
      else if (std::abs(v) <= off)
        held = 0;
      return held;
    };
    if (axis(x, aimX) > 0)
      buttons |= P_RIGHT;
    else if (aimX < 0)
      buttons |= P_LEFT;
    if (axis(y, aimY) > 0)
      buttons |= P_DOWN;
    else if (aimY < 0)
      buttons |= P_UP;
    lx = 128 + 120 * (((d & P_RIGHT) != 0) - ((d & P_LEFT) != 0));
    ly = 128 + 120 * (((d & P_DOWN) != 0) - ((d & P_UP) != 0));
  }
  float sx = lx - 128.0f, sy = ly - 128.0f;
  static int stillX, stillY, still;
  if (std::abs(lx - stillX) > 3 || std::abs(ly - stillY) > 3)
    stillX = lx, stillY = ly, still = 0;
  else if (still < 99)
    still++;
  int need = going && still < 20 ? std::min(S.rest, S.dead)
                                 : S.dead; // a worn stick that comes to rest between the two must not walk on for ever
  bool moving = going = sx * sx + sy * sy > need * need;
  int oct = moving ? ((int)std::floor(std::atan2(-sy, sx) * 4 / 3.14159265f + .5f) + 8) % 8
                   : -1; // 8 directions, 0 = right, counter-clockwise
  bool R_ = oct == 0 || oct == 1 || oct == 7, U = oct >= 1 && oct <= 3, L = oct >= 3 && oct <= 5,
       D = oct >= 5 && oct <= 7;
  Instance* me = any(PLAYER);
  bool ask = any(ASK) || any(ASK2), talk = ask || any(TALK), paused = any(PAUSE) || any(PAUSE2),
       play = me && !talk && !paused && !any(MASK);
  // some deaths leave no body behind: burning (the molotovs in the office) and dying while the stairs already fade to
  // the next floor. The restart key works then too, so CROSS has to
  static const int BURNS = obj("objBurningGuy"), FLOOR = obj("objEffector");
  static int here = -1, lostIn = -1, diedIn = -1;
  int room_ = (int)R.room;
  bool dead = any(DEAD);
  if (me) {
    here = room_;
    lostIn = diedIn = -1;
  } else {
    if (here == room_ && any(BURNS))
      lostIn = room_;
    here = -1;
    if (dead)
      diedIn = room_;
    else if (diedIn >= 0 && diedIn != room_) {
      Instance* e = any(FLOOR);
      if (e && e->object_index == FLOOR)
        lostIn = room_;
    }
    if (lostIn == room_ && !talk && !paused)
      dead = true;
  }
  // a button still held when talking, a menu or dying begins or ends does not count until it is pressed again: START on
  // the last line opened the pause menu, a held attack restarted the level at once
  int now_ = play ? 1 : talk ? 2 : paused ? 3 : dead ? 4 : 0;
  static int lWait, lHeld, finWait;
  static bool lSent, owed;
  static Instance* locked;
  static unsigned dualWas;
  static int dualAge;
  static bool dualOk;
  static float dualAim;
  unsigned faceMask = S.aimL | S.aimR | S.aimU | S.aimD | (S.iso ? P_LEFT | P_RIGHT | P_UP | P_DOWN : 0u),
           dualMask = S.btnLock & faceMask;
  if (now_ != mode) {
    mute = buttons & (P_START | P_SELECT | P_CROSS | S.btnPick | (play ? 0 : S.btnFire | P_CIRCLE));
    mode = now_;
    lWait = lHeld = finWait = 0;
    lSent = owed = false;
    locked = nullptr;
    G.v_enemy = -1234;
    dualWas = 0;
    dualAge = 0;
    dualOk = false;
  }
  mute &= buttons;
  buttons &= ~mute;
  unsigned press = buttons & ~last;
  last = buttons;
  if (!me && !talk)
    pauseSoon = 0;
  const bool pauseNow = pauseSoon && play && --pauseSoon == 0;
  bool dualNow = dualMask && (buttons & dualMask);
  bool dualTap = false;
  if (!dualMask)
    dualWas = 0, dualAge = 0, dualOk = false;
  else if (dualNow) {
    if (!dualWas)
      dualAge = 0, dualOk = true, dualAim = aimNow;
    dualAge++;
    if ((buttons & (faceMask & ~dualMask)) || (buttons & S.btnFire))
      dualOk = false;
  } else if (dualWas) {
    dualTap = dualOk && dualAge <= 8;
    dualOk = false;
    dualAge = 0;
  }
  if (dualMask)
    dualWas = dualNow;
  static float px_ = 720, py_ = 405;
  static int pick;
  if (!ask)
    pick = 0;
  if (any(PUZZLE)) { // the letter puzzle: stick or D-pad moves the pointer, CROSS (or R) held drags a letter, CIRCLE
                     // leaves
    float vx = moving ? sx / 128 * 9 : 0, vy = moving ? sy / 128 * 9 : 0;
    vx += 5 * (b(P_RIGHT) - b(P_LEFT));
    vy += 5 * (b(P_DOWN) - b(P_UP));
    in.mx = px_ = std::min(1439.0f, std::max(0.0f, px_ + vx));
    in.my = py_ = std::min(809.0f, std::max(0.0f, py_ + vy));
    in.button[1] = b(P_CROSS) || b(S.btnFire);
    in.key[27] = b(P_CIRCLE);
    return;
  }
  px_ = 720;
  py_ = 405;
  if (!play) {
    if (me && !ask)
      in.mx = std::nearbyint(720 + 300 * std::cos(aim / 57.29578f)),
      in.my =
          std::nearbyint(405 - 300 * std::sin(aim / 57.29578f)); // he goes on looking where he looked: with the pointer
                                                                 // on him he would turn to the right in every talk
    in.key['W'] = U || b(P_UP);
    in.key['S'] = D || b(P_DOWN);
    in.key['A'] = L || b(P_LEFT);
    in.key['D'] = R_ || b(P_RIGHT);
    bool ok = b(P_CROSS) || (b(P_START) && !(S.iso && talk));
    in.key[13] = ok;
    if (!paused && !any(LEVELS))
      in.button[1] = ok;
    if (talk) {
      in.key[32] = ok;
      in.button[2] = b(S.btnSkip ? S.btnSkip : S.btnPick);
    }
    if (ask) {
      if (in.key['W'])
        pick = 0;
      if (in.key['S'])
        pick = 1;
      in.my = pick ? 710 : 650;
    } // the two questions in the last talk go by the pointer's height
    in.key['Q'] = b(P_L);
    in.key['E'] = b(P_R);
    in.key['G'] = b(P_SQUARE);
    in.key['T'] = b(P_TRIANGLE);
    in.key[27] = S.iso ? (talk ? b(P_START) : b(P_CIRCLE)) : b(P_CIRCLE);
    if (dead || b(P_SELECT))
      in.key['R'] = ok || b(P_SELECT) || b(S.btnFire);
    return;
  }
  bool fighter = me->object_index == MOUSE, biker = me->object_index == BIKER;
  const char* look = me->sprite_index >= 0 ? NAMES_sprite[(int)me->sprite_index] : "";
  bool gun = false;
  for (auto* g : {"M16", "Shotgun", "DoubleBarrel", "Silence", "Uzi", "MP5", "Magnum", "Scorpion"})
    gun |= strstr(look, g) != nullptr;
  bool loaded = gun && T(me->v_ammo);
  auto sees = [&](Instance* i) {
    return !T(collision_line(me, me, me->x, me->y, i->x, i->y, (float)SOLID, 0, 0));
  };
  auto each = [&](auto f) {
    for (int k = 0; k < (biker ? 8 : 6); k++)
      for (auto* i : rt_group((float)ENEMY[k]))
        if (!i->dead && i->active)
          f(i);
  };
  auto aims = [&](auto f) {
    each(f);
    for (auto* i : rt_group((float)SWAT))
      if (!i->dead && i->active)
        f(i);
    for (auto* i : rt_group((float)PRISONER))
      if (!i->dead && i->active && (float)i->v_state >= 2)
        f(i);
    for (int o : FAT)
      for (auto* i : rt_group((float)o))
        if (!i->dead && i->active && i->sprite_index >= 0 && !strstr(NAMES_sprite[(int)i->sprite_index], "Die") &&
            !strstr(NAMES_sprite[(int)i->sprite_index], "Decap"))
          f(i);
  };
  in.key['W'] = U;
  in.key['S'] = D;
  in.key['A'] = L;
  in.key['D'] = R_;
  if (S.full && moving && (fighter || biker) &&
      !(eq(G.v_maskindex.num(), 20) &&
        T(G.v_maskon))) { // the game only knows keys: the weaker direction's keys go on and off so that its speed is
                          // right on average. Never faster than with keys alone; near the 8 directions these are kept,
                          // so walls and doors feel the same
    static float ex, ey;
    float a = std::atan2(-sy, sx), off = std::fabs(turn(a * 57.29578f, oct * 45.0f));
    if (off > 8) {
      float c = std::cos(a), s = -std::sin(a), ac = std::fabs(c), as = std::fabs(s), top = me->v_myspeed.get(0);
      if (top < 1)
        top = 3;
      float k = std::min(top / std::max(ac, as), (top + 2) / (ac + as)), vx = me->x - me->xprevious,
            vy = me->y - me->yprevious;
      if (ac > as) {
        in.key['D'] = c > 0;
        in.key['A'] = c < 0;
        float sg = s < 0 ? -1 : 1;
        ey = std::min(1.5f, std::max(-1.5f, ey + as * k - vy * sg));
        bool on = ey > 0;
        in.key['S'] = on && s > 0;
        in.key['W'] = on && s < 0;
        ex = 0;
      } else {
        in.key['S'] = s > 0;
        in.key['W'] = s < 0;
        float sg = c < 0 ? -1 : 1;
        ex = std::min(1.5f, std::max(-1.5f, ex + ac * k - vx * sg));
        bool on = ex > 0;
        in.key['D'] = on && c > 0;
        in.key['A'] = on && c < 0;
        ey = 0;
      }
    } else
      ex = ey = 0;
  }
  bool lockAim = S.iso && b(S.btnLook);
  in.key[16] = S.iso ? (lockAim && !moving) : b(S.btnLook);
  in.key[27] = b(P_START) || pauseNow;
  in.key['R'] = b(P_SELECT) || (dead && b(P_CROSS)); // the game asks whether the player is dead; in the demo preset
                                                     // Square holds the aim (and looks ahead while standing)
  // ---- aim
  int ax = b(S.aimR) - b(S.aimL), ay = b(S.aimU) - b(S.aimD);
  if (S.iso) {
    ax = std::min(1, std::max(-1, ax + b(P_RIGHT) - b(P_LEFT)));
    ay = std::min(1, std::max(-1, ay + b(P_UP) - b(P_DOWN)));
  } // the PSP demo's main preset: the stick walks, the D-pad aims
  static int px, py, held;
  if (ax && ay || !ax && !ay || !(px && py) || ++held > 4)
    px = ax, py = ay,
    held = 0; // letting go of a diagonal: the two buttons never leave together, so the first 4 steps keep it
  const bool nubOn = stickAim && nx * nx + ny * ny > S.dead * S.dead;
  bool face = stickAim ? nubOn : ax || ay, frozen = (!face && S.hold && b(S.btnPick)) || lockAim;
  static bool kept;
  kept = face || (kept && owed); // kept: a shot still owed goes where the face buttons aimed, not where the stick walks
  float want = aim;
  if (face)
    want = std::atan2((float)(stickAim ? -ny : py), (float)(stickAim ? nx : px)) * 57.29578f;
  else if (S.stickAim && moving && !frozen && !kept)
    want = std::atan2(-sy, sx) * 57.29578f;
  float d = std::fmod(want - aim + 540, 360.0f) - 180;
  aim += face || (S.snap && std::fabs(d) >= S.snap) ? d : d * .4f;
  float shown = aim;
  static Instance* bent;
  float cone = kept && !stickAim ? S.assist : b(S.btnFire) || owed || frozen ? S.nub : 0;
  if (cone > 0) { // the enemy nearest to the player's own direction; the one already aimed at keeps a small lead, so
                  // the aim does not jump between two
    std::pair<float, Instance*> v[24];
    int n = 0;
    float vx = R.view_xview[0], vy = R.view_yview[0], vw = R.view_wview[0], vh = R.view_hview[0];
    aims([&](Instance* i) {
      if (n == 24 || i->x < vx - 8 || i->y < vy - 8 || i->x > vx + vw + 8 || i->y > vy + vh + 8)
        return;
      float x = i->x - me->x, y = i->y - me->y, r = std::sqrt(x * x + y * y),
            off = std::fabs(turn(std::atan2(-y, x) * 57.29578f, aim)),
            reach = cone + (r < 60 ? 10 : 0) + (i == bent ? 4 : 0);
      if (off <= reach)
        v[n++] = {off / cone + r / 250 - (i == bent ? .3f : 0), i};
    });
    std::sort(v, v + n, [](auto& a, auto& b) {
      return a.first < b.first;
    });
    bent = nullptr;
    for (int k = 0; k < n && k < 4 && !bent; k++)
      if (sees(v[k].second))
        bent = v[k].second;
    if (bent)
      shown = std::atan2(me->y - bent->y, bent->x - me->x) * 57.29578f;
  } else
    bent = nullptr;
  in.mx = std::nearbyint(720 + 300 * std::cos(shown / 57.29578f));
  in.my = std::nearbyint(405 - 300 * std::sin(shown / 57.29578f));
  auto aimAt = [&](Instance* t) {
    if (R.view_wview[0] > 0) {
      in.mx = std::nearbyint(720 + (t->x - me->x) * DISPLAY_W / R.view_wview[0]);
      in.my = std::nearbyint(405 + (t->y - me->y) * DISPLAY_H / R.view_hview[0]);
    }
  };
  if (!S.lock) {
    bool lock = b(S.btnLock & ~faceMask) || (dualNow && dualAge > 8);
    if (lock) { // lock-on: put the pointer on the enemy nearest to where we aim (on a face button: hold; a short tap
                // aims)
      Instance* t = nullptr;
      float best = 1e9f;
      aims([&](Instance* i) {
        float x = i->x - me->x, y = i->y - me->y, r = std::sqrt(x * x + y * y),
              off = std::fabs(std::fmod(std::atan2(-y, x) * 57.29578f - aim + 900, 360.0f) - 180),
              s = r * (1 + off / 90);
        if (r < 260 && s < best)
          best = s, t = i;
      });
      if (t)
        aimAt(t);
      in.button[3] = lock;
    }
  } else { // the original gamepad lock-on: a tap toggles a hard lock on the enemy nearest to the cursor; walls and
           // distance do not matter, and the game's own global.enemy moves the cursor, changes it red and plays the
           // lock/release sounds. Other scripts may hand the lock to a new instance when the enemy changes into one.
    auto live = [&](float id) -> Instance* {
      if (id < 100000)
        return nullptr;
      auto& v = rt_group(id);
      return !v.empty() && !v[0]->dead && v[0]->active ? v[0] : nullptr;
    };
    locked = live(G.v_enemy);
    if (!locked)
      G.v_enemy = -1234;
    bool toggle = (press & (S.btnLock & ~faceMask)) || dualTap;
    if (toggle) {
      if (locked)
        locked = nullptr, G.v_enemy = -1234;
      else {
        float factor = in.key[16] ? 1.8f : 1.0f;
        float vw = R.view_wview[0] > 0 ? R.view_wview[0] : CANVAS_W;
        float vh = R.view_hview[0] > 0 ? R.view_hview[0] : CANVAS_H;
        float cx = me->x + (in.mx - DISPLAY_W * 0.5f) * vw / DISPLAY_W * factor;
        float cy = me->y + (in.my - DISPLAY_H * 0.5f) * vh / DISPLAY_H * factor;
        Instance* t = nullptr;
        float best = 1e30f;
        aims([&](Instance* i) {
          float x = i->x - cx, y = i->y - cy, d = x * x + y * y;
          if (d < best)
            best = d, t = i;
        });
        if (t)
          locked = t, G.v_enemy = (float)t->id;
        else if (dualTap)
          aim = dualAim;
      }
    }
    if (locked) {
      G.v_enemy = (float)locked->id;
      aimAt(locked);
      shown = aim = std::atan2(me->y - locked->y, locked->x - me->x) * 57.29578f;
    }
  }
  // ---- buttons
  bool fire = b(S.btnFire) || owed;
  static int fireWait;
  static bool fired;
  if (!fire)
    fired = false, fireWait = 0;
  bool ready = !(me->v_reload > 0),
       over = false; // over: standing on a downed enemy, by the game's own measures (scrKillShield, objECrawl)
  if (S.finish && (fighter || biker) && !loaded) {
    for (auto* i : rt_group((float)DOWNED))
      if (!i->dead && std::fabs(i->x - me->x) < 28 && std::fabs(i->y - me->y) < 28)
        over = true;
    for (auto* i : rt_group((float)CRAWL))
      if (!i->dead && point_distance(i->x, i->y, me->x, me->y) < 11)
        over = true;
    for (auto* i : rt_group((float)HOBO))
      if (!i->dead && std::fabs(i->x - me->x) < 22 && std::fabs(i->y - me->y) < 22)
        over = true;
    if (over)
      each([&](Instance* i) {
        if (over && point_distance(i->x, i->y, me->x, me->y) < S.finish && sees(i))
          over = false;
      });
  }
  static bool fin, byDown;
  if (press & S.btnFire)
    byDown = false, fin = over, finWait = over ? std::max(S.keep, 1) : finWait;
  if (!fire)
    fin = false;
  if (fin)
    fire = false;
  if (finWait > 0 && !over && !byDown)
    finWait = 0;
  if (S.wait && fire && !fired && loaded) {
    if (std::fabs(turn(me->v_dir, shown)) > 6 && fireWait < S.wait)
      fireWait++, fire = false, owed = true;
  }
  if (fire)
    fired = true, owed = false; // owed: let go of before the shot came
  in.button[1] = fire;
  if (press & S.btnFinish && S.keep)
    finWait = S.keep, byDown = true;
  in.key[32] = S.keep ? false : b(S.btnFinish) || (finWait && over);
  if (finWait > 0) {
    finWait--;
    if (ready)
      in.key[32] = !before.key[32];
    if (in.key[32])
      finWait = 0;
  }
  if ((b(S.btnFinish) || (fin && over)) && S.keep && !finWait)
    in.key[32] = true; // still held: crawling enemies ask for a held key
  if (!S.hold)
    in.button[2] = b(S.btnPick);
  else { // the game acts when its button is let go (the biker's knife: when it goes down). An attack in these two steps
         // would forbid it: with R held nothing was ever thrown
    if (b(S.btnPick))
      lHeld++;
    else {
      if (lHeld && lHeld <= S.hold)
        lWait = std::max(S.keep, 2);
      lHeld = 0;
    }
    if (lHeld > S.hold)
      in.key[16] = true;
    if (lSent)
      lSent = in.button[1] = false;
    else if (lWait > 0) {
      lWait--;
      if (ready)
        in.button[2] = lSent = true, lWait = 0, in.button[1] = false;
    }
  }
  if (S.iso) {
    in.interact =
        b(S.btnFinish); // Cross executes/uses things (engine.cpp); Circle skips dialogues and the tutorial/dreams
    in.attackOnly = in.pickOnly = true; // R only attacks (no old left-click object interactions); L only picks
                                        // up/throws and skips (the right-click world interactions are Cross's)
    if (b(S.btnSkip) && (any(TUTORIAL) || any(LIGHTING)))
      in.button[2] = true;
  }
}
