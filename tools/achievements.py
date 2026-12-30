"""The game's Steam achievements: definitions, all localizations and the icon files.

The list, flags, progress stats and English texts are the Steam schema of app 219150; the other
languages are our translations in the style of the game's own localization. Icons come from the
owner's Steam cache or Steam's public image CDN (64x64, reduced to a small palette for the PSP's
texture sheets); they are cached under data/ach/ (ignored by git).
"""

import hashlib
import os
import struct
import urllib.request

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "data", "ach")
ICON_DIR = os.path.join(DATA, "icons")
LANGS = ["en", "fr", "pt", "es", "ru", "de", "pl", "it", "ja"]
LOCKED_HASH = "59a9bf6da63099a7e049442de963c41c3b98ff4e.jpg"
CDN = "https://cdn.akamai.steamstatic.com/steamcommunity/public/images/apps/219150/"


def A(api, hidden, stat, mx, icon, en, fr, pt, es, ru, de, pl, it, ja):
    """One achievement: its 9 (name, description) pairs in LANGS order."""
    return {
        "api": api,
        "hidden": hidden,
        "stat": stat,
        "max": mx,
        "icon": icon,
        "text": dict(zip(LANGS, (en, fr, pt, es, ru, de, pl, it, ja))),
    }


ACHIEVEMENTS = [
    A(
        "ACH_COMBO_BEGINNER",
        False,
        None,
        0,
        "20917c6b4638be28909a721702effd1452811ed6.jpg",
        ("Combo Beginner", "Perform a 4x combo"),
        ("Combo Débutant", "Réaliser un combo 4x"),
        ("Combo Iniciante", "Faça um combo 4x"),
        ("Combo Principiante", "Haz un combo 4x"),
        ("Комбо-новичок", "Сделайте комбо 4x"),
        ("Kombo-Neuling", "Schaffe einen 4x-Kombo"),
        ("Nowicjusz combo", "Zrób kombo 4x"),
        ("Combo Principiante", "Fai una combo 4x"),
        ("コンボ・ビギナー", "4コンボを決める"),
    ),
    A(
        "ACH_COMBO_INTERMEDIATE",
        False,
        None,
        0,
        "836f00d63afd72deb3f55fc44c27ce106a0dd157.jpg",
        ("Combo Intermediate", "Perform a 6x combo"),
        ("Combo Intermédiaire", "Réaliser un combo 6x"),
        ("Combo Intermediário", "Faça um combo 6x"),
        ("Combo Intermedio", "Haz un combo 6x"),
        ("Комбо-любитель", "Сделайте комбо 6x"),
        ("Kombo-Amateur", "Schaffe einen 6x-Kombo"),
        ("Amator combo", "Zrób kombo 6x"),
        ("Combo Intermedio", "Fai una combo 6x"),
        ("コンボ・ミドル", "6コンボを決める"),
    ),
    A(
        "ACH_COMBO_PRO",
        False,
        None,
        0,
        "d5a6850b54add0fb769cfe3fbaba03783b855595.jpg",
        ("Combo Pro", "Perform a 8x combo"),
        ("Combo Pro", "Réaliser un combo 8x"),
        ("Combo Profissional", "Faça um combo 8x"),
        ("Combo Experto", "Haz un combo 8x"),
        ("Комбо-профи", "Сделайте комбо 8x"),
        ("Kombo-Profi", "Schaffe einen 8x-Kombo"),
        ("Combo Pro", "Zrób kombo 8x"),
        ("Combo Esperto", "Fai una combo 8x"),
        ("コンボ・プロ", "8コンボを決める"),
    ),
    A(
        "ACH_COMBO_MASTER",
        False,
        None,
        0,
        "ec17dac62f257dae694b039058651cb91e58bbd8.jpg",
        ("Combo Master", "Perform a 10x combo"),
        ("Combo Maître", "Réaliser un combo 10x"),
        ("Combo Mestre", "Faça um combo 10x"),
        ("Combo Maestro", "Haz un combo 10x"),
        ("Мастер комбо", "Сделайте комбо 10x"),
        ("Kombo-Meister", "Schaffe einen 10x-Kombo"),
        ("Mistrz combo", "Zrób kombo 10x"),
        ("Combo Maestro", "Fai una combo 10x"),
        ("コンボ・マスター", "10コンボを決める"),
    ),
    A(
        "ACH_COMBO_KING",
        False,
        None,
        0,
        "007faddcfc21b18679bfe50a7ef16dad8f0e2bd8.jpg",
        ("Combo King", "Perform a 12x combo"),
        ("Combo Roi", "Réaliser un combo 12x"),
        ("Combo Rei", "Faça um combo 12x"),
        ("Combo Rey", "Haz un combo 12x"),
        ("Король комбо", "Сделайте комбо 12x"),
        ("Kombo-König", "Schaffe einen 12x-Kombo"),
        ("Król combo", "Zrób kombo 12x"),
        ("Combo Re", "Fai una combo 12x"),
        ("コンボ・キング", "12コンボを決める"),
    ),
    A(
        "ACH_THE_END",
        True,
        None,
        0,
        "3d1a1b1244edc36f80d4433dd893683200527f7d.jpg",
        ("The End?", "Beat the mainstory"),
        ("La Fin ?", "Terminer l'histoire principale"),
        ("O Fim?", "Zerar a história principal"),
        ("¿El Fin?", "Completa la historia principal"),
        ("Конец?", "Пройдите основную сюжетную линию"),
        ("Das Ende?", "Schließe die Hauptgeschichte ab"),
        ("Koniec?", "Ukończ główną historię"),
        ("La Fine?", "Completa la storia principale"),
        ("終わり?", "メインストーリーをクリアする"),
    ),
    A(
        "ACH_THATS_IT",
        True,
        None,
        0,
        "ab8a7a4b855b7d4173eadb5ba05d9b8e7cf44598.jpg",
        ("That's It?", "Beat the epilogue"),
        ("C'est Tout ?", "Terminer l'épilogue"),
        ("É Isso?", "Zerar o epílogo"),
        ("¿Eso es Todo?", "Completa el epílogo"),
        ("И это всё?", "Пройдите эпилог"),
        ("War's das?", "Schließe den Epilog ab"),
        ("To wszystko?", "Ukończ epilog"),
        ("Tutto Qui?", "Completa l'epilogo"),
        ("これで終わり?", "エピローグをクリアする"),
    ),
    A(
        "ACH_THAT_IS_IT",
        True,
        None,
        0,
        "3909d7641ab8d5e99865ff087c46be97c27ffc6d.jpg",
        ("This Is It", "Beat the epilogue with secret ending"),
        ("C'est Ça", "Terminer l'épilogue avec la fin secrète"),
        ("É Isso Mesmo", "Zerar o epílogo com o final secreto"),
        ("Esto es Todo", "Completa el epílogo con el final secreto"),
        ("Вот и всё", "Пройдите эпилог с секретной концовкой"),
        ("Das ist es", "Schließe den Epilog mit dem geheimen Ende ab"),
        ("To jest to", "Ukończ epilog z tajnym zakończeniem"),
        ("Ecco Fatto", "Completa l'epilogo con il finale segreto"),
        ("これぞ集大成", "エピローグを秘密のエンディングでクリアする"),
    ),
    A(
        "ACH_ACED_IT",
        False,
        None,
        0,
        "a1c591495f0b77a272eb2d3284cb6b3d061b55ea.jpg",
        ("Aced It", "Get an A+ on any chapter"),
        ("Sans Faute", "Obtenir un A+ dans un chapitre"),
        ("Nota Máxima", "Tirar A+ em qualquer capítulo"),
        ("Sobresaliente", "Consigue un A+ en cualquier capítulo"),
        ("На отлично", "Получите A+ в любой главе"),
        ("Eins mit Stern", "Hol dir ein A+ in einem Kapitel"),
        ("Na szóstkę", "Zdobądź A+ w dowolnym rozdziale"),
        ("Da Dieci e Lode", "Prendi A+ in qualsiasi capitolo"),
        ("エース", "いずれかのチャプターでA+を取る"),
    ),
    A(
        "ACH_GET_A_LIFE",
        False,
        None,
        0,
        "2778bcc507c5e065608a303cea86cf68a02ef73d.jpg",
        ("Get A Life", "Get A+ on all the chapters"),
        ("Une Vie Réussie", "Obtenir un A+ dans tous les chapitres"),
        ("Vida de Rei", "Tirar A+ em todos os capítulos"),
        ("Vive la Vida", "Consigue un A+ en todos los capítulos"),
        ("Жизнь удалась", "Получите A+ во всех главах"),
        ("Süßes Leben", "Hol dir ein A+ in allen Kapiteln"),
        ("Pełnia życia", "Zdobądź A+ we wszystkich rozdziałach"),
        ("Vita da Re", "Prendi A+ in tutti i capitoli"),
        ("完全クリア", "すべてのチャプターでA+を取る"),
    ),
    A(
        "ACH_1989",
        False,
        "Kills",
        1989,
        "09f0ec4268aada8e5841334bfa2dedf7f2272b61.jpg",
        ("1989", "Kill 1989 enemies"),
        ("1989", "Tuer 1989 ennemis"),
        ("1989", "Matar 1989 inimigos"),
        ("1989", "Mata a 1989 enemigos"),
        ("1989", "Убейте 1989 врагов"),
        ("1989", "Töte 1989 Gegner"),
        ("1989", "Zabij 1989 wrogów"),
        ("1989", "Uccidi 1989 nemici"),
        ("1989", "敵を1989体やっつける"),
    ),
    A(
        "ACH_DOGLOVER",
        False,
        "Dogs",
        99,
        "5d36ec2d06c0b3ab82fc59ae96a5988e4d931391.jpg",
        ("Dog Lover", "Kill 99 dogs"),
        ("Ami des Chiens", "Tuer 99 chiens"),
        ("Amante de Cães", "Matar 99 cães"),
        ("Amante de Perros", "Mata a 99 perros"),
        ("Любитель собак", "Убейте 99 собак"),
        ("Hundeliebhaber", "Töte 99 Hunde"),
        ("Miłośnik psów", "Zabij 99 psów"),
        ("Amante dei Cani", "Uccidi 99 cani"),
        ("犬好き", "犬を99体やっつける"),
    ),
    A(
        "ACH_LET_IN_SOME_FRESH_AIR",
        False,
        "Windows",
        200,
        "5220e04897be8d0930e2de60d72ef0626441d191.jpg",
        ("Let In Some Air", "Destroy 200 glass panels"),
        ("Un Peu d'Air", "Détruire 200 vitres"),
        ("Deixe o Ar Entrar", "Destruir 200 painéis de vidro"),
        ("Que Entre el Aire", "Destruye 200 paneles de cristal"),
        ("Впустите воздух", "Разбейте 200 стеклянных панелей"),
        ("Frische Luft", "Zerstöre 200 Glasscheiben"),
        ("Świeże powietrze", "Zniszcz 200 szklanych paneli"),
        ("Aria Fresca", "Distruggi 200 pannelli di vetro"),
        ("空気を入れよう", "ガラスパネルを200枚こわす"),
    ),
    A(
        "ACH_NIGEL_LOWRIE",
        False,
        None,
        0,
        "62f28f03f01848e10632ac0da569f829c0f84604.jpg",
        ("Nigel Lowrie", "Use a human shield"),
        ("Nigel Lowrie", "Utiliser un bouclier humain"),
        ("Nigel Lowrie", "Usar um escudo humano"),
        ("Nigel Lowrie", "Usa un escudo humano"),
        ("Найджел Лоури", "Используйте живого щита"),
        ("Nigel Lowrie", "Benutze einen menschlichen Schild"),
        ("Nigel Lowrie", "Użyj żywej tarczy"),
        ("Nigel Lowrie", "Usa uno scudo umano"),
        ("ナイジェル・ローリー", "人間をカベにして守る"),
    ),
    A(
        "ACH_TWO_BIRDS_WITH_ONE_STONE",
        False,
        None,
        0,
        "d748fe963c4cb65833c143bd111a0a8df2c272ef.jpg",
        ("Two Birds With One Stone", "Kill two enemies with the same brick in one throw"),
        ("D'une Pierre Deux Coups", "Tuer deux ennemis avec la même brique en un lancer"),
        ("Dois Coelhos", "Matar dois inimigos com o mesmo tijolo em um arremesso"),
        ("Dos Pájaros de un Tiro", "Mata a dos enemigos con el mismo ladrillo en un lanzamiento"),
        ("Двух зайцев", "Убейте двух врагов одним кирпичом за один бросок"),
        ("Zwei Fliegen", "Töte zwei Gegner mit demselben Ziegelstein bei einem Wurf"),
        ("Dwa na raz", "Zabij dwóch wrogów tą samą cegłą jednym rzutem"),
        ("Due Piccioni con una Fava", "Uccidi due nemici con lo stesso mattone in un lancio"),
        ("一石二鳥", "同じレンガを1回投げて敵を2体やっつける"),
    ),
    A(
        "ACH_PLAIN_LUCK",
        False,
        None,
        0,
        "a242059404af9463861febdc53aada3afda96084.jpg",
        ("Plain Luck", "Kill three or more enemies with the same brick in one throw"),
        ("Pure Chance", "Tuer trois ennemis ou plus avec la même brique en un lancer"),
        ("Pura Sorte", "Matar três ou mais inimigos com o mesmo tijolo em um arremesso"),
        ("Pura Suerte", "Mata a tres o más enemigos con el mismo ladrillo en un lanzamiento"),
        ("Чистая удача", "Убейте трёх или более врагов одним кирпичом за один бросок"),
        ("Glück pur", "Töte drei oder mehr Gegner mit demselben Ziegelstein bei einem Wurf"),
        ("Czysty fart", "Zabij trzech lub więcej wrogów tą samą cegłą jednym rzutem"),
        ("Pura Fortuna", "Uccidi tre o più nemici con lo stesso mattone in un lancio"),
        ("まぐれ当たり", "同じレンガを1回投げて敵を3体以上やっつける"),
    ),
    A(
        "ACH_PLAYING_POOL",
        False,
        None,
        0,
        "d6d67232862773af827274133b664e2c61579134.jpg",
        ("Playing Pool", "Kill an enemy with a brick bounced against a wall"),
        ("Billard", "Tuer un ennemi avec une brique après un rebond contre un mur"),
        ("Sinuca", "Matar um inimigo com um tijolo que ricocheteou na parede"),
        ("Billar", "Mata a un enemigo con un ladrillo que rebote en una pared"),
        ("Бильярд", "Убейте врага кирпичом, отскочившим от стены"),
        ("Billard", "Töte einen Gegner mit einem von der Wand abprallenden Ziegelstein"),
        ("Bilard", "Zabij wroga cegłą odbitą od ściany"),
        ("Biliardo", "Uccidi un nemico con un mattone rimbalzato su un muro"),
        ("ビリヤード", "かべでバウンドしたレンガで敵をやっつける"),
    ),
    A(
        "ACH_DOMINO_EFFECT",
        False,
        None,
        0,
        "4a0f5f95cd2dae28ac23755a15ae524281f50691.jpg",
        ("Domino Effect", "Throw a weapon at an enemy so that his weapon hits another"),
        ("Effet Domino", "Lancer une arme sur un ennemi pour que la sienne touche un autre"),
        ("Efeito Dominó", "Jogar uma arma em um inimigo para que a arma dele atinja outro"),
        ("Efecto Dominó", "Lanza un arma a un enemigo para que la suya golpee a otro"),
        ("Эффект домино", "Бросьте оружие во врага, чтобы его оружие попало в другого"),
        ("Dominoeffekt", "Wirf eine Waffe auf einen Gegner, sodass seine Waffe einen anderen trifft"),
        ("Efekt domina", "Rzuć bronią we wroga, aby jego broń trafiła innego"),
        ("Effetto Domino", "Lancia un'arma a un nemico in modo che la sua colpisca un altro"),
        ("ドミノ効果", "敵に武器を投げ、その武器を別の敵に当てる"),
    ),
    A(
        "ACH_ZOO_KEEPER",
        False,
        None,
        0,
        "ef719707a9fbbe7ea9d374473e0eec42e085433a.jpg",
        ("Zoo Keeper", "Collect all the masks"),
        ("Gardien du Zoo", "Obtenir tous les masques"),
        ("Zelador do Zoológico", "Colecionar todas as máscaras"),
        ("Cuidador del Zoo", "Consigue todas las máscaras"),
        ("Смотритель зоопарка", "Соберите все маски"),
        ("Zoowärter", "Sammle alle Masken"),
        ("Opiekun zoo", "Zbierz wszystkie maski"),
        ("Guardiano dello Zoo", "Colleziona tutte le maschere"),
        ("飼育係", "すべてのマスクを集める"),
    ),
    A(
        "ACH_SOUNDS_OF_ANIMALS_FIGHTING",
        False,
        None,
        0,
        "d50298b3693340097293853e50319886d3609457.jpg",
        ("Sounds of Animals Fighting", "Wear all masks at least once"),
        ("Cris d'Animaux", "Porter chaque masque au moins une fois"),
        ("Som de Bichos Brigando", "Usar todas as máscaras pelo menos uma vez"),
        ("Sonidos de Animales Peleando", "Lleva puestas todas las máscaras al menos una vez"),
        ("Звуки дерущихся зверей", "Наденьте все маски хотя бы по разу"),
        ("Tierkampfgeräusche", "Trage jede Maske mindestens einmal"),
        ("Odgłosy zwierząt", "Załóż każdą maskę co najmniej raz"),
        ("Versi di Animali che Litigano", "Indossa tutte le maschere almeno una volta"),
        ("動物のケンカ", "すべてのマスクを1回以上着ける"),
    ),
    A(
        "ACH_I_GOT_NEW_FRIENDS",
        False,
        None,
        0,
        "b142f6c5129d715b5f72ae8508877312ce122fc1.jpg",
        ("I Got New Friends", "Unlock all weapons"),
        ("Nouveaux Amis", "Débloquer toutes les armes"),
        ("Novos Amigos", "Desbloquear todas as armas"),
        ("Nuevos Amigos", "Desbloquea todas las armas"),
        ("Новые друзья", "Разблокируйте всё оружие"),
        ("Neue Freunde", "Schalte alle Waffen frei"),
        ("Nowi przyjaciele", "Odblokuj całą broń"),
        ("Nuovi Amici", "Sblocca tutte le armi"),
        ("新しい友達", "すべての武器を手に入れる"),
    ),
    A(
        "ACH_GUNS_FOR_SHOW",
        False,
        None,
        0,
        "b465c802810477b72c80f1db88da28f790ab12b9.jpg",
        ("Guns For Show", "use all guns at least once"),
        ("Armes d'Exposition", "Utiliser chaque arme à feu au moins une fois"),
        ("Armas de Vitrine", "Usar todas as armas de fogo pelo menos uma vez"),
        ("Armas de Exhibición", "Usa todas las armas de fuego al menos una vez"),
        ("Оружие для показухи", "Используйте всё огнестрельное оружие хотя бы по разу"),
        ("Waffen zum Angeben", "Benutze alle Schusswaffen mindestens einmal"),
        ("Broń na pokaz", "Użyj każdej broni palnej co najmniej raz"),
        ("Armi da Mostra", "Usa tutte le armi da fuoco almeno una volta"),
        ("見せびらかし", "すべての銃を1回以上使う"),
    ),
    A(
        "ACH_KNIFE_FOR_PROS",
        False,
        None,
        0,
        "8169bbcda355b222434113e918e3e407955cc178.jpg",
        ("Knife For Pros", "use all melee weapon at least once"),
        ("Couteau Expert", "Utiliser chaque arme de mêlée au moins une fois"),
        ("Faca para Profissionais", "Usar todas as armas corpo a corpo pelo menos uma vez"),
        ("Cuchillo para Expertos", "Usa todas las armas cuerpo a cuerpo al menos una vez"),
        ("Нож для профи", "Используйте всё холодное оружие хотя бы по разу"),
        ("Messer für Profis", "Benutze alle Nahkampfwaffen mindestens einmal"),
        ("Nóż dla profesjonalistów", "Użyj każdej broni białej co najmniej raz"),
        ("Coltello da Pro", "Usa tutte le armi corpo a corpo almeno una volta"),
        ("プロのナイフ", "すべての近接武器を1回以上使う"),
    ),
    A(
        "ACH_PITCHER",
        False,
        None,
        0,
        "9431c813a2bf925765943f42ec1b2119f1e4eb69.jpg",
        ("Pitcher", "use all throwing weapon at least once"),
        ("Lanceur", "Utiliser chaque arme de jet au moins une fois"),
        ("Arremessador", "Usar todas as armas de arremesso pelo menos uma vez"),
        ("Lanzador", "Usa todas las armas arrojadizas al menos una vez"),
        ("Метатель", "Используйте всё метательное оружие хотя бы по разу"),
        ("Werfer", "Benutze alle Wurfwaffen mindestens einmal"),
        ("Mistrz rzutu", "Użyj każdej broni do rzucania co najmniej raz"),
        ("Lanciatore", "Usa tutte le armi da lancio almeno una volta"),
        ("ピッチャー", "すべての投げ武器を1回以上使う"),
    ),
    A(
        "ACH_ALWAYS_ON_TOP",
        False,
        None,
        0,
        "1da218bd2ee270aa13a0278dcdade84c6d4ba75f.jpg",
        ("Always On Top", "Perform every ground kill in the game"),
        ("Toujours au Top", "Faire tous les coups au sol du jeu"),
        ("Sempre no Topo", "Fazer todas as finalizações do jogo"),
        ("Siempre Arriba", "Haz todas las ejecuciones del juego"),
        ("Всегда наверху", "Выполните все добивания в игре"),
        ("Immer obenauf", "Führe alle Boden-Kills im Spiel aus"),
        ("Zawsze na szczycie", "Wykonaj wszystkie dobicia w grze"),
        ("Sempre in Cima", "Esegui tutte le uccisioni a terra del gioco"),
        ("常にトップ", "すべてのとどめを決める"),
    ),
    A(
        "ACH_THESE_ARE_MY_GUNS",
        False,
        None,
        0,
        "95c5ab52f55595925344da95183c74f47d463d3a.jpg",
        ("These Are My Guns", "Complete chapter five barehanded"),
        ("Mes Armes à Moi", "Terminer le chapitre cinq à mains nues"),
        ("Estas São Minhas Armas", "Completar o capítulo cinco sem armas"),
        ("Estas Son Mis Armas", "Completa el capítulo cinco sin armas"),
        ("Это моё оружие", "Пройдите пятую главу без оружия"),
        ("Das sind meine Waffen", "Schließe Kapitel fünf waffenlos ab"),
        ("To moja broń", "Ukończ piąty rozdział gołymi rękami"),
        ("Queste Sono le Mie Armi", "Completa il capitolo cinque a mani nude"),
        ("俺の武器だ", "第5章を素手でクリアする"),
    ),
    A(
        "ACH_KARMA",
        False,
        "Deaths",
        1000,
        "b7704c6f5c1937af1ce22ec2a6b4c8de844ff848.jpg",
        ("Karma", "Die 1000 times"),
        ("Karma", "Mourir 1000 fois"),
        ("Karma", "Morrer 1000 vezes"),
        ("Karma", "Muere 1000 veces"),
        ("Карма", "Умрите 1000 раз"),
        ("Karma", "Stirb 1000-mal"),
        ("Karma", "Zgiń 1000 razy"),
        ("Karma", "Muori 1000 volte"),
        ("カルマ", "1000回死ぬ"),
    ),
    A(
        "ACH_ACHIEVEMENT_WHORE",
        False,
        None,
        0,
        "33b64f95ae89bfd7f305a1fd19ab119b8d691ac2.jpg",
        ("Achievement Whore", "Unlock all achievements"),
        ("Accro aux Succès", "Débloquer tous les succès"),
        ("Viciado em Conquistas", "Desbloquear todas as conquistas"),
        ("Adicto a los Logros", "Desbloquea todos los logros"),
        ("Коллекционер достижений", "Получите все остальные достижения"),
        ("Erfolgsjunkie", "Schalte alle Erfolge frei"),
        ("Łowca osiągnięć", "Odblokuj wszystkie osiągnięcia"),
        ("Dipendente dagli Obiettivi", "Sblocca tutti gli obiettivi"),
        ("コレクター", "アチーブメントをすべて集める"),
    ),
    A(
        "ACH_SMELL_SOMETHING_BURNING",
        True,
        None,
        0,
        "56380f0516cc9a41e959543d0d17f85601357064.jpg",
        ("Smell Something Burning", "Kill the crapping gangster with a fireaxe"),
        ("Ça Sent le Roussi", "Tuer le gangster au feu de camp avec une hache"),
        ("Cheiro de Queimado", "Matar o gângster cagão com um machado de incêndio"),
        ("Huele a Quemado", "Mata al gánster del retrete con una hacha de bomberos"),
        ("Пахнет жареным", "Убейте бандита в туалете пожарным топором"),
        ("Es riecht verbrannt", "Töte den kackenden Gangster mit einer Feueraxt"),
        ("Palonym czuć", "Zabij srającego gangstera strażacką siekierą"),
        ("Odore di Bruciato", "Uccidi il gangster che caga con un'accetta da pompieri"),
        ("焦げくさい", "うんこ中のギャングをオノでやっつける"),
    ),
    A(
        "ACH_BATMAN",
        True,
        None,
        0,
        "d3a7a6ed0616921210a60c4662def5a071039d1e.jpg",
        ("Batman", "Clear chapter 2 using Nigel the Bat"),
        ("Batman", "Terminer le chapitre 2 avec Nigel la Chauve-Souris"),
        ("Batman", "Terminar o capítulo 2 com Nigel, o Morcego"),
        ("Batman", "Completa el capítulo 2 con Nigel el Murciélago"),
        ("Бэтмен", "Пройдите вторую главу в маске Найджела-летучей мыши"),
        ("Batman", "Schließe Kapitel 2 mit Nigel, der Fledermaus, ab"),
        ("Batman", "Ukończ rozdział 2 jako Nigel Nietoperz"),
        ("Batman", "Completa il capitolo 2 con Nigel il Pipistrello"),
        ("バットマン", "コウモリのナイジェルで第2章をクリアする"),
    ),
    A(
        "ACH_SEWER_ALLIGATOR",
        True,
        None,
        0,
        "603c900019554f0a7681f4a168d326d4226f5e80.jpg",
        ("Sewer Alligator", "Find Jones The Crocodile"),
        ("Alligator des Égouts", "Trouver Jones le Crocodile"),
        ("Jacaré do Esgoto", "Encontrar Jones, o Crocodilo"),
        ("Cocodrilo de Alcantarilla", "Encuentra a Jones el Cocodrilo"),
        ("Аллигатор из канализации", "Найдите крокодила Джонса"),
        ("Kanalalligator", "Finde Jones, das Krokodil"),
        ("Aligator z kanałów", "Znajdź Jonesa Krokodyla"),
        ("Alligatore delle Fogne", "Trova Jones il Coccodrillo"),
        ("下水のワニ", "ワニのジョーンズを見つける"),
    ),
    A(
        "ACH_CAT_FIGHT",
        True,
        None,
        0,
        "c9a6cf97a1b8edd0160ed37ea946a17b2845d5bf.jpg",
        ("Cat Fight", "Kill the panthers using Brandon the Panther"),
        ("Combat de Félins", "Tuer les panthères avec Brandon la Panthère"),
        ("Briga de Gatas", "Matar as panteras com Brandon, a Pantera"),
        ("Pelea de Gatos", "Mata a las panteras con Brandon la Pantera"),
        ("Кошачья драка", "Убейте пантер с помощью Брэндона-пантеры"),
        ("Katzenkampf", "Töte die Panther mit Brandon, dem Panther"),
        ("Kocia walka", "Zabij pantery jako Brandon Pantera"),
        ("Rissa tra Gatti", "Uccidi le pantere con Brandon la Pantera"),
        ("ネコのケンカ", "パンサーのブランドンでパンサーをやっつける"),
    ),
    A(
        "ACH_60_TO_CAR",
        False,
        "Car",
        60,
        "eb7984e5ff13bb2dea79c4ac55f0aaa0d1c3fd0f.jpg",
        ("60 To Car", "Go to the car 60 times"),
        ("60 Fois", "Aller à la voiture 60 fois"),
        ("60 de Carro", "Ir até o carro 60 vezes"),
        ("60 al Coche", "Ve al coche 60 veces"),
        ("60 к машине", "Сходите к машине 60 раз"),
        ("60 zur Karre", "Geh 60-mal zum Auto"),
        ("60 po auto", "Idź do auta 60 razy"),
        ("60 All'Auto", "Vai all'auto 60 volte"),
        ("車で60回", "車に60回行く"),
    ),
    A(
        "ACH_EYE_FOR_DETAILS",
        True,
        None,
        0,
        "39099f09c7f01a551639b33361b3bc7d2f52594d.jpg",
        ("Eye For Details", "Collect all the puzzle pieces"),
        ("Œil de Lynx", "Rassembler toutes les pièces du puzzle"),
        ("Olho de Águia", "Coletar todas as peças do quebra-cabeça"),
        ("Vista de Lince", "Reúne todas las piezas del puzle"),
        ("Глаз-алмаз", "Соберите все кусочки головоломки"),
        ("Adlerauge", "Sammle alle Puzzleteile"),
        ("Sokole oko", "Zbierz wszystkie części układanki"),
        ("Occhio di Falco", "Raccogli tutti i pezzi del puzzle"),
        ("目の付け所", "パズルのピースをすべて集める"),
    ),
    A(
        "ACH_THE_BOSS",
        True,
        None,
        0,
        "29a8fd8019604edfbfcf7c093a1ca698486a2f6e.jpg",
        ("The Boss", "Solve the puzzle"),
        ("Le Boss", "Résoudre le puzzle"),
        ("O Chefão", "Resolver o quebra-cabeça"),
        ("El Jefe", "Resuelve el puzle"),
        ("Босс", "Решите головоломку"),
        ("Der Boss", "Löse das Puzzle"),
        ("Szef", "Rozwiąż układankę"),
        ("Il Boss", "Risolvi il puzzle"),
        ("ボス", "パズルを解く"),
    ),
]

BY_API = {a["api"]: a for a in ACHIEVEMENTS}
ICON_FONTS = len(ACHIEVEMENTS) + 1  # one unlocked icon per achievement, then the shared locked icon


def _steam_dirs():
    seen = set()
    here = os.environ.get("HOTLINE_WAD")
    if here:
        d = os.path.dirname(here) if os.path.isfile(here) else here
        for q in (d, os.path.dirname(d)):
            if q not in seen:
                seen.add(q)
                yield q
    home = os.path.expanduser("~")
    for base in (
        os.path.join(home, ".local", "share", "Steam"),
        os.path.join(home, ".steam", "steam"),
        os.path.join(home, "Library", "Application Support", "Steam"),
    ):
        if base not in seen and os.path.isdir(base):
            seen.add(base)
            yield base
    for base in ("/run/media", "/media", "/Volumes"):
        if os.path.isdir(base):
            try:
                libs = os.listdir(base)
            except OSError:
                continue
            for dev in libs:
                for sub in ("SteamLibrary", "steamapps"):
                    q = os.path.join(base, dev, sub)
                    if q not in seen and os.path.isdir(q):
                        seen.add(q)
                        yield q


def _find_cached(icon_hash):
    key = hashlib.sha1(icon_hash.encode()).hexdigest()
    for base in _steam_dirs():
        for p in (
            os.path.join(base, "appcache", "achievementscache", "219150", key),
            os.path.join(base, "steamapps", "workshop", "content", "219150", key),
            os.path.join(base, "appcache", "librarycache", "219150", key),
        ):
            if os.path.isfile(p):
                return p
    return None


def _quantize(im):
    im = im.convert("RGB")
    if im.size != (64, 64):
        im = im.resize((64, 64), Image.Resampling.LANCZOS)
    q = im.quantize(colors=64, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    return q.convert("RGBA")


def _load_one(icon_hash, name):
    os.makedirs(ICON_DIR, exist_ok=True)
    out = os.path.join(ICON_DIR, name + ".png")
    if os.path.isfile(out):
        try:
            return Image.open(out).convert("RGBA")
        except Exception:
            pass
    raw = None
    cached = _find_cached(icon_hash)
    if cached:
        try:
            raw = Image.open(cached)
        except Exception:
            raw = None
    if raw is None:
        try:
            with urllib.request.urlopen(CDN + icon_hash, timeout=20) as r:
                from io import BytesIO

                raw = Image.open(BytesIO(r.read()))
        except Exception:
            raw = None
    if raw is None:
        # a quiet placeholder: a dark hotline-style phone icon
        from PIL import ImageDraw

        raw = Image.new("RGB", (64, 64), (34, 10, 40))
        d = ImageDraw.Draw(raw)
        d.rectangle((8, 8, 55, 55), fill=(255, 60, 150), outline=(0, 220, 255))
        d.rectangle((17, 15, 46, 25), fill=(10, 6, 18))
        d.rectangle((17, 30, 28, 48), fill=(10, 6, 18))
        d.rectangle((34, 30, 46, 48), fill=(10, 6, 18))
    im = _quantize(raw)
    im.save(out)
    return im


def locked_icon():
    return _load_one(LOCKED_HASH, "locked")


def unlocked_icon(api):
    return _load_one(BY_API[api]["icon"], api)


def write_bin(path):
    """Write the text/definition file read by runtime/ach.cpp (all strings UTF-8)."""
    b = bytearray(b"HMACH1\0\0")
    b += struct.pack("<I", len(ACHIEVEMENTS))
    for a in ACHIEVEMENTS:
        api = a["api"].encode()
        b += struct.pack("<B", len(api)) + api
        b += struct.pack(
            "<BBii",
            1 if a["hidden"] else 0,
            1 if a["stat"] else 0,
            STATS.index(a["stat"]) if a["stat"] else -1,
            a["max"],
        )
        for code in LANGS:
            name, desc = a["text"][code]
            # display in capitals: the game's tiny bitmap fonts have shorter lowercase
            # glyphs, so mixed-case names looked like letters of different sizes
            nb, db = name.upper().encode("utf-8"), desc.upper().encode("utf-8")
            b += struct.pack("<HH", len(nb), len(db)) + nb + db
    open(path, "wb").write(b)


STATS = ["Windows", "Dogs", "Deaths", "Kills", "Car"]

if __name__ == "__main__":
    for a in ACHIEVEMENTS:
        unlocked_icon(a["api"])
    locked_icon()
    print("achievement icons in", ICON_DIR)
