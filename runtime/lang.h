// Languages: text of the game's localization table, switching, and the _INT/_JP font variants.
#pragma once
#include "rt.h"
#include <string>
bool langLoad(const std::string& dir);      // data/lang.bin or .z; without it English only
int langCount();
const char* langCode(int i);
const char* langName(int i);
int langFind(const char* codeOrName);       // index or -1
int langNowIndex();
void langSetIndex(int i);                   // switch language and its font variants
int langFont(int f);                        // font resource in the current language
int langFontIntl(int f);                    // current language variant, or the international one for English/base fonts
int utf8Decode(const char*& p);             // one code point, advances p
void utf8Append(std::string& o, int cp);
// GML functions (builtins.txt)
float lang_now(); float lang_count(); float lang_set(float i); Str lang_name(float i);
