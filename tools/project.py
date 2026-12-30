"""Load a GameMaker: Studio 1.x project: every piece of code parsed, plus object, room and resource tables."""

import os, re, sys, glob, xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gml


def once(a, b):
    def f(t):
        assert t.count(a) == 1, a
        return t.replace(a, b)

    return f


CHANGES = {
    ("objGoreSurface", (0, "0")): once("scale = 2", "scale = 1")
}  # our edits to the game's code. Blood layer at screen size: 2x only helps on a PC display


# Stacked copies a quarter pixel apart (menu logo) or in one colour (score text): at PSP size the ones left out were hidden under the next. The last copies always stay
def every(*rs):
    def f(t):
        for a, b in rs:
            t = once(a, b)(t)
        return t

    return f


_K = "(i mod 4 = 0 or i + 2 > 1 + (coldir - 90) * 0.4"
CHANGES[("objTitleUpdated", (3, "0"))] = every(
    (
        "        draw_sprite_ext(sprTitle, 0, lengthdir_x(i",
        "        if " + _K + ") draw_sprite_ext(sprTitle, 0, lengthdir_x(i",
    ),
    (
        "if i < times draw_sprite_ext(sprTitle, 1,",
        "if i < times and (i mod 2 = 0 or i + 1 >= times) draw_sprite_ext(sprTitle, 1,",
    ),
)
CHANGES[("objScoreDetails", (3, "0"))] = every(
    (
        "draw_text_transformed((room_width-50)-string_width(mystring)*0.325",
        "if i mod 2 = 0 or i + 2 > times draw_text_transformed((room_width-50)-string_width(mystring)*0.325",
    ),
)
# one bullet while hitting an enemy on the ground with bare hands: half of the time the player was taken away without dying, no body, no "TO RESTART"
for _o in ("objEnemyBash", "objPHoboBash", "objPBodyguardBash", "objPKillBodyguard"):
    CHANGES[(_o, (4, "objEBullet"))] = once(
        "if bullets>1 or round(random(1)) or energie<0 {", "if bullets>1 or round(random(1)) or energie<0 or 1 {"
    )
# the credits' light: two layers three times the room's size (5.4 MB, 9 million points a step: several times what the PSP's graphics chip can do). The same sum is now in the engine (glow_*, runtime/gfx.h), at the room's size on the PSP
_BIG = "global.surf%d=surface_create(room_width*3,room_height*3)\n"
_WIPE = "surface_set_target(global.surf%d)\ndraw_clear_alpha(c_black,0)\nsurface_reset_target()\n"
CHANGES[("objCredits", (0, "0"))] = lambda t: swap(
    (_BIG % 2 + _BIG % 3, ""), (_WIPE % 2 + _WIPE % 3, "glow_start(global.surf1)\n")
)(t)


def _light(t):
    for k in (2, 3):
        t = once("if !surface_exists(global.surf%d) {\n" % k + _BIG % k + _WIPE % k + "}\n", "")(t)
    a = t.index("surface_set_target(global.surf3)\ndraw_surface_ext(global.surf2,0,0,1,1,0,c_white,0.998)")
    e = "draw_set_blend_mode(bm_normal)\nsurface_reset_target()"
    b = t.index(e, a) + len(e)
    assert (
        "with objSpread draw_sprite_ext(sprite_index,image_index,x*3,y*3,image_xscale*3,image_yscale*3,image_angle,merge_color(c_white,c_yellow,random(1)),image_alpha)"
        in t[a:b]
    )
    return t[:a] + "glow_step()\nwith objSpread glow_spot(merge_color(c_white,c_yellow,random(1)))\n" + t[b:]


CHANGES[("objCredits", (3, "0"))] = _light
CHANGES[("objCredits", (8, "0"))] = lambda t: re.sub(
    r"draw_surface_ext\(global\.surf2,0,0,1/3,1/3,0,(merge_color\(.*\)),0\.4\)\n", r"glow_draw(\1,0.4)\n", t, count=1
)
# PSP buttons instead of keys and mouse, a direct exit from the menu, and a controls page that lists the real PSP controls
import psp_art as B


def swap(*rs):  # every occurrence, at least one
    def f(t):
        for a, b in rs:
            assert a in t, a
            t = t.replace(a, b)
        return t

    return f


def line(*rs):  # a whole pair of dialogue lines: line1[n]/line2[n] with this old text get the new text
    return swap(*[('"%s"' % a, '"%s"' % b) for a, b in rs])


CHANGES[("objDreamPlayer", (2, "0"))] = once(
    'global.pretitle="ELEVENTH CHAPTER"', 'global.pretitle="TWELFTH CHAPTER"'
)  # Trauma's title card; its rooms and the chapter list say twelfth, the eleventh is Deadline
CHANGES[("objPuzzle", (3, "0"))] = lambda t: once(
    "{global.puzzledone=1 ", '{file_text_close(file_text_open_write("puzzled")) global.puzzledone=1 '
)(
    swap(("objPause.", "objPauseUpdated."))(t)
)  # the pause menu had been replaced: closing the letter puzzle opened it again for ever
P = lambda k: '"+prompt("%s")+"' % k  # inside a text: what the chosen layout calls this button (runtime/layout.cpp)
_TALK = line(
    ("Press the left mouse button", "Press " + P("attack")),
    ("To do this you press space.", "To do this you press " + P("finish") + "."),
    ("Left mouse button to punch!", P("attack") + " to punch!"),
    ("Space to finish!", P("finish") + " to finish!"),
    ("Press the right mouse button", P("Pick")),
    ("Then you press the left", "Then you press " + P("attack")),
    ("mouse button to swing it!", "to swing it!"),
    ("Right mouse to pick up!", P("pick") + " to pick up!"),
    ("Left mouse to swing it!", P("attack") + " to swing it!"),
    ("Just press the right mouse", "Just " + P("pickdo") + ","),
    ("button, can you handle that?", "can you handle that?"),
    ("Use the shift button to look ", P("lookdo") + " to look"),
    ("You can press the scroll", "You can " + P("lockdo")),
    ("wheel to lock on to enemies.", "to lock on to enemies."),
    ("Just make sure to place your", "Just make sure to aim"),
    ("crosshair over them first!", "towards them first!"),
    ("Right mouse button to grab!", P("pick") + " to grab!"),
    ("Shift to look!", P("look") + " to look!"),
    ("Left mouse button to shoot!", P("attack") + " to shoot!"),
    ("Scroll wheel to lock on!", P("lock") + " to lock on!"),
    ("By pressing your right", P("pickby")),
    ("mouse button.", B.L + "."),
)
_STICK = '""+prompt("aimname")+" "+prompt("aim")'
_WALK_LINE = 'my_id.line1[1]=""+prompt("walkname")+" "+prompt("walk")'
_AIM_LINE = 'my_id.line2[1]=""+prompt("aimname")+" "+prompt("aim")'
# The tutorial in the console version of the game, as text of the localization table: the control names are filled in by runtime/lang.cpp, which also translates the lines.
_X08 = "\b"
_TALK_PSP = swap(
    ('my_id.line1[1]="This game is controlled with"', _WALK_LINE),
    ('my_id.line2[1]="your "+upkey+leftkey+downkey+rightkey+"-keys and MOUSE."', _AIM_LINE),
    ('my_id.line1[5]="I think I know what you"', 'my_id.line1[5]=""+prompt("barline1")'),
    ('my_id.line2[5]="want... One moment."', 'my_id.line2[5]=""+prompt("barline2")'),
    ('"Press the left mouse button"', '"Press %ATTACK_CONTROL%"'),
    ('"To do this you press space."', '"To do this you press the"'),
    ('"You got it? Are you sure?"', '"' + _X08 + ' button. You got it? "'),
    ('"Left mouse button to punch!"', '"%ATTACK_CONTROL% to punch!"'),
    ('"Space to finish!"', '"' + _X08 + ' button to finish!"'),
    ('"Press the right mouse button"', '"Press %THROW_CONTROL%"'),
    ('"Then you press the left"', '"Then you press %ATTACK_CONTROL%"'),
    ('"mouse button to swing it!"', '"to swing it!"'),
    ('"Right mouse to pick up!"', '"%THROW_CONTROL% to pick up!"'),
    ('"Left mouse to swing it!"', '"%ATTACK_CONTROL% to swing it!"'),
    ('"Just press the right mouse"', '"Just press %THROW_CONTROL%"'),
    ('"button, can you handle that?"', '"can you handle that?"'),
    ('"Use the shift button to look "', '"Use %AIM_CONTROL% to look "'),
    ('"You can press the scroll"', '"You can press %LOCK_CONTROL%"'),
    ('"wheel to lock on to enemies."', '"to lock on to enemies."'),
    ('"crosshair over them first!"', '"crosshair close to them first!"'),
    ('"Right mouse button to grab!"', '"%THROW_CONTROL% to grab!"'),
    ('"Shift to look!"', '"%AIM_CONTROL% to look!"'),
    ('"Left mouse button to shoot!"', '"%ATTACK_CONTROL% to shoot!"'),
    ('"Scroll wheel to lock on!"', '"%LOCK_CONTROL% to lock on!"'),
    ('"By pressing your right"', '"By pressing %THROW_CONTROL%"'),
    ('"mouse button."', '""'),
)
CHANGES[("script", "scrGetMessage")] = lambda t: _TALK_PSP(t)


# the accented letters of the French texts (Phil's mask) are lost in this source, and the font has none: the plain letter of the word meant; all the others were an e
def _plain(t):
    import re

    q = "\ufffd"
    for a, b in (
        ("COMME " + q + "A", "COMME CA"),
        ("gar" + q + "ons", "garcons"),
        ("b" + q + "tard", "batard"),
        ("PLA" + q + "T", "PLAIT"),
        ("AUCUNE O" + q, "AUCUNE OU"),
        ("l" + q + "-bas", "la-bas"),
        ("pas l" + q + "!", "pas la!"),
        ('"' + q + " vous dire", '"a vous dire'),
    ):
        assert a in t, a
        t = t.replace(a, b)
    t = re.sub('(?<=[" ])' + q + "(?= )", "A", t)
    t = re.sub("(?<=[a-z])" + q + "|" + q + "(?=[a-z])", "e", t)
    return t.replace(q, "E")


def _french_messages(t):
    t = once('my_id.line1[1]="This game is controlled with"', _WALK_LINE)(t)
    return once('"your WASD-keys and MOUSE."', _STICK)(_TALK(_plain(t)))


CHANGES[("script", "scrGetMessageFrench")] = _french_messages
_XIO = '"%s"+" TO RESTART!"' % B.CROSS
CHANGES[("script", "scrScoreDrawStory")] = swap(
    ('global.restartkey + " TO RESTART!"', _XIO),
    ('"[SHIFT] TO AIM"', '"%AIM_CONTROL% TO AIM"'),
    ('"[RIGHT MOUSE] TO TAKE WEAPON"', '"%THROW_CONTROL% TO TAKE WEAPON"'),
    ('"[RIGHT MOUSE] TO THROW WEAPON"', '"%THROW_CONTROL% TO THROW WEAPON"'),
    ('"[SPACE] FOR GROUND KILLS"', '"' + _X08 + ' FOR GROUND KILLS"'),
)


def _story_ammo(t):
    t = once('global.restartkey+" TO RESTART!"', _XIO)(t)
    a = "if showammo=1 {\n\n\ndraw_set_valign(fa_top)"
    assert a in t
    return t.replace(
        a,
        "if showammo=1 {\ndraw_set_color(c_black)\n"
        "draw_rectangle(0,view_hview[0]-45,8+string_width(ammostring)+8,view_hview[0]-23,0)\n"
        "draw_set_valign(fa_top)",
        1,
    )


CHANGES[("script", "scrStoryDrawAmmo")] = _story_ammo


def _score_draw(t):
    t = once('ammostring = "R TO RESTART!"', "ammostring = " + _XIO)(t)
    return once('ammostring = "ENTER TO PROCEED!"', 'ammostring = prompt("proceed")')(t)


CHANGES[("script", "scrScoreDraw")] = _score_draw
CHANGES[("objEffectorHouse", (8, "0"))] = once('"R TO RESTART!"', _XIO)
# title menu: Start, Continue, Achievements, Options (Controls, Volume and Language inside), Exit. No leaderboards; volume is kept when its page is left
CHANGES[("script", "scrInitMainMenu")] = once(
    'alt[2] = "LEADERBOARDS";\nalt[3] = "OPTIONS";\nalt[4] = "EXIT GAME";\nselectionMax = 4;',
    'alt[2] = prompt("achievements");\nalt[3] = "OPTIONS";\nalt[4] = "EXIT GAME";\nselectionMax = 4;',
)
CHANGES[("script", "scrInitMenuOptions")] = lambda t: """scrMainMenuReset();
alt[0] = "CONTROLS";
alt[1] = "VOLUME";
alt[2] = prompt("language");
selectionMax = 2;
"""
CHANGES[("script", "scrMainMenuSelections")] = lambda t: """if (select == 0 && level = 0) {
    sxeasy_stop();
    sxeasy_setVolume(0);
    sxeasy_play(working_directory + "\\Static.mp3");
    room = nextlevel;
}

if (select == 0 && level == 1) {
    room = rmControls;
}

if (select == 1 && level == 0) {
    room = rmLevelSelect;
}

if (select == 2 && level == 0) {
    ach_open();
}

if (select == 4 && level == 0) {
    game_end();
}
"""


# progress/achievements are local and always on (the Steam DLL is not used on the PSP)
CHANGES[("script", "SteamSetAchievement")] = lambda t: "return ach_unlock(argument0);\n"
CHANGES[("script", "SteamIncStat")] = lambda t: "ach_inc_stat(argument0, argument1);\n"
CHANGES[("script", "SteamCheckFinal")] = lambda t: "return ach_check_final();\n"


def _menu_cross(t):
    t = (
        "if fade or wait>0 exit\nwait=3\n" + t
    )  # the PSP maps CROSS to Enter and mouse button 1 together; one press must act once
    t = once(
        """    if select = 2 {
        fade = 1;
     }
    if select = 3 {
        level = 1
        select = 0
        scrInitMenuOptions();
        exit
    }
    if select = 4 {
        fade = 1;
        file_delete(working_directory + "\\skip");
    }""",
        """    if select = 2 {
        fade = 1;
    }
    if select = 3 {
        level = 1
        select = 0
        scrInitMenuOptions();
        exit
    }
    if select = 4 {
        fade = 1;
        file_delete(working_directory + "\\skip");
    }""",
    )(t)
    t = once(
        """if level = 1 {
    if select = 0 {
        scrInitScore();
        fade = 1;
    }
    if select = 1 {
        level = 2;
        select = 0;
        scrInitMenuMusic();
        exit;
    }
}""",
        """if level = 1 {
    if select = 0 {
        scrInitScore();
        fade = 1;
    }
    if select = 1 {
        level = 2;
        select = 0;
        scrInitMenuMusic();
        exit;
    }
    if select = 2 {
        level = 5;
        select = 0;
        exit;
    }
}""",
    )(t)
    t = once(
        """if level = 2 {
    if select = 1 {
        scrSaveVol()
        level = 1
        select = 0
        scrInitMenuOptions();
        exit
    }
}""",
        """if level = 2 {
    scrSaveVol()
    level = 1
    select = 0
    scrInitMenuOptions();
    exit
}

if level = 5 {
    level = 1
    select = 2
    scrInitMenuOptions();
    exit
}""",
    )(t)
    return t


CHANGES[("objTitleUpdated", (9, "13"))] = _menu_cross
CHANGES[("objTitleUpdated", (9, "27"))] = lambda t: once(
    """if (fade) exit;
switch (level) {
    case 1:
        select=0;
        scrInitMainMenu();
        level=0;
        break;
    case 2:
    case 3:
    case 4:
        scrInitMenuOptions();
        select=0;
        level=1;
        break;
    default:
        file_delete(working_directory+"\\skip"); 
        fade=1;
        select=4;
        break;
}""",
    """if (fade) exit;
scrSaveVol();
switch (level) {
    case 1:
        select=0;
        scrInitMainMenu();
        level=0;
        break;
    case 2:
    case 3:
    case 4:
        scrInitMenuOptions();
        select=0;
        level=1;
        break;
    case 5:
        scrInitMenuOptions();
        select=2;
        level=1;
        break;
    default:
        file_delete(working_directory+"\\skip"); 
        fade=1;
        select=4;
        break;
}""",
)(t)
_LANG_PAGE = (
    "if level = 5 {\n"
    "amount = 0.5 + lengthdir_x(0.5, dir * 10)\n"
    "draw_set_color(merge_color(c_white, c_aqua, amount))\n"
    'draw_text(x + 1, y + 56 + 1, prompt("language"))\n'
    "amount = 0.5 - lengthdir_x(0.5, dir * 10)\n"
    "draw_set_color(merge_color(c_white, c_aqua, amount))\n"
    'draw_text(x, y + 56, prompt("language"))\n'
    "repeats = 6 + lengthdir_x(5, dir * 10)\n"
    "repeat(repeats) {\n"
    "draw_set_color(merge_color(c_fuchsia, c_white, ii * 0.085))\n"
    'draw_text(x + ii, y + 76, "' + B.L + ' < "+lang_name(lang_now())+" > ' + B.R + '")\n'
    "ii += 1\n"
    "}\n"
    "}\n\n"
)


def _title_menu(t):
    t = every(
        ("if level = 1 {\n    repeat(5) {", "if level = 1 {\n    repeat(3) {"),
    )(t)
    return once(
        "draw_set_blend_mode(bm_normal)\n\nif coldir > 90 {",
        _LANG_PAGE + "draw_set_blend_mode(bm_normal)\n\nif coldir > 90 {",
    )(t)


_title_step = CHANGES[("objTitleUpdated", (3, "0"))]
CHANGES[("objTitleUpdated", (3, "0"))] = lambda t: _title_step(_title_menu(t))
_LANG_PREV = "if level=5 {\nif fade=1 or wait>0 exit\nwait=3\nif lang_count()>1 lang_set(lang_now()-1)\nexit\n}\n"
_LANG_NEXT = "if level=5 {\nif fade=1 or wait>0 exit\nwait=3\nif lang_count()>1 lang_set(lang_now()+1)\nexit\n}\n"
CHANGES[("objTitleUpdated", (9, "68"))] = lambda t: _LANG_NEXT + t
CHANGES[("objTitleUpdated", (9, "65"))] = lambda t: _LANG_PREV + t


def _then(key, fn):
    prev = CHANGES.get(key, lambda t: t)
    CHANGES[key] = lambda t: fn(prev(t))


# global lists are created once and reused: GameMaker's ds_list objects are not freed when a global variable is overwritten
_LIST_INIT = """if global.listsready = 0 {
    global.listsready = 1
    global.bonuslist = ds_list_create()
    global.roomlist = ds_list_create()
    global.showlist = ds_list_create()
}"""
_then(("objTitle", (0, "0")), once("global.bonuslist=ds_list_create()", _LIST_INIT + "\nds_list_clear(global.bonuslist)"))
_then(
    ("objTitleUpdated", (0, "0")),
    once("global.bonuslist= ds_list_create();", _LIST_INIT + "\nds_list_clear(global.bonuslist)"),
)
for _script, _var, _line in (
    ("scrResetStory", "global.roomlist", "global.roomlist=ds_list_create()"),
    ("scrCreateBonusList", "global.bonuslist", "global.bonuslist=ds_list_create()"),
    ("scrCompileBonusList", "global.showlist", "global.showlist=ds_list_create()"),
):
    _then(("script", _script), once(_line, _LIST_INIT + "\nds_list_clear(%s)" % _var))
CHANGES[("objSurfaceManager", (1, "0"))] = lambda t: t.rstrip() + "\nds_list_destroy(surflist)\n"
# the title always plays the menu track (also on the very first launch) at the saved volume; coming back from a tab keeps it running
_then(
    ("objTitleUpdated", (0, "0")),
    once(
        "scrLoadVol();",
        'scrLoadVol();\nif global.currentsong = 0 {sxeasy_play(working_directory + "\\HorseSteppin.mp3")} else {sxeasy_setVolume(1)}',
    ),
)
# only Start Game fades the title music out; Options -> Controls enters another room and must keep it playing
_then(
    ("objTitleUpdated", (8, "0")),
    once(
        "if (select == 0) {\n            sxeasy_setVolume(c_amount * (1 / 180));\n        }",
        "if (select == 0 && level == 0) {\n            sxeasy_setVolume(c_amount * (1 / 180));\n        }",
    ),
)


# HUD hints, score and ammo: keep the original movement and tilt, with every glyph upright on the pixel grid
def _crisp_hud(t):
    for a, b in (
        (
            "draw_text_transformed(view_wview[0] - 18 - string_width(scorestring) * 0.5 + lengthdir_x(1, dir), 20 + lengthdir_y(1, dir), scorestring, 1, 1, lengthdir_x(2, dir * 1.34))",
            "draw_text_pixel(view_wview[0] - 18 - string_width(scorestring) * 0.5 + lengthdir_x(1, dir), 20 + lengthdir_y(1, dir), scorestring, lengthdir_x(2, dir * 1.34))",
        ),
        (
            "draw_text_transformed(view_wview[0] - 18 - string_width(scorestring) * 0.5 + lengthdir_x(1, dir - 180), 20 + lengthdir_y(1, dir - 180), scorestring, 1, 1, lengthdir_x(2, dir * 1.34 - 10))",
            "draw_text_pixel(view_wview[0] - 18 - string_width(scorestring) * 0.5 + lengthdir_x(1, dir - 180), 20 + lengthdir_y(1, dir - 180), scorestring, lengthdir_x(2, dir * 1.34 - 10))",
        ),
        (
            "draw_text_transformed(18 + string_width(ammostring) * 0.5 + lengthdir_x(1, dir), view_hview[0] - ammoy + lengthdir_y(1, dir), ammostring, 1, 1, lengthdir_x(2, dir * 1.34))",
            "draw_text_pixel(18 + string_width(ammostring) * 0.5 + lengthdir_x(1, dir), view_hview[0] - ammoy + lengthdir_y(1, dir), ammostring, lengthdir_x(2, dir * 1.34))",
        ),
        (
            "draw_text_transformed(18 + string_width(ammostring) * 0.5 + lengthdir_x(1, dir - 180), view_hview[0] - ammoy + lengthdir_y(1, dir - 180), ammostring, 1, 1, lengthdir_x(2, dir * 1.34 - 10))",
            "draw_text_pixel(18 + string_width(ammostring) * 0.5 + lengthdir_x(1, dir - 180), view_hview[0] - ammoy + lengthdir_y(1, dir - 180), ammostring, lengthdir_x(2, dir * 1.34 - 10))",
        ),
    ):
        t = t.replace(a, b)
    return t


_then(("script", "scrScoreDraw"), _crisp_hud)
_then(
    ("script", "scrScoreDrawStory"),
    lambda t: _crisp_hud(t.replace("string_width(finishstring) * 0.375", "string_width(finishstring) * 0.5"))
    .replace(
        "if finish = 1 draw_text_transformed(view_wview[0] / 2 + lengthdir_x(0.5, dir), view_hview[0] - 11 + lengthdir_x(0.5, dir), finishstring, 0.75, 0.75, lengthdir_x(2, dir * 1.34 + 90))",
        "if finish = 1 draw_text_pixel(view_wview[0] / 2 + lengthdir_x(0.5, dir), view_hview[0] - 11 + lengthdir_x(0.5, dir), finishstring, lengthdir_x(2, dir * 1.34 + 90))",
    )
    .replace(
        "if finish = 1 draw_text_transformed(view_wview[0] / 2 + lengthdir_x(0.5, dir - 180), view_hview[0] - 11 + lengthdir_x(0.5, dir - 180), finishstring, 0.75, 0.75, lengthdir_x(2, dir * 1.34 + 100))",
        "if finish = 1 draw_text_pixel(view_wview[0] / 2 + lengthdir_x(0.5, dir - 180), view_hview[0] - 11 + lengthdir_x(0.5, dir - 180), finishstring, lengthdir_x(2, dir * 1.34 + 100))",
    ),
)


def _crisp_house(t):
    for a, b in (
        (
            "if ammoy>-32 draw_text_transformed(18+string_width(ammostring)*0.5+lengthdir_x(1,dir),view_hview[0]-ammoy+lengthdir_y(1,dir),ammostring,1,1,lengthdir_x(2,dir))",
            "if ammoy>-32 draw_text_pixel(18+string_width(ammostring)*0.5+lengthdir_x(1,dir),view_hview[0]-ammoy+lengthdir_y(1,dir),ammostring,lengthdir_x(2,dir))",
        ),
        (
            "if ammoy>-32 draw_text_transformed(18+string_width(ammostring)*0.5+lengthdir_x(1,dir-180),view_hview[0]-ammoy+lengthdir_y(1,dir-180),ammostring,1,1,lengthdir_x(2,dir-10))",
            "if ammoy>-32 draw_text_pixel(18+string_width(ammostring)*0.5+lengthdir_x(1,dir-180),view_hview[0]-ammoy+lengthdir_y(1,dir-180),ammostring,lengthdir_x(2,dir-10))",
        ),
        (
            "draw_text_transformed(18+string_width(ammostring)*0.5+lengthdir_x(1,dir),view_hview[0]-ammoy+lengthdir_y(1,dir),ammostring,1,1,lengthdir_x(2,dir*1.34))",
            "draw_text_pixel(18+string_width(ammostring)*0.5+lengthdir_x(1,dir),view_hview[0]-ammoy+lengthdir_y(1,dir),ammostring,lengthdir_x(2,dir*1.34))",
        ),
        (
            "draw_text_transformed(18+string_width(ammostring)*0.5+lengthdir_x(1,dir-180),view_hview[0]-ammoy+lengthdir_y(1,dir-180),ammostring,1,1,lengthdir_x(2,dir*1.34-10))",
            "draw_text_pixel(18+string_width(ammostring)*0.5+lengthdir_x(1,dir-180),view_hview[0]-ammoy+lengthdir_y(1,dir-180),ammostring,lengthdir_x(2,dir*1.34-10))",
        ),
    ):
        t = t.replace(a, b)
    return t


_then(("objEffectorHouse", (8, "0")), _crisp_house)
# the Controls page: everything on one page instead of one move at a time, in the page's own colours; the man in the middle goes through his weapons. Left and right change the preset, up and down what aims (buttons or stick), CROSS the aim assist, SQUARE opens the in-game binding editor, where TRIANGLE copies the bindings into a new custom preset
_ROWS = [
    ("walkname", 'prompt("walk")'),
    ("aimname", 'prompt("aim")'),
    ("act_fire", 'prompt("attack")'),
    ("act_pick", 'prompt("pick")'),
    ("act_look", 'prompt("look")'),
    ("act_lock", 'prompt("lockpage")'),
    ("act_finish", 'prompt("finish")'),
    ("shieldname", 'prompt("shield")'),
    ("pausename", '"START"'),
    ("restartname", '"%s"' % B.CROSS),
    ("talkname", '"%s"' % B.CROSS),
    ("skipname", 'prompt("skip")'),
]
_ACTIONS = ["act_fire", "act_pick", "act_look", "act_lock", "act_finish", "aim_up", "aim_down", "aim_left", "aim_right"]
_POSES = "sprPWalkUnarmed sprPAttackPunch sprPWalkBat sprPAttackBat sprPWalkShotgun sprPAttackShotgun sprPWalkSilencer sprPAttackSilencer".split()
_KEYS = "if wait>0 or fade=1 exit\nwait=3\n"
CHANGES[("script", "scrInitControls")] = (
    lambda t: t
    + '\nmove[0]="CONTROLS"\nsprite[0]=sprPWalkUnarmed\npose=0\n'
    + "\n".join('rowname[%d]=prompt("%s")' % (i, n) for i, (n, _) in enumerate(_ROWS))
    + "\n"
    + "\n".join("poses[%d]=%s" % q for q in enumerate(_POSES))
)
CHANGES[("objShowControls", (0, "0"))] = lambda t: t + "\nedopen=0\nedact=0\nedbtn=0\ndelask=0\n"
CHANGES[("objShowControls", (2, "1"))] = (
    lambda t: "pose=(pose+1) mod %d\nsprite_index=poses[pose]\nimage_index=0\nimage_yscale=1\nif pose mod 2=0 alarm[1]=70 else alarm[1]=50"
    % len(_POSES)
)


def _shadow_text(color, x, y, text):
    """GML for a two-pass shadowed draw_text, in the page's colours."""
    return (
        "draw_set_color(merge_color(%s,c_white,0.5+lengthdir_x(0.5,dir*16)))\n"
        "draw_text(%s+1,%s+1,%s)\n"
        "draw_set_color(merge_color(%s,c_white,0.5-lengthdir_x(0.5,dir*16)))\n"
        "draw_text(%s,%s,%s)\n"
    ) % (color, x, y, text, color, x, y, text)


def _shadow_text_scaled(color, x, y, text, scale):
    """GML for a two-pass shadowed draw_text_transformed, in the page's colours."""
    return (
        "draw_set_color(merge_color(%s,c_white,0.5+lengthdir_x(0.5,dir*16)))\n"
        "draw_text_transformed(%s+1,%s+1,%s,%s,1,0)\n"
        "draw_set_color(merge_color(%s,c_white,0.5-lengthdir_x(0.5,dir*16)))\n"
        "draw_text_transformed(%s,%s,%s,%s,1,0)\n"
    ) % (color, x, y, text, scale, color, x, y, text, scale)


def _editor_gml():
    """Draw the binding editor inside the Controls page's surface."""
    out = []
    # title: the page's heading and the preset being edited
    out.append(
        "draw_set_font(fntMenu)\n"
        "draw_set_halign(fa_center)\n"
        "draw_set_valign(fa_center)\n"
        'edtitle=string_upper(prompt("editlabel"))+" - "+string_upper(prompt("name"))\n'
        "edtw=string_width(edtitle)\n"
        "edts=1\n"
        "if edtw>460 edts=460/edtw\n"
        "draw_set_color(merge_color(c_orange,c_white,0.5+lengthdir_x(0.5,dir*16)))\n"
        "draw_text_transformed(room_width/2+1,37,edtitle,edts,1,0)\n"
        "draw_set_color(merge_color(c_orange,c_white,0.5-lengthdir_x(0.5,dir*16)))\n"
        "draw_text_transformed(room_width/2,36,edtitle,edts,1,0)\n"
    )
    # column headings
    out.append(
        "draw_set_font(fntScore)\n"
        "draw_set_halign(fa_left)\n"
        "draw_set_color(c_white)\n"
        'draw_text(14,58,string_upper(prompt("acthead")))\n'
        "draw_set_halign(fa_center)\n"
        'draw_text(335,58,string_upper(prompt("btnhead")))\n'
    )
    # action list, with the selected action highlighted and its current bindings at the right
    for i, action in enumerate(_ACTIONS):
        y = 76 + i * 16
        out.append(
            "if edact=%d {\n"
            "draw_set_alpha(0.3)\n"
            "draw_set_color(c_orange)\n"
            "draw_rectangle(8,%d,202,%d,0)\n"
            "draw_set_alpha(1)\n"
            "draw_set_color(c_yellow)\n"
            "} else draw_set_color(c_white)\n"
            "draw_set_halign(fa_left)\n"
            'draw_text(14,%d,prompt("%s"))\n'
            "draw_set_halign(fa_right)\n"
            "draw_set_color(c_lime)\n"
            "draw_text(198,%d,bind_label(%d))\n" % (i, y - 7, y + 7, y, action, y, i)
        )
    # 4 x 3 button grid: dim boxes, lime when bound, yellow box around the cursor
    out.append(
        "i=0\n"
        "repeat (12) {\n"
        "bx=210+((i mod 4)*63)\n"
        "by=76+((i div 4)*42)\n"
        "edon=bind_has(edact,i)\n"
        "if edon=1 {\n"
        "draw_set_alpha(0.32)\n"
        "draw_set_color(c_lime)\n"
        "} else {\n"
        "draw_set_alpha(0.18)\n"
        "draw_set_color(c_white)\n"
        "}\n"
        "draw_rectangle(bx,by,bx+60,by+38,0)\n"
        "draw_set_alpha(1)\n"
        "if i=edbtn {\n"
        "draw_set_color(c_yellow)\n"
        "draw_rectangle(bx-2,by-2,bx+62,by+40,1)\n"
        "}\n"
        "if i=edbtn draw_set_color(c_yellow) else if edon=1 draw_set_color(c_white) else draw_set_color(merge_color(c_black,c_white,0.8))\n"
        "draw_set_halign(fa_center)\n"
        "draw_text(bx+30,by+19,bind_button_name(i))\n"
        "i+=1\n"
        "}\n"
    )
    # two-line key hint, scaled to the page width
    first = '%s "+prompt("toggleword")+"    %s "+prompt("clearword")+"    %s "+prompt("newpreset")' % (
        B.CROSS,
        B.SQUARE,
        B.TRIANGLE,
    )
    second = '%s "+prompt("backword")+"    "+bind_button_name(11)+" "+prompt("resetlabel")' % B.CIRCLE
    rename_hint = 'if layout_is_custom()=1 edhint=edhint+"    ' + B.R + ' "+string_upper(prompt("renameword"))\n'
    out.append("draw_set_halign(fa_center)\n")
    for y, hint, extra in ((223, first, ""), (239, second, rename_hint)):
        out.append(
            'edhint="%s\n' % hint
            + extra
            + "edhw=string_width(edhint)\n"
            + "edhs=1\n"
            + "if edhw>452 edhs=452/edhw\n"
            + "draw_set_color(merge_color(c_yellow,c_white,0.5+lengthdir_x(0.5,dir*16)))\n"
            + "draw_text_transformed(room_width/2+1,%d,edhint,edhs,1,0)\n" % (y + 1)
            + "draw_set_color(merge_color(c_yellow,c_white,0.5-lengthdir_x(0.5,dir*16)))\n"
            + "draw_text_transformed(room_width/2,%d,edhint,edhs,1,0)\n" % y
        )
    return "".join(out)


def _hint_line(y, text):
    """GML for a fitting, shadowed hint line centered at y."""
    return (
        "hintstr=%s\n"
        "hintw=string_width(hintstr)\n"
        "hintsc=1\n"
        "if hintw>452 hintsc=452/hintw\n"
        "draw_set_color(merge_color(c_yellow,c_white,0.5+lengthdir_x(0.5,dir*16)))\n"
        "draw_text_transformed(room_width/2+1,%d,hintstr,hintsc,1,0)\n"
        "draw_set_color(merge_color(c_yellow,c_white,0.5-lengthdir_x(0.5,dir*16)))\n"
        "draw_text_transformed(room_width/2,%d,hintstr,hintsc,1,0)\n" % (text, y + 1, y)
    )


def _page(t):
    """Replace objShowControls' original step-drawn page with the one-page Controls screen."""
    # keep the key forwarding at the top and the no-keyboard-setup path
    pre = (
        "if delask>0 delask-=1\n"
        + t[: t.index("if global.xbox=1 {")]
        + t[t.index("if keyboard_check_pressed(ord(global.leftkey))") : t.index("upkey=global.upkey")]
    )
    # keep the surface setup, then replace the old title and rows
    old = t[t.index("surface_set_target(global.surf1)") :].split(
        "draw_set_color(merge_color(c_orange,c_white,0.5+lengthdir_x(0.5,dir*16)))\n", 1
    )[0]
    setup = old[: old.index("texts=7+")]
    main = old[old.index("texts=7+") :].replace("room_height*0.28-i*0.5", "40-i*0.5")  # the old title, higher up
    # layout selector, like the chosen line of the title menu
    main += (
        "i=0\n"
        "repeat (6+lengthdir_x(5,dir*10)) {\n"
        "draw_set_color(merge_color(c_fuchsia,c_white,i*0.085))\n"
        'draw_text(room_width/2+i,68,"< "+prompt("name")+" >")\n'
        "i+=1\n"
        "}\n"
        "draw_set_font(fntScore)\n"
    )
    for n, (_, value) in enumerate(_ROWS):
        main += "rowkey[%d]=%s\n" % (n, value.replace("prompt(", "string_upper(prompt(").replace('")', '"))'))
    main += (
        "i=0\n"
        "repeat (%d) {\n"
        "rowx=22+(i div 6)*246\n"
        "rowy=100+(i mod 6)*19\n"
        "rowsw=string_width(string_upper(rowname[i]))\n"
        "rowallow=176-string_width(rowkey[i])\n"
        "if rowsw>rowallow and rowsw>0 rowsc=rowallow/rowsw else rowsc=1\n"
        "draw_set_halign(fa_left)\n" % len(_ROWS)
        + _shadow_text_scaled("c_orange", "rowx", "rowy", "string_upper(rowname[i])", "rowsc")
        + "draw_set_halign(fa_right)\n"
        + _shadow_text("c_lime", "rowx+190", "rowy", "rowkey[i]")
        + "i+=1\n"
        "}\n"
        "draw_set_halign(fa_center)\n"
    )
    first = (
        '"'
        + B.SQUARE
        + ' "+string_upper(prompt("editlabel"))+"    '
        + B.TRIANGLE
        + ' "+string_upper(prompt("newpreset"))'
    )
    second = (
        '"'
        + B.UP
        + B.DOWN
        + ' "+string_upper(prompt("sticklabel"))+" "+string_upper(prompt("stick"))+"    '
        + B.CROSS
        + ' "+string_upper(prompt("assistlabel"))+" "+string_upper(prompt("assist"))+"    '
        + B.CIRCLE
        + ' "+string_upper(prompt("backword"))'
    )
    main += (
        "hintstr="
        + first
        + "\n"
        + 'if layout_is_custom()=1 hintstr=hintstr+"    '
        + B.R
        + ' "+string_upper(prompt("renameword"))\n'
        + _hint_line(224, "hintstr")
        + "hintstr="
        + second
        + "\n"
        + 'if layout_is_custom()=1 hintstr=hintstr+"    SELECT "+string_upper(prompt("deleteword"))\n'
        + 'if delask>0 hintstr=string_upper(prompt("deleteconfirm"))\n'
        + _hint_line(240, "hintstr")
    )
    return pre + setup + "if edopen=0 {\n" + main + "} else {\n" + _editor_gml() + "}\nsurface_reset_target()\n"


CHANGES[("objShowControls", (3, "0"))] = _page
# The page has no 44 px bands like the old layout picker: it uses the title menu's narrow bands, and hides
# the character in the middle while the button grid is open.
CHANGES[("objShowControls", (8, "0"))] = every(
    (
        "view_yview[0]+44,view_xview[0]+view_wview[0],view_yview[0]+view_hview[0]-43",
        "view_yview[0],view_xview[0]+view_wview[0],view_yview[0]+view_hview[0]",
    ),
    ("draw_rectangle(0,0,room_width,44,0)", "draw_rectangle(-1,-1,room_width+1,15,0)"),
    (
        "draw_rectangle(0,room_height,room_width,room_height-44,0)",
        "draw_rectangle(-1,room_height+1,room_width+1,room_height-15,0)",
    ),
    (
        "draw_sprite_ext(sprite_index,image_index,room_width/2,room_height/2,1,image_yscale,mapdir,c_white,1)",
        "if edopen=0 draw_sprite_ext(sprite_index,image_index,room_width/2,room_height/2,1,image_yscale,mapdir,c_white,1)",
    ),
)
CHANGES[("objShowControls", (9, "68"))] = (
    lambda t: _KEYS + "delask=0\nif edopen=1 {edbtn=(edbtn+1) mod 12} else {layout_step(1)}"
)
CHANGES[("objShowControls", (9, "65"))] = (
    lambda t: _KEYS + "delask=0\nif edopen=1 {edbtn=(edbtn+11) mod 12} else {layout_step(-1)}"
)
CHANGES[("objShowControls", (9, "13"))] = (
    lambda t: _KEYS
    + "delask=0\nif edopen=1 {bind_toggle(edact,edbtn)} else {layout_set(layout_now(),1-layout_assist())}"
)
CHANGES[("objShowControls", (9, "27"))] = (
    lambda t: "if fade=1 exit\nif edit=1 or global.xbox=1 exit\nif edopen=1 {\nif wait>0 exit\nwait=2\nedopen=0\ndelask=0\n} else {\nrestart=1\nfade=1\n}\n"
)
CHANGES[("objShowControls", (9, "1"))] = lambda t: "exit"  # no key setup on the PSP


def _editor_up(t):
    return "if fade=1 exit\nif wait>0 exit\nif edopen=0 {wait=3 delask=0 layout_aim() exit}\nwait=2\nif edact>0 edact-=1 else edact=8\n"


def _editor_down(t):
    return "if fade=1 exit\nif wait>0 exit\nif edopen=0 {wait=3 delask=0 layout_aim() exit}\nwait=2\nif edact<8 edact+=1 else edact=0\n"


def _editor_square(t):
    return (
        "if fade=1 exit\n"
        "if wait>0 exit\n"
        "wait=2\n"
        "delask=0\n"
        "if edopen=1 {\n"
        "bind_clear(edact)\n"
        "} else {\n"
        "edopen=1\n"
        "edact=0\n"
        "edbtn=0\n"
        "}\n"
    )


def _editor_select(t):
    return (
        "if fade=1 exit\n"
        "if wait>0 exit\n"
        "wait=3\n"
        "if edopen=1 {\n"
        "bind_reset()\n"
        "delask=0\n"
        "} else if layout_is_custom()=1 {\n"
        "if delask>0 {\n"
        "bind_deletepreset()\n"
        "delask=0\n"
        "} else delask=180\n"
        "}\n"
    )


def _editor_new_preset(t):
    return "if fade=1 exit\nif wait>0 exit\nwait=2\ndelask=0\nif bind_newpreset()>=0 { bind_rename() }\n"


_RENAME = "if fade=1 exit\nif wait>0 exit\nwait=3\ndelask=0\nif layout_is_custom()=1 { bind_rename() }\n"

EXTRA_EVENTS = {
    "objShowControls": {
        (9, "87"): _editor_up(""),
        (9, "83"): _editor_down(""),
        (9, "71"): _editor_square(""),
        (9, "82"): _editor_select(""),
        (9, "84"): _editor_new_preset(""),
        (9, "69"): _RENAME,
        (9, "81"): _RENAME,
    },
    "objTitleUpdated": {
        (9, "81"): _LANG_PREV,
        (9, "69"): _LANG_NEXT,
    },
}
# points for a kill are multiplied by 1 + the armed enemies who have noticed the player. The source kept the 1 as a
# comment (objSurfacer: //global.factor=1) and its new script began with 0: "+0pts" with nobody alerted, and 400 taken
# away where one is subtracted again
CHANGES[("script", "scrGetFactor")] = once("var factor = 0;", "var factor = 1;")
# music fades: this version of the source adds a hundredth of the asked volume instead of multiplying (the line for its older sound library, still there as a comment, multiplies)
CHANGES[("script", "sxeasy_setVolume")] = once(
    "audio_sound_gain(global.currentsong,(argument0/100)+global.mvol,0)",
    "audio_sound_gain(global.currentsong,argument0*global.mvol,0)",
)
# with fades that work, a Restart from the pause menu kept the pause's half volume for the whole floor: the menu goes in the middle of a step, before it could turn the music up again
CHANGES[("objPauseUpdated", (6, "53"))] = once(
    "if select=2 {game_load(",
    'if select=2 {if file_exists("newer") file_text_close(file_text_open_write("again")) sxeasy_setVolume(1) audio_stop_sound(sndPolice) audio_stop_sound(sndPhoneCall) game_load(',
)  # the siren and the ringing phone, the two looping effects, went on in the restarted chapter
# the same after the bomb: R turns the music up again, but the slow return went on until the restart and left it where it was
CHANGES[("objExplosion", (9, "82"))] = once("sxeasy_setVolume(1)", "{vol=1 sxeasy_setVolume(1)}")
# also when the player takes the stairs before the music is back (nobody turned it up downstairs), and when the bomb kills the last enemies (the end of the fight turned it up, the slow return turned it down again)
CHANGES[("objTeleporter", (4, "objPlayer"))] = once(
    "objEffector.next=1", "with objExplosion {if on>0 {if vol<1 {vol=1 sxeasy_setVolume(1)}}} objEffector.next=1"
)
CHANGES[("objLevelComplete", (0, "0"))] = once("dir=0", "dir=0 with objExplosion vol=1")
# straight back out of a room: the stairs can already be fading to the next floor when the alarm 36 steps after the last arrival ends the player's persistence, and the next room began without a player: stuck for good. The same with a human shield
for _o in ("objPlayer", "objPlayerShieldMouse"):
    CHANGES[(_o, (2, "0"))] = once(
        "persistent=0",
        "if instance_exists(objEffector) {if objEffector.fade=1 and objEffector.next=1 exit}\npersistent=0",
    )
# the date that runs backwards is drawn three times as large and shown at a third: at its own size the same points, and small surfaces keep the faint grey and the see-through text on the PSP
_DATE = (
    lambda t: t.replace("room_width/2)*3+3", "room_width/2)+1")
    .replace("room_height/2)*3+3", "room_height/2)+1")
    .replace("room_width/2)*3", "room_width/2)")
    .replace("room_height/2)*3", "room_height/2)")
    .replace("room_width*3", "room_width")
    .replace("room_height*3", "room_height")
)
CHANGES[("objDateRewind", (0, "0"))] = lambda t: every(
    (
        ', 1989#Miami - Florida",3,3,0)\ndraw_set_color(c_white)',
        ', 1989#Miami - Florida",1,1,0)\ndraw_set_color(c_white)',
    ),
    (', 1989#Miami - Florida",3,3,0)\nsurface_reset', ', 1989#Miami - Florida",1,1,0)\nsurface_reset'),
)(_DATE(t))
CHANGES[("objDateRewind", (3, "0"))] = lambda t: swap(
    ("+addx,", "+addx/3,"),
    ("+addy,", "+addy/3,"),
    ("3-random(addx*0.2),3-random(addy*0.4)", "(3-random(addx*0.2))/3,(3-random(addy*0.4))/3"),
)(_DATE(t))
CHANGES[("objDateRewind", (8, "0"))] = lambda t: swap(
    ("split_y1[i]*3", "split_y1[i]"), ("split_y2[i]*3", "split_y2[i]"), ("1/3,1/3", "1,1")
)(_DATE(t))
# sight checks: once glass or furniture has been seen the answer cannot change, so the rest of the line is not tested for them (the test changes nothing). Same answers, fewer checks
CHANGES[("script", "scrLook")] = every(
    (
        "if scrSeeThroughCollision(lx1,ly1) {if check=0 check=2}",
        "if check=0 {if scrSeeThroughCollision(lx1,ly1) check=2}",
    ),
    ("repeat round((point_distance", "sweep_begin(x,y,argument0,argument1)\nrepeat round((point_distance"),
    ("with objWallSoftH solid=0", "sweep_end()\nwith objWallSoftH solid=0"),
)
# starting a chase wandered a point out of the walls with up to thousands of checks at once, and then never used it (the path below draws its own). The unused point is gone; only the run of random numbers differs
for _s in ("scrChase", "scrDogChase"):
    CHANGES[("script", _s)] = once("while !place_free(myx,myy) {myx+=-2+random(4) myy+=-2+random(4)}", "")
# its list was never freed (the line for it sits in a comment): one lost per shot
# a shot fired with the player's middle inside something solid: no line from there is ever free, and the search for a place to run to never ended (the original stops there too). 1000 tries are never needed in the open
CHANGES[("script", "scrHearPlayer")] = lambda t: swap(
    (
        "while collision_line(objPlayer.x,objPlayer.y,targetx,targety,objSolid,1,1) {",
        "var tries;tries=0 while tries<1000 and collision_line(objPlayer.x,objPlayer.y,targetx,targety,objSolid,1,1) {tries+=1",
    )
)(once("/*", "ds_list_destroy(global.list)\n/*")(t))
# Restart in a shop or home goes back to the title of the chapter just finished, and with it all variables: its score and everything it unlocked were forgotten, then saved over. "newer": progress was saved since that title; "again": Restart went back past it, so what was saved counts
CHANGES[("script", "scrSaveUnlocked")] = (
    lambda t: 'if file_exists("puzzled") global.puzzledone=1\n'
    + t
    + '\nfile_text_close(file_text_open_write("newer")) file_delete("again")\n'
)
for _o in ("objLevelTitle", "objMCLevelTitle", "objHospitalTitle"):
    CHANGES[(_o, (8, "0"))] = once(
        '{room_goto(global.level) game_save("restart.dat")}',
        '{if file_exists("again") scrLoadUnlocked() file_delete("again") file_delete("newer") file_delete("listsong") room_goto(global.level) game_save("restart.dat")}',
    )


# the chapter list opens on the newest unlocked chapter with the map of the first one: the picture was only chosen when moving (a flaw of the original)
# and every locked chapter is marked LOCKED, not only the first one
def _level_select(t):
    a = """i = 0;
repeat (20) {
    if (global.levels[i] == 0) {
        if (select == 0 && global.levels[1] == 1) {
            select = i-1;
            title[i] = "LOCKED";
        }
    } i += 1;
}"""
    b = """i = 0;
repeat (20) {
    if (global.levels[i] == 0) {
        if (select == 0 && global.levels[1] == 1) {
            select = i-1;
        }
        title[i] = "LOCKED";
    } i += 1;
}"""
    assert a in t
    return t.replace(a, b, 1) + "\nsprite_index=level[select]\n"


CHANGES[("objLevelSelect", (0, "0"))] = _level_select
# the letter puzzle solved during a chapter and then a death on that floor: the way back to the floor's start forgot it, and with it the other ending. "puzzled" outlives that
_DONE = 'if file_exists("puzzled") global.puzzledone=1\n'
CHANGES[("objPuzzle", (0, "0"))] = lambda t: _DONE + t
CHANGES[("objJanitorComputer", (2, "0"))] = lambda t: _DONE + t
# a finished chapter was only saved when the last of the score and unlock screens was left: switched off on one of them, the next chapter, the highscore and the unlocked masks and weapons were lost (a flaw of the original).
# Now all of it is saved as soon as the score comes up; the variables go back to what they were, so the screens play out as before
_SCORED = """
var sn,sg,sh,sl,sm,st,sw;
sn=scrGetCurrentLevel()
sl=global.levels[sn]
global.levels[sn]=1
sg=global.grade[sn-1]
sh=global.highscore[sn-1]
sm=global.masks[global.currentmask]
st=1
if global.myscore>=scrGetMaxpoints()/15 st=2
i=3
repeat (13) {if global.myscore>scrGetMaxpoints()*(i/15) st=i i+=1}
if st>sg global.grade[sn-1]=st
if global.myscore>sh global.highscore[sn-1]=global.myscore
if st>=7 global.masks[global.currentmask]=1
sw=0
while global.newgun[sw]=1 and sw<15 sw+=1
if global.newguns>0 global.newgun[sw]=1
if global.newguns>1 global.newgun[sw+1]=1
scrSaveUnlocked()
if global.newguns>0 global.newgun[sw]=0
if global.newguns>1 global.newgun[sw+1]=0
global.levels[sn]=sl
global.grade[sn-1]=sg
global.highscore[sn-1]=sh
global.masks[global.currentmask]=sm
"""
CHANGES[("objScoreStats", (0, "0"))] = lambda t: t[: t.rindex("/*")] + _SCORED + t[t.rindex("/*") :]


# Score screens on the PSP are heavy for the graphics chip: skip half of the stacked wave copies (the last one always
# stays, as with the logo and score details), reuse the size and animation angle of each row and build each number
# string once instead of three times.
def _score_stats_step(t):
    t = once(
        "ii=0\n"
        "repeat (1+abs(lengthdir_y(15,amount[i]))) {\n"
        "draw_set_color(merge_color(merge_color(c_purple,c_fuchsia,0.5-lengthdir_y(0.5,dir*8+i*25)),merge_color(c_white,c_yellow,0.25-lengthdir_y(0.25,dir*12+i*25)),0.5-lengthdir_x(0.5,ii*(180/16))))\n"
        "dist=((64+i*16)-(room_height/2))*0.25\n"
        "draw_text_transformed(start_x,64+i*16-lengthdir_y(dist,45-lengthdir_x(45,ii*(180/16))),type[i],1+abs(lengthdir_y(0.25,45-lengthdir_x(45,ii*(180/16)))),1+abs(lengthdir_y(1,45-lengthdir_x(45,ii*(180/16)))),0)\n"
        "ii+=1\n"
        "}",
        "ii=0\n"
        "times=1+abs(lengthdir_y(15,amount[i]))\n"
        "dist=((64+i*16)-(room_height/2))*0.25\n"
        "repeat (times) {\n"
        "if ii mod 2 = 0 or ii + 2 > times {\n"
        "waveang=45-lengthdir_x(45,ii*(180/16))\n"
        "draw_set_color(merge_color(merge_color(c_purple,c_fuchsia,0.5-lengthdir_y(0.5,dir*8+i*25)),merge_color(c_white,c_yellow,0.25-lengthdir_y(0.25,dir*12+i*25)),0.5-lengthdir_x(0.5,ii*(180/16))))\n"
        "draw_text_transformed(start_x,64+i*16-lengthdir_y(dist,waveang),type[i],1+abs(lengthdir_y(0.25,waveang)),1+abs(lengthdir_y(1,waveang)),0)\n"
        "}\n"
        "ii+=1\n"
        "}",
    )(t)
    t = once(
        "draw_set_halign(fa_right)\n"
        "draw_set_color(merge_color(c_teal,c_black,0.35+lengthdir_x(0.35,dir*24)))\n"
        "draw_text_transformed(room_width-66,64+i*16,string(drawbonus[i]),1,1,0)\n"
        "draw_set_color(merge_color(c_aqua,c_teal,0.35+lengthdir_x(0.35,dir*24)))\n"
        "draw_text_transformed(room_width-68,64+i*16,string(drawbonus[i]),1,1,0)\n"
        "draw_set_color(c_white)\n"
        "draw_text_transformed(room_width-70,64+i*16,string(drawbonus[i]),1,1,0)",
        "draw_set_halign(fa_right)\n"
        "valstr=string(drawbonus[i])\n"
        "draw_set_color(merge_color(c_teal,c_black,0.35+lengthdir_x(0.35,dir*24)))\n"
        "draw_text_transformed(room_width-66,64+i*16,valstr,1,1,0)\n"
        "draw_set_color(merge_color(c_aqua,c_teal,0.35+lengthdir_x(0.35,dir*24)))\n"
        "draw_text_transformed(room_width-68,64+i*16,valstr,1,1,0)\n"
        "draw_set_color(c_white)\n"
        "draw_text_transformed(room_width-70,64+i*16,valstr,1,1,0)",
    )(t)
    t = once(
        "times=lengthdir_x(11,dir*15)\n"
        "if times<1 times=1\n"
        "if global.myscore<real(string_digits(parscore)) color1=c_red else color1=c_lime\n"
        "repeat (times) {\n"
        "draw_set_color(merge_color(color1,c_white,0.5-lengthdir_x(0.5,i*16)))\n"
        "draw_text_transformed((room_width/2),view_hview[0]-64,string(global.myscore)+parscore,0.65+i*0.005,1+i*0.05,lengthdir_x(4,dir*8))\n"
        "i+=1\n"
        "}",
        "times=lengthdir_x(11,dir*15)\n"
        "if times<1 times=1\n"
        "if global.myscore<real(string_digits(parscore)) color1=c_red else color1=c_lime\n"
        "scorestr=string(global.myscore)+parscore\n"
        "scoretilt=lengthdir_x(4,dir*8)\n"
        "repeat (times) {\n"
        "if i mod 2 = 0 or i + 2 > times {\n"
        "draw_set_color(merge_color(color1,c_white,0.5-lengthdir_x(0.5,i*16)))\n"
        "draw_text_transformed((room_width/2),view_hview[0]-64,scorestr,0.65+i*0.005,1+i*0.05,scoretilt)\n"
        "}\n"
        "i+=1\n"
        "}",
    )(t)
    return t


CHANGES[("objScoreStats", (3, "0"))] = _score_stats_step


# The night/light overlays cover the view with a little room to spare, but the view is tilted by `view_angle` (up to
# ~2.7 degrees at the room corners). The old 500x288 and 500x272 surfaces left a thin strip at the bottom/right
# uncovered, so a wall was visible without the darkening. 16 px on every side is enough for that tilt.
_LIGHT_SURF = "global.surf1=surface_create(512,304)"
CHANGES[("objTutorialLight", (0, "0"))] = once("global.surf1=surface_create(500,288)", _LIGHT_SURF)
CHANGES[("objTutorialLight", (3, "0"))] = once("global.surf1=surface_create(432,288)", _LIGHT_SURF)
CHANGES[("objLightingEngine", (0, "0"))] = once("global.surf1=surface_create(500,272)", _LIGHT_SURF)
CHANGES[("objSequence12Light", (0, "0"))] = once("global.surf1=surface_create(500,288)", _LIGHT_SURF)


# The pause menu redraws its text surface every frame with stacked copies for the glow. Keep every second copy (and
# the last one) as with the title and score text: the animation looks the same, but the first pause frames use much
# less chip time and the menu appears without a dropped frame.
def _pause_copies(t):
    t = once(
        "ii=0\n"
        "repeat (5+lengthdir_x(4,textdir1+i*60)) {\n"
        "draw_set_color(merge_color(c_teal,c_white,ii*0.1))\n"
        "draw_text_transformed(start_x,room_height*0.35-ii*0.5,letter,1+ii*0.01,1+ii*0.01,0)\n"
        "ii+=1\n"
        "}",
        "ii=0\n"
        "times=5+lengthdir_x(4,textdir1+i*60)\n"
        "repeat (times) {\n"
        "if ii mod 2 = 0 or ii + 2 > times {\n"
        "draw_set_color(merge_color(c_teal,c_white,ii*0.1))\n"
        "draw_text_transformed(start_x,room_height*0.35-ii*0.5,letter,1+ii*0.01,1+ii*0.01,0)\n"
        "}\n"
        "ii+=1\n"
        "}",
    )(t)
    return once(
        "repeat (repeats) {\n"
        "draw_set_color(merge_color(c_fuchsia,c_white,ii*0.085))\n"
        "draw_text(room_width/2-56+ii+addx,room_height/2+i*20,choice[i])\n"
        "ii+=1\n"
        "}",
        "repeat (repeats) {\n"
        "if ii mod 2 = 0 or ii + 2 > repeats {\n"
        "draw_set_color(merge_color(c_fuchsia,c_white,ii*0.085))\n"
        "draw_text(room_width/2-56+ii+addx,room_height/2+i*20,choice[i])\n"
        "}\n"
        "ii+=1\n"
        "}",
    )(t)


for _obj in ("objPause", "objPauseUpdated"):
    _then((_obj, (3, "0")), _pause_copies)
# the final chapter was over, but the next one opened only with its title, after the credits (four minutes), the rewind and the bar: switched off before that, the last fight had to be won again (a flaw of the original)
CHANGES[("objCredits", (0, "0"))] = (
    lambda f: lambda t: once("global.levels[15]=1", "global.levels[15]=1 global.levels[16]=1")(f(t))
)(CHANGES[("objCredits", (0, "0"))])
# the same at the very end: progress was saved just before the last grade was given, and the mask for the ending only with the screen after the credits, so switching off during "THE END" lost both, and without a new mask the grade was always lost
CHANGES[("objBikeEnding", (0, "0"))] = (
    lambda f: lambda t: once(
        "global.grade[19]=15",
        "global.grade[19]=15\nif global.newmasks>0 global.masks[global.newmask[global.newmasks-1]]=1\nscrSaveUnlocked()\nif global.newmasks>0 global.masks[global.newmask[global.newmasks-1]]=0",
    )(f(t))
)(CHANGES.get(("objBikeEnding", (0, "0")), lambda t: t))
# a home or dream chosen in the chapter list had no point for Restart: it did nothing, or after another chapter had been played it went to that one (a flaw of the original). Now it starts the scene again, with the song of its first room ("listsong")
CHANGES[("objLevelSelect", (8, "0"))] = (
    lambda f: lambda t: once(
        "room_goto(mylevel)",
        '{file=file_text_open_write("listsong") file_text_write_string(file,song) file_text_close(file) file_delete("again") file_delete("newer") room_goto(mylevel) game_save("restart.dat")}',
    )(f(t))
)(CHANGES.get(("objLevelSelect", (8, "0")), lambda t: t))
CHANGES[("objPauseUpdated", (6, "53"))] = (
    lambda f: lambda t: once(
        "if blacky>=1 on=0",
        "on=0",
    )(
        once(
            'game_load("restart.dat")',
            'game_load("restart.dat") if file_exists("listsong") {file=file_text_open_read("listsong") sxeasy_play(file_text_read_string(file)) file_text_close(file)}',
        )(f(t))
    )
)(CHANGES[("objPauseUpdated", (6, "53"))])
# The same for the menu's pause key: Resume must also work while the menu is still animating in.
CHANGES[("objPauseUpdated", (9, "27"))] = once("if blacky>=1 on=0", "on=0")
# On the final fade-out frame, keep drawing the pause frame: deleting the snapshot and leaving here cleared the screen
# for one frame, showing a black flash before the room resumed. Do not run the rest of the event's random-consuming
# drawing after the room change is scheduled, and return to the room only after the pause frame has been drawn.
def _pause_draw(t):
    # Two full-screen copies of the snapshot sit a fraction of a pixel apart and use the same tint. Two normal alpha
    # layers with alpha a1 and a2 give exactly one layer with alpha 1 - (1-a1)(1-a2) = 0.96 + d*d: one full-screen
    # draw instead of two leaves almost all of the menu's chip time free while keeping the same blended picture.
    t = once(
        "    myx=lengthdir_x(0.5*blur,dir*1.35)\n"
        "    myy=lengthdir_y(0.5*blur,dir*1.35)",
        "    myx=0\n"
        "    myy=lengthdir_x(0.2,dir+2)",
    )(t)
    t = once(
        "        draw_sprite_ext(global.sprite,0,myx,myy,lowres,lowres,0,merge_color(c_white,color1,blur*0.5),0.8+lengthdir_x(0.2,dir))\n"
        "        draw_sprite_ext(global.sprite,0,-myx,-myy,lowres,lowres,0,merge_color(c_white,color1,blur*0.5),0.8-lengthdir_x(0.2,dir))",
        "        draw_sprite_ext(global.sprite,0,0,0,lowres,lowres,0,merge_color(c_white,color1,blur*0.5),0.96+myy*myy)",
    )(t)
    t = once(
        "        draw_sprite_ext(global.sprite,0,myx,myy,sprx,spry,0,merge_color(c_white,color1,blur*0.5),0.8+lengthdir_x(0.2,dir))\n"
        "        draw_sprite_ext(global.sprite,0,-myx,-myy,sprx,spry,0,merge_color(c_white,color1,blur*0.5),0.8-lengthdir_x(0.2,dir))",
        "        draw_sprite_ext(global.sprite,0,0,0,sprx,spry,0,merge_color(c_white,color1,blur*0.5),0.96+myy*myy)",
    )(t)
    t = "_plv=0\n" + once(
        "if blacky>0 blacky-=0.05 else {\n"
        "                if sprite_exists(global.sprite) sprite_delete(global.sprite)\n"
        '                if file_exists(working_directory+"\\pause.bmp") file_delete(working_directory+"\\pause.bmp")\n'
        "                room=global.lastroom\n"
        "                exit\n"
        "                }",
        "if blacky>0 blacky-=0.05 else _plv=1",
    )(t)
    t = once(
        "drawVignette();",
        "if _plv {\n"
        "draw_set_blend_mode(bm_subtract)\n"
        "draw_circle_color(_x,_y,_r,c_black,_vc,0)\n"
        "draw_set_blend_mode(bm_normal)\n"
        "} else drawVignette();",
    )(t)
    return (
        t.rstrip()
        + "\nif _plv {\n"
        + 'if file_exists(working_directory+"\\pause.bmp") file_delete(working_directory+"\\pause.bmp")\n'
        + "room=global.lastroom\n}\n"
    )


CHANGES[("objPauseUpdated", (8, "0"))] = _pause_draw
# The last pause frame reuses the previous frame's vignette circle and colour instead of drawing a new random one:
# the pause menu's draw must not consume random numbers that belong to the game.
CHANGES[("script", "drawVignette")] = once(
    "draw_circle_color(_x,_y,_r,c_black,merge_color(c_navy,c_aqua,0.25+random(0.25)),0);",
    "_vc=merge_color(c_navy,c_aqua,0.25+random(0.25));\n"
    "draw_circle_color(_x,_y,_r,c_black,_vc,0);",
)
# the same for a new game: Restart in the tutorial, the first dream and the first home
CHANGES[("script", "scrMainMenuSelections")] = (
    lambda f: lambda t: once(
        "room = nextlevel;",
        'file=file_text_open_write("listsong") file_text_write_string(file,working_directory + "\\Static.mp3") file_text_close(file) file_delete("again") file_delete("newer") room = nextlevel; game_save("restart.dat")',
    )(f(t))
)(CHANGES[("script", "scrMainMenuSelections")])
# objPause replaces itself with objPauseUpdated at once, so pausing threw the floor's blood and bodies away
CHANGES[("objSurfaceManager", (7, "4"))] = once(
    "if instance_exists(objPause) exit",
    "if instance_exists(objPause) or instance_exists(objPauseUpdated) exit\nds_list_clear(surflist)",
)
# bonus and community rooms use objEffectorInstant: its escape key restarted the floor instead of opening the pause menu
CHANGES[("objEffectorInstant", (9, "27"))] = lambda t: once(
    "fade=1\nrestart=1",
    "if fade=0 and amount=180 {\n"
    "if instance_exists(objPlayer) {\n"
    "if objPlayer.persistent=1 objPlayer.persistent=0\n"
    "}\n"
    "global.lastroom=room\n"
    "room_persistent=1\n"
    'screen_save(working_directory+"\\pause.bmp")\n'
    'global.sprite=sprite_add(working_directory+"\\pause.bmp",0,0,0,0,1)\n'
    "room=rmPause\n"
    "}",
)(t)
# On returning from the pause menu, Room Start events run again. Player room starts without the paused guard reset
# the camera to the player (a visible jerk in house/hub rooms such as the pizzeria), so skip them while paused.
for _o in ("objPlayerHospital", "objPlayerShieldMouse", "objPlayerController", "objMCBartender", "objTrain"):
    CHANGES[(_o, (7, "4"))] = lambda t: "if global.paused=1 exit\n" + t
CHANGES[("objPlayerMouseHouse", (7, "4"))] = lambda t: once(
    "if persistent=1 {",
    "if global.paused=1 {\nglobal.maskon=0\nexit\n}\nif persistent=1 {",
)(t)
# Pausing must not create a checkpoint. Leaving the pause menu keeps global.paused=1 until the room's Room Start
# event: objEffector consumes it there and skips scrCheckpoint(). The other room effectors reset it in their own
# Room Start below, so resuming works in every room without saving a checkpoint.
for _o in ("objEffectorHospital", "objEffectorInstant"):
    CHANGES[(_o, (7, "4"))] = lambda t: once("global.myscore=0\n", "global.paused=0\nglobal.myscore=0\n")(t)
# dogs: glass after furniture still turns 2 into 1, so only 1 is final
CHANGES[("script", "scrDogLook")] = every(
    ("if stop=0 {", "if stop=0 and check!=1 {"),
    ("repeat round((point_distance", "sweep_begin(x,y,argument0,argument1)\nrepeat round((point_distance"),
    ("with objWallSoftH solid=0", "sweep_end()\nwith objWallSoftH solid=0"),
)
# these went on testing after the answer was known
for _s in ("scrCollisionLine", "scrCollisionLineDouble", "scrCollisionLineExt"):
    CHANGES[("script", _s)] = every(
        ("while (i<repeats)  {", "sweep_begin(x,y,x+claddx*repeats,y+claddy*repeats)\nwhile (i<repeats and test=0)  {"),
        ("x=clstartx\ny=clstarty\nreturn", "sweep_end()\nx=clstartx\ny=clstarty\nreturn"),
    )
# waits in a loop for the clock, which stands still within a step here: only the compiler's right to drop an endless loop kept the homes and the credits from hanging
CHANGES[("script", "sleep")] = lambda t: ""
# holding L also throws and picks up on the PSP: skipping the tutorial has to begin while the man talks
CHANGES[("objTutorialLight", (6, "51"))] = once(
    "if skip<30", "if skip=0 and !instance_exists(objPhoneConversation) exit\nif skip<30"
)
# the last talk: one answer says "message" for "messages", so it kept the page count of the answer before and showed that one's fourth page again (a flaw of the original)
CHANGES[("script", "scrDialogueGetAnswers")] = once("message=2", "messages=2")
# and it drew a mouse pointer over the words; on the PSP the chosen question is the white one
CHANGES[("objFinalDialogue", (8, "0"))] = every(
    ("draw_sprite_ext(sprCursor,global.dir*0.2,mousex+1,mousey+1,1,1,0,c_black,0.5)", ""),
    ("draw_sprite_ext(sprCursor,global.dir*0.2,mousex,mousey,1,1,0,c_white,1)", ""),
)
# the secret sewer is entered with the mask on and has no French text: with Phil's mask the talk was an empty box with a telephone (a flaw of the original). English there
CHANGES[("script", "scrGetMessage")] = (
    lambda f: lambda t: once("global.maskon=1 {", "global.maskon=1 and room!=rmSecretSewer {")(f(t))
)(CHANGES[("script", "scrGetMessage")])


# Fades that finish during a Draw event used to draw their room normally for one frame after the screen had reached
# full black: the else branch does the room change without drawing the overlay, and code after the fade block draws the
# HUD or title on top. End such an event with a full-screen subtract overlay while the fade is at its end. In the
# objects whose else branch turns fade off before leaving, keep fade on for that last frame so the guard still sees it.
def _brace_end(t, i):
    assert t[i] == "{", i
    depth = 0
    while i < len(t):
        if t[i] == "{":
            depth += 1
        elif t[i] == "}":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    raise AssertionError("unclosed brace in GML")


def _fade_guard(t, drop_reset=False, wrap=None):
    import re

    pat = re.compile(r"if\s*\(?\s*(fade|endfade)\s*(?:==|=)\s*1\s*\)?\s*\{")
    block = None
    for m in pat.finditer(t):
        line = t[t.rfind("\n", 0, m.start()) + 1 : m.start()]
        if "//" in line or "/*" in line:
            continue
        op = t.find("{", m.end() - 1)
        cl = _brace_end(t, op)
        body = t[op + 1 : cl]
        if "bm_subtract" not in body or "draw_rectangle_color" not in body:
            continue
        am = re.search(r"if\s*\(?\s*(c_amount|amount)\s*>\s*0\s*\)?\s*\{", body)
        if not am:
            continue
        io = body.find("{", am.end() - 1)
        ic = _brace_end(body, io)
        rest = body[ic + 1 :]
        em = re.match(r"\s*else\s*\{", rest)
        if not em:
            continue
        eo = ic + 1 + rest.find("{", em.start())
        ec = _brace_end(body, eo)
        rect = re.search(r"draw_rectangle_color\s*\(([^)]*)\)", body[io + 1 : ic])
        assert rect, (m.group(1), am.group(1))
        args = [x.strip() for x in rect.group(1).split(",")]
        assert len(args) == 9, args
        rect_white = ",".join(args[:4] + ["c_white"] * 4 + ["0"])
        block = (op, m.group(1), am.group(1), body, eo, ec, rect_white)
        break
    assert block, "fade-out block not found"
    op, fade, amt, body, eo, ec, rect_white = block
    if drop_reset:
        old_else = body[eo + 1 : ec]
        new_else = re.sub(r"^\s*" + fade + r"\s*=\s*0[ \t]*", "fadeEnd=1\n", old_else, count=1)
        assert new_else != old_else, old_else[:80]
        t = t[: op + 1 + eo + 1] + new_else + t[op + 1 + ec :]
    guard = (
        "\nif (" + fade + " = 1 and " + amt + " <= 0) {\n"
        "draw_set_blend_mode(bm_subtract)\n"
        "draw_rectangle_color(" + rect_white + ")\n"
        "draw_set_blend_mode(bm_normal)\n"
        + ("if (fadeEnd = 1) {\n" + fade + " = 0\nfadeEnd=0\n}\n" if drop_reset else "")
        + "}\n"
    )
    if wrap:
        guard = "with " + wrap + " {\n" + guard + "}\n"
    return t.rstrip() + "\n" + guard


def _fade_guard_end_only(t, fade, amt):
    import re

    # objEffector runs its fade in Step and Draw always draws the current amount.
    m = re.search(r"if\s+" + fade + r"\s*=\s*1\s*\{", t)
    assert m
    op = t.find("{", m.end() - 1)
    cl = _brace_end(t, op)
    body = t[op + 1 : cl]
    rect = re.search(r"draw_rectangle_color\s*\(([^)]*)\)", body)
    assert rect
    args = [x.strip() for x in rect.group(1).split(",")]
    assert len(args) == 9, args
    rect_white = ",".join(args[:4] + ["c_white"] * 4 + ["0"])
    guard = (
        "\nif (" + fade + " = 1 and " + amt + " <= 0) {\n"
        "draw_set_blend_mode(bm_subtract)\n"
        "draw_rectangle_color(" + rect_white + ")\n"
        "draw_set_blend_mode(bm_normal)\n"
        "}\n"
    )
    return t.rstrip() + "\n" + guard


_fade_keys = (
    ("objBandCredits", (8, "0")),
    ("objBikeEnding", (8, "0")),
    ("objCredits", (8, "0")),
    ("objEffectorHouse", (8, "0")),
    ("objEffectorInstant", (8, "0")),
    ("objHospitalTitle", (8, "0")),
    ("objHospitalTransition", (8, "0")),
    ("objInterlude", (8, "0")),
    ("objLevelSelect", (8, "0")),
    ("objLevelTitle", (8, "0")),
    ("objMCLevelTitle", (8, "0")),
    ("objMaskUnlock", (8, "0")),
    ("objPartTitle", (8, "0")),
    ("objPause", (8, "0")),
    ("objPauseUpdated", (8, "0")),
    ("objScoreDetails", (8, "0")),
    ("objScoreStats", (8, "0")),
    ("objShowControls", (8, "0")),
    ("objSteamQuestion", (8, "0")),
    ("objTitle", (8, "0")),
    ("objWeaponUnlock", (8, "0")),
)
for _obj, _ev in _fade_keys:
    _drop = _obj in ("objEffectorHouse", "objEffectorInstant")
    _then((_obj, _ev), lambda t, d=_drop: _fade_guard(t, d))
# objDizzy draws the hospital floor and its fade inside `with objEffectorHospital`: the guard must run for that
# instance, not for the dizzy controller.
_then(("objDizzy", (8, "64")), lambda t: _fade_guard(t, True, "objEffectorHospital"))
_then(("objEffector", (8, "0")), lambda t: _fade_guard_end_only(t, "fade", "amount"))
_then(
    ("objTitleUpdated", (8, "0")),
    lambda t: t.rstrip()
    + '\nif (fade = 1 and c_amount <= 0) scrMainMenuFadingDraw(c_white, c_white, c_white, c_white)\n',
)


class Unit:
    def __init__(s, kind, name, ast, obj=None, ev=None):
        s.kind, s.name, s.ast, s.obj, s.ev = kind, name, ast, obj, ev


class Project:
    def __init__(p, G):
        p.G = G
        p.units = []
        p.errs = []
        p.dnd = []
        p.obj = {}
        p.rooms = {}
        p.res = {}
        f = lambda d, e: {os.path.basename(x)[: -len(e)]: x for x in sorted(glob.glob(G + "/" + d + "/*" + e))}
        order = ET.parse(glob.glob(G + "/*.project.gmx")[0]).getroot()

        def listed(tag, ext, d):  # project order fixes the resource numbers
            have = f(d, ext)
            o = []
            for x in order.iter(tag):
                if x.text and len(x) == 0:
                    n = x.text.replace("\\", "/").split("/")[-1]
                    if n.endswith(".gml"):
                        n = n[:-4]
                    if n in have and n not in o:
                        o.append(n)
            return o + [n for n in have if n not in o], have

        for tag, ext, d in (
            ("sprite", ".sprite.gmx", "sprites"),
            ("sound", ".sound.gmx", "sound"),
            ("background", ".background.gmx", "background"),
            ("script", ".gml", "scripts"),
            ("font", ".font.gmx", "fonts"),
            ("object", ".object.gmx", "objects"),
            ("room", ".room.gmx", "rooms"),
        ):
            names, p.__dict__[tag + "_files"] = listed(tag, ext, d)
            p.res[tag] = names
        for n in p.res["script"]:
            p.units.append(
                Unit(
                    "script",
                    n,
                    p.parse(
                        ("script", n),
                        CHANGES.get(("script", n), lambda t: t)(
                            open(p.script_files[n], encoding="utf-8-sig", errors="replace").read()
                        ),
                    ),
                )
            )
        for n in p.res["object"]:
            r = ET.parse(p.object_files[n]).getroot()
            g = lambda k: (r.findtext(k) or "")
            par = g("parentName")
            o = dict(
                sprite=g("spriteName"),
                parent=par if par in p.object_files else None,
                mask=g("maskName"),
                solid=g("solid") != "0",
                visible=g("visible") != "0",
                persistent=g("persistent") != "0",
                depth=int(g("depth") or 0),
                ev={},
            )
            p.obj[n] = o
            for e in r.iter("event"):
                k = (int(e.get("eventtype")), e.get("ename") or e.get("enumb"))
                b = []
                conds = []
                for j, a in enumerate(e.iter("action")):
                    f = a.findtext("functionname")
                    ar = [(x.findtext("script") or x.findtext("string") or "") for x in a.iter("argument")]
                    st = None
                    if a.findtext("kind") == "7" or a.findtext("id") == "603":
                        st = p.parse((n, k, j), CHANGES.get((n, k), lambda t: t)("".join(ar)))
                    elif f == "action_if_variable":  # applies to the next action only
                        q = p.parse(
                            (n, k, j), "dnd_=(%s) %s (%s)" % (ar[0], {"0": "==", "1": "<", "2": ">"}[ar[2]], ar[1])
                        )
                        conds.append(q[1][0][3])
                        continue
                    elif f == "action_execute_script":
                        st = p.parse((n, k, j), "%s(%s)" % (ar[0], ",".join(ar[1:])))
                    else:
                        p.dnd.append((n, k, f))
                        continue
                    for c in reversed(conds):
                        st = ("if", c, st, None)
                    conds = []
                    b.append(st)
                o["ev"][k] = u = Unit("event", "%s_%d_%s" % (n, k[0], k[1]), ("block", b), n, k)
                p.units.append(u)
            for (et, en), code in EXTRA_EVENTS.get(n, {}).items():
                k = (et, str(en))
                st = p.parse((n, k, 0), code)
                o["ev"][k] = u = Unit("event", "%s_%d_%s" % (n, k[0], k[1]), ("block", [st]), n, k)
                p.units.append(u)
        for n in p.res["room"]:
            r = ET.parse(p.room_files[n]).getroot()
            R = p.rooms[n] = dict(ins=[], code=None, w=int(r.findtext("width")), h=int(r.findtext("height")))
            if (r.findtext("code") or "").strip():
                R["code"] = Unit("room", n, p.parse(("room", n), r.findtext("code")))
                p.units.append(R["code"])
            for i, x in enumerate(r.iter("instance")):
                u = None
                if (x.get("code") or "").strip():
                    u = Unit("inst", "%s_%d" % (n, i), p.parse(("inst", n, i), x.get("code")), x.get("objName"))
                    p.units.append(u)
                R["ins"].append((x, u))

    def parse(p, key, src):
        try:
            return gml.parse(src)
        except (gml.GMLError, IndexError) as x:
            p.errs.append((key, str(x)))
            return ("block", [])

    def chain(p, o):
        while o in p.obj:
            yield o
            o = p.obj[o]["parent"]
