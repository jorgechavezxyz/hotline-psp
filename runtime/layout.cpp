// The button layouts the player can choose on the Controls page, and what each one calls its buttons. Everything that names a button asks here (prompt("...") in tools/project.py): the page, the tutorial, the hints during play
#include "engine.h"
#include "layout.h"
#include <map>
int padLayout = CLASSIC, padAssist = 0;      // recordings and tests start like this; the PSP starts with MODERN and the assist (psp_main.cpp)
// the button pictures, characters of tools/psp_art.py
#define X_ "\1"
#define O_ "\2"
#define L_ "\5"
#define R_ "\6"
#define UP_ "\7"
#define DOWN_ "\x08"
#define LEFT_ "\x0e"
#define NUB_ "\x0f"
#define PAD_ "\x10"
#define NUP_ "\x11"
#define NDOWN_ "\x12"
#define NLEFT_ "\x13"
struct Word { const char *key, *say[LAYOUTS]; };      // CLASSIC, MODERN, DPAD
static const Word WORDS[] = {
  {"name", {"Classic", "Modern", "D-Pad"}},
  {"walk", {NUB_, NUB_, PAD_}}, {"walkword", {"the stick", "the stick", "the D-pad"}},
  {"attack", {R_, R_, R_}},
  {"pick", {L_, "Tap " L_, "Tap " L_}}, {"Pick", {"Press " L_, "Tap " L_, "Tap " L_}}, {"pickdo", {"press " L_, "tap " L_, "tap " L_}}, {"pickby", {"By pressing", "By tapping", "By tapping"}},      // the last three: inside a sentence
  {"look", {LEFT_, "Hold " L_, "Hold " L_}}, {"lookdo", {"Use " LEFT_, "Hold " L_, "Hold " L_}},
  {"lock", {UP_, "Tap " UP_, "Tap " NUP_}}, {"lockpage", {"Hold " UP_, "Tap " UP_, "Tap " NUP_}}, {"lockdo", {"press " UP_, "tap " UP_, "tap " NUP_}},
  {"finish", {DOWN_, R_ " or " DOWN_, R_ " or " NDOWN_}},      // R shoots when the gun is loaded
  {"shield", {DOWN_, DOWN_, NDOWN_}},
};
Str prompt(const Str& k) {
  if (!strcmp(k.c(), "assist")) return Str::copy(padAssist ? "On" : "Off");
  for (auto& w : WORDS) if (!strcmp(w.key, k.c())) return Str::copy(w.say[padLayout]); rt_warn("no such prompt"); return Str("?");
}
float layout_now() { return padLayout; }
float layout_set(float l, float a) {      // chosen on the page: kept with the progress
  padLayout = ((int)l % LAYOUTS + LAYOUTS) % LAYOUTS; padAssist = a > 0; files["layout.dat"] = std::string(1, '0' + padLayout) + char('0' + padAssist); filesVer++; return 0;
}
float layout_assist() { return padAssist; }
bool layoutSaved() { auto f = files.find("layout.dat"); if (f == files.end() || f->second.size() < 2) return false; int l = f->second[0] - '0', a = f->second[1] - '0'; if (l < 0 || l >= LAYOUTS || a < 0 || a > 1) return false; padLayout = l; padAssist = a; return true; }
