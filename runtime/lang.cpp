// Language table and switching. The file is one loaded block (loadFile), translations point into it.
#include "lang.h"
#include "engine.h"
#include "layout.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
struct LangDef {
  std::string code, name;
  const char* blob = nullptr;
  const uint8_t* offs = nullptr;
};
struct FontMap {
  int base, intl, jp;
};
static std::vector<LangDef> langs;
static std::vector<FontMap> fontMaps;
static std::vector<int> fontRedirect;
static uint32_t strCount;
static int curLang;
static uint8_t* langData;
static bool langReady;
static Str promptLoc(const char* key) {
  extern Str prompt(const Str&);
  return prompt(Str::borrow(key));
}
static void makeFallback() {
  langs.clear();
  fontMaps.clear();
  langs.push_back({"en", "English", nullptr, nullptr});
  strCount = 0;
  curLang = 0;
  int n = (int)fonts.size();
  fontRedirect.resize(n);
  for (int i = 0; i < n; i++)
    fontRedirect[i] = i;
  langReady = true;
}
bool langLoad(const std::string& dir) {
  if (langData) {
    langReady = true;
    return true;
  }
  size_t size = 0;
  uint8_t* d = loadFile(dir + "/lang", size);
  if (!d || size < 8 || memcmp(d, "HMLANG1\0", 8)) {
    if (d)
      free(d);
    makeFallback();
    return false;
  }
  const uint8_t* p = d + 8;
  const uint8_t* end = d + size;
  auto U = [&](int& v) {
    if (p + 4 > end)
      return false;
    memcpy(&v, p, 4);
    p += 4;
    return true;
  };
  auto U32 = [&](uint32_t& v) {
    if (p + 4 > end)
      return false;
    memcpy(&v, p, 4);
    p += 4;
    return true;
  };
  int fm = 0;
  if (!U(fm) || fm < 0 || fm > 256)
    goto bad;
  for (int i = 0; i < fm; i++) {
    FontMap m;
    if (!U(m.base) || !U(m.intl) || !U(m.jp))
      goto bad;
    fontMaps.push_back(m);
  }
  {
    int sc, lc;
    if (!U(sc) || !U(lc) || sc < 0 || lc < 1 || lc > 64)
      goto bad;
    strCount = (uint32_t)sc;
    for (int li = 0; li < lc; li++) {
      if (p >= end)
        goto bad;
      int cl = *p++;
      if (p + cl + 1 > end)
        goto bad;
      std::string code((const char*)p, cl);
      p += cl;
      int nl = *p++;
      if (p + nl > end)
        goto bad;
      std::string name((const char*)p, nl);
      p += nl;
      uint32_t bsz;
      if (!U32(bsz))
        goto bad;
      const uint8_t* offs = p;
      if (p + 4 * (size_t)(sc + 1) > end)
        goto bad;
      p += 4 * (size_t)(sc + 1);
      const char* blob = (const char*)p;
      if (p + bsz > end)
        goto bad;
      p += bsz;
      langs.push_back({code, name, blob, offs});
    }
  }
  if (p > end)
    goto bad;
  langData = d;
  langReady = true;
  curLang = 0;
  langSetIndex(0);
  if (const char* e = getenv("HOTLINE_LANG")) {
    int k = langFind(e);
    if (k >= 0)
      langSetIndex(k);
  }
  return true;
bad:
  free(d);
  makeFallback();
  return false;
}
int langCount() {
  if (!langReady)
    makeFallback();
  return (int)langs.size();
}
const char* langCode(int i) {
  if (!langReady)
    makeFallback();
  return i >= 0 && i < (int)langs.size() ? langs[i].code.c_str() : "";
}
const char* langName(int i) {
  if (!langReady)
    makeFallback();
  return i >= 0 && i < (int)langs.size() ? langs[i].name.c_str() : "";
}
int langNowIndex() {
  if (!langReady)
    makeFallback();
  return curLang;
}
int langFind(const char* s) {
  if (!langReady || !s)
    return -1;
  for (int i = 0; i < (int)langs.size(); i++)
    if (!strcasecmp(s, langs[i].code.c_str()) || !strcasecmp(s, langs[i].name.c_str()))
      return i;
  static const struct {
    const char *n, *c;
  } A[] = {{"english", "en"}, {"french", "fr"}, {"brazilian", "pt"}, {"portuguese", "pt"}, {"spanish", "es"},
           {"russian", "ru"}, {"german", "de"}, {"polish", "pl"},    {"italian", "it"},    {"japanese", "ja"}};
  for (auto& a : A)
    if (!strcasecmp(a.n, s))
      for (int i = 0; i < (int)langs.size(); i++)
        if (langs[i].code == a.c)
          return i;
  return -1;
}
static const char* translated(int i, int id) {
  if (!langReady || i < 0 || i >= (int)langs.size() || !langs[i].offs || id < 0 || (uint32_t)id >= strCount)
    return nullptr;
  uint32_t a, b;
  memcpy(&a, langs[i].offs + id * 4, 4);
  memcpy(&b, langs[i].offs + (id + 1) * 4, 4); // the table is not aligned inside the language file
  if (b <= a)
    return nullptr;
  return langs[i].blob + a;
}
static bool allQuestion(const char* s) {
  bool any = false;
  for (; *s; s++) {
    if (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
      continue;
    if (*s != '?')
      return false;
    any = true;
  }
  return any;
}
void langSetIndex(int i) {
  if (!langReady)
    makeFallback();
  int n = (int)langs.size();
  if (n <= 0)
    return;
  curLang = ((i % n) + n) % n;
  int fn = (int)fonts.size();
  fontRedirect.resize(fn);
  for (int k = 0; k < fn; k++)
    fontRedirect[k] = k;
  bool jp = langs[curLang].code == "ja", en = langs[curLang].code == "en";
  if (!en)
    for (auto& m : fontMaps) {
      int id = jp ? m.jp : m.intl;
      if (id >= 0 && id < fn && m.base >= 0 && m.base < fn)
        fontRedirect[m.base] = id;
    }
}
int langFont(int f) {
  return f >= 0 && f < (int)fontRedirect.size() ? fontRedirect[f] : f;
}
int langFontIntl(int f) {
  if (!langReady)
    makeFallback();
  int g = langFont(f);
  if (g != f)
    return g;
  for (auto& m : fontMaps)
    if (m.base == f && m.intl >= 0 && m.intl < (int)fonts.size())
      return m.intl;
  return f;
}
float lang_now() {
  return (float)langNowIndex();
}
float lang_count() {
  return (float)langCount();
}
Str lang_name(float i) {
  int k = (int)i;
  if (!langReady)
    makeFallback();
  return k >= 0 && k < (int)langs.size() ? Str::copy(langs[k].name.c_str()) : Str();
}
float lang_set(float i) {
  langSetIndex((int)i);
  layoutWrite();
  extern void gfxWarmPauseFonts();
  gfxWarmPauseFonts();
  return (float)langNowIndex();
}
static Str expand(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size();) {
    char c = s[i];
    if (c == '%') {
      size_t j = i + 1;
      while (j < s.size() && j - i <= 32 && (isupper((unsigned char)s[j]) || s[j] == '_'))
        j++;
      if (j < s.size() && s[j] == '%' && j > i + 1) {
        std::string tok = s.substr(i + 1, j - i - 1);
        const char* key = nullptr;
        if (tok == "ATTACK_CONTROL")
          key = "btn_attack";
        else if (tok == "THROW_CONTROL")
          key = "btn_pick";
        else if (tok == "AIM_CONTROL")
          key = "btn_aim";
        else if (tok == "LOCK_CONTROL")
          key = "btn_lock";
        else if (tok == "MOVEMENT_KEYS")
          key = "walkword";
        if (key) {
          o += promptLoc(key).c();
          i = j + 1;
          continue;
        }
        o.append(s, i, j - i + 1);
        i = j + 1;
        continue;
      }
    }
    if ((unsigned char)c == 8) {
      o += promptLoc("finish").c();
      i++;
      continue;
    }
    o += c;
    i++;
  }
  return Str::copy(o.c_str());
}
static bool needsExpand(const char* s) {
  for (; *s; s++)
    if (*s == '%' || (unsigned char)*s == 8)
      return true;
  return false;
}
static bool edgeCh(char c) {
  return isspace((unsigned char)c) || c == '#';
}
Str locS(int id, const char* en) {
  if (!langReady)
    makeFallback();
  if (id == 648)
    return promptLoc("walkword"); // this game is controlled with the stick / the D-pad (one stick on the PSP)
  if (id == 1314)
    return promptLoc("locked"); // the game table has "????????" in some languages
  const char* t = (id >= 0 && curLang != 0) ? translated(curLang, id) : nullptr;
  if (t && *t && !allQuestion(t)) {
    const char* e = en;
    size_t el = strlen(e), lead = 0, trail = 0;
    while (lead < el && edgeCh(e[lead]))
      lead++;
    while (trail + lead < el && edgeCh(e[el - 1 - trail]))
      trail++;
    const char* te = t + strlen(t);
    bool tl = te > t && edgeCh(t[0]), tt = te > t && edgeCh(te[-1]);
    bool adjusted = (lead && !tl) || (trail && !tt);
    if (adjusted) {
      std::string s;
      s.assign(e, lead);
      s += t;
      s.append(e + el - trail, trail);
      if (needsExpand(s.c_str()))
        return expand(s);
      return Str::copy(s.c_str());
    }
    if (needsExpand(t))
      return expand(t);
    return Str::borrow(t);
  }
  if (needsExpand(en))
    return expand(en);
  return Str::borrow(en);
}
