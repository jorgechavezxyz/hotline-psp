// The button layouts the player can choose on the Controls page, and what each one calls its buttons. Everything that
// names a button asks here (prompt("...") in tools/project.py): the page, the tutorial, the hints during play
#include "engine.h"
#include "controls.h"
#include "lang.h"
#include "layout.h"
#include "rt.h"
#include <map>
#include <string>
int padLayout = CLASSIC, padAssist = 0,
    padStick = 0; // recordings and tests start like this; the PSP starts with MODERN and the assist (psp_main.cpp)
// the button pictures, characters of tools/psp_art.py
#define X_ "\1"
#define O_ "\2"
#define SQ_ "\3"
#define TRI_ "\4"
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
#define RIGHT_ "\x14"
static const char* const NAMES[LAYOUTS] = {"Classic", "Modern", "D-Pad"};
struct WordRow {
  const char* en;
  const char* fr;
  const char* pt;
  const char* es;
  const char* ru;
  const char* de;
  const char* pl;
  const char* it;
  const char* ja;
};
static const WordRow WORDS[] = {
    {"Modern", "Moderne", "Moderno", "Moderno", "Современный", "Modern", "Nowoczesny", "Moderno", "モダン"},
    {"D-Pad", "Croix", "Direcional", "Cruceta", "Крестовина", "Steuerkreuz", "Krzyżak", "Croce", "Dパッド"},
    {"the stick", "le stick", "o analógico", "el stick", "стик", "der Stick", "gałka", "la levetta", "スティック"},
    {"the D-pad", "la croix", "o direcional", "la cruceta", "крестовина", "das Steuerkreuz", "krzyżak", "la croce",
     "Dパッド"},
    {"Tap", "Appuie sur", "Toque em", "Pulsa", "Нажми", "Tippe", "Naciśnij", "Tocca", "タップ"},
    {"Hold", "Maintiens", "Segure", "Mantén", "Держи", "Halte", "Przytrzymaj", "Tieni", "長押し"},
    {"Press", "Appuie sur", "Pressione", "Pulsa", "Нажми", "Drücke", "Wciśnij", "Premi", "押す"},
    {"tap", "appuie sur", "toque em", "pulsa", "нажми", "tippe", "naciśnij", "tocca", "タップ"},
    {"press", "appuie sur", "pressione", "pulsa", "нажми", "drücke", "wciśnij", "premi", "押す"},
    {"Use", "Utilise", "Use", "Usa", "Используй", "Benutze", "Użyj", "Usa", "使う"},
    {"or", "ou", "ou", "o", "или", "oder", "lub", "o", "または"},
    {"CUSTOM", "PERSO", "PERSONALIZADO", "PERSONALIZADO", "СВОЙ", "EIGEN", "WŁASNY", "PERSONALIZZATO", "カスタム"},
    {"NEW PRESET", "NOUVEAU", "NOVO PRESET", "NUEVO PRESET", "НОВЫЙ ПРЕСЕТ", "NEUE VORGABE", "NOWY PRESET",
     "NUOVO PRESET", "新規プリセット"},
    {"DELETE PRESET", "SUPPRIMER PRESET", "EXCLUIR PRESET", "BORRAR PRESET", "УДАЛИТЬ ПРЕСЕТ", "PRESET LÖSCHEN",
     "USUŃ PRESET", "ELIMINA PRESET", "プリセットを削除"},
    {"PRESS SELECT AGAIN", "APPUIE ENCORE SELECT", "PRESSIONE SELECT DE NOVO", "PULSA SELECT OTRA VEZ",
     "НАЖМИ SELECT ЕЩЁ РАЗ", "SELECT NOCHMAL DRÜCKEN", "NACIŚNIJ SELECT PONOWNIE", "PREMI ANCORA SELECT",
     "もう一度SELECT"},
    {"AIM ASSIST", "AIDE VISÉE", "AJUDA DE MIRA", "AYUDA DE PUNTERÍA", "ПОМОЩЬ ПРИЦЕЛА", "ZIELHILFE", "POMOC CELOWANIA",
     "AIUTO MIRA", "エイムアシスト"},
    {"NONE", "AUCUN", "NENHUM", "NINGUNO", "НЕТ", "KEINE", "BRAK", "NESSUNO", "なし"},
    {"EDIT CONTROLS", "MODIFIER COMMANDES", "EDITAR CONTROLES", "EDITAR CONTROLES", "НАСТРОИТЬ УПРАВЛЕНИЕ",
     "STEUERUNG ÄNDERN", "EDYTUJ STEROWANIE", "MODIFICA COMANDI", "操作方法を編集"},
    {"RESET DEFAULTS", "VALEURS PAR DÉFAUT", "RESTAURAR", "RESTABLECER", "СБРОСИТЬ", "ZURÜCKSETZEN",
     "PRZYWRÓĆ DOMYŚLNE", "RIPRISTINA", "初期化"},
    {"AIM UP", "VISER HAUT", "MIRAR CIMA", "APUNTAR ARRIBA", "ПРИЦЕЛ ВВЕРХ", "ZIELEN OBEN", "CELUJ GÓRA", "MIRA SU",
     "上を狙う"},
    {"AIM DOWN", "VISER BAS", "MIRAR BAIXO", "APUNTAR ABAJO", "ПРИЦЕЛ ВНИЗ", "ZIELEN UNTEN", "CELUJ DÓŁ", "MIRA GIÙ",
     "下を狙う"},
    {"AIM LEFT", "VISER GAUCHE", "MIRAR ESQ.", "APUNTAR IZQ.", "ПРИЦЕЛ ВЛЕВО", "ZIELEN LINKS", "CELUJ LEWO",
     "MIRA SINISTRA", "左を狙う"},
    {"AIM RIGHT", "VISER DROITE", "MIRAR DIR.", "APUNTAR DER.", "ПРИЦЕЛ ВПРАВО", "ZIELEN RECHTS", "CELUJ PRAWO",
     "MIRA DESTRA", "右を狙う"},
    {"BACK", "RETOUR", "VOLTAR", "ATRÁS", "НАЗАД", "ZURÜCK", "WSTECZ", "INDIETRO", "もどる"},
    {"EDIT", "MODIFIER", "EDITAR", "EDITAR", "ИЗМЕНИТЬ", "ÄNDERN", "EDYTUJ", "MODIFICA", "編集"},
    {"CLEAR", "EFFACER", "LIMPAR", "BORRAR", "ОЧИСТИТЬ", "LEEREN", "WYCZYŚĆ", "CANCELLA", "クリア"},
    {"TOGGLE", "BASCULER", "ALTERNAR", "CAMBIAR", "ПЕРЕКЛЮЧИТЬ", "UMSCHALTEN", "PRZEŁĄCZ", "ALTERNA", "切り替え"},
    {"ACTION", "ACTION", "AÇÃO", "ACCIÓN", "ДЕЙСТВИЕ", "AKTION", "AKCJA", "AZIONE", "アクション"},
    {"BUTTONS", "BOUTONS", "BOTÕES", "BOTONES", "КНОПКИ", "TASTEN", "PRZYCISKI", "TASTI", "ボタン"},
    {"ATTACK", "ATTAQUER", "ATACAR", "ATACAR", "АТАКА", "ANGRIFF", "ATAK", "ATTACCO", "攻撃"},
    {"PICK UP", "RAMASSER", "PEGAR", "RECOGER", "ПОДОБРАТЬ", "AUFHEBEN", "PODNIEŚ", "RACCOGLI", "拾う"},
    {"LOOK", "REGARDER", "OLHAR", "MIRAR", "СМОТРЕТЬ", "SCHAUEN", "SPÓJRZ", "GUARDA", "見る"},
    {"LOCK", "VERROUILLER", "TRAVAR", "FIJAR", "ЗАХВАТ", "ZIELEN", "BLOKUJ", "BLOCCA", "ロック"},
    {"FINISH ENEMY", "ACHEVER", "FINALIZAR", "REMATE", "ПРИКОНЧИТЬ ВРАГА", "BESIEGEN", "DOBIJ", "FINISCI", "とどめ"},
    {"LANGUAGE", "LANGUE", "IDIOMA", "IDIOMA", "ЯЗЫК", "SPRACHE", "JĘZYK", "LINGUA", "言語"},
    {"RENAME", "RENOMMER", "RENOMEAR", "RENOMBRAR", "ПЕРЕИМЕНОВАТЬ", "UMBENENNEN", "ZMIEŃ NAZWĘ", "RINOMINA",
     "名前を変更"},
    {"Walk", "Marcher", "Ande", "Caminar", "Идти", "Gehen", "Poruszanie się", "Cammina", "歩く"},
    {"Aim", "Viser", "Mira", "Apuntar", "Цель", "Zielen", "Celowanie", "Mira", "照準"},
    {"Human Shield", "Bouclier humain", "Escudo Humano", "Escudo humano", "Человек-щит", "Menschlicher Schild",
     "Ludzka tarcza", "Scudo umano", "人間の盾"},
    {"Pause Menu", "Menu pause", "Menu de Pausa", "Menú Pausa", "Меню паузы", "Menü Pause", "Menu pauzy", "Menu pausa",
     "ポーズメニュー"},
    {"Restart", "Redémarrer", "Reiniciar", "Reiniciar", "Начать заново", "Neu starten", "Zacznij od nowa", "Riavvia",
     "リスタート"},
    {"Advance Dialogue", "Avancer le dialogue", "Avançar Diálogo", "Avanzar diálogo", "Продолжить диалог",
     "Dialog fortsetzen", "Przewiń dialog", "Avanza dialogo", "会話を進める"},
    {"Skip Dialogue", "Passer le dialogue", "Pular Diálogo", "Omitir diálogo", "Пропустить диалог",
     "Dialog überspringen", "Pomiń dialog", "Salta dialogo", "会話をスキップ"},
    {"LOCKED", "VERROUILLÉ", "BLOQUEADO", "BLOQUEADO", "ЗАКРЫТО", "GESPERRT", "ZABLOKOWANE", "BLOCCATO", "ロック"},
    {"By pressing", "En appuyant sur", "Pressionando", "Pulsando", "Нажав", "Drücke", "Naciskając", "Premendo", "押す"},
    {"By tapping", "En tapant sur", "Tocando", "Tocando", "Нажав", "Tippe", "Stukając", "Toccando", "タップ"},
    {"TO PROCEED!", "POUR CONTINUER", "PARA CONTINUAR", "PARA CONTINUAR", "ПРОДОЛЖИТЬ", "WEITER", "DALEJ",
     "PER CONTINUARE", "続ける"},
    {"I think I know what you", "Je crois savoir ce que tu", "Acho que sei o que você", "Creo que sé lo que",
     "Кажется, я знаю, чего", "Ich glaube, ich weiß, was", "Chyba wiem, czego", "Credo di sapere cosa", "何が欲しいか"},
    {"want... One moment.", "veux... Un instant.", "quer... Um momento.", "quieres... Un momento.",
     "ты хочешь... Секундочку.", "du willst... Einen Moment.", "chcesz... Chwileczkę.", "vuoi... Un momento.",
     "わかった…ちょっと待って。"},
    {"Classic", "Classique", "Clássico", "Clásico", "Классика", "Klassisch", "Klasyczny", "Classico", "クラシック"},
    {"Controls", "Commandes", "Controles", "Controles", "УПРАВЛЕНИЕ", "Steuerung", "Sterowanie", "Comandi", "操作方法"},
    {"STICK", "STICK", "ANALÓGICO", "STICK", "СТИК", "STICK", "GAŁKA", "LEVETTA", "スティック"},
    {"AIM WITH", "VISER AVEC", "MIRAR COM", "APUNTAR CON", "ПРИЦЕЛ", "ZIELEN MIT", "CELUJ", "MIRA CON", "エイム"},
    {"WALK UP", "MARCHER HAUT", "ANDAR CIMA", "CAMINAR ARRIBA", "ИДТИ ВВЕРХ", "GEHEN OBEN", "IDŹ GÓRA", "CAMMINA SU",
     "上へ歩く"},
    {"WALK DOWN", "MARCHER BAS", "ANDAR BAIXO", "CAMINAR ABAJO", "ИДТИ ВНИЗ", "GEHEN UNTEN", "IDŹ DÓŁ", "CAMMINA GIÙ",
     "下へ歩く"},
    {"WALK LEFT", "MARCHER GAUCHE", "ANDAR ESQ.", "CAMINAR IZQ.", "ИДТИ ВЛЕВО", "GEHEN LINKS", "IDŹ LEWO",
     "CAMMINA SINISTRA", "左へ歩く"},
    {"WALK RIGHT", "MARCHER DROITE", "ANDAR DIR.", "CAMINAR DER.", "ИДТИ ВПРАВО", "GEHEN RECHTS", "IDŹ PRAWO",
     "CAMMINA DESTRA", "右へ歩く"},
    {"ACHIEVEMENTS", "SUCCÈS", "CONQUISTAS", "LOGROS", "ДОСТИЖЕНИЯ", "ERFOLGE", "OSIĄGNIĘCIA", "OBIETTIVI",
     "アチーブメント"},
    {"ACHIEVEMENT UNLOCKED", "SUCCÈS DÉBLOQUÉ", "CONQUISTA DESBLOQUEADA", "LOGRO DESBLOQUEADO", "ДОСТИЖЕНИЕ ОТКРЫТО",
     "ERFOLG FREIGESCHALTET", "OSIĄGNIĘCIE ODBLOKOWANE", "OBIETTIVO SBLOCCATO", "アチーブメント解除"},
    {"UNLOCKED", "DÉBLOQUÉ", "DESBLOQUEADO", "DESBLOQUEADO", "ОТКРЫТО", "FREIGESCHALTET", "ODBLOKOWANE", "SBLOCCATO",
     "解除"},
    {"SECRET ACHIEVEMENT", "SUCCÈS SECRET", "CONQUISTA SECRETA", "LOGRO SECRETO", "СЕКРЕТНОЕ ДОСТИЖЕНИЕ",
     "GEHEIMER ERFOLG", "TAJNE OSIĄGNIĘCIE", "OBIETTIVO SEGRETO", "シークレット"},
    {"KEEP PLAYING TO UNLOCK", "JOUEZ POUR LE DÉBLOQUER", "CONTINUE JOGANDO PARA DESBLOQUEAR",
     "SIGUE JUGANDO PARA DESBLOQUEAR", "ПРОДОЛЖАЙТЕ ИГРУ, ЧТОБЫ ОТКРЫТЬ", "WEITERSPIELEN ZUM FREISCHALTEN",
     "GRAJ DALEJ, ABY ODBLOKOWAĆ", "CONTINUA A GIOCARE PER SBLOCCARE", "プレイを続けて解除"},
    {"SCROLL", "DÉFILER", "ROLAR", "DESPLAZAR", "ЛИСТАТЬ", "BLÄTTERN", "PRZEWIJAJ", "SCORRI", "スクロール"},
};
static const char* word(const char* en) {
  const char* c = langCode(langNowIndex());
  const WordRow* w = nullptr;
  for (auto& q : WORDS)
    if (!strcmp(q.en, en)) {
      w = &q;
      break;
    }
  if (!w)
    return en;
  if (!strcmp(c, "fr"))
    return w->fr;
  if (!strcmp(c, "pt"))
    return w->pt;
  if (!strcmp(c, "es"))
    return w->es;
  if (!strcmp(c, "ru"))
    return w->ru;
  if (!strcmp(c, "de"))
    return w->de;
  if (!strcmp(c, "pl"))
    return w->pl;
  if (!strcmp(c, "it"))
    return w->it;
  if (!strcmp(c, "ja"))
    return w->ja;
  return w->en;
}
static std::string button(unsigned mask) {
  static const struct {
    unsigned bit;
    const char* s;
  } B[] = {{P_TRIANGLE, TRI_}, {P_CIRCLE, O_},    {P_SQUARE, SQ_},    {P_CROSS, X_},
           {P_L, L_},          {P_R, R_},         {P_UP, UP_},        {P_DOWN, DOWN_},
           {P_LEFT, LEFT_},    {P_RIGHT, RIGHT_}, {P_START, "START"}, {P_SELECT, "SELECT"}};
  std::string o;
  for (auto& b : B)
    if (mask & b.bit) {
      if (!o.empty())
        o += "+";
      o += b.s;
    }
  return o.empty() ? std::string(word("NONE")) : o;
}
Str layoutButtonText(unsigned mask) {
  return Str::copy(button(mask).c_str());
}
Str prompt(const Str& k) {
  const char* s = k.c();
  const int layout = layoutBase(padLayout);
  const bool iso = scheme.iso != 0, stick = scheme.stick != 0, padWalk = iso && stick, faceWalk = !iso && stick;
  auto tap = [](const char* w, const std::string& b) {
    return std::string(w) + " " + b;
  };
  auto aimButtons = [&]() {
    unsigned masks[4] = {scheme.aimL, scheme.aimU, scheme.aimR, scheme.aimD};
    std::string v;
    for (unsigned m : masks)
      if (m)
        v += button(m);
    return v;
  };
  if (!strcmp(s, "achievements"))
    return Str::copy(word("ACHIEVEMENTS"));
  if (!strcmp(s, "assist"))
    return padAssist ? locS(1503, "ON") : locS(1504, "OFF");
  if (!strcmp(s, "assistlabel"))
    return Str::copy(word("AIM ASSIST"));
  if (!strcmp(s, "stick"))
    return Str::copy(word(stick ? "STICK" : "BUTTONS"));
  if (!strcmp(s, "sticklabel"))
    return Str::copy(word("AIM WITH"));
  if (!strcmp(s, "language"))
    return Str::copy(word("LANGUAGE"));
  if (!strcmp(s, "walkname"))
    return Str::copy(word("Walk"));
  if (!strcmp(s, "aimname"))
    return Str::copy(word("Aim"));
  if (!strcmp(s, "shieldname"))
    return Str::copy(word("Human Shield"));
  if (!strcmp(s, "pausename"))
    return Str::copy(word("Pause Menu"));
  if (!strcmp(s, "restartname"))
    return Str::copy(word("Restart"));
  if (!strcmp(s, "talkname"))
    return Str::copy(word("Advance Dialogue"));
  if (!strcmp(s, "skipname"))
    return Str::copy(word("Skip Dialogue"));
  if (!strcmp(s, "locked"))
    return Str::copy(word("LOCKED"));
  if (!strcmp(s, "renameword"))
    return Str::copy(word("RENAME"));
  if (!strcmp(s, "newpreset"))
    return Str::copy(word("NEW PRESET"));
  if (!strcmp(s, "deleteword"))
    return Str::copy(word("DELETE PRESET"));
  if (!strcmp(s, "deleteconfirm"))
    return Str::copy(word("PRESS SELECT AGAIN"));
  if (!strcmp(s, "aim") || !strcmp(s, "aimword") || (faceWalk && (!strcmp(s, "walk") || !strcmp(s, "walkword")))) {
    if (stick) {
      if (s[0] == 'a')
        return Str::copy(s[3] ? word("the stick") : NUB_);
    } else if (iso) {
      if (s[0] == 'a')
        return Str::copy(s[3] ? word("the D-pad") : PAD_);
    }
    std::string v = aimButtons();
    return Str::copy(v.empty() ? word("NONE") : v.c_str());
  }
  if (!strcmp(s, "aim_up"))
    return Str::copy(word(faceWalk ? "WALK UP" : "AIM UP"));
  if (!strcmp(s, "aim_down"))
    return Str::copy(word(faceWalk ? "WALK DOWN" : "AIM DOWN"));
  if (!strcmp(s, "aim_left"))
    return Str::copy(word(faceWalk ? "WALK LEFT" : "AIM LEFT"));
  if (!strcmp(s, "aim_right"))
    return Str::copy(word(faceWalk ? "WALK RIGHT" : "AIM RIGHT"));
  if (!strcmp(s, "editlabel"))
    return Str::copy(word("EDIT CONTROLS"));
  if (!strcmp(s, "resetlabel"))
    return Str::copy(word("RESET DEFAULTS"));
  if (!strcmp(s, "none"))
    return Str::copy(word("NONE"));
  if (!strcmp(s, "backword"))
    return Str::copy(word("BACK"));
  if (!strcmp(s, "proceed"))
    return Str::copy((std::string(X_) + " " + word("TO PROCEED!")).c_str());
  if (!strcmp(s, "barline1"))
    return Str::copy(word("I think I know what you"));
  if (!strcmp(s, "barline2"))
    return Str::copy(word("want... One moment."));
  if (!strcmp(s, "editword"))
    return Str::copy(word("EDIT"));
  if (!strcmp(s, "clearword"))
    return Str::copy(word("CLEAR"));
  if (!strcmp(s, "toggleword"))
    return Str::copy(word("TOGGLE"));
  if (!strcmp(s, "acthead"))
    return Str::copy(word("ACTION"));
  if (!strcmp(s, "btnhead"))
    return Str::copy(word("BUTTONS"));
  if (!strcmp(s, "act_fire"))
    return Str::copy(word("ATTACK"));
  if (!strcmp(s, "act_pick"))
    return Str::copy(word("PICK UP"));
  if (!strcmp(s, "act_look"))
    return Str::copy(word("LOOK"));
  if (!strcmp(s, "act_lock"))
    return Str::copy(word("LOCK"));
  if (!strcmp(s, "act_finish"))
    return Str::copy(word("FINISH ENEMY"));
  if (!strcmp(s, "name"))
    return layoutPresetName(padLayout);
  if (!strcmp(s, "walk"))
    return Str::copy(padWalk ? PAD_ : NUB_);
  if (!strcmp(s, "walkword"))
    return Str::copy(word(padWalk ? "the D-pad" : "the stick"));
  if (!strcmp(s, "attack")) {
    std::string v = button(scheme.btnFire);
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "btn_attack")) {
    std::string v = button(scheme.btnFire);
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "btn_pick")) {
    std::string v = button(scheme.btnPick);
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "btn_lock")) {
    std::string v = button(scheme.btnLock);
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "btn_aim")) {
    std::string v = button(scheme.hold ? scheme.btnPick : scheme.btnLook);
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "pick")) {
    std::string v = scheme.hold ? tap(word("Tap"), button(scheme.btnPick)) : button(scheme.btnPick);
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "Pick")) {
    std::string v = scheme.hold ? tap(word("Tap"), button(scheme.btnPick)) : tap(word("Press"), button(scheme.btnPick));
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "pickdo")) {
    std::string v = scheme.hold ? tap(word("tap"), button(scheme.btnPick)) : tap(word("press"), button(scheme.btnPick));
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "pickby"))
    return Str::copy(word(scheme.hold ? "By tapping" : "By pressing"));
  if (!strcmp(s, "look")) {
    std::string v = iso           ? tap(word("Hold"), button(scheme.btnLook))
                    : scheme.hold ? tap(word("Hold"), button(scheme.btnPick))
                                  : button(scheme.btnLook);
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "lookdo")) {
    std::string v = iso || scheme.hold ? tap(word("Hold"), button(iso ? scheme.btnLook : scheme.btnPick))
                                       : tap(word("Use"), button(scheme.btnLook));
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "lock") || !strcmp(s, "lockpage")) {
    std::string v = tap(word(scheme.lock ? "Tap" : "Hold"), button(scheme.btnLock));
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "lockdo")) {
    std::string v = tap(word(scheme.lock ? "tap" : "press"), button(scheme.btnLock));
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "skip")) {
    std::string v = tap(word("Hold"), button(scheme.btnSkip ? scheme.btnSkip : scheme.btnPick));
    return Str::copy(v.c_str());
  }
  if (!strcmp(s, "finish")) {
    if (!scheme.finish) {
      std::string v = button(scheme.btnFinish);
      return Str::copy(v.c_str());
    }
    std::string f = button(scheme.btnFire), b = button(scheme.btnFinish);
    return Str::copy((f == b ? f : f + " " + word("or") + " " + b).c_str());
  }
  if (!strcmp(s, "shield")) {
    std::string v = button(scheme.btnFinish);
    return Str::copy(v.c_str());
  }
  rt_warn("no such prompt");
  return Str("?");
}
const char* layoutWord(const char* en) {
  return word(en);
}
float layout_now() {
  return padLayout;
}
Str layoutPresetName(int layout) {
  if (layoutCustom(layout)) {
    if (const char* n = layoutCustomName(layout))
      return Str::copy(n);
    int n = layout - LAYOUTS + 1;
    std::string v = std::string(word("CUSTOM")) + " " + std::to_string(n);
    return Str::copy(v.c_str());
  }
  int k = layout >= 0 && layout < LAYOUTS ? layout : MODERN;
  return Str::copy(word(NAMES[k]));
}
void layoutWrite() {
  std::string v;
  int l = padLayout;
  if (l >= 10)
    v += char('0' + l / 10);
  v += char('0' + l % 10);
  v += char('0' + padAssist);
  files["layout.dat"] = v;
  files["lang.dat"] = std::string(1, char('0' + (langNowIndex() % 10)));
  filesVer++;
}
float layout_set(float l, float a) { // chosen on the page: kept with the progress
  int k = (int)l;
  if (k < 0 || k >= PRESETS || (k >= LAYOUTS && !layoutCustom(k)))
    k = ((k % LAYOUTS) + LAYOUTS) % LAYOUTS;
  padLayout = k;
  padAssist = a > 0;
  layoutWrite();
  return 0;
}
float layout_step(float dir) {
  int k = layoutNext(padLayout, dir < 0 ? -1 : 1);
  return layout_set((float)k, (float)padAssist);
}
float layout_assist() {
  return padAssist;
}
float layout_aim() { // the other way to aim, for every layout. A file of its own: older versions read layout.dat
  padStick = !padStick;
  files["aim.dat"] = padStick ? "1" : "0";
  filesVer++;
  scheme = schemeOf(padLayout, padAssist);
  return padStick;
}
float layout_is_custom() {
  return layoutCustom(padLayout) ? 1.0f : 0.0f;
}
bool layoutSaved() {
  padStick = 0;
  if (auto a = files.find("aim.dat"); a != files.end())
    padStick = a->second == "1";
  auto f = files.find("layout.dat");
  if (f == files.end())
    return false;
  const std::string& v = f->second;
  int l = -1, a = -1, g = 0;
  auto gf = files.find("lang.dat");
  bool hasLang = gf != files.end() && !gf->second.empty();
  if (hasLang) {
    g = gf->second[0] - '0';
    if (v.size() == 3)
      l = (v[0] - '0') * 10 + (v[1] - '0'), a = v[2] - '0';
    else if (v.size() >= 2)
      l = v[0] - '0', a = v[1] - '0';
  } else {
    // saves from the fork kept the language in layout.dat
    if (v.size() == 4)
      l = (v[0] - '0') * 10 + (v[1] - '0'), a = v[2] - '0', g = v[3] - '0';
    else if (v.size() >= 3)
      l = v[0] - '0', a = v[1] - '0', g = v[2] - '0';
    else if (v.size() >= 2)
      l = v[0] - '0', a = v[1] - '0';
  }
  if (l < 0 || l >= PRESETS || a < 0 || a > 1 || g < 0 || (l >= LAYOUTS && !layoutCustom(l)))
    return false;
  if (g >= langCount())
    g = 0;
  padLayout = l;
  padAssist = a;
  langSetIndex(g);
  return true;
}
