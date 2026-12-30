// PSP-only pieces shared between gfx_ge.cpp and psp_main.cpp.
#pragma once
#include <cstdint>
#include <string>
struct GfxStats {
  int quads, batches, stamps, dropped, tiles, tileMem, tileQuads, early, back, art, artKB, artAhead, artMiss, listMost,
      quadMost;
  uint32_t artWorst; // art: sheets unpacked when needed, artAhead: before; artMiss: no room for one
  uint32_t ge, wait, shot;
  int late;
};
extern GfxStats gs;
extern bool gfxVsync, gfxDirect;
extern bool artBorrowed, artInList;
void artSleep(), artWake(), gfxWoke(), gfxWipe(), artIdle(uint32_t us, int room);
void gfxInit();
void gfxEnd();
extern std::string gfxShotName;
void pspLog(const char* f, ...);
void gfxDialogBegin();
void gfxDialogClear();
void gfxDialogPresent();
void gfxDialogEnd();  // system dialog (OSK) on top of the game picture
extern bool pspTrace; // a file "trace" next to the EBOOT: detailed progress in log.txt (for tracking down a crash)
