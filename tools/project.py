"""Load a GameMaker: Studio 1.x project: every piece of code parsed, plus object, room and resource tables."""
import os,re,sys,glob,xml.etree.ElementTree as ET
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));import gml
def once(a,b):
    def f(t):assert t.count(a)==1,a;return t.replace(a,b)
    return f
CHANGES={('objGoreSurface',(0,'0')):once('scale = 2','scale = 1')}   # our edits to the game's code. Blood layer at screen size: 2x only helps on a PC display
# Stacked copies a quarter pixel apart (menu logo) or in one colour (score text): at PSP size the ones left out were hidden under the next. The last copies always stay
def every(*rs):
    def f(t):
        for a,b in rs:t=once(a,b)(t)
        return t
    return f
_K='(i mod 4 = 0 or i + 2 > 1 + (coldir - 90) * 0.4'
CHANGES[('objTitleUpdated',(3,'0'))]=every(('        draw_sprite_ext(sprTitle, 0, lengthdir_x(i','        if '+_K+') draw_sprite_ext(sprTitle, 0, lengthdir_x(i'),('if i < times draw_sprite_ext(sprTitle, 1,','if i < times and (i mod 2 = 0 or i + 1 >= times) draw_sprite_ext(sprTitle, 1,'))
CHANGES[('objScoreDetails',(3,'0'))]=every(('draw_text_transformed((room_width-50)-string_width(mystring)*0.325','if i mod 2 = 0 or i + 2 > times draw_text_transformed((room_width-50)-string_width(mystring)*0.325'),)
# one bullet while hitting an enemy on the ground with bare hands: half of the time the player was taken away without dying, no body, no "TO RESTART"
for _o in ('objEnemyBash','objPHoboBash','objPBodyguardBash','objPKillBodyguard'):CHANGES[(_o,(4,'objEBullet'))]=once('if bullets>1 or round(random(1)) or energie<0 {','if bullets>1 or round(random(1)) or energie<0 or 1 {')
# the credits' light: two layers three times the room's size (5.4 MB, 9 million points a step: several times what the PSP's graphics chip can do). The same sum is now in the engine (glow_*, runtime/gfx.h), at the room's size on the PSP
_BIG='global.surf%d=surface_create(room_width*3,room_height*3)\n'; _WIPE='surface_set_target(global.surf%d)\ndraw_clear_alpha(c_black,0)\nsurface_reset_target()\n'
CHANGES[('objCredits',(0,'0'))]=lambda t:swap((_BIG%2+_BIG%3,''),(_WIPE%2+_WIPE%3,'glow_start(global.surf1)\n'))(t)
def _light(t):
    for k in (2,3):t=once('if !surface_exists(global.surf%d) {\n'%k+_BIG%k+_WIPE%k+'}\n','')(t)
    a=t.index('surface_set_target(global.surf3)\ndraw_surface_ext(global.surf2,0,0,1,1,0,c_white,0.998)');e='draw_set_blend_mode(bm_normal)\nsurface_reset_target()';b=t.index(e,a)+len(e)
    assert 'with objSpread draw_sprite_ext(sprite_index,image_index,x*3,y*3,image_xscale*3,image_yscale*3,image_angle,merge_color(c_white,c_yellow,random(1)),image_alpha)' in t[a:b]
    return t[:a]+'glow_step()\nwith objSpread glow_spot(merge_color(c_white,c_yellow,random(1)))\n'+t[b:]
CHANGES[('objCredits',(3,'0'))]=_light
CHANGES[('objCredits',(8,'0'))]=lambda t:re.sub(r'draw_surface_ext\(global\.surf2,0,0,1/3,1/3,0,(merge_color\(.*\)),0\.4\)\n',r'glow_draw(\1,0.4)\n',t,count=1)
# PSP buttons instead of keys and mouse, a direct exit from the menu, and a controls page that lists the real PSP controls
import psp_art as B
def swap(*rs):                                                  # every occurrence, at least one
    def f(t):
        for a,b in rs:assert a in t,a;t=t.replace(a,b)
        return t
    return f
def line(*rs):                                                  # a whole pair of dialogue lines: line1[n]/line2[n] with this old text get the new text
    return swap(*[('"%s"'%a,'"%s"'%b) for a,b in rs])
CHANGES[('objDreamPlayer',(2,'0'))]=once('global.pretitle="ELEVENTH CHAPTER"','global.pretitle="TWELFTH CHAPTER"')      # Trauma's title card; its rooms and the chapter list say twelfth, the eleventh is Deadline
CHANGES[('objPuzzle',(3,'0'))]=lambda t:once('{global.puzzledone=1 ','{file_text_close(file_text_open_write("puzzled")) global.puzzledone=1 ')(swap(('objPause.','objPauseUpdated.'))(t))      # the pause menu had been replaced: closing the letter puzzle opened it again for ever
P=lambda k:'"+prompt("%s")+"'%k                                 # inside a text: what the chosen layout calls this button (runtime/layout.cpp)
_TALK=line(('Press the left mouse button','Press '+P('attack')),('To do this you press space.','To do this you press '+P('finish')+'.'),('Left mouse button to punch!',P('attack')+' to punch!'),('Space to finish!',P('finish')+' to finish!'),
    ('Press the right mouse button',P('Pick')),('Then you press the left','Then you press '+P('attack')),('mouse button to swing it!','to swing it!'),('Right mouse to pick up!',P('pick')+' to pick up!'),('Left mouse to swing it!',P('attack')+' to swing it!'),
    ('Just press the right mouse','Just '+P('pickdo')+','),('button, can you handle that?','can you handle that?'),('Use the shift button to look ',P('lookdo')+' to look'),('You can press the scroll','You can '+P('lockdo')),('wheel to lock on to enemies.','to lock on to enemies.'),
    ('Just make sure to place your','Just make sure to aim'),('crosshair over them first!','towards them first!'),('Right mouse button to grab!',P('pick')+' to grab!'),('Shift to look!',P('look')+' to look!'),('Left mouse button to shoot!',P('attack')+' to shoot!'),('Scroll wheel to lock on!',P('lock')+' to lock on!'),
    ('By pressing your right',P('pickby')),('mouse button.',B.L+'.'))
_STICK='""+prompt("walkword")+". Aim with '+B.SQUARE+B.TRIANGLE+B.CIRCLE+B.CROSS+'."'
CHANGES[('script','scrGetMessage')]=lambda t:once('"your "+upkey+leftkey+downkey+rightkey+"-keys and MOUSE."',_STICK)(_TALK(t))
# the accented letters of the French texts (Phil's mask) are lost in this source, and the font has none: the plain letter of the word meant; all the others were an e
def _plain(t):
    import re
    q='\ufffd'
    for a,b in (('COMME '+q+'A','COMME CA'),('gar'+q+'ons','garcons'),('b'+q+'tard','batard'),('PLA'+q+'T','PLAIT'),('AUCUNE O'+q,'AUCUNE OU'),('l'+q+'-bas','la-bas'),('pas l'+q+'!','pas la!'),('"'+q+' vous dire','"a vous dire')):
        assert a in t,a
        t=t.replace(a,b)
    t=re.sub('(?<=[" ])'+q+'(?= )','A',t);t=re.sub('(?<=[a-z])'+q+'|'+q+'(?=[a-z])','e',t);return t.replace(q,'E')
CHANGES[('script','scrGetMessageFrench')]=lambda t:once('"your WASD-keys and MOUSE."',_STICK)(_TALK(_plain(t)))
_U=lambda k,s:'string_upper(prompt("%s"))+"%s"'%(k,s)
CHANGES[('script','scrScoreDrawStory')]=swap(('global.restartkey + " TO RESTART!"','"%s TO RESTART!"'%B.CROSS),('"[SHIFT] TO AIM"',_U('look',' TO LOOK')),('"[RIGHT MOUSE] TO TAKE WEAPON"',_U('pick',' TO TAKE WEAPON')),('"[RIGHT MOUSE] TO THROW WEAPON"',_U('pick',' TO THROW WEAPON')),('"[SPACE] FOR GROUND KILLS"',_U('finish',' FOR GROUND KILLS')))
CHANGES[('script','scrStoryDrawAmmo')]=once('global.restartkey+" TO RESTART!"','"%s TO RESTART!"'%B.CROSS)
CHANGES[('script','scrScoreDraw')]=swap(('"ENTER TO','"%s TO'%B.CROSS),('"R TO','"%s TO'%B.CROSS))
CHANGES[('objEffectorHouse',(8,'0'))]=once('"R TO RESTART!"','"%s TO RESTART!"'%B.CROSS)
# title menu: Start, Continue, Controls, Volume, Exit. No Options page or leaderboards; the volume is kept when its page is left
CHANGES[('script','scrMainMenuSelections')]=every(('room = rmBandCredits','game_end()'),('select == 0 && level == 1','select == 2 && level == 0'),('if (select == 2 && level == 0) {\n    room = rmLeaderboards;\n}',''))
CHANGES[('script','scrInitMainMenu')]=every(('"LEADERBOARDS"','"CONTROLS"'),('"OPTIONS"','"VOLUME"'))
_BACK='{scrSaveVol() scrInitMainMenu() level=0 select=3}'
CHANGES[('objTitleUpdated',(9,'13'))]=lambda t:'if fade or wait>0 exit\nwait=3\nif level=2 '+_BACK+' else if select=3 {level=2 select=0 scrInitMenuMusic()} else {fade=1 if select<2 scrInitScore() if select=4 file_delete(working_directory+"\\skip")}'
CHANGES[('objTitleUpdated',(9,'27'))]=lambda t:'if fade or wait>0 exit\nwait=3\nif level=2 '+_BACK+' else {file_delete(working_directory+"\\skip") fade=1 select=4}'
# the Controls page: everything on one page instead of one move at a time, in the page's own colours; the man in the middle goes through his weapons. Left and right change the layout, CROSS the aim assist
_ROWS=[('WALK','prompt("walk")'),('AIM','"%s"'%(B.SQUARE+B.TRIANGLE+B.CIRCLE+B.CROSS)),('ATTACK','prompt("attack")'),('TAKE/THROW','prompt("pick")'),('LOOK AHEAD','prompt("look")'),('LOCK ON','prompt("lockpage")'),
       ('FINISH','prompt("finish")'),('HUMAN SHIELD','prompt("shield")'),('PAUSE','"START"'),('RETRY','"%s"'%B.CROSS),('TALK','"%s"'%B.CROSS),('SKIP TALK','"HOLD %s"'%B.L)]
_POSES='sprPWalkUnarmed sprPAttackPunch sprPWalkBat sprPAttackBat sprPWalkShotgun sprPAttackShotgun sprPWalkSilencer sprPAttackSilencer'.split()
_KEYS='if wait>0 or fade=1 exit\nwait=3\n'
CHANGES[('script','scrInitControls')]=lambda t:t+'\nmove[0]="Controls"\nsprite[0]=sprPWalkUnarmed\npose=0\n'+'\n'.join('rowname[%d]="%s"'%(i,n) for i,(n,_) in enumerate(_ROWS))+'\n'+'\n'.join('poses[%d]=%s'%q for q in enumerate(_POSES))
CHANGES[('objShowControls',(2,'1'))]=lambda t:'pose=(pose+1) mod %d\nsprite_index=poses[pose]\nimage_index=0\nimage_yscale=1\nif pose mod 2=0 alarm[1]=70 else alarm[1]=50'%len(_POSES)
def _page(t):
    t=t[:t.index('if global.xbox=1 {')]+t[t.index('if keyboard_check_pressed(ord(global.leftkey))'):t.index('upkey=global.upkey')]+t[t.index('surface_set_target(global.surf1)'):]
    a,b=t.split('draw_set_color(merge_color(c_orange,c_white,0.5+lengthdir_x(0.5,dir*16)))\n',1);t=a.replace('room_height*0.28-i*0.5','40-i*0.5')      # the old title, higher up
    two='draw_set_color(merge_color(%s,c_white,0.5+lengthdir_x(0.5,dir*16)))\ndraw_text(%s+1,%s+1,%s)\ndraw_set_color(merge_color(%s,c_white,0.5-lengthdir_x(0.5,dir*16)))\ndraw_text(%s,%s,%s)\n'
    text=lambda col,x,y,s:two%(col,x,y,s,col,x,y,s)
    t+='i=0\nrepeat (6+lengthdir_x(5,dir*10)) {\ndraw_set_color(merge_color(c_fuchsia,c_white,i*0.085))\ndraw_text(room_width/2+i,68,"< "+prompt("name")+" >")\ni+=1\n}\ndraw_set_font(fntScore)\n'      # like the chosen line of the title menu
    for n,(_,say) in enumerate(_ROWS):t+='rowkey[%d]=%s\n'%(n,say.replace('prompt(','string_upper(prompt(').replace('")','"))'))
    t+='i=0\nrepeat (%d) {\nrowx=22+(i div 6)*246\nrowy=100+(i mod 6)*19\ndraw_set_halign(fa_left)\n'%len(_ROWS)+text('c_orange','rowx','rowy','rowname[i]')+'draw_set_halign(fa_right)\n'+text('c_lime','rowx+190','rowy','rowkey[i]')+'i+=1\n}\ndraw_set_halign(fa_center)\n'
    return t+text('c_yellow','room_width/2','228','"%s AIM ASSIST "+string_upper(prompt("assist"))+"    %s BACK"'%(B.CROSS,B.CIRCLE))+'surface_reset_target()\n'
CHANGES[('objShowControls',(3,'0'))]=_page
CHANGES[('objShowControls',(8,'0'))]=every(('view_yview[0]+44,view_xview[0]+view_wview[0],view_yview[0]+view_hview[0]-43','view_yview[0],view_xview[0]+view_wview[0],view_yview[0]+view_hview[0]'),('draw_rectangle(0,0,room_width,44,0)','draw_rectangle(-1,-1,room_width+1,15,0)'),('draw_rectangle(0,room_height,room_width,room_height-44,0)','draw_rectangle(-1,room_height+1,room_width+1,room_height-15,0)'))      # bars as on the title menu
CHANGES[('objShowControls',(9,'68'))]=lambda t:_KEYS+'layout_set(layout_now()+2,layout_assist())'      # Modern, Classic, D-Pad
CHANGES[('objShowControls',(9,'65'))]=lambda t:_KEYS+'layout_set(layout_now()+1,layout_assist())'
CHANGES[('objShowControls',(9,'13'))]=lambda t:_KEYS+'layout_set(layout_now(),1-layout_assist())'
CHANGES[('objShowControls',(9,'1'))]=lambda t:'exit'             # no key setup on the PSP
# music fades: this version of the source adds a hundredth of the asked volume instead of multiplying (the line for its older sound library, still there as a comment, multiplies)
CHANGES[('script','sxeasy_setVolume')]=once('audio_sound_gain(global.currentsong,(argument0/100)+global.mvol,0)','audio_sound_gain(global.currentsong,argument0*global.mvol,0)')
# with fades that work, a Restart from the pause menu kept the pause's half volume for the whole floor: the menu goes in the middle of a step, before it could turn the music up again
# the menu is there at once instead of sliding in for a third of a second (the user's wish, 2026-12-22)
CHANGES[('objPauseUpdated',(0,'0'))]=lambda t:once('blacky=0','blacky=1')(once('textdir2=0','textdir2=180')(once('blur=0','blur=1')(t)))
CHANGES[('objPauseUpdated',(6,'53'))]=once('if select=2 {game_load(','if select=2 {if file_exists("newer") file_text_close(file_text_open_write("again")) sxeasy_setVolume(1) audio_stop_sound(sndPolice) audio_stop_sound(sndPhoneCall) game_load(')      # the siren and the ringing phone, the two looping effects, went on in the restarted chapter
# the same after the bomb: R turns the music up again, but the slow return went on until the restart and left it where it was
CHANGES[('objExplosion',(9,'82'))]=once('sxeasy_setVolume(1)','{vol=1 sxeasy_setVolume(1)}')
# also when the player takes the stairs before the music is back (nobody turned it up downstairs), and when the bomb kills the last enemies (the end of the fight turned it up, the slow return turned it down again)
CHANGES[('objTeleporter',(4,'objPlayer'))]=once('objEffector.next=1','with objExplosion {if on>0 {if vol<1 {vol=1 sxeasy_setVolume(1)}}} objEffector.next=1')
CHANGES[('objLevelComplete',(0,'0'))]=once('dir=0','dir=0 with objExplosion vol=1')
# straight back out of a room: the stairs can already be fading to the next floor when the alarm 36 steps after the last arrival ends the player's persistence, and the next room began without a player: stuck for good. The same with a human shield
for _o in ('objPlayer','objPlayerShieldMouse'):CHANGES[(_o,(2,'0'))]=once('persistent=0','if instance_exists(objEffector) {if objEffector.fade=1 and objEffector.next=1 exit}\npersistent=0')
# the date that runs backwards is drawn three times as large and shown at a third: at its own size the same points, and small surfaces keep the faint grey and the see-through text on the PSP
_DATE=lambda t:t.replace('room_width/2)*3+3','room_width/2)+1').replace('room_height/2)*3+3','room_height/2)+1').replace('room_width/2)*3','room_width/2)').replace('room_height/2)*3','room_height/2)').replace('room_width*3','room_width').replace('room_height*3','room_height')
CHANGES[('objDateRewind',(0,'0'))]=lambda t:every((', 1989#Miami - Florida",3,3,0)\ndraw_set_color(c_white)',', 1989#Miami - Florida",1,1,0)\ndraw_set_color(c_white)'),(', 1989#Miami - Florida",3,3,0)\nsurface_reset',', 1989#Miami - Florida",1,1,0)\nsurface_reset'))(_DATE(t))
CHANGES[('objDateRewind',(3,'0'))]=lambda t:swap(('+addx,','+addx/3,'),('+addy,','+addy/3,'),('3-random(addx*0.2),3-random(addy*0.4)','(3-random(addx*0.2))/3,(3-random(addy*0.4))/3'))(_DATE(t))
CHANGES[('objDateRewind',(8,'0'))]=lambda t:swap(('split_y1[i]*3','split_y1[i]'),('split_y2[i]*3','split_y2[i]'),('1/3,1/3','1,1'))(_DATE(t))
# sight checks: once glass or furniture has been seen the answer cannot change, so the rest of the line is not tested for them (the test changes nothing). Same answers, fewer checks
CHANGES[('script','scrLook')]=every(('if scrSeeThroughCollision(lx1,ly1) {if check=0 check=2}','if check=0 {if scrSeeThroughCollision(lx1,ly1) check=2}'),('repeat round((point_distance','sweep_begin(x,y,argument0,argument1)\nrepeat round((point_distance'),('with objWallSoftH solid=0','sweep_end()\nwith objWallSoftH solid=0'))
# starting a chase wandered a point out of the walls with up to thousands of checks at once, and then never used it (the path below draws its own). The unused point is gone; only the run of random numbers differs
for _s in ('scrChase','scrDogChase'):CHANGES[('script',_s)]=once('while !place_free(myx,myy) {myx+=-2+random(4) myy+=-2+random(4)}','')
# its list was never freed (the line for it sits in a comment): one lost per shot
# a shot fired with the player's middle inside something solid: no line from there is ever free, and the search for a place to run to never ended (the original stops there too). 1000 tries are never needed in the open
CHANGES[('script','scrHearPlayer')]=lambda t:swap(('while collision_line(objPlayer.x,objPlayer.y,targetx,targety,objSolid,1,1) {','var tries;tries=0 while tries<1000 and collision_line(objPlayer.x,objPlayer.y,targetx,targety,objSolid,1,1) {tries+=1'))(once('/*','ds_list_destroy(global.list)\n/*')(t))
# Restart in a shop or home goes back to the title of the chapter just finished, and with it all variables: its score and everything it unlocked were forgotten, then saved over. "newer": progress was saved since that title; "again": Restart went back past it, so what was saved counts
CHANGES[('script','scrSaveUnlocked')]=lambda t:'if file_exists("puzzled") global.puzzledone=1\n'+t+'\nfile_text_close(file_text_open_write("newer")) file_delete("again")\n'
for _o in ('objLevelTitle','objMCLevelTitle','objHospitalTitle'):CHANGES[(_o,(8,'0'))]=once('{room_goto(global.level) game_save("restart.dat")}','{if file_exists("again") scrLoadUnlocked() file_delete("again") file_delete("newer") file_delete("listsong") room_goto(global.level) game_save("restart.dat")}')
# the chapter list opens on the newest chapter with the map of the first one: the picture was only chosen when moving (a flaw of the original)
CHANGES[('objLevelSelect',(0,'0'))]=lambda t:t+'\nsprite_index=level[select]\n'
# the letter puzzle solved during a chapter and then a death on that floor: the way back to the floor's start forgot it, and with it the other ending. "puzzled" outlives that
_DONE='if file_exists("puzzled") global.puzzledone=1\n'
CHANGES[('objPuzzle',(0,'0'))]=lambda t:_DONE+t
CHANGES[('objJanitorComputer',(2,'0'))]=lambda t:_DONE+t
# a finished chapter was only saved when the last of the score and unlock screens was left: switched off on one of them, the next chapter, the highscore and the unlocked masks and weapons were lost (a flaw of the original).
# Now all of it is saved as soon as the score comes up; the variables go back to what they were, so the screens play out as before
_SCORED='''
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
'''
CHANGES[('objScoreStats',(0,'0'))]=lambda t:t[:t.rindex('/*')]+_SCORED+t[t.rindex('/*'):]
# the final chapter was over, but the next one opened only with its title, after the credits (four minutes), the rewind and the bar: switched off before that, the last fight had to be won again (a flaw of the original)
CHANGES[('objCredits',(0,'0'))]=(lambda f:lambda t:once('global.levels[15]=1','global.levels[15]=1 global.levels[16]=1')(f(t)))(CHANGES[('objCredits',(0,'0'))])
# the same at the very end: progress was saved just before the last grade was given, and the mask for the ending only with the screen after the credits, so switching off during "THE END" lost both, and without a new mask the grade was always lost
CHANGES[('objBikeEnding',(0,'0'))]=(lambda f:lambda t:once('global.grade[19]=15','global.grade[19]=15\nif global.newmasks>0 global.masks[global.newmask[global.newmasks-1]]=1\nscrSaveUnlocked()\nif global.newmasks>0 global.masks[global.newmask[global.newmasks-1]]=0')(f(t)))(CHANGES.get(('objBikeEnding',(0,'0')),lambda t:t))
# a home or dream chosen in the chapter list had no point for Restart: it did nothing, or after another chapter had been played it went to that one (a flaw of the original). Now it starts the scene again, with the song of its first room ("listsong")
CHANGES[('objLevelSelect',(8,'0'))]=(lambda f:lambda t:once('room_goto(mylevel)','{file=file_text_open_write("listsong") file_text_write_string(file,song) file_text_close(file) file_delete("again") file_delete("newer") room_goto(mylevel) game_save("restart.dat")}')(f(t)))(CHANGES.get(('objLevelSelect',(8,'0')),lambda t:t))
CHANGES[('objPauseUpdated',(6,'53'))]=(lambda f:lambda t:once('game_load("restart.dat")','game_load("restart.dat") if file_exists("listsong") {file=file_text_open_read("listsong") sxeasy_play(file_text_read_string(file)) file_text_close(file)}')(f(t)))(CHANGES[('objPauseUpdated',(6,'53'))])
# the same for a new game: Restart in the tutorial, the first dream and the first home
CHANGES[('script','scrMainMenuSelections')]=(lambda f:lambda t:once('room = nextlevel;','file=file_text_open_write("listsong") file_text_write_string(file,working_directory + "\\Static.mp3") file_text_close(file) file_delete("again") file_delete("newer") room = nextlevel; game_save("restart.dat")')(f(t)))(CHANGES[('script','scrMainMenuSelections')])
# objPause replaces itself with objPauseUpdated at once, so pausing threw the floor's blood and bodies away
CHANGES[('objSurfaceManager',(7,'4'))]=once('if instance_exists(objPause) exit','if instance_exists(objPause) or instance_exists(objPauseUpdated) exit')
# dogs: glass after furniture still turns 2 into 1, so only 1 is final
CHANGES[('script','scrDogLook')]=every(('if stop=0 {','if stop=0 and check!=1 {'),('repeat round((point_distance','sweep_begin(x,y,argument0,argument1)\nrepeat round((point_distance'),('with objWallSoftH solid=0','sweep_end()\nwith objWallSoftH solid=0'))
# these went on testing after the answer was known
for _s in ('scrCollisionLine','scrCollisionLineDouble','scrCollisionLineExt'):CHANGES[('script',_s)]=every(('while (i<repeats)  {','sweep_begin(x,y,x+claddx*repeats,y+claddy*repeats)\nwhile (i<repeats and test=0)  {'),('x=clstartx\ny=clstarty\nreturn','sweep_end()\nx=clstartx\ny=clstarty\nreturn'))
# waits in a loop for the clock, which stands still within a step here: only the compiler's right to drop an endless loop kept the homes and the credits from hanging
CHANGES[('script','sleep')]=lambda t:''
# holding L also throws and picks up on the PSP: skipping the tutorial has to begin while the man talks
CHANGES[('objTutorialLight',(6,'51'))]=once('if skip<30','if skip=0 and !instance_exists(objPhoneConversation) exit\nif skip<30')
# the last talk: one answer says "message" for "messages", so it kept the page count of the answer before and showed that one's fourth page again (a flaw of the original)
CHANGES[('script','scrDialogueGetAnswers')]=once('message=2','messages=2')
# and it drew a mouse pointer over the words; on the PSP the chosen question is the white one
CHANGES[('objFinalDialogue',(8,'0'))]=every(('draw_sprite_ext(sprCursor,global.dir*0.2,mousex+1,mousey+1,1,1,0,c_black,0.5)',''),('draw_sprite_ext(sprCursor,global.dir*0.2,mousex,mousey,1,1,0,c_white,1)',''))
# the secret sewer is entered with the mask on and has no French text: with Phil's mask the talk was an empty box with a telephone (a flaw of the original). English there
CHANGES[('script','scrGetMessage')]=(lambda f:lambda t:once('global.maskon=1 {','global.maskon=1 and room!=rmSecretSewer {')(f(t)))(CHANGES[('script','scrGetMessage')])
class Unit:
    def __init__(s,kind,name,ast,obj=None,ev=None):s.kind,s.name,s.ast,s.obj,s.ev=kind,name,ast,obj,ev
class Project:
    def __init__(p,G):
        p.G=G;p.units=[];p.errs=[];p.dnd=[];p.obj={};p.rooms={};p.res={}
        f=lambda d,e:{os.path.basename(x)[:-len(e)]:x for x in sorted(glob.glob(G+'/'+d+'/*'+e))}
        order=ET.parse(glob.glob(G+'/*.project.gmx')[0]).getroot()
        def listed(tag,ext,d):                                  # project order fixes the resource numbers
            have=f(d,ext);o=[]
            for x in order.iter(tag):
                if x.text and len(x)==0:
                    n=x.text.replace('\\','/').split('/')[-1]
                    if n.endswith('.gml'):n=n[:-4]
                    if n in have and n not in o:o.append(n)
            return o+[n for n in have if n not in o],have
        for tag,ext,d in(('sprite','.sprite.gmx','sprites'),('sound','.sound.gmx','sound'),('background','.background.gmx','background'),('script','.gml','scripts'),('font','.font.gmx','fonts'),('object','.object.gmx','objects'),('room','.room.gmx','rooms')):
            names,p.__dict__[tag+'_files']=listed(tag,ext,d);p.res[tag]=names
        for n in p.res['script']:p.units.append(Unit('script',n,p.parse(('script',n),CHANGES.get(('script',n),lambda t:t)(open(p.script_files[n],encoding='utf-8-sig',errors='replace').read()))))
        for n in p.res['object']:
            r=ET.parse(p.object_files[n]).getroot();g=lambda k:(r.findtext(k) or '')
            par=g('parentName');o=dict(sprite=g('spriteName'),parent=par if par in p.object_files else None,mask=g('maskName'),solid=g('solid')!='0',visible=g('visible')!='0',persistent=g('persistent')!='0',depth=int(g('depth') or 0),ev={});p.obj[n]=o
            for e in r.iter('event'):
                k=(int(e.get('eventtype')),e.get('ename') or e.get('enumb'));b=[];conds=[]
                for j,a in enumerate(e.iter('action')):
                    f=a.findtext('functionname');ar=[(x.findtext('script') or x.findtext('string') or '') for x in a.iter('argument')];st=None
                    if a.findtext('kind')=='7' or a.findtext('id')=='603':st=p.parse((n,k,j),CHANGES.get((n,k),lambda t:t)(''.join(ar)))
                    elif f=='action_if_variable':            # applies to the next action only
                        q=p.parse((n,k,j),'dnd_=(%s) %s (%s)'%(ar[0],{'0':'==','1':'<','2':'>'}[ar[2]],ar[1]));conds.append(q[1][0][3]);continue
                    elif f=='action_execute_script':st=p.parse((n,k,j),'%s(%s)'%(ar[0],','.join(ar[1:])))
                    else:p.dnd.append((n,k,f));continue
                    for c in reversed(conds):st=('if',c,st,None)
                    conds=[];b.append(st)
                o['ev'][k]=u=Unit('event','%s_%d_%s'%(n,k[0],k[1]),('block',b),n,k);p.units.append(u)
        for n in p.res['room']:
            r=ET.parse(p.room_files[n]).getroot();R=p.rooms[n]=dict(ins=[],code=None,w=int(r.findtext('width')),h=int(r.findtext('height')))
            if (r.findtext('code') or '').strip():R['code']=Unit('room',n,p.parse(('room',n),r.findtext('code')));p.units.append(R['code'])
            for i,x in enumerate(r.iter('instance')):
                u=None
                if (x.get('code') or '').strip():u=Unit('inst','%s_%d'%(n,i),p.parse(('inst',n,i),x.get('code')),x.get('objName'));p.units.append(u)
                R['ins'].append((x,u))
    def parse(p,key,src):
        try:return gml.parse(src)
        except(gml.GMLError,IndexError)as x:p.errs.append((key,str(x)));return('block',[])
    def chain(p,o):
        while o in p.obj:yield o;o=p.obj[o]['parent']
