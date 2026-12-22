// PSP buttons -> keys and pointer of the game. Knows nothing of the PSP's system, so the Mac tests can play with the same buttons (tests/hm.cpp).
// The layouts are chosen on the Controls page (layout.h). controls.txt next to the EBOOT: "layout modern" to start with one, or single settings, one a line ("assist 15")
#pragma once
#include "rt_inst.h"
#include "engine.h"
#include "layout.h"
#include <algorithm>
#include <cmath>
enum { P_SELECT = 1, P_START = 8, P_UP = 0x10, P_RIGHT = 0x20, P_DOWN = 0x40, P_LEFT = 0x80, P_L = 0x100, P_R = 0x200, P_TRIANGLE = 0x1000, P_CIRCLE = 0x2000, P_CROSS = 0x4000, P_SQUARE = 0x8000 };      // as in pspctrl.h
struct Scheme {
  int assist = 0, nub = 0;     // the aim bends to an enemy in sight up to this many degrees off: aim from the face buttons, from the stick (only while R is down)
  int wait = 0;                // the first shot waits up to this many steps until the player has turned
  int snap = 0;                // the stick turns the aim at once when it is this many degrees or more off
  int keep = 0;                // DOWN and L pressed during a swing count for this many steps
  int finish = 0;              // R finishes a downed enemy underfoot (not with a loaded gun, not with a standing enemy this near)
  int hold = 0;                // L: a tap picks up or throws, held for longer than this many steps looks ahead; the aim stays while it is down (strafe)
  int lock = 0;                // UP: a tap locks on or off, the face buttons change the target
  int full = 0;                // the stick steers in all directions
  int swap = 0;                // the D-pad walks; the stick pushed up, down or left is the D-pad
  int dead = 45, rest = 45;    // the stick counts from here, and until it is back within this
};
inline Scheme schemeOf(int layout, bool assist) { Scheme s; if (assist) s.assist = 24, s.nub = 14, s.wait = 4, s.snap = 60; if (layout != CLASSIC) { s.wait = 4; s.snap = 60; s.swap = layout == DPAD; s.keep = 24; s.finish = 56; s.hold = 14; s.lock = 1; s.full = 1; s.rest = 34; } return s; }
inline Scheme scheme;
inline bool schemeLine(const char* k, int v) {
  struct { const char* n; int* p; } a[] = {{"assist", &scheme.assist}, {"nub", &scheme.nub}, {"wait", &scheme.wait}, {"snap", &scheme.snap}, {"keep", &scheme.keep}, {"finish", &scheme.finish}, {"hold", &scheme.hold}, {"lock", &scheme.lock}, {"full", &scheme.full}, {"swap", &scheme.swap}, {"dead", &scheme.dead}, {"rest", &scheme.rest}};
  static const int MOST[] = {90, 90, 20, 180, 60, 200, 60, 1, 1, 1, 110, 110}; int n = 0; for (auto& q : a) { if (!strcmp(q.n, k)) { *q.p = std::min(std::max(v, n > 9 ? 10 : 0), MOST[n]); return true; } n++; } return false;      // never outside what works: "dead 200" made him stand still
}
inline bool schemeSplit(char* line, char k[32], char v[32]) {      // "name value" or "name = value" on a line of its own; notes and empty lines are left out and do not shift the lines after them
  char* s = strncmp(line, "\xEF\xBB\xBF", 3) ? line : line + 3; for (char* c = s; *c; c++) if (*c == '=' || *c == ':') *c = ' '; else if (*c >= 'A' && *c <= 'Z') *c |= 32; return sscanf(s, " %31s %31s", k, v) == 2 && k[0] >= 'a' && k[0] <= 'z';
}
static int obj(const char* n) { for (int i = 0; i < NOBJECTS; i++) if (!strcmp(OBJECTS[i].name, n)) return i; return -1; }
static Instance* any(int o) { for (auto* i : rt_group((float)o)) if (!i->dead && i->active) return i; return nullptr; }
static float turn(float a, float b) { return std::fmod(a - b + 900, 360.0f) - 180; }      // from b to a, -180..180
inline float aimNow = 90; inline void aimReset(float a) { aimNow = a; }      // the direction the player last asked for
static int pauseSoon;      // just back from sleep: the game pauses after so many steps (the pause menu shows the last picture, so there has to be one), as soon as he can be hurt again. In a talk, a menu or with nobody to play there is nothing to pause
static void padToInput(unsigned buttons, int lx, int ly, Input& in) {
  static const int PLAYER = obj("objPlayer"), DEAD = obj("objPlayerDead"), MASK = obj("objMaskMenu"), TALK = obj("objPhoneConversation"), PAUSE = obj("objPause"), PAUSE2 = obj("objPauseUpdated"), LEVELS = obj("objLevelSelect"), ASK = obj("objFinalDialogue"), ASK2 = obj("objFinalDialogue2"), PUZZLE = obj("objPuzzle"), MOUSE = obj("objPlayerMouse"), BIKER = obj("objPlayerBiker"), DOWNED = obj("objKnockedOut"), CRAWL = obj("objECrawl"), HOBO = obj("objHoboKnockedOut"), SOLID = obj("objSolid"), ENEMY[8] = {obj("objEnemy"), obj("objEnemyIdle"), obj("objBoss"), obj("objEHideM16"), obj("objPanther"), obj("objMiscEnemy"), obj("objPlayerBoss"), obj("objJanitor")};      // the last two: whom the biker fights at the end of his chapters
  // no enemies for the game, but to be shot or beaten all the same: only while that is possible, and they do not stand in the way of a finisher
  static const int SWAT = obj("objSwat"), PRISONER = obj("objPrisoner"), FAT[3] = {obj("objFatmanEating"), obj("objFatmanTelephone"), obj("objFatmanShit")};
  const Scheme& S = scheme; float& aim = aimNow; static int mode = -1; static unsigned mute, last; static bool going; in = Input(); auto b = [&](int k) { return (buttons & k) != 0; };
  static const int MOVER = obj("objPlayer"); static bool pushed; if (S.swap && any(MOVER)) {      // changed over before anything else looks. The stick counts from a clear push, in its main direction only
    int x = lx - 128, y = ly - 128, r2 = x * x + y * y, lim = pushed ? 50 : 80; pushed = r2 > lim * lim; unsigned d = buttons & (P_UP | P_DOWN | P_LEFT | P_RIGHT); buttons &= ~(P_UP | P_DOWN | P_LEFT | P_RIGHT); if (pushed) buttons |= std::abs(x) > std::abs(y) ? x < 0 ? P_LEFT : P_RIGHT : y < 0 ? P_UP : P_DOWN;
    lx = 128 + 120 * (((d & P_RIGHT) != 0) - ((d & P_LEFT) != 0)); ly = 128 + 120 * (((d & P_DOWN) != 0) - ((d & P_UP) != 0));
  }
  float sx = lx - 128.0f, sy = ly - 128.0f; static int stillX, stillY, still; if (std::abs(lx - stillX) > 3 || std::abs(ly - stillY) > 3) stillX = lx, stillY = ly, still = 0; else if (still < 99) still++; int need = going && still < 20 ? std::min(S.rest, S.dead) : S.dead;      // a worn stick that comes to rest between the two must not walk on for ever
  bool moving = going = sx * sx + sy * sy > need * need; int oct = moving ? ((int)std::floor(std::atan2(-sy, sx) * 4 / 3.14159265f + .5f) + 8) % 8 : -1;      // 8 directions, 0 = right, counter-clockwise
  bool R_ = oct == 0 || oct == 1 || oct == 7, U = oct >= 1 && oct <= 3, L = oct >= 3 && oct <= 5, D = oct >= 5 && oct <= 7;
  Instance* me = any(PLAYER); bool ask = any(ASK) || any(ASK2), talk = ask || any(TALK), paused = any(PAUSE) || any(PAUSE2), play = me && !talk && !paused && !any(MASK);
  // some deaths leave no body behind: burning (the molotovs in the office) and dying while the stairs already fade to the next floor. The restart key works then too, so CROSS has to
  static const int BURNS = obj("objBurningGuy"), FLOOR = obj("objEffector"); static int here = -1, lostIn = -1, diedIn = -1; int room_ = (int)R.room; bool dead = any(DEAD);
  if (me) { here = room_; lostIn = diedIn = -1; } else { if (here == room_ && any(BURNS)) lostIn = room_; here = -1; if (dead) diedIn = room_; else if (diedIn >= 0 && diedIn != room_) { Instance* e = any(FLOOR); if (e && e->object_index == FLOOR) lostIn = room_; } if (lostIn == room_ && !talk && !paused) dead = true; }
  // a button still held when talking, a menu or dying begins or ends does not count until it is pressed again: START on the last line opened the pause menu, a held attack restarted the level at once
  int now_ = play ? 1 : talk ? 2 : paused ? 3 : dead ? 4 : 0; static int lWait, lHeld, finWait; static bool lSent, owed; static Instance* locked; if (now_ != mode) { mute = buttons & (P_START | P_SELECT | P_CROSS | P_L | (play ? 0 : P_R | P_CIRCLE)); mode = now_; lWait = lHeld = finWait = 0; lSent = owed = false; locked = nullptr; } mute &= buttons; buttons &= ~mute;
  unsigned press = buttons & ~last; last = buttons; if (!me && !talk) pauseSoon = 0; const bool pauseNow = pauseSoon && play && --pauseSoon == 0;
  static float px_ = 720, py_ = 405; static int pick; if (!ask) pick = 0;
  if (any(PUZZLE)) {                                                  // the letter puzzle: stick or D-pad moves the pointer, CROSS (or R) held drags a letter, CIRCLE leaves
    float vx = moving ? sx / 128 * 9 : 0, vy = moving ? sy / 128 * 9 : 0; vx += 5 * (b(P_RIGHT) - b(P_LEFT)); vy += 5 * (b(P_DOWN) - b(P_UP));
    in.mx = px_ = std::min(1439.0f, std::max(0.0f, px_ + vx)); in.my = py_ = std::min(809.0f, std::max(0.0f, py_ + vy)); in.button[1] = b(P_CROSS) || b(P_R); in.key[27] = b(P_CIRCLE); return;
  } px_ = 720; py_ = 405;
  if (!play) {
    if (me && !ask) in.mx = std::nearbyint(720 + 300 * std::cos(aim / 57.29578f)), in.my = std::nearbyint(405 - 300 * std::sin(aim / 57.29578f));      // he goes on looking where he looked: with the pointer on him he would turn to the right in every talk
    in.key['W'] = U || b(P_UP); in.key['S'] = D || b(P_DOWN); in.key['A'] = L || b(P_LEFT); in.key['D'] = R_ || b(P_RIGHT); bool ok = b(P_CROSS) || b(P_START);
    in.key[13] = ok; if (!paused && !any(LEVELS)) in.button[1] = ok; if (talk) { in.key[32] = ok; in.button[2] = b(P_L); } if (ask) { if (in.key['W']) pick = 0; if (in.key['S']) pick = 1; in.my = pick ? 710 : 650; }      // the two questions in the last talk go by the pointer's height
    in.key[27] = b(P_CIRCLE); if (dead || b(P_SELECT)) in.key['R'] = ok || b(P_SELECT) || b(P_R); return;
  }
  bool fighter = me->object_index == MOUSE, biker = me->object_index == BIKER; const char* look = me->sprite_index >= 0 ? NAMES_sprite[(int)me->sprite_index] : ""; bool gun = false; for (auto* g : {"M16", "Shotgun", "DoubleBarrel", "Silence", "Uzi", "MP5", "Magnum", "Scorpion"}) gun |= strstr(look, g) != nullptr; bool loaded = gun && T(me->v_ammo);
  auto sees = [&](Instance* i) { return !T(collision_line(me, me, me->x, me->y, i->x, i->y, (float)SOLID, 0, 0)); };
  auto each = [&](auto f) { for (int k = 0; k < (biker ? 8 : 6); k++) for (auto* i : rt_group((float)ENEMY[k])) if (!i->dead && i->active) f(i); };
  auto aims = [&](auto f) { each(f); for (auto* i : rt_group((float)SWAT)) if (!i->dead && i->active) f(i); for (auto* i : rt_group((float)PRISONER)) if (!i->dead && i->active && (float)i->v_state >= 2) f(i); for (int o : FAT) for (auto* i : rt_group((float)o)) if (!i->dead && i->active && i->sprite_index >= 0 && !strstr(NAMES_sprite[(int)i->sprite_index], "Die") && !strstr(NAMES_sprite[(int)i->sprite_index], "Decap")) f(i); };
  in.key['W'] = U; in.key['S'] = D; in.key['A'] = L; in.key['D'] = R_;
  if (S.full && moving && (fighter || biker) && !(eq(G.v_maskindex.num(), 20) && T(G.v_maskon))) {      // the game only knows keys: the weaker direction's keys go on and off so that its speed is right on average. Never faster than with keys alone; near the 8 directions these are kept, so walls and doors feel the same
    static float ex, ey; float a = std::atan2(-sy, sx), off = std::fabs(turn(a * 57.29578f, oct * 45.0f)); if (off > 8) {
      float c = std::cos(a), s = -std::sin(a), ac = std::fabs(c), as = std::fabs(s), top = me->v_myspeed.get(0); if (top < 1) top = 3; float k = std::min(top / std::max(ac, as), (top + 2) / (ac + as)), vx = me->x - me->xprevious, vy = me->y - me->yprevious;
      if (ac > as) { in.key['D'] = c > 0; in.key['A'] = c < 0; float sg = s < 0 ? -1 : 1; ey = std::min(1.5f, std::max(-1.5f, ey + as * k - vy * sg)); bool on = ey > 0; in.key['S'] = on && s > 0; in.key['W'] = on && s < 0; ex = 0; }
      else { in.key['S'] = s > 0; in.key['W'] = s < 0; float sg = c < 0 ? -1 : 1; ex = std::min(1.5f, std::max(-1.5f, ex + ac * k - vx * sg)); bool on = ex > 0; in.key['D'] = on && c > 0; in.key['A'] = on && c < 0; ey = 0; }
    } else ex = ey = 0;
  }
  in.key[16] = b(P_LEFT); in.key[27] = b(P_START) || pauseNow; in.key['R'] = b(P_SELECT) || (dead && b(P_CROSS));      // the game asks whether the player is dead
  // ---- aim
  int ax = b(P_CIRCLE) - b(P_SQUARE), ay = b(P_TRIANGLE) - b(P_CROSS); static int px, py, held; if (ax && ay || !ax && !ay || !(px && py) || ++held > 4) px = ax, py = ay, held = 0;      // letting go of a diagonal: the two buttons never leave together, so the first 4 steps keep it
  bool face = ax || ay, frozen = !face && S.hold && b(P_L); static bool kept; kept = face || (kept && owed);      // kept: a shot still owed goes where the face buttons aimed, not where the stick walks
  float want = aim; if (face) want = std::atan2((float)py, (float)px) * 57.29578f; else if (moving && !frozen && !kept) want = std::atan2(-sy, sx) * 57.29578f;
  float d = std::fmod(want - aim + 540, 360.0f) - 180; aim += face || (S.snap && std::fabs(d) >= S.snap) ? d : d * .4f;
  float shown = aim; static Instance* bent; float cone = kept ? S.assist : b(P_R) || owed || frozen ? S.nub : 0;
  if (cone > 0) {      // the enemy nearest to the player's own direction; the one already aimed at keeps a small lead, so the aim does not jump between two
    std::pair<float, Instance*> v[24]; int n = 0; float vx = R.view_xview[0], vy = R.view_yview[0], vw = R.view_wview[0], vh = R.view_hview[0];
    aims([&](Instance* i) { if (n == 24 || i->x < vx - 8 || i->y < vy - 8 || i->x > vx + vw + 8 || i->y > vy + vh + 8) return; float x = i->x - me->x, y = i->y - me->y, r = std::sqrt(x * x + y * y), off = std::fabs(turn(std::atan2(-y, x) * 57.29578f, aim)), reach = cone + (r < 60 ? 10 : 0) + (i == bent ? 4 : 0); if (off <= reach) v[n++] = {off / cone + r / 250 - (i == bent ? .3f : 0), i}; });
    std::sort(v, v + n, [](auto& a, auto& b) { return a.first < b.first; }); bent = nullptr; for (int k = 0; k < n && k < 4 && !bent; k++) if (sees(v[k].second)) bent = v[k].second; if (bent) shown = std::atan2(me->y - bent->y, bent->x - me->x) * 57.29578f;
  } else bent = nullptr;
  in.mx = std::nearbyint(720 + 300 * std::cos(shown / 57.29578f)); in.my = std::nearbyint(405 - 300 * std::sin(shown / 57.29578f));
  auto aimAt = [&](Instance* t) { if (R.view_wview[0] > 0) { in.mx = std::nearbyint(720 + (t->x - me->x) * DISPLAY_W / R.view_wview[0]); in.my = std::nearbyint(405 + (t->y - me->y) * DISPLAY_H / R.view_hview[0]); } };
  if (!S.lock) {
    bool lock = b(P_UP); if (lock) {                            // lock-on: put the pointer on the enemy nearest to where we aim
      Instance* t = nullptr; float best = 1e9f; aims([&](Instance* i) { float x = i->x - me->x, y = i->y - me->y, r = std::sqrt(x * x + y * y), off = std::fabs(std::fmod(std::atan2(-y, x) * 57.29578f - aim + 900, 360.0f) - 180), s = r * (1 + off / 90); if (r < 260 && s < best) best = s, t = i; });
      if (t) aimAt(t); in.button[3] = lock;
    }
  } else {                                                      // a tap on UP locks and lets go (so does a target that is off the screen: face buttons and stick did nothing any more); a face button moves on to the next enemy in its direction
    bool there = false; if (locked) aims([&](Instance* i) { there |= i == locked && point_distance(i->x, i->y, me->x, me->y) < 320; }); if (!there) locked = nullptr; auto find = [&](float dir, float wide, Instance* not_) { Instance* t = nullptr; float best = 1e9f; aims([&](Instance* i) { float x = i->x - me->x, y = i->y - me->y, r = std::sqrt(x * x + y * y), off = std::fabs(turn(std::atan2(-y, x) * 57.29578f, dir)), s = r * (1 + off / 45); if (i != not_ && r < 280 && off <= wide && s < best && sees(i)) best = s, t = i; }); return t; };
    if (press & P_UP) locked = locked ? nullptr : find(aim, 180, nullptr); else if (locked && face && press & 0xf000) if (Instance* t = find(want, 50, nullptr)) locked = t;
    if (locked) { aimAt(locked); shown = aim = std::atan2(me->y - locked->y, locked->x - me->x) * 57.29578f; }
  }
  // ---- buttons
  bool fire = b(P_R) || owed; static int fireWait; static bool fired; if (!fire) fired = false, fireWait = 0;
  bool ready = !(me->v_reload > 0), over = false;      // over: standing on a downed enemy, by the game's own measures (scrKillShield, objECrawl)
  if (S.finish && (fighter || biker) && !loaded) { for (auto* i : rt_group((float)DOWNED)) if (!i->dead && std::fabs(i->x - me->x) < 28 && std::fabs(i->y - me->y) < 28) over = true; for (auto* i : rt_group((float)CRAWL)) if (!i->dead && point_distance(i->x, i->y, me->x, me->y) < 11) over = true; for (auto* i : rt_group((float)HOBO)) if (!i->dead && std::fabs(i->x - me->x) < 22 && std::fabs(i->y - me->y) < 22) over = true;
    if (over) each([&](Instance* i) { if (over && point_distance(i->x, i->y, me->x, me->y) < S.finish && sees(i)) over = false; }); }
  static bool fin, byDown; if (press & P_R) byDown = false, fin = over, finWait = over ? std::max(S.keep, 1) : finWait; if (!fire) fin = false; if (fin) fire = false; if (finWait > 0 && !over && !byDown) finWait = 0;
  if (S.wait && fire && !fired && loaded) { if (std::fabs(turn(me->v_dir, shown)) > 6 && fireWait < S.wait) fireWait++, fire = false, owed = true; } if (fire) fired = true, owed = false;      // owed: let go of before the shot came
  in.button[1] = fire;
  if (press & P_DOWN && S.keep) finWait = S.keep, byDown = true; in.key[32] = S.keep ? false : b(P_DOWN) || (finWait && over); if (finWait > 0) { finWait--; if (ready) in.key[32] = !before.key[32]; if (in.key[32]) finWait = 0; }
  if ((b(P_DOWN) || (fin && over)) && S.keep && !finWait) in.key[32] = true;      // still held: crawling enemies ask for a held key
  if (!S.hold) in.button[2] = b(P_L);
  else {                                                        // the game acts when its button is let go (the biker's knife: when it goes down). An attack in these two steps would forbid it: with R held nothing was ever thrown
    if (b(P_L)) lHeld++; else { if (lHeld && lHeld <= S.hold) lWait = std::max(S.keep, 2); lHeld = 0; } if (lHeld > S.hold) in.key[16] = true;
    if (lSent) lSent = in.button[1] = false; else if (lWait > 0) { lWait--; if (ready) in.button[2] = lSent = true, lWait = 0, in.button[1] = false; }
  }
}
