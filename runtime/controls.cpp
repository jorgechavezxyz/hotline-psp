// Custom button bindings, saved control presets and the in-game editor helpers.
#include "controls.h"
#include "lang.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
static const unsigned ALL_BUTTONS =
    P_SELECT | P_START | P_UP | P_RIGHT | P_DOWN | P_LEFT | P_L | P_R | P_TRIANGLE | P_CIRCLE | P_CROSS | P_SQUARE;
static const char* const ACTIONS[ACT_COUNT] = {"fire",   "pick",     "look",     "lock",     "finish",
                                               "aim_up", "aim_down", "aim_left", "aim_right"};
static const struct {
  const char* name;
  unsigned mask;
} BUTTONS[BTN_COUNT] = {
    {"up", P_UP},       {"down", P_DOWN},     {"left", P_LEFT},         {"right", P_RIGHT},
    {"l", P_L},         {"r", P_R},           {"triangle", P_TRIANGLE}, {"circle", P_CIRCLE},
    {"cross", P_CROSS}, {"square", P_SQUARE}, {"start", P_START},       {"select", P_SELECT},
};
// ---- presets: 3 built in plus CUSTOM_MAX slots made in the editor, stored in files["controls.dat"]
// controls.dat layout:
//   HMCONTROLS2
//   custom <slot> <base-layout>          one line for each created preset
//   bind <layout-or-preset> <action> <hex mask>   action masks that differ from its base preset
enum { PRESET_TOTAL = LAYOUTS + CUSTOM_MAX };
struct CustomPreset {
  bool used = false;
  int base = MODERN;
  std::string name;
};
static CustomPreset custom[CUSTOM_MAX];
static int renameSlot = -1;
static bool overrideHas[PRESET_TOTAL][ACT_COUNT];
static unsigned overrideMask[PRESET_TOTAL][ACT_COUNT];
static std::string cleanPresetName(const char* s) {
  std::string o;
  const char* p = s ? s : "";
  int n = 0;
  while (*p) {
    const char* q = p;
    int c = utf8Decode(p);
    if (c == '\n' || c == '\r' || c == '\t')
      c = ' ';
    if (c >= 32 && c != 127 && n < 24) {
      o.append(q, p - q);
      n++;
    }
  }
  size_t a = 0, b = o.size();
  while (a < b && o[a] == ' ')
    a++;
  while (b > a && o[b - 1] == ' ')
    b--;
  return o.substr(a, b - a);
}
static Scheme baseScheme(int layout, bool assist) {
  Scheme s;
  if (layout == MODERN || layout == DPAD) { // the PSP demo's main preset, and the same with the D-pad and stick changed
                                            // over for players who walk with the D-pad: stick walks and D-pad aims in
                                            // Modern; D-pad walks and stick aims in D-pad. Cross executes/interacts;
                                            // Circle skips; Square holds the aim; Triangle locks; L picks up/throws;
                                            // R attacks
    s.iso = 1;
    s.btnFire = P_R;
    s.btnPick = P_L;
    s.btnLock = P_TRIANGLE;
    s.btnFinish = P_CROSS;
    s.btnLook = P_SQUARE;
    s.btnSkip = P_CIRCLE;
    s.aimL = s.aimR = s.aimU = s.aimD = 0;
    s.wait = 0;
    s.snap = 0;
    s.keep = 0;
    s.finish = 0;
    s.hold = 0;
    s.lock = 1;
    s.full = 1;
    s.rest = 34;
    if (layout == DPAD)
      s.swap = 1;
    if (assist)
      s.assist = 24, s.nub = 14;
  } else if (assist)
    s.assist = 24, s.nub = 14, s.wait = 4, s.snap = 60; // Classic, the first scheme
  return s;
}
static unsigned actionGet(const Scheme& s, int action) {
  switch (action) {
  case ACT_FIRE:
    return s.btnFire;
  case ACT_PICK:
    return s.btnPick;
  case ACT_LOOK:
    return s.btnLook;
  case ACT_LOCK:
    return s.btnLock;
  case ACT_FINISH:
    return s.btnFinish;
  case ACT_AIM_UP:
    return s.aimU;
  case ACT_AIM_DOWN:
    return s.aimD;
  case ACT_AIM_LEFT:
    return s.aimL;
  case ACT_AIM_RIGHT:
    return s.aimR;
  default:
    return 0;
  }
}
static void actionSet(Scheme& s, int action, unsigned mask) {
  mask &= ALL_BUTTONS;
  switch (action) {
  case ACT_FIRE:
    s.btnFire = mask;
    break;
  case ACT_PICK:
    s.btnPick = mask;
    break;
  case ACT_LOOK:
    s.btnLook = mask;
    break;
  case ACT_LOCK:
    s.btnLock = mask;
    break;
  case ACT_FINISH:
    s.btnFinish = mask;
    break;
  case ACT_AIM_UP:
    s.aimU = mask;
    break;
  case ACT_AIM_DOWN:
    s.aimD = mask;
    break;
  case ACT_AIM_LEFT:
    s.aimL = mask;
    break;
  case ACT_AIM_RIGHT:
    s.aimR = mask;
    break;
  }
}
int layoutBase(int layout) {
  int slot = layout - LAYOUTS;
  if (slot >= 0 && slot < CUSTOM_MAX && custom[slot].used)
    return custom[slot].base;
  return layout >= 0 && layout < LAYOUTS ? layout : MODERN;
}
bool layoutCustom(int layout) {
  int slot = layout - LAYOUTS;
  return slot >= 0 && slot < CUSTOM_MAX && custom[slot].used;
}
const char* layoutCustomName(int layout) {
  int slot = layout - LAYOUTS;
  return slot >= 0 && slot < CUSTOM_MAX && custom[slot].used && !custom[slot].name.empty() ? custom[slot].name.c_str()
                                                                                           : nullptr;
}
int layoutNext(int from, int dir) {
  int step = dir < 0 ? -1 : 1;
  for (int k = 1; k <= PRESET_TOTAL; k++) {
    int j = ((from + step * k) % PRESET_TOTAL + PRESET_TOTAL) % PRESET_TOTAL;
    if (j < LAYOUTS || layoutCustom(j))
      return j;
  }
  return from;
}
Scheme schemeOf(int layout, bool assist) {
  int base = layoutBase(layout);
  Scheme s = baseScheme(base, assist);
  if (s.iso) {
    bool stick = ((s.swap != 0) != (padStick != 0));
    s.swap = stick ? 1 : 0;
    s.stick = stick ? 1 : 0;
  } else
    s.stick = padStick != 0;
  if (layout >= 0 && layout < PRESET_TOTAL)
    for (int a = 0; a < ACT_COUNT; a++)
      if (overrideHas[layout][a])
        actionSet(s, a, overrideMask[layout][a]);
  return s;
}
// ---- keeping presets and bindings with the save
void controlsLoad() {
  for (auto& c : custom)
    c = CustomPreset();
  memset(overrideHas, 0, sizeof overrideHas);
  memset(overrideMask, 0, sizeof overrideMask);
  auto f = files.find("controls.dat");
  if (f == files.end())
    return;
  const std::string& text = f->second;
  bool header = false;
  std::string names[CUSTOM_MAX];
  for (size_t at = 0; at < text.size();) {
    size_t nl = text.find('\n', at);
    std::string line = text.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
    at = nl == std::string::npos ? text.size() : nl + 1;
    if (line.size() >= 256)
      continue;
    if (!header) {
      if (line == "HMCONTROLS2")
        header = true;
      continue;
    }
    if (line.compare(0, 5, "name ") == 0) {
      char* e = nullptr;
      long slot = strtol(line.c_str() + 5, &e, 10);
      if (e != line.c_str() + 5 && slot >= 0 && slot < CUSTOM_MAX) {
        while (*e == ' ' || *e == '\t')
          e++;
        names[slot] = cleanPresetName(e);
      }
      continue;
    }
    char kind[16];
    int id = -1, a = -1;
    if (sscanf(line.c_str(), "%15s %d %d", kind, &id, &a) != 3)
      continue;
    if (!strcmp(kind, "custom")) {
      if (id >= 0 && id < CUSTOM_MAX && a >= 0 && a < LAYOUTS)
        custom[id] = {true, a, ""};
    } else if (!strcmp(kind, "bind")) {
      unsigned mask = 0;
      if (sscanf(line.c_str(), "bind %d %d %x", &id, &a, &mask) == 3 && id >= CLASSIC && id < PRESET_TOTAL && a >= 0 &&
          a < ACT_COUNT) {
        overrideHas[id][a] = true;
        overrideMask[id][a] = mask & ALL_BUTTONS;
      }
    }
  }
  for (int i = 0; i < CUSTOM_MAX; i++)
    if (custom[i].used)
      custom[i].name = names[i];
}
void controlsSave() {
  int cur = padLayout;
  if (cur >= 0 && cur < PRESET_TOTAL) {
    Scheme base = baseScheme(layoutBase(cur), false);
    for (int a = 0; a < ACT_COUNT; a++) {
      unsigned m = actionGet(scheme, a), preset = actionGet(base, a);
      if (m != preset)
        overrideHas[cur][a] = true, overrideMask[cur][a] = m & ALL_BUTTONS;
      else
        overrideHas[cur][a] = false;
    }
  }
  std::string out = "HMCONTROLS2\n";
  bool any = false;
  for (int i = 0; i < CUSTOM_MAX; i++)
    if (custom[i].used) {
      char line[64];
      snprintf(line, sizeof line, "custom %d %d\n", i, custom[i].base);
      out += line;
      any = true;
      if (!custom[i].name.empty())
        out += "name " + std::to_string(i) + " " + custom[i].name + "\n";
    }
  for (int l = 0; l < PRESET_TOTAL; l++)
    if (l < LAYOUTS || layoutCustom(l)) {
      Scheme base = baseScheme(layoutBase(l), false);
      for (int a = 0; a < ACT_COUNT; a++)
        if (overrideHas[l][a]) {
          unsigned m = overrideMask[l][a] & ALL_BUTTONS;
          if (m == actionGet(base, a)) {
            overrideHas[l][a] = false;
            continue;
          }
          char line[64];
          snprintf(line, sizeof line, "bind %d %d %x\n", l, a, m);
          out += line;
          any = true;
        }
    }
  auto old = files.find("controls.dat");
  bool was = old != files.end();
  if (any) {
    if (!was || old->second != out) {
      files["controls.dat"] = out;
      filesVer++;
    }
  } else if (was) {
    files.erase("controls.dat");
    filesVer++;
  }
}
void controlsReset() {
  Scheme base = baseScheme(layoutBase(padLayout), padAssist);
  for (int a = 0; a < ACT_COUNT; a++)
    actionSet(scheme, a, actionGet(base, a));
  if (padLayout >= 0 && padLayout < PRESET_TOTAL)
    for (int a = 0; a < ACT_COUNT; a++)
      overrideHas[padLayout][a] = false;
  controlsSave();
}
// ---- GML entry points of the Controls page editor
unsigned schemeActionGet(int action) {
  return actionGet(scheme, action);
}
void schemeActionSet(int action, unsigned mask) {
  actionSet(scheme, action, mask);
}
unsigned schemeButtonMask(int button) {
  return button >= 0 && button < BTN_COUNT ? BUTTONS[button].mask : 0;
}
Str bind_button_name(float button) {
  return layoutButtonText(schemeButtonMask((int)button));
}
Str bind_label(float action) {
  return layoutButtonText(schemeActionGet((int)action));
}
float bind_has(float action, float button) {
  return (schemeActionGet((int)action) & schemeButtonMask((int)button)) ? 1.0f : 0.0f;
}
float bind_toggle(float action, float button) {
  int a = (int)action;
  if (a < 0 || a >= ACT_COUNT)
    return 0;
  schemeActionSet(a, schemeActionGet(a) ^ schemeButtonMask((int)button));
  controlsSave();
  return (float)schemeActionGet(a);
}
float bind_clear(float action) {
  int a = (int)action;
  if (a < 0 || a >= ACT_COUNT)
    return 0;
  schemeActionSet(a, 0);
  controlsSave();
  return 0;
}
float bind_reset() {
  controlsReset();
  return 0;
}
float bind_newpreset() {
  int slot = -1;
  for (int i = 0; i < CUSTOM_MAX; i++)
    if (!custom[i].used) {
      slot = i;
      break;
    }
  if (slot < 0)
    return -1;
  custom[slot] = {true, layoutBase(padLayout), ""};
  int layout = LAYOUTS + slot;
  for (int a = 0; a < ACT_COUNT; a++)
    overrideHas[layout][a] = false;
  padLayout = layout;
  controlsSave();
  layoutWrite();
  return (float)layout;
}
float bind_deletepreset() {
  int layout = padLayout, slot = layout - LAYOUTS;
  if (slot < 0 || slot >= CUSTOM_MAX || !custom[slot].used)
    return -1;
  int base = layoutBase(layout); // before the slot forgets what it was made from
  custom[slot] = CustomPreset();
  for (int a = 0; a < ACT_COUNT; a++)
    overrideHas[layout][a] = false, overrideMask[layout][a] = 0;
  padLayout = base;
  scheme = schemeOf(padLayout, padAssist);
  controlsSave();
  layoutWrite();
  return (float)padLayout;
}
float bind_setname(const Str& name) {
  int slot = padLayout - LAYOUTS;
  if (slot < 0 || slot >= CUSTOM_MAX || !custom[slot].used)
    return 0;
  custom[slot].name = cleanPresetName(name.c());
  controlsSave();
  return 1;
}
float bind_rename() {
  int slot = padLayout - LAYOUTS;
  if (slot < 0 || slot >= CUSTOM_MAX || !custom[slot].used)
    return 0;
  renameSlot = slot;
  return 1;
}
bool presetRenameWanted(int& slot) {
  if (renameSlot < 0)
    return false;
  slot = renameSlot;
  return true;
}
std::string presetRenameInitial(int slot) {
  if (slot >= 0 && slot < CUSTOM_MAX && custom[slot].used && !custom[slot].name.empty())
    return custom[slot].name;
  if (slot >= 0 && slot < CUSTOM_MAX && custom[slot].used)
    return std::string(layoutPresetName(LAYOUTS + slot).c());
  return {};
}
void presetRenameDone(int slot, const char* name) {
  if (name && slot >= 0 && slot < CUSTOM_MAX && custom[slot].used) {
    custom[slot].name = cleanPresetName(name);
    controlsSave();
  }
  renameSlot = -1;
}
void presetRenameCancel() {
  renameSlot = -1;
}
