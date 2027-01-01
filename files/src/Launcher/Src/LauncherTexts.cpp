#include "LauncherTexts.h"
#include <SDL3/SDL.h>

const std::vector<FLauncherLanguage>& GetLauncherLanguages()
{
	static const std::vector<FLauncherLanguage> Languages =
	{
		{ "int", "ENGLISH" }, { "deu", "DEUTSCH" }, { "fra", "FRANÇAIS" }, { "ita", "ITALIANO" }, { "spa", "ESPAÑOL" }, { "rus", "Русский" }
	};
	return Languages;
}

// English, then the others in the order from above.
static const char* const Texts[][6] =
{
	{ "CHOOSE FILE", "DATEI WÄHLEN", "CHOISIR UN FICHIER", "SCEGLI UN FILE", "ELEGIR ARCHIVO", "Выбрать файл" },
	{ "AN IMAGE OF THE XBOX DISC (.XISO, .ISO) OR A .ZIP WITH THE FILES OF THE GAME",
		"EIN ABBILD DER XBOX-DISC (.XISO, .ISO) ODER EINE .ZIP-DATEI MIT DEM SPIEL",
		"UNE IMAGE DU DISQUE XBOX (.XISO, .ISO) OU UN .ZIP AVEC LES FICHIERS DU JEU",
		"UN'IMMAGINE DEL DISCO XBOX (.XISO, .ISO) O UNO .ZIP CON I FILE DEL GIOCO",
		"UNA IMAGEN DEL DISCO DE XBOX (.XISO, .ISO) O UN .ZIP CON LOS ARCHIVOS DEL JUEGO",
		"Образ диска Xbox (.xiso, .iso) или архив .zip с файлами игры" },
	{ "CHOOSE FOLDER", "ORDNER WÄHLEN", "CHOISIR UN DOSSIER", "SCEGLI UNA CARTELLA", "ELEGIR CARPETA", "Выбрать папку" },
	{ "A FOLDER WITH SYSTEM AND THE REST OF THE GAME", "EIN ORDNER MIT SYSTEM UND DEM REST DES SPIELS", "UN DOSSIER AVEC SYSTEM ET LE RESTE DU JEU",
		"UNA CARTELLA CON SYSTEM E IL RESTO DEL GIOCO", "UNA CARPETA CON SYSTEM Y EL RESTO DEL JUEGO", "Папка, в которой лежит System и остальное содержимое игры" },
	{ "LANGUAGE", "SPRACHE", "LANGUE", "LINGUA", "IDIOMA", "Язык" },
	{ "OF THIS WINDOW AND THE GAME", "DIESES FENSTERS UND DES SPIELS", "DE CETTE FENÊTRE ET DU JEU", "DI QUESTA FINESTRA E DEL GIOCO", "DE ESTA VENTANA Y DEL JUEGO", "Этого окна и игры" },
	{ "EDITOR", "EDITOR", "ÉDITEUR", "EDITOR", "EDITOR", "Редактор" },
	{ "NEEDS THE CONTENT OF THE GAME", "BENÖTIGT DIE INHALTE DES SPIELS", "NÉCESSITE LE CONTENU DU JEU", "RICHIEDE I CONTENUTI DEL GIOCO", "NECESITA EL CONTENIDO DEL JUEGO", "Нужны файлы игры" },
	{ "QUIT", "BEENDEN", "QUITTER", "ESCI", "SALIR", "Выход" },
	{ "THE GAME ASKS AGAIN AT THE NEXT START", "DAS SPIEL FRAGT BEIM NÄCHSTEN START WIEDER", "LE JEU REDEMANDERA AU PROCHAIN DÉMARRAGE",
		"IL GIOCO LO CHIEDERÀ DI NUOVO AL PROSSIMO AVVIO", "EL JUEGO VOLVERÁ A PREGUNTAR LA PRÓXIMA VEZ", "Игра спросит снова при следующем запуске" },
	{ "Cannot open the system's file dialog (%s). Drop the file or the folder here instead.",
		"Der Dateidialog des Systems lässt sich nicht öffnen (%s). Ziehen Sie die Datei oder den Ordner hierher.",
		"Impossible d'ouvrir la fenêtre de fichiers du système (%s). Déposez le fichier ou le dossier ici.",
		"Impossibile aprire la finestra dei file del sistema (%s). Trascina qui il file o la cartella.",
		"No se puede abrir el diálogo de archivos del sistema (%s). Arrastra aquí el archivo o la carpeta.",
		"Не удаётся открыть системное окно выбора файла (%s). Перетащите файл или папку сюда." },
	{ "The installation of the game content was not finished. Choose the same place to go on.",
		"Die Installation der Spielinhalte wurde nicht beendet. Wählen Sie dieselbe Quelle, um fortzufahren.",
		"L'installation du contenu du jeu n'est pas terminée. Choisissez la même source pour continuer.",
		"L'installazione dei contenuti del gioco non è terminata. Scegli la stessa origine per continuare.",
		"La instalación del contenido del juego no terminó. Elige el mismo lugar para continuar.",
		"Установка файлов игры не была закончена. Выберите тот же источник, чтобы продолжить." },
	{ "The content of the original game is not installed yet: maps, textures, sounds, movies.",
		"Die Inhalte des Originalspiels sind noch nicht installiert: Karten, Texturen, Sounds, Filme.",
		"Le contenu du jeu d'origine n'est pas encore installé : cartes, textures, sons, films.",
		"I contenuti del gioco originale non sono ancora installati: mappe, texture, suoni, filmati.",
		"El contenido del juego original aún no está instalado: mapas, texturas, sonidos, películas.",
		"Файлы оригинальной игры ещё не установлены: карты, текстуры, звуки, ролики." },
	{ "Choose where it is, or drop it on this window. It will be copied into the folder of the game.",
		"Wählen Sie die Quelle oder ziehen Sie sie auf dieses Fenster. Alles wird in den Ordner des Spiels kopiert.",
		"Choisissez où il se trouve, ou déposez-le sur cette fenêtre. Il sera copié dans le dossier du jeu.",
		"Scegli dove si trovano o trascinali su questa finestra. Saranno copiati nella cartella del gioco.",
		"Elige dónde está o arrástralo a esta ventana. Se copiará en la carpeta del juego.",
		"Выберите, где они лежат, или перетащите их на это окно. Они будут скопированы в папку игры." },
	{ "GAME CONTENT", "SPIELINHALTE", "CONTENU DU JEU", "CONTENUTI DEL GIOCO", "CONTENIDO DEL JUEGO", "ФАЙЛЫ ИГРЫ" },
	{ "THIS DID NOT WORK", "DAS HAT NICHT FUNKTIONIERT", "CELA N'A PAS FONCTIONNÉ", "NON HA FUNZIONATO", "NO HA FUNCIONADO", "НЕ ПОЛУЧИЛОСЬ" },
	{ "CANCEL", "ABBRECHEN", "ANNULER", "ANNULLA", "CANCELAR", "Отмена" },
	{ "WHAT IS COPIED SO FAR STAYS FOR THE NEXT TIME", "WAS SCHON KOPIERT IST, BLEIBT FÜR DAS NÄCHSTE MAL", "CE QUI EST DÉJÀ COPIÉ RESTE POUR LA PROCHAINE FOIS",
		"CIÒ CHE È GIÀ COPIATO RESTA PER LA PROSSIMA VOLTA", "LO YA COPIADO SE CONSERVA PARA LA PRÓXIMA VEZ", "Уже скопированное останется до следующего раза" },
	{ "INSTALLING", "INSTALLATION", "INSTALLATION", "INSTALLAZIONE", "INSTALANDO", "УСТАНОВКА" },
	{ "From %s", "Von %s", "Depuis %s", "Da %s", "Desde %s", "Откуда: %s" },
	{ "Looking for the files", "Suche nach den Dateien", "Recherche des fichiers", "Ricerca dei file", "Buscando los archivos", "Поиск файлов" },
	{ "%s of %s MB   %s", "%s von %s MB   %s", "%s sur %s Mo   %s", "%s di %s MB   %s", "%s de %s MB   %s", "%s из %s МБ   %s" },
	{ "CONTINUE", "WEITER", "CONTINUER", "CONTINUA", "CONTINUAR", "Продолжить" },
	{ "THE GAME WORKS WITHOUT THESE FILES, ONLY WHAT THEY ARE FOR IS MISSING", "DAS SPIEL LÄUFT AUCH OHNE DIESE DATEIEN, NUR WOFÜR SIE DA SIND, FEHLT",
		"LE JEU FONCTIONNE SANS CES FICHIERS, SEUL CE QU'ILS APPORTENT MANQUE", "IL GIOCO FUNZIONA ANCHE SENZA QUESTI FILE, MANCA SOLO CIÒ A CUI SERVONO",
		"EL JUEGO FUNCIONA SIN ESTOS ARCHIVOS, SOLO FALTA LO QUE APORTAN", "Игра работает и без этих файлов, не будет только того, для чего они нужны" },
	{ "THE GAME IS INSTALLED, IT STARTS THE NEXT TIME", "DAS SPIEL IST INSTALLIERT UND STARTET BEIM NÄCHSTEN MAL", "LE JEU EST INSTALLÉ, IL DÉMARRERA LA PROCHAINE FOIS",
		"IL GIOCO È INSTALLATO, SI AVVIERÀ LA PROSSIMA VOLTA", "EL JUEGO ESTÁ INSTALADO, SE INICIARÁ LA PRÓXIMA VEZ", "Игра установлена и запустится в следующий раз" },
	{ "INSTALLED, BUT NOT COMPLETE", "INSTALLIERT, ABER UNVOLLSTÄNDIG", "INSTALLÉ, MAIS INCOMPLET", "INSTALLATO, MA INCOMPLETO", "INSTALADO, PERO INCOMPLETO", "УСТАНОВЛЕНО НЕ ПОЛНОСТЬЮ" },
	{ "This source has not all of the game, or has another edition of it.", "Diese Quelle enthält nicht das ganze Spiel oder eine andere Ausgabe davon.",
		"Cette source n'a pas tout le jeu, ou en a une autre édition.", "Questa origine non contiene tutto il gioco, o ne contiene un'altra edizione.",
		"Este origen no tiene todo el juego, o tiene otra edición.", "В этом источнике не вся игра или другое её издание." },
	{ "PLAY", "SPIELEN", "JOUER", "GIOCA", "JUGAR", "Играть" },
	{ "START THE GAME", "DAS SPIEL STARTEN", "LANCER LE JEU", "AVVIA IL GIOCO", "INICIAR EL JUEGO", "Запустить игру" },
	{ "RENDERER", "RENDERER", "MOTEUR DE RENDU", "RENDERER", "MOTOR GRÁFICO", "Рендерер" },
	{ "ANOTHER ONE MAY WORK BETTER ON THIS SYSTEM", "EIN ANDERER LÄUFT AUF DIESEM SYSTEM VIELLEICHT BESSER", "UN AUTRE PEUT MIEUX FONCTIONNER SUR CE SYSTÈME",
		"UN ALTRO PUÒ FUNZIONARE MEGLIO SU QUESTO SISTEMA", "OTRO PUEDE FUNCIONAR MEJOR EN ESTE SISTEMA", "Другой может работать лучше на этой системе" },
	{ "MAKE MAPS AND MODS", "KARTEN UND MODS ERSTELLEN", "CRÉER DES CARTES ET DES MODS", "CREA MAPPE E MOD", "CREAR MAPAS Y MODS", "Создавать карты и моды" },
	{ "THIS VERSION OF THE GAME COMES WITHOUT THE EDITOR", "DIESE VERSION DES SPIELS KOMMT OHNE DEN EDITOR", "CETTE VERSION DU JEU EST SANS ÉDITEUR",
		"QUESTA VERSIONE DEL GIOCO È SENZA EDITOR", "ESTA VERSIÓN DEL JUEGO VIENE SIN EDITOR", "В этой версии игры нет редактора" },
	{ "THE GAME DID NOT CLOSE PROPERLY", "DAS SPIEL WURDE NICHT RICHTIG BEENDET", "LE JEU NE S'EST PAS FERMÉ CORRECTEMENT", "IL GIOCO NON SI È CHIUSO CORRETTAMENTE",
		"EL JUEGO NO SE CERRÓ BIEN", "Игра завершилась неправильно" },
	{ "This happened more than once in a row. If it crashes at the start, try another renderer.",
		"Das ist mehrmals hintereinander passiert. Wenn es beim Start abstürzt, versuchen Sie einen anderen Renderer.",
		"C'est arrivé plusieurs fois de suite. S'il plante au démarrage, essayez un autre moteur de rendu.",
		"È successo più volte di seguito. Se si blocca all'avvio, prova un altro renderer.",
		"Ha ocurrido varias veces seguidas. Si falla al iniciar, prueba otro motor gráfico.",
		"Так было несколько раз подряд. Если игра падает при запуске, попробуйте другой рендерер." },
	{ "Cannot start the editor. %s", "Der Editor lässt sich nicht starten. %s", "Impossible de lancer l'éditeur. %s", "Impossibile avviare l'editor. %s", "No se puede iniciar el editor. %s", "Не удаётся запустить редактор. %s" },
	{ "Disc images and zip archives", "Disc-Abbilder und Zip-Archive", "Images de disque et archives zip", "Immagini disco e archivi zip", "Imágenes de disco y archivos zip", "Образы дисков и архивы zip" },
	{ "All files", "Alle Dateien", "Tous les fichiers", "Tutti i file", "Todos los archivos", "Все файлы" },

	// What can go wrong.
	{ "Cannot read %s", "%s lässt sich nicht lesen", "Impossible de lire %s", "Impossibile leggere %s", "No se puede leer %s", "Не удаётся прочитать %s" },
	{ "Cannot open %s", "%s lässt sich nicht öffnen", "Impossible d'ouvrir %s", "Impossibile aprire %s", "No se puede abrir %s", "Не удаётся открыть %s" },
	{ "Cannot write %s", "%s lässt sich nicht schreiben", "Impossible d'écrire %s", "Impossibile scrivere %s", "No se puede escribir %s", "Не удаётся записать %s" },
	{ "Cannot write to %s", "In %s lässt sich nicht schreiben", "Impossible d'écrire dans %s", "Impossibile scrivere in %s", "No se puede escribir en %s", "Не удаётся записать в %s" },
	{ "This is not a zip archive or an image of the Xbox disc, or it is damaged", "Das ist weder ein Zip-Archiv noch ein Abbild der Xbox-Disc, oder es ist beschädigt",
		"Ce n'est ni une archive zip ni une image du disque Xbox, ou elle est endommagée", "Non è un archivio zip né un'immagine del disco Xbox, oppure è danneggiato",
		"No es un archivo zip ni una imagen del disco de Xbox, o está dañado", "Это не архив zip и не образ диска Xbox, либо файл повреждён" },
	{ "There is no System/Engine.u in this archive", "In diesem Archiv gibt es kein System/Engine.u", "Il n'y a pas de System/Engine.u dans cette archive",
		"In questo archivio non c'è System/Engine.u", "No hay System/Engine.u en este archivo", "В этом архиве нет System/Engine.u" },
	{ "There is no System/Engine.u in this folder", "In diesem Ordner gibt es kein System/Engine.u", "Il n'y a pas de System/Engine.u dans ce dossier",
		"In questa cartella non c'è System/Engine.u", "No hay System/Engine.u en esta carpeta", "В этой папке нет System/Engine.u" },
	{ "There is no System/Engine.u on this disc", "Auf dieser Disc gibt es kein System/Engine.u", "Il n'y a pas de System/Engine.u sur ce disque",
		"Su questo disco non c'è System/Engine.u", "No hay System/Engine.u en este disco", "На этом диске нет System/Engine.u" },
	{ "The archive is damaged at %s", "Das Archiv ist bei %s beschädigt", "L'archive est endommagée à %s", "L'archivio è danneggiato in %s", "El archivo está dañado en %s", "Архив повреждён, файл %s" },
	{ "The disc image is damaged", "Das Disc-Abbild ist beschädigt", "L'image du disque est endommagée", "L'immagine del disco è danneggiata", "La imagen del disco está dañada", "Образ диска повреждён" },
	{ "Cannot read %s from the disc image", "%s lässt sich nicht aus dem Disc-Abbild lesen", "Impossible de lire %s dans l'image du disque",
		"Impossibile leggere %s dall'immagine del disco", "No se puede leer %s de la imagen del disco", "Не удаётся прочитать %s из образа диска" },
	{ "This is another edition of the disc, or it is damaged at %s", "Das ist eine andere Ausgabe der Disc, oder sie ist bei %s beschädigt",
		"C'est une autre édition du disque, ou il est endommagé à %s", "È un'altra edizione del disco, oppure è danneggiato in %s",
		"Es otra edición del disco, o está dañado en %s", "Это другое издание диска, либо он повреждён, файл %s" },
	{ "Out of memory", "Nicht genug Speicher", "Mémoire insuffisante", "Memoria esaurita", "No hay memoria suficiente", "Не хватает памяти" },
	{ "The archive has a password", "Das Archiv hat ein Passwort", "L'archive a un mot de passe", "L'archivio ha una password", "El archivo tiene contraseña", "Архив защищён паролем" },
	{ "The archive uses a compression other than Deflate", "Das Archiv ist nicht mit Deflate gepackt", "L'archive utilise une autre compression que Deflate",
		"L'archivio usa una compressione diversa da Deflate", "El archivo usa una compresión distinta de Deflate", "Архив сжат не методом Deflate" },
	{ "Not enough space: %s MB are needed, %s MB are free", "Nicht genug Platz: %s MB werden gebraucht, %s MB sind frei", "Espace insuffisant : il faut %s Mo, %s Mo sont libres",
		"Spazio insufficiente: servono %s MB, ne sono liberi %s", "No hay espacio suficiente: hacen falta %s MB y hay %s MB libres", "Не хватает места: нужно %s МБ, свободно %s МБ" },
	{ "%s file is missing: %s", "%s Datei fehlt: %s", "%s fichier manque : %s", "Manca %s file: %s", "Falta %s archivo: %s", "Не хватает файлов (%s): %s" },
	{ "%s files are missing: %s", "%s Dateien fehlen: %s", "%s fichiers manquent : %s", "Mancano %s file: %s", "Faltan %s archivos: %s", "Не хватает файлов (%s): %s" },
};

static size_t Current = 0;

const char* GetLauncherLanguage()
{
	return GetLauncherLanguages()[Current].Code;
}

void SetLauncherLanguage( const char* Code )
{
	Current = 0;
	for( size_t Index = 0; Index < GetLauncherLanguages().size(); Index++ )
		if( !SDL_strcasecmp( GetLauncherLanguages()[Index].Code, Code ) )
			Current = Index;
}

const char* FindSystemLanguage()
{
	static const struct { const char *System, *Game; } Names[] =
	{
		{ "en", "int" }, { "de", "deu" }, { "fr", "fra" }, { "it", "ita" }, { "es", "spa" }, { "ru", "rus" }
	};
	const char* Result = nullptr;
	int Count = 0;
	SDL_Locale** const Preferred = SDL_GetPreferredLocales( &Count );
	for( int Index = 0; Index < Count && !Result; Index++ )
		for( const auto& Name : Names )
			if( !SDL_strcasecmp( Preferred[Index]->language, Name.System ) )
				Result = Name.Game;
	SDL_free( Preferred );
	return Result ? Result : "int";
}

const char* Tr( const char* English )
{
	for( const auto& Text : Texts )
		if( !SDL_strcmp( Text[0], English ) )
			return Text[Current];
	return English;
}

std::string Tr( const char* English, const std::vector<std::string>& Values )
{
	std::string Result;
	size_t Next = 0;
	for( const char* Letter = Tr( English ); *Letter; Letter++ )
		if( Letter[0] == '%' && Letter[1] == 's' && Next < Values.size() )
		{
			Result += Values[Next++];
			Letter++;
		}
		else
			Result += *Letter;
	return Result;
}
