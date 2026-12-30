#pragma once
class Str;
enum {
  CLASSIC,
  MODERN,
  DPAD,
  LAYOUTS
}; // CLASSIC: the original scheme (face buttons aim, L picks up/throws, R attacks, UP locks, DOWN finishes, LEFT
   // looks). MODERN: the PSP demo's main preset with walking on the analog stick (stick walks in any direction;
   // D-pad aims; Cross executes/interacts; Circle skips; Square holds aim; Triangle locks; L picks up/throws; R
   // attacks). DPAD: the same with stick and D-pad changed over, for a stick that drifts
enum {
  CUSTOM_MAX = 8,
  PRESETS = LAYOUTS + CUSTOM_MAX
}; // additional control presets made in the editor, kept with the save
extern int padLayout, padAssist, padStick; // padStick: aim with the stick (Classic: the buttons that aimed walk;
                                           // Modern/D-Pad: stick and D-pad change over)
int layoutBase(int layout);                // built-in layout whose tuning a custom preset uses
int layoutNext(int from, int dir);         // next selectable preset (skips unused custom presets, wraps)
bool layoutCustom(int layout);             // layout is a created custom preset
const char* layoutCustomName(int layout);  // name given to a custom preset, or null
bool layoutSaved();                        // takes over the choice kept with the progress; false: there is none
void layoutWrite();                        // writes layout.dat from the current layout, assist and language
Str layoutPresetName(int layout);          // name shown for a built-in or custom preset
Str prompt(const Str& k);                  // what the chosen layout/bindings call a button or action
float layout_aim();                        // switches aiming with the stick/buttons, kept in aim.dat
const char* layoutWord(const char* en);    // a word of the layout/UI table in the current language
Str layoutButtonText(unsigned mask);       // button pictures/names for a binding mask
float layout_is_custom();                  // current layout/preset is a custom preset made in the editor
