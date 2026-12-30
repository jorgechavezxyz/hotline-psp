// PSP program: loads the packs, reads the buttons, keeps 60 steps a second, writes log.txt next to the EBOOT.
// Started from a folder whose name contains BENCH it instead replays metro.hmr as fast as it can, checks every checksum
// and logs times.
#ifdef __PSP__
#include "psp.h"
#include "replay.h"
#include "sound.h"
#include "controls.h"
#include "lang.h"
extern bool paintScreen;
void gfxWarmPauseFonts();
#include <algorithm>
#include <new>
#include <cmath>
#include <malloc.h>
#include <pspiofilemgr.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <psppower.h>
#include <psprtc.h>
#include <pspsuspend.h>
#include <psputility.h>
extern "C" int sceKernelPowerLock(int), sceKernelPowerUnlock(int); // in the library but in no header
#include <stdarg.h>
#include <unistd.h>
PSP_MODULE_INFO("Hotline", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1);
PSP_HEAP_THRESHOLD_SIZE_KB(
    4096); // the size only says "all but the threshold". 4 MB stay for threads and Sony's music decoder
PSP_MAIN_THREAD_STACK_SIZE_KB(512);
static std::string home;
static volatile bool quit;
bool pspTrace;
static uint32_t now() {
  return sceKernelGetSystemTimeLow();
}
// The log is written by a low-priority thread while the game waits: opening the file takes about 10 ms, which used to
// stop the game at every line
static char logPath[256];
static char logText[2][32768];
static int logLen, logNow;
static SceUID logLock = -1, logFile = -1; // no std::string here: two threads must not share the memory allocator
static void logFlush() {
  sceKernelWaitSema(logFile, 1, nullptr);
  sceKernelWaitSema(logLock, 1, nullptr);
  const char* t = logText[logNow];
  int n = logLen;
  if (n) {
    logNow ^= 1;
    logLen = 0;
  }
  sceKernelSignalSema(logLock, 1);
  if (n) {
    SceUID d = -1;
    for (int k = 0; k < 15 && (d = sceIoOpen(logPath, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777)) < 0; k++)
      sceKernelDelayThread(200000);
    if (d >= 0) {
      sceIoWrite(d, t, n);
      sceIoClose(d);
    }
  }
  sceKernelSignalSema(logFile, 1);
}
// progress: written by the same thread into save.new, which then takes the place of save.dat, so there is always one
// good file
static char savePath[256], saveNew[256], saveBuf[8192];
static volatile int saveLen;
static SceUID saveLock = -1;
static bool saving, half;
static void saveWrite();
static void saveFlush() {
  if (!saveLen)
    return;
  sceKernelPowerLock(0);
  saveWrite();
  sceKernelPowerUnlock(0);
} // the PSP does not go to sleep between the first byte and the new name
static void saveWrite() {
  sceKernelWaitSema(saveLock, 1, nullptr);
  int n = saveLen;
  if (!n) {
    sceKernelSignalSema(saveLock, 1);
    return;
  }
  bool ok = false; // the other thread may just have written it: an empty file must not replace a good one
  if (half) {
    sceIoRemove(savePath);
    if (sceIoRename(saveNew, savePath) < 0) {
      sceKernelSignalSema(saveLock, 1);
      return;
    }
    half = false;
  } // save.dat is gone or unreadable and save.new did not get its name yet: it is the only good file, so not to be
    // written over
  SceUID d = sceIoOpen(saveNew, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
  if (d >= 0) {
    ok = sceIoWrite(d, saveBuf, n) == n;
    ok = sceIoClose(d) >= 0 && ok;
  }
  if (ok) {
    bool gone = sceIoRemove(savePath) >= 0;
    ok = sceIoRename(saveNew, savePath) >= 0;
    half = gone && !ok;
  }
  if (ok) {
    char dev[8];
    const char* c = strchr(savePath, ':');
    int n = c ? c - savePath + 1 : 0;
    if (n > 0 && n < 8) {
      memcpy(dev, savePath, n);
      dev[n] = 0;
      sceIoSync(dev, 0);
    }
    saveLen = 0;
  }
  sceKernelSignalSema(saveLock, 1); // not written (just back from sleep, card out): tried again
}
static bool
saveRead(const char* p) { // a file that is there but cannot be read just now (card error) is tried again for two
                          // seconds: otherwise the game would start with nothing and write over good progress
  static char b[8192];
  for (int k = 0; k < 10; k++) {
    if (k)
      sceKernelDelayThread(200000);
    SceUID d = sceIoOpen(p, PSP_O_RDONLY, 0777);
    if (d < 0) {
      if (access(p, F_OK) < 0)
        return false;
      continue;
    }
    int n = sceIoRead(d, b, sizeof b);
    sceIoClose(d);
    if (n >= 0)
      return n > 0 && saveRestore(std::string(b, n));
  }
  return false;
}
static void saveCheck(bool wait = false) { // after each step: hand over what the game wrote
  static int ver;
  static std::string last;
  if (!saving || filesVer == ver)
    return;
  if (wait)
    sceKernelWaitSema(saveLock, 1, nullptr);
  else if (sceKernelPollSema(saveLock, 1) < 0)
    return; // still writing the last one: next step
  ver = filesVer;
  std::string t = saveText();
  if (t == last || t.size() > sizeof saveBuf) {
    if (t != last)
      pspLog("progress is too big to save: %d\n", (int)t.size());
    sceKernelSignalSema(saveLock, 1);
    return;
  }
  last = t;
  memcpy(saveBuf, t.data(), t.size());
  saveLen = (int)t.size();
  sceKernelSignalSema(saveLock, 1);
}
static volatile uint32_t
    logQuiet; // no log lines to the card for 1.5 s from this time on: writing them can make the pause menu stutter
static volatile bool pauseQuiet; // nothing at all to the card while the pause menu is open; sleep still flushes
static SceUID hurry = -1;
static int logThread(SceSize, void*) {
  for (;;) {
    SceUInt t = 200000;
    const bool now_ = sceKernelWaitSema(hurry, 1, &t) >= 0;
    if (now_ || !pauseQuiet) {
      saveFlush();
      if (now_ || now() - logQuiet > 1500000)
        logFlush();
    }
  }
} // hurry: the PSP is about to sleep
static void logStart() {
  snprintf(logPath, sizeof logPath, "%s/log.txt", home.c_str());
  snprintf(savePath, sizeof savePath, "%s/save.dat", home.c_str());
  snprintf(saveNew, sizeof saveNew, "%s/save.new", home.c_str());
  saveLock = sceKernelCreateSema("save", 0, 1, 1, nullptr);
  logFile = sceKernelCreateSema("logfile", 0, 1, 1, nullptr);
  logLock = sceKernelCreateSema("log", 0, 1, 1, nullptr);
  hurry = sceKernelCreateSema("hurry", 0, 0, 1, nullptr);
  SceUID t = sceKernelCreateThread("log", logThread, 0x60, 0x4000, PSP_THREAD_ATTR_USER, nullptr);
  if (t >= 0)
    sceKernelStartThread(t, 0, nullptr);
}
void pspLog(const char* f, ...) {
  char b[400];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b, f, a);
  va_end(a);
  int n = strlen(b);
  for (;;) {
    sceKernelWaitSema(logLock, 1, nullptr);
    if (logLen + n <= (int)sizeof logText[0])
      break;
    sceKernelSignalSema(logLock, 1);
    logFlush();
  }
  memcpy(logText[logNow] + logLen, b, n);
  logLen += n;
  sceKernelSignalSema(logLock, 1);
}
static int onExit(int, int, void*) {
  quit = true;
  return 0;
}
// Going to sleep and waking. The power callback reports the state bits: POWER_SWITCH is the manual power switch,
// SUSPENDING/STANDBY sleep (manual or automatic), RESUMING/RESUME_COMPLETE wake. AC, battery and HOLD events must not
// wake us. "Resume complete" may come only with a later event (for example together with a new POWER_SWITCH), so sleep
// bits are checked before it, and RESUMING counts as soon as it arrives. Should all wake events get lost, slept() (the
// calendar clock) covers it.
static volatile bool woke, tired;
static int onPower(int, int info, void*) {
  if (info & PSP_POWER_CB_RESUMING) {
    tired = false, woke = true;
  } else if (info & (PSP_POWER_CB_POWER_SWITCH | PSP_POWER_CB_SUSPENDING | PSP_POWER_CB_STANDBY)) {
    if (!tired) {
      tired = true;
      if (hurry >= 0)
        sceKernelSignalSema(hurry, 1);
    }
  } else if (info & PSP_POWER_CB_RESUME_COMPLETE) {
    if (tired)
      tired = false, woke = true;
  }
  return 0;
}
static bool slept() {
  static int64_t was;
  static bool set;
  u64 t;
  if (sceRtcGetCurrentTick(&t) < 0)
    return false;
  int64_t d = (int64_t)t - (int64_t)sceKernelGetSystemTimeWide();
  bool s = set && d - was > 2000000;
  was = d;
  set = true;
  return s;
}
// The callback thread only registers the handlers; callbacks run while it sleeps here.
static int callbacks(SceSize, void*) {
  int slot =
      scePowerRegisterCallback(-1, sceKernelCreateCallback("power", (SceKernelCallbackFunction)onPower, nullptr));
  if (slot < 0)
    pspLog("power callback: %08x\n", slot);
  sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", onExit, nullptr));
  sceKernelSleepThreadCB();
  return 0;
}
static float usedMB() {
  return mallinfo().uordblks / 1048576.0f;
}
static int heapKB, leastKB = 1 << 20;
static int largestKB() {
  int lo = 0, hi = 65536;
  while (hi - lo > 64) {
    int k = (lo + hi) / 2;
    void* volatile q = malloc(k * 1024);
    (q ? lo : hi) = k;
    free(q);
  }
  return lo;
} // volatile: the compiler may otherwise leave both calls out and take them for a success
static int freeBytes() {
  return heapKB * 1024 - (int)mallinfo().uordblks;
}
static void memoryReport() {
  leastKB = std::min(leastKB, freeBytes() / 1024);
  pspLog("  art        %d sheets unpacked (%d KB), worst step %.1f ms, %d ahead of time, no room %d; draw list up to "
         "%d KB, %d quads; free memory %d KB, least %d KB\n",
         gs.art, gs.artKB, gs.artWorst / 1000.0, gs.artAhead, gs.artMiss, gs.listMost / 1024, gs.quadMost,
         freeBytes() / 1024, leastKB);
  gs.artWorst = 0;
}
// The system wants to sleep: give it back the memory borrowed for pictures (PSP-1000), and wait here until the PSP is
// awake again
static int testDeep;
static void deepSleep() { // test, one step after the wish to sleep: what a real sleep does to us, and worse: files
                          // closed, video memory wiped (the system keeps it), clock down, and no "resume complete"
  if (testDeep == 1) {
    testDeep = 2;
    onPower(0, (int)PSP_POWER_CB_POWER_SWITCH | PSP_POWER_CB_SUSPENDING | 50, nullptr);
    return;
  }
  if (testDeep != 2)
    return;
  testDeep = 0;
  pspSoundBreak();
  gfxWipe();
  scePowerSetClockFrequency(222, 222, 111);
  onPower(0, PSP_POWER_CB_HOLD_SWITCH | PSP_POWER_CB_SUSPENDING | 50, nullptr);
  onPower(0, PSP_POWER_CB_RESUMING | PSP_POWER_CB_SUSPENDING | 50, nullptr);
  pspLog("test: slept\n");
}
static bool testSleep;
static void napTime() {
  if (!tired || artInList || !artBorrowed)
    return;
  artSleep();
  pspLog("the borrowed memory is back with the system\n");
  if (testSleep)
    woke = true, tired = false;
  slept();
  for (int k = 0; tired && !quit; k++) {
    sceKernelDelayThread(10000);
    if (slept() || k > 3000)
      tired = false, woke = true;
  }
  if (!quit)
    artWake();
} // no time limit: once asked, the system waits for its memory for as long as it takes
static void spareTime(uint32_t used) {
  static int n;
  if (used < 8000 && ++n % 30 == 0)
    leastKB = std::min(leastKB, freeBytes() / 1024);
  if (!quit && paintScreen && (int)R.room != pauseRoomId() && (gfxDirect ? used + gs.ge : used) < 8000)
    artIdle(3000, (int)R.room); // not in the pause menu: its steps are cheap and unpacking here would make them late
} // used: what the last step and its picture cost
// ---- buttons
// tests: pad.txt next to the EBOOT replaces the real buttons; lines "from-step to-step buttons(hex) stick-x stick-y",
// then "0 0 0 0 0"; log and pictures every 60 steps
struct Pad {
  int a, b;
  unsigned k;
  int x, y;
};
static std::vector<Pad> pad;
static int padEnd;
static void readPad() {
  FILE* f = fopen((home + "/pad.txt").c_str(), "r");
  if (!f)
    return;
  Pad p;
  while (fscanf(f, "%d %d %x %d %d", &p.a, &p.b, &p.k, &p.x, &p.y) == 5) {
    pad.push_back(p);
    padEnd = std::max(padEnd, p.b);
  }
  fclose(f);
}
static void padActs() {
  static std::vector<std::pair<int, int>> v;
  static bool read;
  if (!read) {
    read = true;
    if (FILE* f = fopen((home + "/acts.txt").c_str(), "r")) {
      int a, b;
      while (fscanf(f, "%d %d", &a, &b) == 2)
        v.push_back({a, b});
      fclose(f);
    }
  }
  for (auto& q : v)
    if (q.first == frameNo) {
      if (q.second == -99)
        tired = testSleep = true;
      else if (q.second == -98)
        testDeep = 1;
      else if (q.second == -97)
        onPower(0, PSP_POWER_CB_RESUME_COMPLETE | 50, nullptr);
      else
        replayAct(q.second);
    }
} // tests: "step action", actions as in replay.h
static uint32_t drawTime() {
  return tDraw > gs.wait + gs.shot ? tDraw - gs.wait - gs.shot : 0;
} // nothing is drawn in a step that leaves the room; test screenshots are not drawing
// the layout chosen on the Controls page and kept with the progress; the first time MODERN with aim assist.
// controls.txt (or controls.ini) next to the EBOOT: a "layout classic|modern|dpad" to start with, "language
// english|french|...|ru..." and single settings ("assist 15", "lock triangle", "aim_up square", "aimstick 1") that
// always count (see controls.h)
static void schemeRead(bool start) {
  controlsLoad();
  if (start && !layoutSaved())
    padLayout = MODERN, padAssist = 1;
  FILE* f = fopen((home + "/controls.txt").c_str(), "r");
  if (!f)
    f = fopen((home + "/controls.ini").c_str(), "r");
  std::vector<std::pair<std::string, std::string>> own;
  if (f) {
    char l[200], k[32], v[32];
    while (fgets(l, sizeof l, f))
      if (!schemeSplit(l, k, v))
        continue;
      else if (!strcmp(k, "layout")) {
        if (start) {
          int c = v[0];
          if (c == 'm' || c == 'c' || c == 'd')
            padLayout = c == 'm' ? MODERN : c == 'd' ? DPAD : CLASSIC, padAssist = c != 'c';
          else
            pspLog("controls.txt: no layout %s\n", v);
        }
      } else if (!strcmp(k, "language") || !strcmp(k, "lang")) {
        if (start) {
          int q = langFind(v);
          if (q >= 0)
            langSetIndex(q);
          else
            pspLog("controls.txt: no language %s\n", v);
        }
      } else
        own.push_back({k, v});
    fclose(f);
  }
  scheme = schemeOf(padLayout, padAssist);
  for (auto& q : own) {
    const char* v = q.second.c_str();
    if (v[0] == '-' || (v[0] >= '0' && v[0] <= '9')) {
      if (!schemeLine(q.first.c_str(), atoi(v)))
        pspLog("controls.txt: no setting called %s\n", q.first.c_str());
    } else if (!schemeBind(q.first.c_str(), v))
      pspLog("controls.txt: no setting called %s\n", q.first.c_str());
  }
  pspLog("layout %d, assist %d%s\n", padLayout, padAssist, scheme.stick ? ", the stick aims" : "");
  pspLog("language %d (%s)\n", langNowIndex(), langCode(langNowIndex()));
  gfxWarmPauseFonts();
}
// ---- custom preset name: the system on-screen keyboard
static void utf8ToU16(const std::string& s, unsigned short* out, int cap) {
  int n = 0;
  const char* p = s.c_str();
  while (*p && n < cap - 1) {
    int c = utf8Decode(p);
    if (c > 0xFFFF)
      c = 0xFFFD;
    out[n++] = (unsigned short)c;
  }
  out[n] = 0;
}
static std::string u16ToUtf8(const unsigned short* s, int cap) {
  std::string o;
  for (int i = 0; i < cap && s[i]; i++) {
    int c = s[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < cap && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
      c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00);
      i++;
    }
    utf8Append(o, c);
  }
  return o;
}
static int oskGameLanguage() {
  const char* c = langCode(langNowIndex());
  if (!strcmp(c, "ja"))
    return PSP_UTILITY_OSK_LANGUAGE_JAPANESE;
  if (!strcmp(c, "en"))
    return PSP_UTILITY_OSK_LANGUAGE_ENGLISH;
  if (!strcmp(c, "fr"))
    return PSP_UTILITY_OSK_LANGUAGE_FRENCH;
  if (!strcmp(c, "pt"))
    return PSP_UTILITY_OSK_LANGUAGE_PORTUGESE;
  if (!strcmp(c, "es"))
    return PSP_UTILITY_OSK_LANGUAGE_SPANISH;
  if (!strcmp(c, "ru"))
    return PSP_UTILITY_OSK_LANGUAGE_RUSSIAN;
  if (!strcmp(c, "de"))
    return PSP_UTILITY_OSK_LANGUAGE_GERMAN;
  if (!strcmp(c, "it"))
    return PSP_UTILITY_OSK_LANGUAGE_ITALIAN;
  return PSP_UTILITY_OSK_LANGUAGE_DEFAULT;
}
static void presetRenameDialog(int slot) {
  static unsigned short intext[64], outtext[64], desc[64];
  memset(intext, 0, sizeof intext);
  memset(outtext, 0, sizeof outtext);
  memset(desc, 0, sizeof desc);
  std::string initial = presetRenameInitial(slot);
  utf8ToU16(initial, intext, 64);
  Str label = prompt(Str::borrow("renameword"));
  utf8ToU16(label.c(), desc, 64);
  SceUtilityOskData data;
  memset(&data, 0, sizeof data);
  data.language = oskGameLanguage();
  data.inputtype = PSP_UTILITY_OSK_INPUTTYPE_ALL;
  data.lines = 1;
  data.unk_24 = 1;
  data.desc = desc;
  data.intext = intext;
  data.outtextlength = 64;
  data.outtext = outtext;
  data.outtextlimit = 24;
  SceUtilityOskParams params;
  memset(&params, 0, sizeof params);
  params.base.size = sizeof(params);
  int sysLang = 0, swap = 0;
  sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &sysLang);
  sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP, &swap);
  params.base.language = sysLang;
  params.base.buttonSwap = swap;
  params.base.graphicsThread = 17;
  params.base.accessThread = 19;
  params.base.fontThread = 18;
  params.base.soundThread = 16;
  params.datacount = 1;
  params.data = &data;
  gfxDialogBegin();
  int rc = sceUtilityOskInitStart(&params);
  pspLog("osk: rename slot %d init %08x\n", slot, rc);
  if (rc < 0) {
    gfxDialogEnd();
    presetRenameCancel();
    return;
  }
  bool done = false;
  while (!quit && !done) {
    gfxDialogClear();
    switch (sceUtilityOskGetStatus()) {
    case PSP_UTILITY_DIALOG_VISIBLE:
      sceUtilityOskUpdate(1);
      break;
    case PSP_UTILITY_DIALOG_QUIT:
      sceUtilityOskShutdownStart();
      break;
    case PSP_UTILITY_DIALOG_FINISHED:
      break;
    case PSP_UTILITY_DIALOG_NONE:
      done = true;
      break;
    default:
      break;
    }
    if (done)
      break;
    gfxDialogPresent();
  }
  bool changed = done && data.result == PSP_UTILITY_OSK_RESULT_CHANGED;
  std::string name = changed ? u16ToUtf8(outtext, 64) : std::string();
  if (name == initial)
    changed = false;
  pspLog("osk: done result %d\n", data.result);
  gfxDialogEnd();
  if (!quit)
    for (int k = 0; k < 600; k++) { // the button that closed the keyboard must not press anything in the menu
      SceCtrlData p;
      sceCtrlPeekBufferPositive(&p, 1);
      if (!(p.Buttons & 0xffff))
        break;
      sceKernelDelayThread(10000);
    }
  if (done)
    presetRenameDone(slot, changed ? name.c_str() : nullptr);
  else
    presetRenameCancel();
}
static void controls(Input& in) {
  SceCtrlData p;
  sceCtrlPeekBufferPositive(&p, 1);
  if (padEnd) {
    p.Buttons = 0;
    p.Lx = p.Ly = 128;
    for (auto& q : pad)
      if (frameNo >= q.a && frameNo < q.b) {
        p.Buttons |= q.k;
        p.Lx = q.x;
        p.Ly = q.y;
      }
  }
  float sx = p.Lx - 128.0f, sy = p.Ly - 128.0f;
  static int idle;
  if (sx * sx + sy * sy > 45 * 45 || p.Buttons & 0xffff) {
    if (idle-- <= 0)
      scePowerTick(PSP_POWER_TICK_ALL), idle = 60;
  } // the stick alone does not keep the screen lit
  static int was = -1;
  if (int now = padLayout * 4 + padAssist * 2 + padStick; was != now || was < 0) {
    schemeRead(was < 0);
    was = padLayout * 4 + padAssist * 2 + padStick;
  }
  padToInput(p.Buttons & 0xffff, p.Lx, p.Ly, in);
}
// ---- keeping time: one step per screen refresh. When a step runs late the next picture is left out, so the game never
// slows down until even that is not enough (never two pictures in a row)
struct Pace {
  int due = 0, row = 0, tryAt = 2, clean = 0;
  bool painted = true; // due: the refresh this step belongs to
  bool paint() {
    int v = sceDisplayGetVcount();
    if (!due || v - due > 4)
      due = v;
    bool late = v - due >= 1;
    if (!painted || !late) {
      if (painted)
        row = 0;
      painted = true;
      if (++clean > 20)
        tryAt = 2;
      return true;
    }
    clean = 0;
    if (++row <= tryAt)
      return painted = false;
    due = v;
    row = 0;
    tryAt = std::min(tryAt * 4, 256);
    return true; // a skipped plus a painted step can keep each other late although painting fits: drop the one refresh
                 // we are behind and see
  }
  void done() {
    due++;
    if (!painted)
      while ((int)sceDisplayGetVcount() < due)
        sceDisplayWaitVblankStart();
  } // ahead of time: wait
};
// ---- which events cost what (own time only, without what they start)
static uint32_t (*profT)[16], (*profN)[16], (*stepT)[16]; // only made for a test
static std::vector<int> touched;                          /* this step only, for the slow-step log */
struct Pr {
  int o, t;
  uint32_t start, inner;
};
static Pr prS[64];
static int prD;
static void profile(int o, int t, bool enter) {
  if (!profT)
    profT = (uint32_t (*)[16])calloc(3 * 1024, 64), profN = profT + 1024, stepT = profN + 1024;
  uint32_t n = now();
  if (enter) {
    if (prD < 64)
      prS[prD] = {o, t & 15, n, 0};
    prD++;
  } else {
    prD--;
    if (prD < 64) {
      Pr& p = prS[prD];
      uint32_t all = n - p.start;
      profT[p.o][p.t] += all - p.inner;
      profN[p.o][p.t]++;
      if (!stepT[p.o][p.t])
        touched.push_back(p.o * 16 + p.t);
      stepT[p.o][p.t] += all - p.inner;
      if (prD > 0)
        prS[prD - 1].inner += all;
    }
  }
}
// Times are kept as counts per 20 us: adding one costs nothing, and a report does not have to sort thousands of them
// (that took 9 ms when a room was left, and held up the pause menu)
struct Stat {
  enum { N = 2048 };
  uint16_t at[N] = {};
  int n = 0, over = 0;
  uint32_t most = 0;
  uint64_t sum = 0;
  void add(uint32_t t) {
    uint16_t& c = at[std::min<uint32_t>(t / 20, N - 1)];
    if (c < 65535)
      c++;
    n++;
    over += t > 16667;
    most = std::max(most, t);
    sum += t;
  }
  float mean() const {
    return n ? sum / (float)n / 1000 : 0;
  }
  void print(const char* name) {
    if (!n)
      return;
    auto part = [&](int k) {
      int s = 0;
      for (int i = 0; i < N; i++)
        if ((s += at[i]) > k)
          return i * 20 + 10;
      return (int)most;
    };
    int v[4] = {(int)(sum / n), part(n / 2), part(n - 1 - n / 100), (int)most};
    auto a = [&](int k) {
      return v[k] / 1000;
    };
    auto b = [&](int k) {
      return v[k] % 1000 / 10;
    };
    pspLog("  %-10s avg %3d.%02d  median %3d.%02d  99%% %3d.%02d  worst %3d.%02d ms, over 16.7: %d of %d\n", name, a(0),
           b(0), a(1), b(1), a(2), b(2), a(3), b(3), over, n);
    memset(at, 0, sizeof at);
    n = over = 0;
    most = 0;
    sum = 0;
  }
};
#ifdef GECOUNT
const char* rt_drawer() {
  return prD > 0 && prD <= 64 ? OBJECTS[prS[prD - 1].o].name : "-";
}
#endif
static void events(int profiled) {
  if (!profiled)
    return;
  struct Row {
    uint32_t t, n;
    int o, e;
  };
  std::vector<Row> v;
  for (int o = 0; o < 1024; o++)
    for (int e = 0; e < 16; e++)
      if (profN[o][e])
        v.push_back({profT[o][e], profN[o][e], o, e});
  std::sort(v.begin(), v.end(), [](const Row& a, const Row& b) {
    return a.t > b.t;
  });
  static const char* EV[16] = {"create", "destroy", "alarm", "step",  "collision", "key",
                               "mouse",  "other",   "draw",  "press", "release"};
  pspLog("most expensive events, ms per step over %d steps:\n", profiled);
  for (size_t i = 0; i < v.size() && i < 40; i++)
    pspLog("  %6.3f  %5.1f calls  %s %s\n", v[i].t / 1000.0 / profiled, (double)v[i].n / profiled, OBJECTS[v[i].o].name,
           EV[v[i].e] ? EV[v[i].e] : "?");
}
static void slowStep(int n, uint32_t logic) { // a "slowlog" file in the bench folder: steps whose logic took over 12
                                              // ms, with what cost most in them
  if (logic > 12000) {
    std::sort(touched.begin(), touched.end(), [](int a, int b) {
      return stepT[a / 16][a % 16] > stepT[b / 16][b % 16];
    });
    extern int touchN, touchLen;
    extern uint32_t touchT;
    pspLog("slow step %d in %s: %.2f ms (collision questions %d, %.2f ms, on sight lines looked at %d);", n,
           NAMES_room[(int)R.room], logic / 1000.0, touchN, touchT / 1000.0, touchLen);
    for (size_t i = 0; i < touched.size() && i < 5; i++)
      pspLog(" %s/%d %.2f", OBJECTS[touched[i] / 16].name, touched[i] % 16,
             stepT[touched[i] / 16][touched[i] % 16] / 1000.0);
    pspLog("\n");
  }
  for (int k : touched)
    stepT[k / 16][k % 16] = 0;
  touched.clear();
  extern int touchN, touchLen;
  extern uint32_t touchT;
  touchN = touchLen = 0;
  touchT = 0;
}
static void bench() {
  Replay r;
  if (!r.open((home + "/metro.hmr").c_str())) {
    pspLog("metro.hmr is missing\n");
    return;
  }
  // the file "pictures" may hold a number: a picture every that many steps
  int every = 300;
  bool pictures = false;
  if (FILE* f = fopen((home + "/pictures").c_str(), "r")) {
    pictures = true;
    if (fscanf(f, "%d", &every) != 1 || every < 1)
      every = 300;
    fclose(f);
  }
  Input in;
  uint32_t want;
  Pace pace;
  int bad = 0, checks = 0, firstBad = 0, room = -1, inst = 0, q = 0, n = 0, bt = 0, st = 0, profiled = 0;
  Stat logic, draw, drawNo, wait, ge, all;
  int skipped = 0, tq = 0;
  uint32_t begin = now();
  auto report = [&] {
    if (!n)
      return;
#ifdef GECOUNT
    extern void gcReport(const char*, float);
    gcReport(NAMES_room[room], ge.mean());
#endif
    pspLog("[%s] to step %d: objects up to %d, quads %d + %d floor, pictures skipped %d, batches %d, blood stamps %d, "
           "blood tiles %d, memory %.1f MB, dropped %d\n",
           NAMES_room[room], r.n, inst, q / n, tq / n, skipped, bt / n, st, gs.tileMem, usedMB(), gs.dropped);
    logic.print("logic");
    draw.print("draw list");
    drawNo.print("skipped");
    wait.print("GE wait");
    ge.print("GE");
    all.print("CPU total");
    memoryReport();
    pspSoundReport();
    inst = q = n = bt = st = tq = skipped = 0;
  };
  while (!quit && r.next(in)) {
    if (pictures && r.n % every == 0) {
      char b[32];
      snprintf(b, 32, "/r%05d.ppm", r.n);
      gfxShotName = home + b;
    }
    static bool slowlog = access((home + "/slowlog").c_str(), F_OK) == 0;
    extern bool rt_countTouch;
    rt_countTouch = slowlog;
    bool pr = !slowlog && r.n % 200 >= 180;
    rt_profile = pr || slowlog ? profile : nullptr;
#ifdef GECOUNT
    rt_profile = profile;
#endif
    prD = 0;
    profiled += pr;
    paintScreen = (pictures && r.n % every == 0) || pace.paint();
    uint32_t t0 = now();
    if (!gameStep(in))
      break;
    uint32_t t = now() - t0;
    rt_profile = nullptr;
    if (slowlog)
      slowStep(r.n, tLogic);
    spareTime(tLogic + drawTime());
    napTime();
    pace.done();
    bool drawn = paintScreen;
    skipped += !drawn;
#ifdef GECOUNT
    {
      extern bool gcTileLog;
      static int tl = -1;
      if (tl < 0)
        tl = access((home + "/tilelog").c_str(), F_OK) == 0;
      gcTileLog = tl;
      if (tl)
        pspLog("tiles %s\n", NAMES_room[(int)R.room]);
    }
    {
      extern bool gcDump;
      static std::vector<int> d;
      static bool rd;
      if (!rd) {
        rd = true;
        if (FILE* f = fopen((home + "/dump").c_str(), "r")) {
          int k;
          while (fscanf(f, "%d", &k) == 1)
            d.push_back(k);
          fclose(f);
        }
      }
      if (gcDump)
        pspLog("dumpend\n");
      gcDump = std::find(d.begin(), d.end(), r.n + 1) != d.end();
      if (gcDump)
        pspLog("dump %d %s\n", r.n + 1, NAMES_room[(int)R.room]);
    }
    static bool countAll = access((home + "/countall").c_str(), F_OK) == 0;
    if (countAll) {
      extern void gcReport(const char*, float);
      char b[60];
      snprintf(b, 60, "%s:%d", NAMES_room[(int)R.room], r.n);
      gcReport(b, 0);
    }
#endif
    if ((int)R.room != room) {
      if (room >= 0)
        report();
      if (room >= 0)
        pspLog("enter %s took %.0f ms\n", NAMES_room[(int)R.room], t / 1000.0);
      room = (int)R.room;
    } else if (!pr && !(pictures && r.n % every < 2)) {
      logic.add(tLogic);
      (drawn ? draw : drawNo).add(drawTime());
      if (drawn) {
        wait.add(gs.wait);
        ge.add(gs.ge);
      }
      all.add(tLogic + drawTime());
      n++;
      q += gs.quads;
      tq += gs.tileQuads;
      bt += gs.batches;
      st += gs.stamps;
      inst = std::max(inst, (int)rt_all().size());
    }
    if (pspSoundRecorded() && r.n == 100)
      pspSoundWoke(); // sound test: the music has to go on as after sleep
    if (r.n % 600 == 0)
      pspLog("step %d after %.1f s\n", r.n, (now() - begin) / 1e6);
    if (r.check(want)) {
      checks++;
      if (want != stateHash() && !bad++)
        firstBad = r.n;
    }
  }
  report();
  pspLog("%d steps in %.1f s; %d of %d checksums differ%s", r.n, (now() - begin) / 1e6, bad, checks,
         bad ? "" : ": same as the Mac\n");
  if (bad)
    pspLog(", first at step %d\n", firstBad);
  events(profiled);
  pspLog("FINISHED\n");
}
// chain.txt next to the speed test: recordings played one after the other in one run (check_long.sh)
void testReset();
static bool chain() {
  FILE* f = fopen((home + "/chain.txt").c_str(), "r");
  if (!f)
    return false;
  std::vector<std::string> v;
  char b[100];
  while (fscanf(f, "%99s", b) == 1)
    v.push_back(b);
  fclose(f);
  int all = 0, piece = 1 << 20;
  double played = 0;
  for (auto& n : v) {
    if (quit)
      break;
    testReset();
    Replay r;
    if (!r.open((home + "/" + n).c_str())) {
      pspLog("no %s\n", n.c_str());
      continue;
    }
    Input in;
    uint32_t want;
    int bad = 0, checks = 0, room = -1;
    leastKB = 1 << 20;
    piece = 1 << 20;
    while (!quit && r.next(in)) {
      paintScreen = r.n & 1;
      if (!gameStep(in))
        break;
      spareTime(tLogic + drawTime());
      napTime();
      if (r.check(want)) {
        checks++;
        bad += want != stateHash();
      }
      if ((int)R.room != room)
        room = (int)R.room, piece = std::min(piece, largestKB());
    }
    all += bad;
    played += r.n / 3600.0;
    pspLog("played %s: %.0f minutes so far, %d of %d checksums differ, least free %d KB, smallest largest piece %d KB, "
           "no room %d, dropped %d\n",
           n.c_str(), played, bad, checks, leastKB, piece, gs.artMiss, gs.dropped);
    logFlush();
  }
  pspLog("%.0f minutes in one run, %d checksums differ\nFINISHED\n", played, all);
  return true;
}
static void noMemory() { // new found no memory: give back what is only kept for speed and try again; if that does not
                         // help, say so instead of vanishing
  static int before = -1;
  int f = freeBytes();
  int t = gfxGiveBack();
  if (freeBytes() > f + 1024 && ++before < 1000) {
    pspLog("memory is short in %s: %d KB free, now %d KB (%d tiles)\n", NAMES_room[(int)R.room], f / 1024,
           freeBytes() / 1024, t);
    return;
  }
  pspLog("OUT OF MEMORY at step %d in %s: %d KB free\n", frameNo, NAMES_room[(int)R.room], f / 1024);
  saveFlush();
  logFlush();
  sceDisplaySetFrameBuf((void*)0x44000000, 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_IMMEDIATE);
  pspDebugScreenInit();
  pspDebugScreenPrintf(
      "\n  The game ran out of memory.\n  Your progress up to this chapter is saved.\n  Please start it again.\n");
  sceKernelDelayThread(8000000);
  sceKernelExitGame();
  sceKernelSleepThread();
}
int main(int argc, char** argv) {
  uint32_t fpu0, fpu1;
  asm volatile("cfc1 %0, $31" : "=r"(fpu0));
  asm volatile("ctc1 %0, $31\n nop" : : "r"(fpu0 & ~0x3ffffcu));
  asm volatile("cfc1 %0, $31"
               : "=r"(fpu1)); // no stops on invalid numbers or division by zero; rounding and the other settings stay
  home = argc ? argv[0] : "ms0:/PSP/GAME/HOTLINE/EBOOT.PBP";
  home = home.substr(0, home.rfind('/'));
  bool test = home.find("BENCH") != std::string::npos;
  std::string data = home + "/data";
  if (test || access(data.c_str(), F_OK) < 0)
    data = home.substr(0, home.rfind('/')) +
           "/HOTLINE/data"; // no ".." in it: the music opens its files without the C library, which would take that
                            // out. HMPACKED: the same program packed (tools/pack_prx.py), with the data of HOTLINE

  if (access((home + "/fast").c_str(), F_OK) == 0)
    sceIoDevctl("kemulator:", 0x30, (void*)1, 0, nullptr, 0); // tests: PPSSPP stops waiting for the real clock
  scePowerSetClockFrequency(333, 333, 166);
  sceIoRemove((home + "/log.txt").c_str());
  logStart();
  SceUID th = sceKernelCreateThread("cb", callbacks, 0x11, 0x1000, PSP_THREAD_ATTR_USER, nullptr);
  if (th >= 0)
    sceKernelStartThread(th, 0, nullptr);
  pspTrace = access((home + "/trace").c_str(), F_OK) == 0;
  rt_trace = pspTrace;
  rt_log = [](const char* w) {
    pspLog("[warn] step %d: %s\n", frameNo, w);
  };
  rt_clock = now;
  pspLog("number checks %08x -> %08x (stops off when bits f80 are 0)\n", (unsigned)fpu0, (unsigned)fpu1);
  pspLog("firmware %08x\n", (unsigned)sceKernelDevkitVersion());
  pspDebugScreenInit();
  pspLog("free memory %d KB, largest block %d KB, CPU %d MHz\n", (int)sceKernelTotalFreeMemSize() / 1024,
         (int)sceKernelMaxFreeMemSize() / 1024, scePowerGetCpuClockFrequencyInt());
  heapKB = usedMB() * 1024 + largestKB();
  smallMemory = heapKB < 30 << 10;
  rt_free = freeBytes;
  pspLog("memory for the game: %d KB%s\n", heapKB, smallMemory ? " (PSP-1000 way)" : "");
  std::set_new_handler(noMemory);
  uint32_t t = now();
  if (!loadPack(data.c_str())) {
    pspLog("cannot load %s\n", data.c_str());
    logFlush();
    pspDebugScreenPrintf("\n  Cannot load the data folder:\n  %s\n\n  A file is missing, cut short or from another "
                         "version.\n  Copy EBOOT.PBP and the data folder again, together.\n",
                         data.c_str());
    sceKernelDelayThread(8000000);
    sceKernelExitGame();
  }
  pspLog("loaded in %.1f s, memory %.1f MB\n", (now() - t) / 1e6, usedMB());
  sceCtrlSetSamplingCycle(0);
  sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
  gfxDirect = access((home + "/direct").c_str(), F_OK) == 0;
#ifdef GECOUNT
  extern bool gcPlain;
  gcPlain = access((home + "/plain").c_str(), F_OK) == 0;
#endif
  gfxInit();
  readPad();
  saving = !test && (!padEnd || access((home + "/saving").c_str(), F_OK) == 0);
  if (saving) {
    bool ok = saveRead(savePath), spare = !ok && saveRead(saveNew);
    if (!ok && access(savePath, F_OK) == 0) {
      std::string bad = home + "/save.bad";
      sceIoRemove(bad.c_str());
      sceIoRename(savePath, bad.c_str());
      pspLog("save.dat was unreadable: kept as save.bad\n");
    }
    if (spare) {
      ok = true;
      if (sceIoRename(saveNew, savePath) < 0)
        half = true;
      pspLog("progress taken from save.new\n");
    } // switched off between the two: the only good file must not be written over
    pspLog("save file: %s\n", ok ? "loaded" : "none");
  }
  bool record = access((home + "/record").c_str(), F_OK) == 0;
  const int RMAX = 44100 * 70;
  short* tape = record ? (short*)malloc(RMAX * 4) : nullptr;
  if (access((home + "/nosound").c_str(), F_OK) != 0)
    pspSoundStart(data, tape, tape ? RMAX : 0);
  else
    pspLog("sound off (nosound file)\n"); // tests: timing without the sound threads      // tests: a file called
                                          // "record" keeps the first 50 seconds of sound in sound.raw
  if (access((home + "/songtest").c_str(), F_OK) == 0) {
    pspSoundTest();
    quit = true;
  }
  if ((test || padEnd) && access((home + "/unlock").c_str(), F_OK) == 0)
    unlockAll(padEnd > 0 ||
              access((home + "/letters").c_str(), F_OK) == 0); // speed test of a chapter: recorded with hm --unlock
  files["steamoff"] = "";
  if (test || padEnd)
    files["skip"] = ""; // normal launch plays the full Devolver / Dennaton intro; tests keep it short
  gameStart();
  {
    pspLog("started, memory %.1f MB, %.1f MB left for the game, %d KB for the system\n", usedMB(), largestKB() / 1024.0,
           (int)sceKernelTotalFreeMemSize() / 1024);
  }
  if (test) {
    if (!chain())
      bench();
  } else {
    // what is said about a room goes into the log 45 steps after it was left: the step that opens the next one, the
    // pause menu above all, has enough to do
    struct Room {
      Stat all, ge, logic, draw;
      int room = -1, skipped = 0, objects = 0;
    };
    static Room rooms[2];
    Room* here = &rooms[0];
    Input in;
    int profiled = 0, sinceNew = 0;
    Pace pace;
    float peak = 0;
    uint32_t stepT0 = 0;
    struct {
      bool due = false;
      int took = 0, worst = 0, ge = 0, skipped = 0;
    } first; // how the current room opened: its first step and the 40 after it
    auto report = [&](Room& r) {
      const float mb = usedMB();
      peak = std::max(peak, mb);
      if (r.room >= 0 && r.all.n) {
        pspLog("[%s] pictures skipped %d, objects %d, memory %.1f MB, dropped %d\n", NAMES_room[r.room], r.skipped,
               r.objects, mb, gs.dropped);
        if (gs.late)
          pspLog("  refresh    noticed too late %d times\n", gs.late), gs.late = 0;
        if (gfxDirect)
          pspLog("  direct     %d pictures shown early, %d times back to normal\n", gs.early, gs.back),
              gs.early = gs.back = 0;
        r.logic.print("logic");
        r.draw.print("draw list");
        r.all.print("CPU total");
        r.ge.print("GE");
        memoryReport();
        pspSoundReport();
      }
      r.skipped = 0;
      r.room = -1;
    };
    auto tell = [&] {
      if (!first.due)
        return;
      first.due = false;
      report(rooms[here == &rooms[0]]);
      pspLog("enter %s took %d ms, battery %d%%; then the worst step %d.%d ms, GE %d.%d ms, pictures skipped %d\n",
             NAMES_room[here->room], first.took, scePowerGetBatteryLifePercent(), first.worst / 1000,
             first.worst % 1000 / 100, first.ge / 1000, first.ge % 1000 / 100, first.skipped);
    };
    if (padEnd && !gfxDirect)
      gfxVsync = false;
    while (!quit) {
      if (padEnd) {
        if (frameNo >= padEnd) {
          events(profiled);
          pspLog("FINISHED\n");
          break;
        }
        if (frameNo % 60 == 0) {
          char b[32];
          snprintf(b, 32, "/r%05d.ppm", frameNo);
          gfxShotName = home + b;
          Instance* me = any(obj("objPlayer"));
          pspLog("step %d %s, player %d at %.0f %.0f, state %08x\n", frameNo, NAMES_room[(int)R.room], me != nullptr,
                 me ? me->x : 0, me ? me->y : 0, (unsigned)stateHash());
        }
      }
      rt_profile = padEnd ? profile : nullptr;
      prD = 0;
      profiled += padEnd > 0;
      if (padEnd)
        padActs();
      controls(in);
      static bool pauseHeld;
      const bool pauseDown = in.key[27] != 0;
      if (pauseDown && !pauseHeld && (int)R.room != pauseRoomId()) {
        pauseQuiet = true;
        logQuiet = now();
      }
      pauseHeld = pauseDown;
      paintScreen = !gfxShotName.empty() || padEnd || tired || pace.paint();
      stepT0 = now();
      bool ok = gameStep(in);
      stepT0 = now() - stepT0;
      napTime();
      spareTime(tLogic + drawTime());
      pace.done();
      here->skipped += !paintScreen;
      if (int slot; presetRenameWanted(slot))
        presetRenameDialog(slot);
      saveCheck();
      if (pspTrace) { // a "trace" file next to the EBOOT: a line every 10 steps and at changes of state, to find where
                      // a PSP crash happens
        static int lastAt = -100000, lastPhone = -1, lastPause = -1, lastSong = -100000, lastWant = -100000,
                   lastServed = -100000;
        bool phone = any(obj("objPhoneConversation")) != nullptr,
             pause = any(obj("objPause")) != nullptr || any(obj("objPauseUpdated")) != nullptr;
        int served = musServed, song = musSong, want = musWant;
        if (int(phone) != lastPhone) {
          lastPhone = phone;
          pspLog("trace phone %d step %d room %s\n", phone, frameNo, NAMES_room[(int)R.room]);
        }
        if (int(pause) != lastPause) {
          lastPause = pause;
          pspLog("trace pause %d step %d room %s\n", pause, frameNo, NAMES_room[(int)R.room]);
        }
        if (song != lastSong || served != lastServed || want != lastWant) {
          lastSong = song;
          lastServed = served;
          lastWant = want;
          pspLog("trace music step %d song %d served %d want %d\n", frameNo, song, served, want);
        }
        if (frameNo - lastAt >= 10) {
          lastAt = frameNo;
          pspLog("trace step %d %s inst %d phone %d pause %d art %d free %dKB quads %d GE %dus last %s %d/%d\n",
                 frameNo, NAMES_room[(int)R.room], (int)rt_all().size(), phone, pause, gs.art, freeBytes() / 1024,
                 gs.quads, (int)gs.ge, rt_lastObj < (uint32_t)NOBJECTS ? OBJECTS[rt_lastObj].name : "?",
                 (int)(rt_lastEv >> 8), (int)(rt_lastEv & 255));
        }
      }
      if (padEnd)
        deepSleep();
      if (slept())
        tired = false, woke = true;
      if (frameNo % 60 == 0 && !tired && scePowerGetCpuClockFrequencyInt() < 330)
        scePowerSetClockFrequency(333, 333, 166);
      if (woke) {
        woke = false;
        scePowerSetClockFrequency(333, 333, 166);
        pspSoundWoke();
        gfxWoke();
        gfxWarmPauseFonts();
        pauseSoon = testSleep ? 0 : 3;
        testSleep = false;
        pspLog("back from sleep at step %d in %s\n", frameNo, NAMES_room[(int)R.room]);
      }
      if (!ok)
        break;
      if ((int)R.room != here->room) {
        tell();
        here->objects = (int)rt_all().size();
        here = &rooms[here == &rooms[0]];
        const int was = rooms[here == &rooms[0]].room;
        for (int k : {was, (int)R.room})
          if (k >= 0 && !strcmp(NAMES_room[k], "rmPause"))
            logQuiet = now(), pace.due = 0;
        pauseQuiet = (int)R.room == pauseRoomId();
        here->room = (int)R.room;
        sinceNew = 0;
        first = {true, (int)stepT0 / 1000};
      } // into the pause menu or out of it: nothing to the card for a moment, and what the step took is not made up for
        // by leaving out pictures
      else {
        if (pauseQuiet && (int)R.room != pauseRoomId())
          pauseQuiet = false; // Start pressed when pausing was not possible (room fade)
        const uint32_t a = tLogic + drawTime();
        here->logic.add(tLogic);
        here->draw.add(drawTime());
        here->all.add(a);
        if (paintScreen)
          here->ge.add(gs.ge);
        if (first.due && sinceNew < 40)
          first.worst = std::max(first.worst, (int)a), first.skipped += !paintScreen,
          first.ge = paintScreen && sinceNew > 1 ? std::max(first.ge, (int)gs.ge) : first.ge;
        if (++sinceNew == 45)
          tell();
        if (here->all.n >= 3600) {
          const int k = here->room;
          here->objects = (int)rt_all().size();
          report(*here);
          here->room = k;
        }
      }
    }
    tell();
    here->objects = (int)rt_all().size();
    report(*here);
    pspLog("stack left %d\n", sceKernelGetThreadStackFreeSize(0));
    pspLog("left the game normally\n");
  }
  pspSoundReport();
  if (tape) {
    FILE* f = fopen((home + "/sound.raw").c_str(), "wb");
    if (f) {
      fwrite(tape, 4, pspSoundRecorded(), f);
      fclose(f);
    }
    pspLog("RECORDED\n");
  }
  saveCheck(true);
  for (int k = 0; k < 25 && saveLen; k++) {
    saveFlush();
    if (saveLen)
      sceKernelDelayThread(200000);
  }
  if (saveLen) {
    pspLog("progress could not be saved\n");
    sceDisplaySetFrameBuf((void*)0x44000000, 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_IMMEDIATE);
    pspDebugScreenInit();
    pspDebugScreenPrintf(
        "\n  Your progress could not be saved.\n  The Memory Stick is full, locked or was taken out.\n");
    sceKernelDelayThread(5000000);
  }
  logFlush();
  pspSoundEnd();
  pspLog("sound closed\n");
  logFlush();
  gfxEnd();
  sceKernelExitGame();
  return 0;
}
#endif
