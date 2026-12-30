// Steam achievements: definitions and localizations (data/ach), unlocked flags and progress stats (achv.dat in
// save.dat), the in-game "achievement unlocked" pop-up and the Achievements page of the title menu.
#include "engine.h"
#include "gfx.h"
#include "lang.h"
#include "layout.h"
#include "sound.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
struct Ach {
  std::string api;
  bool hidden;
  bool progress;
  int stat; // index into STATS
  int max;
  std::string name[9];
  std::string desc[9];
};
struct Toast {
  int index;
};
const char* const STAT_NAMES[5] = {"Windows", "Dogs", "Deaths", "Kills", "Car"};

std::vector<Ach> achs;
uint8_t* achData;
int iconBase = -1;
int achLang = 0;
uint64_t unlockedBits;
int statNow[5];
bool stateReady;
bool dirty;
bool screenOpen;
bool screenClosing;
bool justOpened;
int screenSel, screenTop, screenAge, screenFade;
std::vector<int> toastQueue;
int toastCur = -1, toastAge, toastSerial;
bool toastPinged;

int rgb(int r, int g, int b) {
  return (r & 255) | (g & 255) << 8 | (b & 255) << 16;
}
// The original English menu/feature fonts have deliberately uneven cap and digit heights; the game's
// international font variants have uniform caps/digits. Use them for this page in every non-Japanese
// language (English included) while body text keeps its native small font.
int achFont(int fontId) {
  if (fontId == r_fntMenu || fontId == r_fntFeats)
    return langFontIntl(fontId);
  return langFont(fontId);
}
void rect(float x1, float y1, float x2, float y2, int col, float al) {
  draw_set_alpha(al);
  draw_set_color((float)col);
  draw_rectangle(x1, y1, x2, y2, 0);
  draw_set_alpha(1);
}
void rectGrad(float x1, float y1, float x2, float y2, int tl, int tr, int br, int bl, float al) {
  draw_set_alpha(al);
  draw_rectangle_color(x1, y1, x2, y2, (float)tl, (float)tr, (float)br, (float)bl, 0);
  draw_set_alpha(1);
}
void lineW(float x1, float y1, float x2, float y2, int col, float al, float w = 2.0f) {
  draw_set_alpha(al);
  draw_line_width_color(x1, y1, x2, y2, w, (float)col, (float)col);
  draw_set_alpha(1);
}
void txtGrad4(int fontId, float x, float y, const char* s, int tl, int tr, int br, int bl, float al, int hAlign = 0,
              int vAlign = 0) {
  if (!s || !*s)
    return;
  draw_set_font((float)achFont(fontId));
  draw_set_alpha(al);
  draw_set_halign((float)hAlign);
  draw_set_valign((float)vAlign);
  draw_text_color(x, y, Str::borrow(s), (float)tl, (float)tr, (float)br, (float)bl, al);
  draw_set_alpha(1);
}
void txt(int fontId, float x, float y, const char* s, int col, float al, int hAlign = 0, int vAlign = 0) {
  if (!s || !*s)
    return;
  draw_set_font((float)achFont(fontId));
  draw_set_color((float)col);
  draw_set_alpha(al);
  draw_set_halign((float)hAlign);
  draw_set_valign((float)vAlign);
  draw_text(x, y, Str::borrow(s));
  draw_set_alpha(1);
}
void txtShadow(int fontId, float x, float y, const char* s, int col, float al, int hAlign = 0) {
  txt(fontId, x + 1, y + 1, s, rgb(0, 0, 0), al * 0.7f, hAlign);
  txt(fontId, x, y, s, col, al, hAlign);
}
void txtWarm(int fontId, float x, float y, const char* s, int col, float al, int hAlign = 0, int vAlign = 0) {
  txt(fontId, x + 2, y + 2, s, rgb(16, 1, 2), al * 0.8f, hAlign, vAlign);
  txt(fontId, x + 1, y + 1, s, rgb(112, 26, 4), al * 0.95f, hAlign, vAlign);
  txt(fontId, x, y, s, col, al, hAlign, vAlign);
}
bool textInk(int fontId, const char* s, int& top, int& bot) {
  int id = achFont(fontId);
  if (id < 0 || id >= (int)fonts.size() || !s)
    return false;
  Font* f = &fonts[id];
  top = 1 << 20;
  bot = -(1 << 20);
  for (const char* p = s; *p;) {
    int cp = utf8Decode(p);
    if (cp <= 32)
      continue;
    Glyph* g = fontGlyph(f, cp);
    if (!g || !g->w || !g->h || g->inkBot <= g->inkTop)
      continue;
    top = std::min(top, g->inkTop);
    bot = std::max(bot, g->inkBot);
  }
  if (bot <= top) {
    top = 0;
    bot = f->height;
    return true;
  }
  return true;
}
int textVisualH(int fontId, const char* s) {
  int top, bot;
  return textInk(fontId, s, top, bot) ? bot - top : 0;
}
int topForCenter(int fontId, const char* s, float centerY) {
  int top, bot;
  if (!textInk(fontId, s, top, bot))
    return (int)std::lround(centerY);
  return (int)std::lround(centerY - (top + bot - 1) * 0.5f);
}

// "got / total" in the header: digits from the uniform international feature font, and a pixel slash
// spanning the same ink height so the separator does not tower over the digits.
void drawCountPass(int xRight, float centerY, int got, int total, int col, float al) {
  const int fid = achFont(r_fntFeats);
  char ls[16], rs[16];
  snprintf(ls, sizeof ls, "%d", got);
  snprintf(rs, sizeof rs, "%d", total);
  int top, bot, t2, b2;
  if (!textInk(r_fntFeats, ls, top, bot))
    return;
  if (textInk(r_fntFeats, rs, t2, b2)) {
    top = std::min(top, t2);
    bot = std::max(bot, b2);
  }
  int wl = (int)gfxTextWidth(fid, ls), wr = (int)gfxTextWidth(fid, rs);
  int gap = 5, sw = 5;
  int totalW = wl + gap + sw + gap + wr;
  int x0 = xRight - totalW;
  int y = (int)std::lround(centerY - (top + bot - 1) * 0.5f);
  txt(r_fntFeats, (float)x0, (float)y, ls, col, al, 0);
  txt(r_fntFeats, (float)(x0 + wl + gap + sw + gap), (float)y, rs, col, al, 0);
  int h = bot - top;
  int sx = x0 + wl + gap;
  for (int i = 0; i < h; i++) {
    int xx = sx + (h - 1 - i) * (sw - 1) / std::max(1, h - 1);
    rect((float)xx, (float)(y + top + i), (float)(xx + 1), (float)(y + top + i), col, al);
  }
}
std::string trim(std::string s) {
  size_t a = 0, b = s.size();
  while (a < b && s[a] == ' ')
    a++;
  while (b > a && s[b - 1] == ' ')
    b--;
  return s.substr(a, b - a);
}
int cpLen(const char* p) {
  const char* q = p;
  utf8Decode(q);
  return (int)(q - p);
}
std::vector<std::string> wrap(const std::string& s, int fontId, int maxW, int maxLines) {
  std::vector<std::string> lines;
  std::string line;
  const int fid = achFont(fontId);
  auto fits = [&](const std::string& t) {
    return gfxTextWidth(fid, t.c_str()) <= (float)maxW;
  };
  auto emit = [&]() {
    lines.push_back(trim(line));
    line.clear();
  };
  for (const char* p = s.c_str(); *p;) {
    const char* q = p;
    int cp = utf8Decode(p);
    if (cp == '\r')
      continue;
    if (cp == '\n') {
      emit();
      continue;
    }
    std::string ch(q, (size_t)(p - q));
    if (cp == ' ') {
      if (line.empty())
        continue;
      if (!fits(line + " "))
        emit(); // end the line instead of starting the next word without its space
      else
        line += ch;
      continue;
    }
    if (!line.empty() && !fits(line + ch)) {
      size_t sp = line.find_last_of(' ');
      if (sp != std::string::npos) {
        std::string head = trim(line.substr(0, sp));
        std::string tail = trim(line.substr(sp + 1));
        if (!head.empty())
          lines.push_back(head);
        line = tail;
      } else {
        emit();
      }
      if (line.empty())
        line = ch;
      else if (fits(line + ch))
        line += ch;
      else {
        emit();
        line = ch;
      }
    } else {
      line += ch;
    }
  }
  if (!line.empty())
    lines.push_back(trim(line));
  if (maxLines > 0 && (int)lines.size() > maxLines) {
    lines.resize(maxLines);
    std::string& last = lines.back();
    std::string dots = "...";
    while (!last.empty() && gfxTextWidth(fid, (last + dots).c_str()) > (float)maxW) {
      size_t k = last.size();
      if (k == 0)
        break;
      k--;
      while (k > 0 && ((unsigned char)last[k] & 0xC0) == 0x80)
        k--;
      last.resize(k);
    }
    last = trim(last) + dots;
  }
  return lines;
}
bool wordTooWide(const char* s, int fontId, int maxW) {
  const int fid = achFont(fontId);
  for (const char* p = s; *p;) {
    while (*p == ' ')
      p++;
    const char* q = p;
    while (*q && *q != ' ')
      q++;
    if (q > p) {
      std::string w(p, (size_t)(q - p));
      if (gfxTextWidth(fid, w.c_str()) > (float)maxW)
        return true;
    }
    p = q;
  }
  return false;
}
int langSlot() {
  const char* c = langCode(langNowIndex());
  if (!strcmp(c, "fr"))
    return 1;
  if (!strcmp(c, "pt"))
    return 2;
  if (!strcmp(c, "es"))
    return 3;
  if (!strcmp(c, "ru"))
    return 4;
  if (!strcmp(c, "de"))
    return 5;
  if (!strcmp(c, "pl"))
    return 6;
  if (!strcmp(c, "it"))
    return 7;
  if (!strcmp(c, "ja"))
    return 8;
  return 0;
}
const char* achName(const Ach& a, bool revealed) {
  if (!revealed && a.hidden)
    return layoutWord("SECRET ACHIEVEMENT");
  return a.name[achLang].c_str();
}
const char* achDesc(const Ach& a, bool revealed) {
  if (!revealed && a.hidden)
    return layoutWord("KEEP PLAYING TO UNLOCK");
  return a.desc[achLang].c_str();
}
bool checkWhore();
bool isUnlocked(int i) {
  return i >= 0 && i < (int)achs.size() && (unlockedBits >> i & 1) != 0;
}
int unlockedCount() {
  int n = 0;
  for (int i = 0; i < (int)achs.size(); i++)
    n += isUnlocked(i);
  return n;
}
int findAch(const char* api) {
  if (!api)
    return -1;
  if (!strcmp(api, "ACH_TROPHY_WHORE"))
    api = "ACH_ACHIEVEMENT_WHORE";
  for (int i = 0; i < (int)achs.size(); i++)
    if (achs[i].api == api)
      return i;
  return -1;
}
void saveState() {
  char b[160];
  snprintf(b, sizeof b, "HMA1 %08x %08x %d %d %d %d %d\n", (unsigned)(unlockedBits & 0xffffffffu),
           (unsigned)(unlockedBits >> 32), statNow[0], statNow[1], statNow[2], statNow[3], statNow[4]);
  auto it = files.find("achv.dat");
  if (it == files.end() || it->second != b) {
    files["achv.dat"] = b;
    filesVer++;
  }
  dirty = false;
}
void loadState() {
  stateReady = true;
  unlockedBits = 0;
  for (int& v : statNow)
    v = 0;
  auto it = files.find("achv.dat");
  if (it != files.end()) {
    unsigned lo = 0, hi = 0;
    int st[5] = {};
    char head[16] = {};
    if (sscanf(it->second.c_str(), "%15s %x %x %d %d %d %d %d", head, &lo, &hi, &st[0], &st[1], &st[2], &st[3],
               &st[4]) == 8 &&
        !strcmp(head, "HMA1")) {
      unlockedBits = (uint64_t)lo | (uint64_t)hi << 32;
      for (int i = 0; i < 5; i++)
        statNow[i] = st[i] < 0 ? 0 : st[i];
    }
  }
  toastQueue.clear();
  toastCur = -1;
  toastAge = 0;
  toastPinged = false;
  screenOpen = false;
  screenClosing = false;
  justOpened = false;
  screenSel = screenTop = screenAge = screenFade = 0;
  if (checkWhore())
    saveState();
}
void pushToast(int idx) {
  if (idx < 0)
    return;
  if (toastQueue.size() < 32)
    toastQueue.push_back(idx);
}
void startNextToast() {
  if (toastCur >= 0 || toastQueue.empty())
    return;
  toastCur = toastQueue.front();
  toastQueue.erase(toastQueue.begin());
  toastAge = 0;
  toastPinged = false;
  toastSerial++;
  sndPlay(0x3e000000 + (toastSerial & 0xffff) * 2, r_sndMenuAccept, false);
}
void unlockRaw(int idx, bool saveNow) {
  if (idx < 0 || isUnlocked(idx))
    return;
  unlockedBits |= (uint64_t)1 << idx;
  pushToast(idx);
  dirty = true;
  if (saveNow)
    saveState();
}
bool checkWhore() {
  int w = findAch("ACH_ACHIEVEMENT_WHORE");
  if (w < 0 || isUnlocked(w) || achs.size() < 2)
    return false;
  for (int i = 0; i < (int)achs.size(); i++)
    if (i != w && !isUnlocked(i))
      return false;
  unlockRaw(w, false);
  return true;
}
int mixCol(int a, int b, float t) {
  t = std::max(0.0f, std::min(1.0f, t));
  int r = (int)((a & 255) + ((b & 255) - (a & 255)) * t + 0.5f);
  int g = (int)((a >> 8 & 255) + ((b >> 8 & 255) - (a >> 8 & 255)) * t + 0.5f);
  int bl = (int)((a >> 16 & 255) + ((b >> 16 & 255) - (a >> 16 & 255)) * t + 0.5f);
  return rgb(r, g, bl);
}
void drawAchBackdrop(int t) {
  const int W = CANVAS_W, H = CANVAS_H;
  float d = (float)t * 0.25f;
  float w1 = 0.5f + 0.5f * std::sin(d * 1.15f);
  float w2 = 0.5f + 0.5f * std::sin(d * 1.73f + 1.1f);
  float w3 = 0.5f + 0.5f * std::sin(d * 3.12f);
  int top = mixCol(rgb(98, 8, 28), rgb(142, 25, 10), w1);
  top = mixCol(top, rgb(108, 9, 14), w2 * 0.45f);
  top = mixCol(top, rgb(126, 16, 48), w3 * 0.30f);
  int bot = mixCol(rgb(24, 1, 3), rgb(48, 4, 5), w1);
  rectGrad(0, 0, W - 1, H - 1, top, top, bot, bot, 1);
  int palmCol = mixCol(rgb(224, 122, 30), rgb(224, 66, 104), 0.5f + 0.5f * std::sin(d * 1.07f + 0.6f));
  palmCol = mixCol(palmCol, rgb(236, 184, 78), 0.25f + 0.25f * std::sin(d * 2.2f));
  const int lifespan = 322;
  draw_set_blend_mode(1);
  for (int i = 0; i < 5; i++) {
    int total = t + i * 64 + 70;
    int age = total % lifespan;
    int cycle = total / lifespan;
    float amount = 10.0f * std::pow(1.01f, (float)age);
    if (amount > 240.0f)
      continue;
    int frame = (i * 3 + cycle * 5) & 7;
    float xs = amount / 240.0f, ys = amount / 120.0f;
    float y = 190.0f - 320.0f * xs;
    float xr = (float)W * 0.5f + amount;
    float xl = (float)W * 0.5f - amount - xs * 82.0f;
    draw_sprite_general(nullptr, nullptr, (float)r_sprPalmTrees, (float)frame, 0.0f, 0.0f, 82.0f, 256.0f, xr, y, xs, ys,
                        0.0f, (float)palmCol, (float)palmCol, 0.0f, 0.0f, 1.0f);
    draw_sprite_general(nullptr, nullptr, (float)r_sprPalmTrees, (float)frame, 0.0f, 0.0f, 82.0f, 256.0f, xl, y, -xs,
                        ys, 0.0f, (float)palmCol, (float)palmCol, 0.0f, 0.0f, 1.0f);
  }
  draw_set_blend_mode(0);
}

void drawAchFadeOverlay() {
  if (!screenClosing && screenFade >= 180)
    return;
  float a = (float)screenFade;
  float rad = a * 3.14159265f / 180.0f;
  float cx = std::cos(rad), sy = std::sin(rad);
  int cAqua = rgb(0, 255, 255), cFuchsia = rgb(255, 0, 255);
  int c1 = mixCol(0, mixCol(cAqua, 0xffffff, 0.5f + 0.5f * cx), 0.5f + 0.5f * cx);
  int c2 = 0xffffff;
  if (a > 90.0f) {
    float k = std::fabs(sy);
    c2 = mixCol(0, mixCol(cFuchsia, 0xffffff, k), k);
  }
  draw_set_blend_mode(3);
  if (screenClosing)
    rectGrad(0, 0, (float)(CANVAS_W - 1), (float)(CANVAS_H - 1), c2, c1, c1, c2, 1.0f);
  else
    rectGrad(0, 0, (float)(CANVAS_W - 1), (float)(CANVAS_H - 1), c1, c2, c2, c1, 1.0f);
  draw_set_blend_mode(0);
}
void finishAchClosing() {
  for (Instance* i : rt_all())
    if (!i->dead && i->object_index == r_objTitleUpdated) {
      i->v_fade = 0.0f;
      i->v_c_amount = 0.0f;
      i->v_select = Var(0.0f);
      i->v_wait = 0.0f;
      i->v_level.set(Var(0.0f), 0);
    }
  screenOpen = false;
  screenClosing = false;
}
void drawAchievementsScreen() {
  const int W = CANVAS_W, H = CANVAS_H;
  const int total = (int)achs.size();
  const int got = unlockedCount();
  achLang = langSlot();

  // animated main-menu style backdrop: slow colour drift and a pulsing palm tunnel
  drawAchBackdrop(screenAge);
  rectGrad(0, 9, W - 1, 51, rgb(12, 1, 3), rgb(12, 1, 3), rgb(12, 1, 3), rgb(12, 1, 3), 0.34f);
  rectGrad(0, 236, W - 1, 259, rgb(12, 1, 3), rgb(12, 1, 3), rgb(12, 1, 3), rgb(12, 1, 3), 0.40f);
  rect(0, 0, W - 1, 8, rgb(4, 0, 0), 0.92f);
  rect(0, 260, W - 1, H - 1, rgb(4, 0, 0), 0.95f);

  // header: gold gradient title like the Controls heading, native font size
  const char* title = layoutWord("ACHIEVEMENTS");
  int ttop = topForCenter(r_fntMenu, title, 25.0f);
  txt(r_fntMenu, (float)(W / 2 + 2), (float)(ttop + 2), title, rgb(14, 1, 2), 0.82f, 1);
  txt(r_fntMenu, (float)(W / 2 + 1), (float)(ttop + 1), title, rgb(126, 34, 0), 0.95f, 1);
  txtGrad4(r_fntMenu, (float)(W / 2), (float)ttop, title, rgb(255, 244, 196), rgb(255, 244, 196), rgb(255, 176, 22),
           rgb(255, 176, 22), 1.0f, 1);
  int cntCol = got >= total && total ? rgb(255, 224, 110) : rgb(170, 230, 136);
  drawCountPass(W - 12, 27.0f, got, total, rgb(16, 1, 2), 0.7f);
  drawCountPass(W - 14, 25.0f, got, total, cntCol, 1.0f);
  rect(18, 41, W - 18, 45, rgb(28, 2, 3), 0.92f);
  if (total > 0 && got > 0) {
    int x1 = 18 + (int)((W - 36) * (float)got / (float)total);
    if (x1 > 18)
      rectGrad(18, 41, (float)x1, 45, rgb(230, 84, 20), rgb(255, 214, 72), rgb(255, 214, 72), rgb(230, 84, 20), 1);
  }

  // content panes: quiet dark red glass, thin gold top edges, no heavy cards
  const int PY = 54, PB = 234;
  rect(10, PY, 236, PB, rgb(12, 1, 3), 0.46f);
  rect(240, PY, 472, PB, rgb(12, 1, 3), 0.50f);
  rect(10, PY, 236, PY, rgb(255, 170, 80), 0.52f);
  rect(240, PY, 472, PY, rgb(255, 198, 86), 0.66f);

  // list rows
  const int rows = 6, rowH = 28, listTop = 58;
  int sel = total ? std::min(std::max(screenSel, 0), total - 1) : 0;
  screenSel = sel;
  if (total <= rows)
    screenTop = 0;
  else
    screenTop = std::min(std::max(screenTop, 0), total - rows);
  if (sel < screenTop)
    screenTop = sel;
  if (sel >= screenTop + rows)
    screenTop = sel - rows + 1;
  for (int r = 0; r < rows; r++) {
    int idx = screenTop + r;
    if (idx >= total)
      break;
    const Ach& a = achs[idx];
    int y = listTop + r * rowH;
    bool on = isUnlocked(idx);
    bool selected = idx == sel;
    if (selected) {
      rect(12, (float)y, 231, (float)(y + 26), rgb(255, 142, 64), 0.24f);
      rect(12, (float)y, 14, (float)(y + 26), rgb(255, 218, 84), 0.95f);
    } else if (r & 1) {
      rect(12, (float)y, 231, (float)(y + 26), rgb(10, 1, 2), 0.22f);
    }
    int iconFont = on ? iconBase + idx : iconBase + total;
    gfxDrawIcon(iconFont, 17, (float)(y + 2), 24, 24, on ? 0xffffff : rgb(200, 180, 164), on ? 1.0f : 0.55f);
    const char* nm = (a.hidden && !on) ? "???" : a.name[achLang].c_str();
    int textCol = selected ? rgb(255, 242, 184) : on ? rgb(255, 160, 112) : rgb(176, 102, 82);
    auto ls = wrap(nm, r_fntDetails, 170, 1);
    if (!ls.empty())
      txtShadow(r_fntDetails, 46, (float)topForCenter(r_fntDetails, ls[0].c_str(), (float)y + 13.5f), ls[0].c_str(),
                textCol, 1.0f);
    if (on) {
      lineW(220, (float)(y + 15), 224, (float)(y + 19), rgb(20, 2, 2), 0.7f, 2.5f);
      lineW(224, (float)(y + 19), 232, (float)(y + 9), rgb(20, 2, 2), 0.7f, 2.5f);
      lineW(219, (float)(y + 14), 223, (float)(y + 18), rgb(158, 232, 136), 1.0f, 2.0f);
      lineW(223, (float)(y + 18), 230, (float)(y + 9), rgb(158, 232, 136), 1.0f, 2.0f);
    } else if (a.progress && a.max > 0) {
      char pg[24];
      snprintf(pg, sizeof pg, "%d/%d", std::min(statNow[a.stat], a.max), a.max);
      txt(r_fntDetails, 230, (float)topForCenter(r_fntDetails, pg, (float)y + 13.5f), pg,
          selected ? rgb(255, 242, 184) : rgb(166, 224, 132), 0.95f, 2);
    } else {
      rect(225, (float)(y + 12), 230, (float)(y + 14), selected ? rgb(255, 230, 180) : rgb(118, 56, 44),
           selected ? 0.6f : 0.8f);
    }
  }
  // scrollbar
  rect(233, 58, 235, 226, rgb(30, 3, 3), 0.88f);
  if (total > rows) {
    int track = 168;
    int th = std::max(18, track * rows / total);
    int ty = 58 + (track - th) * screenTop / std::max(1, total - rows);
    rectGrad(233, (float)ty, 235, (float)(ty + th), rgb(236, 128, 46), rgb(255, 208, 74), rgb(255, 208, 74),
             rgb(236, 128, 46), 0.98f);
  }

  // detail panel
  const Ach* cur = total ? &achs[sel] : nullptr;
  if (cur) {
    bool on = isUnlocked(sel);
    bool secret = cur->hidden && !on;
    int frame = on ? rgb(255, 206, 72) : secret ? rgb(198, 96, 78) : rgb(122, 56, 42);
    rect(248, 60, 315, 127, frame, 0.95f);
    rect(249, 61, 314, 126, rgb(16, 2, 3), 1.0f);
    gfxDrawIcon(on ? iconBase + sel : iconBase + total, 250, 62, 64, 64, on ? 0xffffff : rgb(200, 182, 164),
                on ? 1.0f : 0.58f);
    // status and progress
    const char* status = layoutWord(on ? "UNLOCKED" : "LOCKED");
    int scol = on ? rgb(158, 232, 136) : secret ? rgb(255, 158, 112) : rgb(214, 132, 102);
    rect(326, 69, 330, 73, scol, 1);
    txtShadow(r_fntDetails, 336, (float)topForCenter(r_fntDetails, status, 70.5f), status, scol, 1.0f);
    if (cur->progress && cur->max > 0) {
      int v = on ? cur->max : std::min(statNow[cur->stat], cur->max);
      char pg[32];
      snprintf(pg, sizeof pg, "%d / %d", v, cur->max);
      txt(r_fntDetails, 326, 86, pg, rgb(170, 230, 136), 1);
      rect(326, 100, 462, 104, rgb(34, 3, 3), 0.95f);
      if (v > 0) {
        int x1 = 326 + (int)(136 * (float)v / (float)cur->max);
        if (x1 > 326)
          rectGrad(326, 100, (float)x1, 104, rgb(92, 190, 88), rgb(206, 240, 132), rgb(206, 240, 132), rgb(92, 190, 88),
                   1);
      }
    } else if (secret) {
      auto sl = wrap(layoutWord("SECRET ACHIEVEMENT"), r_fntDetails, 136, 2);
      for (size_t i = 0; i < sl.size(); i++)
        txt(r_fntDetails, 326, (float)(86 + i * 13), sl[i].c_str(), rgb(238, 150, 112), 1);
    }
    // name: start 2 px higher, keep the separator clear of the warm shadow and descenders
    const char* nm = achName(*cur, on);
    int nameFont = wordTooWide(nm, r_fntMenu, 216) ? r_fntFeats : r_fntMenu;
    auto nl = wrap(nm, nameFont, 216, 3);
    int nameCol = secret ? rgb(255, 182, 142) : on ? rgb(255, 240, 186) : rgb(238, 172, 130);
    int tTop = 0, tBot = 21;
    textInk(nameFont, nm, tTop, tBot);
    const int ny = 132;
    for (size_t i = 0; i < nl.size(); i++)
      txtWarm(nameFont, 248, (float)(ny + (int)i * 18), nl[i].c_str(), nameCol, 1);
    int sepY = ny + ((int)nl.size() - 1) * 18 + tBot + 4;
    rect(248, (float)sepY, 464, (float)sepY, rgb(204, 104, 46), 0.65f);
    const char* ds = achDesc(*cur, on);
    int dTop = 0, dBot = 0;
    textInk(r_fntDetails, ds, dTop, dBot);
    int descY = sepY + 9 - dTop;
    int avail = 232 - descY;
    int maxLines = std::max(1, std::min(5, avail / 13));
    auto dl = wrap(ds, r_fntDetails, 216, maxLines);
    int dcol = secret ? rgb(232, 184, 158) : on ? rgb(255, 228, 202) : rgb(204, 162, 138);
    for (size_t i = 0; i < dl.size(); i++)
      txt(r_fntDetails, 248, (float)(descY + (int)i * 13), dl[i].c_str(), dcol, 1);
  } else {
    txtWarm(r_fntMenu, 355, 140, "---", rgb(255, 198, 140), 1, 1);
  }

  // footer hints, centered like the Controls page
  const char* scroll = layoutWord("SCROLL");
  const char* back = layoutWord("BACK");
  std::string hint = std::string("\7\x08 ") + scroll + "    " + std::string("\2 ") + back;
  txtWarm(r_fntMenu, (float)W / 2, (float)topForCenter(r_fntMenu, hint.c_str(), 247.0f), hint.c_str(),
          rgb(255, 230, 140), 1.0f, 1);
  drawAchFadeOverlay();
}
void drawToast() {
  if (toastCur < 0 || toastCur >= (int)achs.size())
    return;
  achLang = langSlot();
  const int W = 290, H = 66, margin = 8, y = 8;
  const int inT = 14, hold = 150, outT = 12;
  int xTarget = margin;
  float x;
  if (toastAge < inT) {
    float t = (float)toastAge / inT, e = 1 - (1 - t) * (1 - t);
    x = -(float)W + ((float)xTarget + W) * e;
  } else if (toastAge >= inT + hold) {
    float t = (float)(toastAge - inT - hold) / outT;
    if (t > 1)
      t = 1;
    x = (float)xTarget - ((float)xTarget + W) * t * t;
  } else
    x = (float)xTarget;
  int ix = (int)x;
  // warm card matching the Achievements page: wine glass, gold rim, orange stripe
  rect((float)(ix + 3), (float)(y + 3), (float)(ix + W - 1 + 3), (float)(y + H - 1 + 3), rgb(0, 0, 0), 0.5f);
  rect((float)ix, (float)y, (float)(ix + W - 1), (float)(y + H - 1), rgb(255, 196, 76), 1.0f);
  rect((float)(ix + 1), (float)(y + 1), (float)(ix + W - 2), (float)(y + H - 2), rgb(78, 16, 10), 1.0f);
  rectGrad((float)(ix + 2), (float)(y + 2), (float)(ix + W - 3), (float)(y + H - 3), rgb(66, 10, 10), rgb(52, 7, 9),
           rgb(28, 3, 5), rgb(40, 6, 7), 1.0f);
  rect((float)(ix + 2), (float)(y + 2), (float)(ix + W - 3), (float)(y + 2), rgb(255, 214, 120), 0.22f);
  rectGrad((float)(ix + 2), (float)(y + 2), (float)(ix + 5), (float)(y + H - 3), rgb(232, 88, 22), rgb(232, 88, 22),
           rgb(255, 214, 72), rgb(255, 214, 72), 1.0f);
  rect((float)(ix + 10), (float)(y + 11), (float)(ix + 53), (float)(y + 54), rgb(255, 200, 80), 1.0f);
  rect((float)(ix + 11), (float)(y + 12), (float)(ix + 52), (float)(y + 53), rgb(80, 18, 10), 1.0f);
  rect((float)(ix + 12), (float)(y + 13), (float)(ix + 51), (float)(y + 52), rgb(14, 2, 3), 1.0f);
  const Ach& a = achs[toastCur];
  gfxDrawIcon(iconBase + toastCur, (float)(ix + 12), (float)(y + 13), 40, 40, 0xffffff, 1.0f);
  const char* label = layoutWord("ACHIEVEMENT UNLOCKED");
  txt(r_fntDetails, (float)(ix + 61), (float)(y + 7), label, rgb(16, 1, 2), 0.78f);
  txtGrad4(r_fntDetails, (float)(ix + 60), (float)(y + 6), label, rgb(255, 214, 132), rgb(255, 214, 132),
           rgb(255, 156, 96), rgb(255, 156, 96), 1.0f);
  lineW((float)(ix + 262), (float)(y + 15), (float)(ix + 266), (float)(y + 19), rgb(16, 1, 2), 0.7f, 2.5f);
  lineW((float)(ix + 266), (float)(y + 19), (float)(ix + 274), (float)(y + 10), rgb(16, 1, 2), 0.7f, 2.5f);
  lineW((float)(ix + 262), (float)(y + 14), (float)(ix + 266), (float)(y + 18), rgb(158, 232, 136), 1.0f, 2.0f);
  lineW((float)(ix + 266), (float)(y + 18), (float)(ix + 273), (float)(y + 10), rgb(158, 232, 136), 1.0f, 2.0f);
  auto nl = wrap(a.name[achLang].c_str(), r_fntFeats, W - 60 - 12, 2);
  int ny = y + 19;
  if (nl.size() == 1)
    ny = topForCenter(r_fntFeats, nl[0].c_str(), (float)y + 33.0f);
  for (size_t i = 0; i < nl.size(); i++) {
    txt(r_fntFeats, (float)(ix + 61), (float)(ny + 1 + (int)i * 18), nl[i].c_str(), rgb(16, 1, 2), 0.8f);
    txt(r_fntFeats, (float)(ix + 60), (float)(ny + (int)i * 18), nl[i].c_str(), rgb(255, 240, 188), 1.0f);
  }
}
bool pressed(bool now, bool& was) {
  bool p = now && !was;
  was = now;
  return p;
}
bool prevUp, prevDown, prevBack;
} // namespace

void achLoadPack(const char* dir) {
  if (achData)
    return;
  size_t size = 0;
  uint8_t* d = loadFile(std::string(dir) + "/ach", size);
  if (!d || size < 12 || memcmp(d, "HMACH1\0\0", 8)) {
    if (d)
      free(d);
    return;
  }
  const uint8_t* p = d + 8;
  const uint8_t* end = d + size;
  auto U8 = [&](int& v) -> bool {
    if (p + 1 > end)
      return false;
    v = *p++;
    return true;
  };
  auto U16 = [&](int& v) -> bool {
    if (p + 2 > end)
      return false;
    v = p[0] | p[1] << 8;
    p += 2;
    return true;
  };
  auto U32 = [&](int& v) -> bool {
    if (p + 4 > end)
      return false;
    memcpy(&v, p, 4);
    p += 4;
    return true;
  };
  int n;
  if (!U32(n) || n < 0 || n > 128) {
    free(d);
    return;
  }
  std::vector<Ach> tmp(n);
  bool ok = true;
  for (int i = 0; i < n && ok; i++) {
    Ach& a = tmp[i];
    int al;
    if (!U8(al) || al <= 0 || p + al > end) {
      ok = false;
      break;
    }
    a.api.assign((const char*)p, al);
    p += al;
    int h, pr, st, mx;
    if (!U8(h) || !U8(pr) || !U32(st) || !U32(mx)) {
      ok = false;
      break;
    }
    a.hidden = h != 0;
    a.progress = pr != 0;
    a.stat = st;
    a.max = mx;
    for (int l = 0; l < 9 && ok; l++) {
      int nl, dl;
      if (!U16(nl) || !U16(dl) || p + nl + dl > end) {
        ok = false;
        break;
      }
      a.name[l].assign((const char*)p, nl);
      p += nl;
      a.desc[l].assign((const char*)p, dl);
      p += dl;
    }
  }
  if (!ok) {
    free(d);
    return;
  }
  achs.swap(tmp);
  achData = d;
  iconBase = (int)fonts.size() - ((int)achs.size() + 1);
  if (iconBase < 0)
    iconBase = -1;
}
void achLoadState() {
  loadState();
}
bool achStep(const Input& in) {
  // pop-up animation
  startNextToast();
  if (toastCur >= 0) {
    toastAge++;
    if (toastAge == 6 && !toastPinged) {
      toastPinged = true;
      sndPlay(0x3e000000 + (toastSerial & 0xffff) * 2 + 1, r_sndToken, false);
    }
    if (toastAge >= 14 + 150 + 12) {
      toastCur = -1;
      toastAge = 0;
    }
  }
  if (!screenOpen)
    return false;
  if (screenClosing) {
    if (screenFade > 0) {
      screenFade = std::max(0, screenFade - 5);
      return true;
    }
    finishAchClosing();
    return true;
  }
  if (screenFade < 180)
    screenFade = std::min(180, screenFade + 10);
  if (justOpened) {
    prevUp = in.key['W'] || in.key[38];
    prevDown = in.key['S'] || in.key[40];
    prevBack = in.key[27] || in.key[8];
    justOpened = false;
    return true;
  }
  screenAge++;
  bool up = in.key['W'] || in.key[38];
  bool down = in.key['S'] || in.key[40];
  bool back = in.key[27] || in.key[8];
  bool nUp = pressed(up, prevUp);
  bool nDown = pressed(down, prevDown);
  bool nBack = pressed(back, prevBack);
  int total = (int)achs.size();
  if (nBack) {
    screenClosing = true;
    screenFade = 175;
    return true;
  }
  if (total > 0) {
    if (nUp) {
      screenSel = (screenSel + total - 1) % total;
      sndPlay(0x3f101000 + (screenAge & 63), r_sndMenuUp, false);
    }
    if (nDown) {
      screenSel = (screenSel + 1) % total;
      sndPlay(0x3f102000 + (screenAge & 63), r_sndMenuDown, false);
    }
  }
  return true;
}
void achDraw() {
  if (!screenOpen && toastCur < 0)
    return;
  gfxAchBegin();
  if (screenOpen)
    drawAchievementsScreen();
  if (toastCur >= 0)
    drawToast();
  gfxAchEnd();
}
// ---- GML entry points (tools/builtins.txt)
float ach_unlock(const Str& apiName) {
  if (!stateReady)
    achLoadState();
  int i = findAch(apiName.c());
  if (i < 0)
    return 0;
  if (isUnlocked(i)) {
    if (checkWhore())
      saveState();
    return 0;
  }
  unlockRaw(i, false);
  checkWhore();
  saveState();
  return 1;
}
float ach_inc_stat(const Str& stat, float delta) {
  if (!stateReady)
    achLoadState();
  int k = -1;
  for (int i = 0; i < 5; i++)
    if (!strcmp(stat.c(), STAT_NAMES[i]))
      k = i;
  int d = (int)delta;
  if (k < 0 || d == 0)
    return 0;
  int nv = statNow[k] + d;
  if (nv < 0)
    nv = 0;
  if (nv > 1000000000)
    nv = 1000000000;
  if (nv == statNow[k])
    return 0;
  statNow[k] = nv;
  dirty = true;
  for (int i = 0; i < (int)achs.size(); i++) {
    const Ach& a = achs[i];
    if (a.progress && a.stat == k && a.max > 0 && statNow[k] >= a.max && !isUnlocked(i))
      unlockRaw(i, false);
  }
  checkWhore();
  saveState();
  return 1;
}
float ach_check_final() {
  if (!stateReady)
    achLoadState();
  int before = (int)unlockedBits;
  checkWhore();
  if ((int)unlockedBits != before)
    saveState();
  return 1;
}
float ach_open() {
  if (!stateReady)
    achLoadState();
  if (!screenOpen) {
    screenOpen = true;
    screenClosing = false;
    justOpened = true;
    screenAge = 0;
    screenFade = 10;
    int total = (int)achs.size();
    if (screenSel < 0 || screenSel >= total)
      screenSel = 0;
    gfxWarmFont(r_fntMenu);
    gfxWarmFont(r_fntDetails);
    gfxWarmFont(r_fntFeats);
  }
  return 1;
}
