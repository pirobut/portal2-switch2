#pragma once
// Texts of the pre-game menu (launcher.c), one block per menu language. The menu follows the
// "Language" option; game languages without a block here show the English menu.
// Option order: language, mod, resolution, subtitles, frame limit, portals, cores, FPS, boost, menu.
typedef struct {
    const char *language;   // Steam name of the game language this block serves
    const char *labels[10];
    const char *subtitles[3], *limit_auto, *limit_none, *shown[2], *boost[3], *cores[2], *depth[2], *no_mod;
    const char *body[10], *note[10];
    const char *voices_ok, *voices_missing, *mods_found, *mods_none;   // voices_missing: %s, mods_found: %d
    const char *play, *choose, *change, *quit;
} MenuText;

static const MenuText menu_texts[] = {
    {"english",
     {"Language", "Mod", "Resolution", "Subtitles", "Frame limit", "Portals in portals", "Processor cores",
      "FPS counter", "CPU boost", "Menu at startup"},
     {"Off", "Dialogue", "All"}, "Auto", "Unlimited", {"Hidden", "Shown"}, {"Off", "Loading screens", "Whole game"},
     {"1 (recommended)", "4 (experimental)"}, {"1 level (smooth)", "2 levels (PC)"}, "None (Portal 2)",
     {"Language of the menus, texts and subtitles. Voices follow if the language folder is installed in game/.",
      "Starts a mod placed in sdmc:/switch/portal2/mods/<name>/ with its gameinfo.txt. Only mods without their "
      "own code (maps, textures, scripts) work.",
      "Rendering resolution, scaled to the whole screen. 1920 × 1080 is the sharpest; lower ones slightly lighten "
      "the graphics work.",
      "Dialogue: what the characters say. All: speech and descriptions of sounds.",
      "Maximum number of frames per second. Auto lets the game decide; Unlimited gives as many frames as possible. "
      "A steady limit feels smoother than a varying speed.",
      "Each visible portal redraws the scene. At 1 level, a portal seen through another portal is not redrawn a "
      "second time: much less work when both portals face each other.",
      "1: recommended. 4: experimental, spreads the game over several cores; almost no FPS gain measured on "
      "Switch 2.",
      "Shows the frames per second in the top-left corner during play.",
      "The processor runs at its top speed (like official games on their loading screens). Loading screens: only "
      "while loading. Whole game: all the time.",
      "Hidden: the game starts straight away with these settings."},
     {"", "", "", "",
      "Limits that divide the screen's refresh rate are synchronised without tearing; the others may show a tear "
      "line.",
      "2 levels = like on PC, but the frame rate drops sharply when looking into a portal.",
      "4 is experimental: if the game crashes or shows glitches, go back to 1.", "",
      "Whole game: during play only the processor keeps this speed (the graphics chip keeps its own). Uses more "
      "battery.",
      "Hold − at launch to see this menu again."},
     "Voices in this language are installed.", "English voices: copy game/portal2_%s for translated voices.",
     "Mods found: %d.", "No mod found yet.", "PLAY", "Select", "Change", "Quit"},

    {"french",
     {"Langue", "Mod", "Résolution", "Sous-titres", "Limite d'images", "Portails dans portails", "Cœurs du processeur",
      "Compteur FPS", "Boost processeur", "Menu au démarrage"},
     {"Désactivés", "Dialogues", "Tout"}, "Auto", "Illimitée", {"Masqué", "Affiché"},
     {"Désactivé", "Chargements", "Tout le jeu"}, {"1 (conseillé)", "4 (expérimental)"},
     {"1 niveau (fluide)", "2 niveaux (PC)"}, "Aucun (Portal 2)",
     {"Langue des menus, des textes et des sous-titres. Les voix suivent si le dossier de la langue est installé "
      "dans game/.",
      "Lance un mod placé dans sdmc:/switch/portal2/mods/<nom>/ avec son gameinfo.txt. Seuls les mods sans code "
      "propre (cartes, textures, scripts) fonctionnent.",
      "Résolution du rendu, agrandie à tout l'écran. 1920 × 1080 est la plus nette ; les plus basses allègent un "
      "peu le travail graphique.",
      "Dialogues : les paroles des personnages. Tout : les paroles et la description des sons.",
      "Nombre maximum d'images par seconde. Auto laisse le jeu décider ; Illimitée donne le plus d'images "
      "possible. Une limite stable est plus fluide qu'une vitesse qui varie.",
      "Chaque portail visible redessine la scène. À 1 niveau, un portail vu à travers un autre portail n'est pas "
      "redessiné une deuxième fois : beaucoup moins de travail quand les deux portails sont face à face.",
      "1 : conseillé. 4 : expérimental, répartit le jeu sur plusieurs cœurs ; gain d'images par seconde "
      "quasi nul mesuré sur Switch 2.",
      "Affiche le nombre d'images par seconde en haut à gauche pendant la partie.",
      "Le processeur passe à sa vitesse maximale (comme les jeux officiels pendant leurs chargements). "
      "Chargements : seulement sur les écrans de chargement. Tout le jeu : en permanence.",
      "Masqué : le jeu démarre directement avec ces réglages."},
     {"", "", "", "",
      "Les limites qui divisent la fréquence de l'écran sont synchronisées sans déchirure ; les autres peuvent "
      "montrer une ligne de déchirure.",
      "2 niveaux = comme sur PC, mais les FPS chutent fortement en regardant dans un portail.",
      "4 est expérimental : en cas de plantage ou de bug d'affichage, reviens à 1.", "",
      "Tout le jeu : en partie, seul le processeur reste à cette vitesse (la puce graphique garde la sienne). "
      "Batterie plus sollicitée.",
      "Maintiens − au lancement pour revoir ce menu."},
     "Voix dans cette langue installées.", "Voix en anglais : copie game/portal2_%s pour les voix traduites.",
     "Mods trouvés : %d.", "Aucun mod trouvé pour l'instant.", "JOUER", "Choisir", "Modifier", "Quitter"},

    {"spanish",
     {"Idioma", "Mod", "Resolución", "Subtítulos", "Límite de imágenes", "Portales en portales",
      "Núcleos del procesador", "Contador FPS", "Impulso del procesador", "Menú al iniciar"},
     {"Desactivados", "Diálogos", "Todo"}, "Auto", "Ilimitado", {"Oculto", "Visible"},
     {"Desactivado", "Cargas", "Todo el juego"}, {"1 (recomendado)", "4 (experimental)"},
     {"1 nivel (fluido)", "2 niveles (PC)"}, "Ninguno (Portal 2)",
     {"Idioma de los menús, los textos y los subtítulos. Las voces también cambian si la carpeta del idioma está "
      "instalada en game/.",
      "Inicia un mod colocado en sdmc:/switch/portal2/mods/<nombre>/ con su gameinfo.txt. Solo funcionan los mods "
      "sin código propio (mapas, texturas, scripts).",
      "Resolución del renderizado, ampliada a toda la pantalla. 1920 × 1080 es la más nítida; las más bajas "
      "aligeran un poco el trabajo gráfico.",
      "Diálogos: lo que dicen los personajes. Todo: los diálogos y la descripción de los sonidos.",
      "Número máximo de imágenes por segundo. Auto deja decidir al juego; Ilimitado da todas las posibles. Un "
      "límite estable se siente más fluido que una velocidad que varía.",
      "Cada portal visible vuelve a dibujar la escena. Con 1 nivel, un portal visto a través de otro portal no se "
      "dibuja una segunda vez: mucho menos trabajo cuando los dos portales están frente a frente.",
      "1: recomendado. 4: experimental, reparte el juego entre varios núcleos; casi ninguna ganancia de FPS "
      "medida en Switch 2.",
      "Muestra las imágenes por segundo arriba a la izquierda durante la partida.",
      "El procesador funciona a su velocidad máxima (como los juegos oficiales en sus pantallas de carga). "
      "Cargas: solo durante las cargas. Todo el juego: siempre.",
      "Oculto: el juego arranca directamente con estos ajustes."},
     {"", "", "", "",
      "Los límites que dividen la frecuencia de la pantalla se sincronizan sin cortes; los demás pueden mostrar "
      "una línea de corte.",
      "2 niveles = como en PC, pero los FPS caen mucho al mirar dentro de un portal.",
      "4 es experimental: si el juego se cierra o muestra fallos, vuelve a 1.", "",
      "Todo el juego: durante la partida solo el procesador mantiene esa velocidad (el chip gráfico conserva la "
      "suya). Gasta más batería.",
      "Mantén − al iniciar para volver a ver este menú."},
     "Voces en este idioma instaladas.", "Voces en inglés: copia game/portal2_%s para tener las voces traducidas.",
     "Mods encontrados: %d.", "Todavía no se ha encontrado ningún mod.", "JUGAR", "Elegir", "Cambiar", "Salir"},

    {"german",
     {"Sprache", "Mod", "Auflösung", "Untertitel", "Bildratenlimit", "Portale in Portalen",
      "Prozessorkerne", "FPS-Anzeige", "Prozessor-Boost", "Menü beim Start"},
     {"Aus", "Dialoge", "Alles"}, "Auto", "Unbegrenzt", {"Ausgeblendet", "Angezeigt"},
     {"Aus", "Ladebildschirme", "Ganzes Spiel"}, {"1 (empfohlen)", "4 (experimentell)"}, {"1 Ebene (flüssig)", "2 Ebenen (PC)"},
     "Keiner (Portal 2)",
     {"Sprache der Menüs, Texte und Untertitel. Die Stimmen folgen, wenn der Sprachordner in game/ installiert ist.",
      "Startet einen Mod aus sdmc:/switch/portal2/mods/<Name>/ mit seiner gameinfo.txt. Nur Mods ohne eigenen "
      "Code (Karten, Texturen, Skripte) funktionieren.",
      "Renderauflösung, auf den ganzen Bildschirm skaliert. 1920 × 1080 ist am schärfsten; niedrigere entlasten "
      "die Grafik etwas.",
      "Dialoge: was die Figuren sagen. Alles: Dialoge und Beschreibungen der Geräusche.",
      "Höchstzahl an Bildern pro Sekunde. Auto lässt das Spiel entscheiden; Unbegrenzt liefert so viele Bilder wie "
      "möglich. Ein stabiles Limit wirkt flüssiger als eine schwankende Bildrate.",
      "Jedes sichtbare Portal zeichnet die Szene neu. Bei 1 Ebene wird ein Portal, das durch ein anderes Portal zu "
      "sehen ist, nicht ein zweites Mal gezeichnet: viel weniger Arbeit, wenn sich beide Portale gegenüberstehen.",
      "1: empfohlen. 4: experimentell, verteilt das Spiel auf mehrere Kerne; auf der Switch 2 kaum "
      "FPS-Gewinn gemessen.",
      "Zeigt die Bilder pro Sekunde oben links während des Spiels an.",
      "Der Prozessor läuft mit Höchsttakt (wie offizielle Spiele auf ihren Ladebildschirmen). Ladebildschirme: "
      "nur beim Laden. Ganzes Spiel: immer.",
      "Ausgeblendet: Das Spiel startet direkt mit diesen Einstellungen."},
     {"", "", "", "",
      "Limits, die die Bildwiederholrate des Bildschirms teilen, laufen ohne Tearing; die anderen können eine "
      "Rissline zeigen.",
      "2 Ebenen = wie am PC, aber die Bildrate bricht beim Blick in ein Portal stark ein.",
      "4 ist experimentell: Bei Abstürzen oder Grafikfehlern zurück auf 1.", "",
      "Ganzes Spiel: Im Spiel bleibt nur der Prozessor auf diesem Takt (der Grafikchip behält seinen). "
      "Verbraucht mehr Akku.",
      "Halte − beim Start gedrückt, um dieses Menü wieder zu sehen."},
     "Stimmen in dieser Sprache installiert.", "Englische Stimmen: kopiere game/portal2_%s für übersetzte Stimmen.",
     "Gefundene Mods: %d.", "Noch kein Mod gefunden.", "SPIELEN", "Auswählen", "Ändern", "Beenden"},

    {"italian",
     {"Lingua", "Mod", "Risoluzione", "Sottotitoli", "Limite fotogrammi", "Portali nei portali", "Core del processore",
      "Contatore FPS", "Boost processore", "Menu all'avvio"},
     {"Disattivati", "Dialoghi", "Tutto"}, "Auto", "Illimitato", {"Nascosto", "Visibile"},
     {"Disattivato", "Caricamenti", "Tutto il gioco"}, {"1 (consigliato)", "4 (sperimentale)"},
     {"1 livello (fluido)", "2 livelli (PC)"}, "Nessuna (Portal 2)",
     {"Lingua dei menu, dei testi e dei sottotitoli. Le voci seguono se la cartella della lingua è installata in "
      "game/.",
      "Avvia una mod posta in sdmc:/switch/portal2/mods/<nome>/ con il suo gameinfo.txt. Funzionano solo le mod "
      "senza codice proprio (mappe, texture, script).",
      "Risoluzione di rendering, ingrandita a tutto lo schermo. 1920 × 1080 è la più nitida; le più basse "
      "alleggeriscono un po' il lavoro grafico.",
      "Dialoghi: le battute dei personaggi. Tutto: le battute e la descrizione dei suoni.",
      "Numero massimo di fotogrammi al secondo. Auto lascia decidere al gioco; Illimitato ne dà il più possibile. "
      "Un limite stabile è più fluido di una velocità che varia.",
      "Ogni portale visibile ridisegna la scena. Con 1 livello, un portale visto attraverso un altro portale non "
      "viene ridisegnato una seconda volta: molto meno lavoro quando i due portali sono uno di fronte all'altro.",
      "1: consigliato. 4: sperimentale, distribuisce il gioco su più core; guadagno di FPS quasi nullo "
      "misurato su Switch 2.",
      "Mostra i fotogrammi al secondo in alto a sinistra durante la partita.",
      "Il processore va alla massima velocità (come i giochi ufficiali nelle schermate di caricamento). "
      "Caricamenti: solo durante i caricamenti. Tutto il gioco: sempre.",
      "Nascosto: il gioco parte subito con queste impostazioni."},
     {"", "", "", "",
      "I limiti che dividono la frequenza dello schermo sono sincronizzati senza tearing; gli altri possono "
      "mostrare una linea di strappo.",
      "2 livelli = come su PC, ma gli FPS calano molto guardando dentro un portale.",
      "4 è sperimentale: se il gioco si chiude o mostra difetti, torna a 1.", "",
      "Tutto il gioco: in partita solo il processore resta a questa velocità (il chip grafico mantiene la sua). "
      "Consuma più batteria.",
      "Tieni premuto − all'avvio per rivedere questo menu."},
     "Voci in questa lingua installate.", "Voci in inglese: copia game/portal2_%s per le voci tradotte.",
     "Mod trovate: %d.", "Nessuna mod trovata per ora.", "GIOCA", "Scegli", "Modifica", "Esci"},

    {"portuguese",
     {"Idioma", "Mod", "Resolução", "Legendas", "Limite de quadros", "Portais em portais", "Núcleos do processador",
      "Contador de FPS", "Turbo do processador", "Menu ao iniciar"},
     {"Desativadas", "Diálogos", "Tudo"}, "Auto", "Ilimitado", {"Oculto", "Visível"},
     {"Desativado", "Carregamentos", "Jogo inteiro"}, {"1 (recomendado)", "4 (experimental)"},
     {"1 nível (fluido)", "2 níveis (PC)"}, "Nenhum (Portal 2)",
     {"Idioma dos menus, textos e legendas. As vozes acompanham se a pasta do idioma estiver instalada em game/.",
      "Inicia um mod colocado em sdmc:/switch/portal2/mods/<nome>/ com o seu gameinfo.txt. Só funcionam mods sem "
      "código próprio (mapas, texturas, scripts).",
      "Resolução de renderização, ampliada para a tela inteira. 1920 × 1080 é a mais nítida; as mais baixas "
      "aliviam um pouco o trabalho gráfico.",
      "Diálogos: as falas dos personagens. Tudo: as falas e a descrição dos sons.",
      "Número máximo de quadros por segundo. Auto deixa o jogo decidir; Ilimitado dá o máximo possível. Um limite "
      "estável é mais fluido do que uma velocidade que varia.",
      "Cada portal visível redesenha a cena. Com 1 nível, um portal visto através de outro portal não é "
      "redesenhado uma segunda vez: muito menos trabalho quando os dois portais estão frente a frente.",
      "1: recomendado. 4: experimental, distribui o jogo por vários núcleos; quase nenhum ganho de FPS "
      "medido no Switch 2.",
      "Mostra os quadros por segundo no canto superior esquerdo durante o jogo.",
      "O processador funciona na velocidade máxima (como os jogos oficiais nas telas de carregamento). "
      "Carregamentos: só durante os carregamentos. Jogo inteiro: sempre.",
      "Oculto: o jogo começa direto com estas configurações."},
     {"", "", "", "",
      "Os limites que dividem a frequência da tela são sincronizados sem cortes; os outros podem mostrar uma linha "
      "de corte.",
      "2 níveis = como no PC, mas os FPS caem muito ao olhar para dentro de um portal.",
      "4 é experimental: se o jogo fechar ou mostrar falhas, volte para 1.", "",
      "Jogo inteiro: durante o jogo só o processador fica nessa velocidade (o chip gráfico mantém a sua). Gasta "
      "mais bateria.",
      "Segure − ao iniciar para ver este menu de novo."},
     "Vozes neste idioma instaladas.", "Vozes em inglês: copie game/portal2_%s para ter as vozes traduzidas.",
     "Mods encontrados: %d.", "Nenhum mod encontrado por enquanto.", "JOGAR", "Escolher", "Alterar", "Sair"},
};
