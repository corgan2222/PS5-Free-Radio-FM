// The texts the radio shows on the PS5 (menu, cards, wheel, notices) in the languages its font can draw. One table
// for both payloads: a key's English text, then each language's. A missing entry falls back to English. Counted
// texts hold their plural forms separated by '|', in the order tr_plural numbers them.
//
// Not here: the web page (web/index.html has its own table and follows the browser) and the sentences the player
// writes for the page. Languages without Latin or Cyrillic letters (ja, ko, zh, th, ar, fa) are missing because
// assets/Roboto-Medium.ttf has no glyphs for them: the menu stays English there.
#pragma once
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { L_EN, L_DE, L_ES, L_FR, L_IT, L_PT, L_NL, L_PL, L_RO, L_HU, L_TR, L_RU, L_UK, LANGS };
static const char *const LANG_CODE[LANGS] = { "en", "de", "es", "fr", "it", "pt", "nl", "pl", "ro", "hu", "tr", "ru", "uk" };
static const char *const LANG_NAME[LANGS] = { "English", "Deutsch", "Español", "Français", "Italiano", "Português", "Nederlands",
                                              "Polski", "Română", "Magyar", "Türkçe", "Русский", "Українська" };

enum {
    T_STATIONS, T_BROWSE, T_MUSIC,
    T_ON_AIR, T_PAUSED, T_WAITING, T_NO_INTERNET, T_VOL, T_VOL_FOOT, T_NOTHING, T_CHECK_DNS, T_LIVE,
    T_SETTINGS_HEAD, T_SETTINGS, T_VOL_VEHICLE, T_VOL_ONFOOT, T_GET_OUT, T_PS5_MSG, T_SHUFFLE, T_LARGE_VIEW, T_CARD, T_LANGUAGE, T_STYLE, T_EMBER,
    T_V_PAUSE, T_KEEP_PLAYING, T_ON, T_OFF, T_SMALL, T_LARGE, T_AUTO, T_SC_NOTE,
    T_WEB_HEAD, T_WEB_HINT, T_NO_ADDR,
    T_PLAY, T_SEEK, T_CHANGE, T_BACK, T_TAB, T_ADD, T_LISTEN, T_OPEN, T_REMOVE, T_VIEW_IS, T_SOURCE_IS, T_VIEW, T_SOURCE,
    T_K_PAUSE, T_LESS_MORE, T_PRESS_VOL, T_FAVORITE,
    T_LOADING, T_NO_FAVS, T_FAV_FULL, T_NOT_RUNNING, T_ASKING, T_DIR_NO_ANSWER, T_NO_MORE, T_STATION,
    T_ALL, T_FOLDERS, T_ARTISTS, T_ALBUMS, T_GENRES, T_PLAYLISTS, T_N_TITLES, T_N_STATIONS,
    T_COUNTRY_IS, T_NEXT_COUNTRY, T_MOST_POPULAR,
    T_C_ALL, T_C_DE, T_C_AT, T_C_CH, T_C_GB, T_C_US, T_C_NL, T_C_FR, T_C_IT, T_C_ES,   /* RADIO_COUNTRY's order */
    T_REMOVED, T_PRESS_AGAIN, T_CHECKING, T_LISTENING, T_ADDED, T_ALREADY, T_FULL, T_NOT_WRITTEN,
    T_BY, T_NOW_PLAYING,
    T_FIND, T_FIND_LINK, T_FINDING, T_FIND_FAILED, T_FOUND_NONE, T_K_FIND, T_SPACE, T_ERASE, T_PASTE, T_QUEUE, T_NEXT,
    T_QUEUED, T_NO_QUEUE, T_RECENT, T_REPEAT, T_SIMILAR, T_BASS, T_SPEED, T_REVERB, T_FADE,
    T_SKIP, T_W_VOLUME, T_CUSTOM, T_NETWORK, T_WEB_FOLDER, T_PLAYLIST, T_FAVORITES, T_LOADED, T_LOADED_HINT, T_REFUSED,
    T_KEYS_HEAD, T_KEY_MENU, T_KEY_BACK, T_KEY_FORWARD, T_KEY_SOURCE, T_KEY_QUIETER, T_KEY_LOUDER,
    T_KEY_RESET, T_KEY_PRESS, T_KEY_BAD, T_KEY_USED, T_PHONE_LOOK, T_WEB_PAGE, T_WEB_HERE, T_WEB_NEW, T_WEB_SHORT,
    T_KEYS
};

/* en, de, es, fr, it, pt, nl, pl, ro, hu, tr, ru, uk */
static const char *const TR[T_KEYS][LANGS] = {
    [T_KEYS_HEAD] = { "Keys", "Tasten", "Teclas", "Touches", "Tasti", "Teclas", "Toetsen", "Klawisze", "Taste", "Billentyűk", "Tuşlar", "Клавиши", "Клавіші" },
    [T_KEY_MENU] = { "Open the menu", "Menü öffnen", "Abrir el menú", "Ouvrir le menu", "Apri il menu", "Abrir o menu", "Menu openen", "Otwórz menu", "Deschide meniul", "Menü megnyitása", "Menüyü aç", "Открыть меню", "Відкрити меню" },
    [T_KEY_BACK] = { "Skip back", "Zurückspringen", "Saltar atrás", "Reculer", "Salta indietro", "Recuar", "Terugspoelen", "Do tyłu", "Sari înapoi", "Ugrás vissza", "Geri atla", "Назад", "Назад" },
    [T_KEY_FORWARD] = { "Skip forward", "Vorspringen", "Saltar adelante", "Avancer", "Salta avanti", "Avançar", "Vooruitspoelen", "Do przodu", "Sari înainte", "Ugrás előre", "İleri atla", "Вперёд", "Вперед" },
    [T_KEY_SOURCE] = { "Source, settings", "Quelle, Einstellungen", "Fuente, ajustes", "Source, réglages", "Fonte, impostazioni", "Fonte, definições", "Bron, instellingen", "Źródło, ustawienia", "Sursă, setări", "Forrás, beállítások", "Kaynak, ayarlar", "Источник, настройки", "Джерело, налаштування" },
    [T_KEY_QUIETER] = { "Quieter", "Leiser", "Bajar volumen", "Moins fort", "Volume giù", "Baixar volume", "Zachter", "Ciszej", "Mai încet", "Halkabban", "Sesi kıs", "Тише", "Тихіше" },
    [T_KEY_LOUDER] = { "Louder", "Lauter", "Subir volumen", "Plus fort", "Volume su", "Subir volume", "Harder", "Głośniej", "Mai tare", "Hangosabban", "Sesi aç", "Громче", "Гучніше" },
    [T_KEY_RESET] = { "Default keys", "Standardtasten", "Teclas originales", "Touches d'origine", "Tasti predefiniti", "Teclas originais", "Standaardtoetsen", "Domyślne klawisze", "Taste implicite", "Alapbillentyűk", "Varsayılan tuşlar", "Сбросить клавиши", "Скинути клавіші" },
    [T_KEY_PRESS] = { "Press a key", "Taste drücken", "Pulsa una tecla", "Appuyez", "Premi un tasto", "Prima uma tecla", "Druk op een toets", "Naciśnij klawisz", "Apasă o tastă", "Nyomj meg egyet", "Bir tuşa bas", "Нажмите", "Натисніть" },
    [T_KEY_BAD] = { "This key does not work here", "Diese Taste geht hier nicht", "Esta tecla no sirve aquí", "Cette touche ne convient pas", "Questo tasto non va bene", "Esta tecla não serve aqui", "Deze toets kan hier niet", "Ten klawisz tu nie działa", "Tasta aceasta nu merge aici", "Ez a billentyű itt nem jó", "Bu tuş burada olmaz", "Эта клавиша не подходит", "Ця клавіша не підходить" },
    [T_KEY_USED] = { "Already used: %s", "Schon belegt: %s", "Ya en uso: %s", "Déjà prise : %s", "Già in uso: %s", "Já em uso: %s", "Al in gebruik: %s", "Zajęty: %s", "Deja folosită: %s", "Már foglalt: %s", "Zaten kullanılıyor: %s", "Уже занята: %s", "Вже зайнята: %s" },
    [T_PHONE_LOOK] = { "Look of a phone", "Handy-Ansicht", "Vista de móvil", "Vue téléphone", "Vista telefono", "Vista de telemóvel", "Telefoonweergave", "Widok telefonu", "Aspect de telefon", "Telefonnézet", "Telefon görünümü", "Вид телефона", "Вигляд телефону" },
    [T_WEB_PAGE] = { "Web page & QR code", "Webseite & QR-Code", "Página web y código QR", "Page web et QR code", "Pagina web e codice QR", "Página web e código QR", "Webpagina & QR-code", "Strona i kod QR", "Pagina web și cod QR", "Weboldal és QR-kód", "Web sayfası ve QR kodu", "Веб-страница и QR-код", "Вебсторінка і QR-код" },
    [T_WEB_HERE] = { "Open on this PC", "Am PC öffnen", "Abrir en este PC", "Ouvrir sur ce PC", "Apri su questo PC", "Abrir neste PC", "Openen op deze pc", "Otwórz na PC", "Deschide pe PC", "Megnyitás a PC-n", "Bu PC'de aç", "Открыть на ПК", "Відкрити на ПК" },
    [T_WEB_NEW] = { "Tip: it is easy to add stations and music in the browser", "Tipp: Sender und Musik fügst du ganz einfach im Browser hinzu", "Consejo: añade emisoras y música fácilmente en el navegador", "Astuce : ajoute radios et musique facilement dans le navigateur", "Consiglio: aggiungi radio e musica facilmente nel browser", "Dica: adicione estações e música facilmente no navegador", "Tip: zenders en muziek voeg je makkelijk toe in de browser", "Wskazówka: stacje i muzykę łatwo dodasz w przeglądarce", "Sfat: adaugi ușor posturi și muzică în browser", "Tipp: állomást és zenét egyszerűen a böngészőben adhatsz hozzá", "İpucu: istasyon ve müziği tarayıcıda kolayca ekleyebilirsin", "Совет: станции и музыку легко добавить в браузере", "Порада: станції та музику легко додати у браузері" },
    [T_WEB_SHORT] = { "Web page", "Webseite", "Web", "Page web", "Pagina web", "Página web", "Webpagina", "Strona", "Pagina web", "Weboldal", "Web sayfası", "Сайт", "Сайт" },
    [T_FIND] = { "Search SoundCloud", "SoundCloud durchsuchen", "Buscar en SoundCloud", "Chercher sur SoundCloud", "Cerca su SoundCloud", "Procurar no SoundCloud", "Zoeken op SoundCloud", "Szukaj w SoundCloud", "Caută pe SoundCloud", "Keresés a SoundCloudon", "SoundCloud'da ara", "Поиск в SoundCloud", "Пошук у SoundCloud" },
    [T_FIND_LINK] = { "Words or a link", "Wörter oder ein Link", "Palabras o un enlace", "Des mots ou un lien", "Parole o un link", "Palavras ou um link", "Woorden of een link", "Słowa lub link", "Cuvinte sau un link", "Szavak vagy egy link", "Kelimeler veya bağlantı", "Слова или ссылка", "Слова або посилання" },
    [T_FINDING] = { "Searching ...", "Suche läuft ...", "Buscando ...", "Recherche ...", "Ricerca ...", "A procurar ...", "Zoeken ...", "Szukam ...", "Se caută ...", "Keresés ...", "Aranıyor ...", "Поиск ...", "Пошук ..." },
    [T_FIND_FAILED] = { "No answer from SoundCloud", "SoundCloud antwortet nicht", "SoundCloud no responde", "SoundCloud ne répond pas", "SoundCloud non risponde", "O SoundCloud não responde", "SoundCloud antwoordt niet", "SoundCloud nie odpowiada", "SoundCloud nu răspunde", "A SoundCloud nem válaszol", "SoundCloud yanıt vermiyor", "SoundCloud не отвечает", "SoundCloud не відповідає" },
    [T_FOUND_NONE] = { "Nothing found", "Nichts gefunden", "Nada encontrado", "Rien trouvé", "Nessun risultato", "Nada encontrado", "Niets gevonden", "Nic nie znaleziono", "Nimic găsit", "Nincs találat", "Bir şey bulunamadı", "Ничего не найдено", "Нічого не знайдено" },
    [T_K_FIND] = { "Search", "Suchen", "Buscar", "Chercher", "Cerca", "Procurar", "Zoeken", "Szukaj", "Caută", "Keresés", "Ara", "Найти", "Знайти" },
    [T_SPACE] = { "Space", "Leer", "Espacio", "Espace", "Spazio", "Espaço", "Spatie", "Spacja", "Spațiu", "Szóköz", "Boşluk", "Пробел", "Пробіл" },
    [T_ERASE] = { "Delete", "Löschen", "Borrar", "Effacer", "Cancella", "Apagar", "Wissen", "Usuń", "Șterge", "Törlés", "Sil", "Стереть", "Стерти" },
    [T_PASTE] = { "Paste", "Einfügen", "Pegar", "Coller", "Incolla", "Colar", "Plakken", "Wklej", "Lipește", "Beillesztés", "Yapıştır", "Вставить", "Вставити" },
    [T_QUEUE] = { "Up next", "Als Nächstes", "A continuación", "À suivre", "Prossimi titoli", "A seguir", "Hierna", "Następne", "Urmează", "Következik", "Sıradakiler", "Далее", "Далі" },
    [T_NEXT] = { "Play next", "Als Nächstes", "Tras esta", "À suivre", "Dopo questo", "A seguir", "Hierna", "Jako następny", "Urmează", "Következőnek", "Sıraya ekle", "Далее", "Далі" },
    [T_QUEUED] = { "Up next: %s", "Als Nächstes: %s", "A continuación: %s", "À suivre : %s", "Dopo questo: %s", "A seguir: %s", "Hierna: %s", "Następny: %s", "Urmează: %s", "Következik: %s", "Sırada: %s", "Далее: %s", "Далі: %s" },
    [T_NO_QUEUE] = { "Nothing is waiting: add titles from the lists", "Noch nichts vorgemerkt: Füge Titel aus den Listen hinzu", "No hay nada en espera: añade canciones de las listas", "Rien en attente : ajoute des titres depuis les listes", "Niente in attesa: aggiungi brani dagli elenchi", "Nada em espera: adicione faixas das listas", "Er wacht niets: voeg nummers toe uit de lijsten", "Nic nie czeka: dodaj utwory z list", "Nimic în așteptare: adaugă piese din liste", "Semmi sem vár: adj hozzá számokat a listákból", "Sırada bir şey yok: listelerden parça ekle", "Очередь пуста: добавьте треки из списков", "Черга порожня: додайте треки зі списків" },
    [T_RECENT] = { "Recently played", "Zuletzt gehört", "Escuchado hace poco", "Écoutés récemment", "Ascoltati di recente", "Ouvidas recentemente", "Onlangs gespeeld", "Ostatnio słuchane", "Ascultate recent", "Nemrég hallgatott", "Son çalınanlar", "Недавно играло", "Нещодавно грало" },
    [T_REPEAT] = { "Repeat the title", "Titel wiederholen", "Repetir la canción", "Répéter le titre", "Ripeti il brano", "Repetir a faixa", "Nummer herhalen", "Powtarzaj utwór", "Repetă piesa", "Szám ismétlése", "Parçayı tekrarla", "Повтор трека", "Повтор треку" },
    [T_SIMILAR] = { "Go on with similar titles", "Ähnliche Titel folgen", "Seguir con similares", "Suite : titres similaires", "Continua con simili", "Continuar com semelhantes", "Verder met soortgelijke", "Dalej podobne utwory", "Continuă cu similare", "Utána hasonló számok", "Benzerleriyle sürdür", "Дальше похожие", "Далі схожі" },
    [T_BASS] = { "Bass", "Bass", "Graves", "Basses", "Bassi", "Graves", "Bas", "Basy", "Bas", "Basszus", "Bas", "Басы", "Баси" },
    [T_SPEED] = { "Speed", "Tempo", "Velocidad", "Vitesse", "Velocità", "Velocidade", "Snelheid", "Tempo", "Viteză", "Sebesség", "Hız", "Скорость", "Швидкість" },
    [T_REVERB] = { "Reverb", "Hall", "Reverberación", "Réverbération", "Riverbero", "Reverberação", "Galm", "Pogłos", "Reverberație", "Zengés", "Yankı", "Эхо", "Відлуння" },
    [T_FADE] = { "Crossfade", "Überblenden", "Fundido", "Fondu enchaîné", "Dissolvenza", "Transição suave", "Overvloeien", "Przenikanie", "Tranziție lină", "Átúsztatás", "Yumuşak geçiş", "Плавный переход", "Плавний перехід" },

    [T_STATIONS] = { "Stations", "Sender", "Emisoras", "Stations", "Stazioni", "Estações", "Zenders", "Stacje", "Posturi", "Adók",
                     "İstasyonlar", "Станции", "Станції" },
    [T_BROWSE] = { "Browse", "Suchen", "Explorar", "Parcourir", "Sfoglia", "Explorar", "Zoeken", "Przeglądaj", "Caută", "Böngészés",
                   "Göz at", "Каталог", "Каталог" },
    [T_MUSIC] = { "Music", "Musik", "Música", "Musique", "Musica", "Música", "Muziek", "Muzyka", "Muzică", "Zene", "Müzik", "Музыка",
                  "Музика" },

    [T_ON_AIR] = { "ON AIR", "LÄUFT", "EN EL AIRE", "À L'ANTENNE", "IN ONDA", "NO AR", "SPEELT", "NA ANTENIE", "ÎN ETER", "MOST SZÓL",
                   "YAYINDA", "В ЭФИРЕ", "В ЕФІРІ" },
    [T_PAUSED] = { "PAUSED", "PAUSIERT", "EN PAUSA", "EN PAUSE", "IN PAUSA", "EM PAUSA", "GEPAUZEERD", "WSTRZYMANO", "ÎN PAUZĂ",
                   "SZÜNETEL", "DURAKLATILDI", "ПАУЗА", "ПАУЗА" },
    [T_WAITING] = { "WAITING", "WARTET", "ESPERANDO", "EN ATTENTE", "IN ATTESA", "À ESPERA", "WACHT", "CZEKA", "AȘTEAPTĂ", "VÁR",
                    "BEKLİYOR", "ОЖИДАНИЕ", "ОЧІКУВАННЯ" },
    [T_NO_INTERNET] = { "NO INTERNET", "KEIN INTERNET", "SIN INTERNET", "PAS D'INTERNET", "NIENTE INTERNET", "SEM INTERNET",
                        "GEEN INTERNET", "BRAK INTERNETU", "FĂRĂ INTERNET", "NINCS INTERNET", "İNTERNET YOK", "НЕТ ИНТЕРНЕТА",
                        "НЕМАЄ ІНТЕРНЕТУ" },
    [T_VOL] = { "Vol %d", "Lautstärke %d", "Vol. %d", "Vol. %d", "Vol. %d", "Vol. %d", "Volume %d", "Głośność %d", "Volum %d",
                "Hangerő %d", "Ses %d", "Громкость %d", "Гучність %d" },
    [T_VOL_FOOT] = { "Vol on foot %d", "Lautstärke zu Fuß %d", "Vol. a pie %d", "Vol. à pied %d", "Vol. a piedi %d", "Vol. a pé %d",
                     "Volume te voet %d", "Głośność pieszo %d", "Volum pe jos %d", "Hangerő gyalog %d", "Yayayken ses %d",
                     "Громк. пешком %d", "Гучн. пішки %d" },
    [T_NOTHING] = { "Nothing playing", "Es läuft nichts", "No suena nada", "Aucune lecture", "Niente in riproduzione", "Nada a tocar",
                    "Er speelt niets", "Nic nie gra", "Nu se redă nimic", "Nincs lejátszás", "Çalan bir şey yok", "Ничего не играет",
                    "Нічого не грає" },
    [T_CHECK_DNS] = { "Check nanoDNS on your PS5", "Prüfe nanoDNS auf deiner PS5", "Revisa nanoDNS en tu PS5", "Vérifie nanoDNS sur ta PS5",
                      "Controlla nanoDNS sulla tua PS5", "Verifique o nanoDNS na sua PS5", "Controleer nanoDNS op je PS5",
                      "Sprawdź nanoDNS na swojej PS5", "Verifică nanoDNS pe PS5", "Ellenőrizd a nanoDNS-t a PS5-ön",
                      "PS5'teki nanoDNS'i kontrol et", "Проверьте nanoDNS на PS5", "Перевірте nanoDNS на PS5" },
    [T_LIVE] = { "Live", "Live", "En directo", "En direct", "In diretta", "Em direto", "Live", "Na żywo", "Live", "Élő", "Canlı",
                 "В эфире", "Наживо" },

    [T_SETTINGS_HEAD] = { "SETTINGS", "EINSTELLUNGEN", "AJUSTES", "RÉGLAGES", "IMPOSTAZIONI", "DEFINIÇÕES", "INSTELLINGEN", "USTAWIENIA",
                          "SETĂRI", "BEÁLLÍTÁSOK", "AYARLAR", "НАСТРОЙКИ", "НАЛАШТУВАННЯ" },
    [T_SETTINGS] = { "Settings", "Einstellungen", "Ajustes", "Réglages", "Impostazioni", "Definições", "Instellingen", "Ustawienia", "Setări",
                     "Beállítások", "Ayarlar", "Настройки", "Налаштування" },
    [T_VOL_VEHICLE] = { "Radio volume", "Radio-Lautstärke", "Volumen de la radio", "Volume de la radio", "Volume della radio", "Volume do rádio",
                        "Radiovolume", "Głośność radia", "Volumul radioului", "A rádió hangereje", "Radyo sesi", "Громкость радио", "Гучність радіо" },
    [T_VOL_ONFOOT] = { "Volume on foot", "Lautstärke zu Fuß", "Volumen a pie", "Volume à pied", "Volume a piedi", "Volume a pé",
                       "Volume te voet", "Głośność pieszo", "Volum pe jos", "Hangerő gyalog", "Yayayken ses düzeyi", "Громкость пешком",
                       "Гучність пішки" },
    [T_GET_OUT] = { "When you get out", "Beim Aussteigen", "Al bajar", "En sortant", "Quando scendi", "Ao sair", "Als je uitstapt",
                    "Gdy wysiadasz", "Când cobori", "Ha kiszállsz", "Araçtan inince", "При выходе", "Під час виходу" },
    [T_PS5_MSG] = { "PS5 message on a new track", "PS5-Meldung bei neuem Titel", "Aviso PS5 en cada canción", "Notification PS5 par titre",
                    "Notifica PS5 a ogni brano", "Mensagem PS5 em cada faixa", "PS5-melding bij nieuw nummer", "Komunikat PS5 przy utworze",
                    "Mesaj PS5 la piesă nouă", "PS5-értesítés új számnál", "Yeni parçada PS5 bildirimi", "Уведомление PS5 о треке",
                    "Сповіщення PS5 про трек" },
    [T_SHUFFLE] = { "Shuffle", "Zufallswiedergabe", "Aleatorio", "Lecture aléatoire", "Riproduzione casuale", "Aleatório", "Willekeurig",
                    "Losowo", "Aleatoriu", "Véletlen sorrend", "Karıştır", "Случайный порядок", "Випадковий порядок" },
    [T_LARGE_VIEW] = { "Large view", "Große Ansicht", "Vista grande", "Grand affichage", "Vista grande", "Vista grande", "Grote weergave",
                       "Duży widok", "Vizualizare mare", "Nagy nézet", "Büyük görünüm", "Крупный вид", "Великий вигляд" },
    [T_CARD] = { "Now-playing card", "Karte „Läuft gerade“", "Tarjeta «Sonando»", "Carte « En lecture »", "Scheda «In onda»",
                 "Cartão «A tocar»", "Kaart “Speelt nu”", "Karta „Teraz gra”", "Card „Se redă”", "„Most szól” kártya", "“Çalıyor” kartı",
                 "Карточка «Играет»", "Картка «Грає»" },
    [T_LANGUAGE] = { "Language", "Sprache", "Idioma", "Langue", "Lingua", "Idioma", "Taal", "Język", "Limbă", "Nyelv", "Dil", "Язык",
                     "Мова" },
    [T_STYLE] = { "Style", "Stil", "Estilo", "Style", "Stile", "Estilo", "Stijl", "Styl", "Stil", "Stílus", "Stil", "Стиль", "Стиль" },
    [T_EMBER] = { "Ember", "Glut", "Brasa", "Braise", "Brace", "Brasa", "Gloed", "Żar", "Jar", "Parázs", "Kor", "Жар", "Жар" },
    [T_V_PAUSE] = { "Pause", "Pause", "Pausar", "Pause", "Pausa", "Pausar", "Pauzeren", "Pauza", "Pauză", "Szünet", "Duraklat", "Пауза",
                    "Пауза" },
    [T_KEEP_PLAYING] = { "Keep playing", "Weiterspielen", "Seguir sonando", "Continuer", "Continua", "Continuar", "Doorspelen", "Graj dalej",
                         "Continuă", "Szóljon tovább", "Devam et", "Играть дальше", "Грати далі" },
    [T_ON] = { "On", "An", "Activado", "Activé", "Attivo", "Ligado", "Aan", "Wł.", "Pornit", "Be", "Açık", "Вкл.", "Увімк." },
    [T_OFF] = { "Off", "Aus", "Desactivado", "Désactivé", "Disattivo", "Desligado", "Uit", "Wył.", "Oprit", "Ki", "Kapalı", "Выкл.",
                "Вимк." },
    [T_SMALL] = { "Small", "Klein", "Pequeña", "Petite", "Piccola", "Pequeno", "Klein", "Mała", "Mic", "Kicsi", "Küçük", "Маленькая",
                  "Маленька" },
    [T_LARGE] = { "Large", "Groß", "Grande", "Grande", "Grande", "Grande", "Groot", "Duża", "Mare", "Nagy", "Büyük", "Большая", "Велика" },
    [T_AUTO] = { "Auto", "Automatisch", "Automático", "Automatique", "Automatica", "Automático", "Automatisch", "Automatycznie", "Automat",
                 "Automatikus", "Otomatik", "Авто", "Авто" },
    [T_SC_NOTE] = { "SoundCloud and Music, not stations", "SoundCloud und Musik, nicht Sender", "SoundCloud y Música, no emisoras",
                    "SoundCloud et Musique, pas les stations", "SoundCloud e Musica, non le stazioni", "SoundCloud e Música, não as estações",
                    "SoundCloud en Muziek, geen zenders", "SoundCloud i Muzyka, nie stacje", "SoundCloud și Muzică, nu posturi",
                    "SoundCloud és Zene, nem adók", "SoundCloud ve Müzik, istasyonlar değil", "SoundCloud и «Музыка», не станции",
                    "SoundCloud і «Музика», не станції" },

    [T_WEB_HEAD] = { "Open the web page in a browser or on your phone", "Öffne die Webseite im Browser oder auf dem Handy",
                     "Abre la página web en un navegador o en tu móvil", "Ouvre la page web dans un navigateur ou ton téléphone",
                     "Apri la pagina web in un browser o sul telefono", "Abra a página web num navegador ou no telemóvel",
                     "Open de webpagina in een browser of op je telefoon", "Otwórz stronę w przeglądarce lub na telefonie",
                     "Deschide pagina web într-un browser sau pe telefon", "Nyisd meg a weboldalt böngészőben vagy a telefonon",
                     "Web sayfasını tarayıcıda veya telefonda aç", "Откройте веб-страницу в браузере или на телефоне",
                     "Відкрийте вебсторінку в браузері або на телефоні" },
    /* \n: where the large view breaks it into two lines */
    [T_WEB_HINT] = { "The phone must be in the same\nnetwork as the PS5", "Das Handy muss im selben\nNetzwerk sein wie die PS5",
                     "El móvil debe estar en la\nmisma red que la PS5", "Le téléphone doit être sur\nle même réseau que la PS5",
                     "Il telefono deve essere nella\nstessa rete della PS5", "O telemóvel tem de estar\nna mesma rede que a PS5",
                     "De telefoon moet in hetzelfde\nnetwerk zitten als de PS5", "Telefon musi być w tej\nsamej sieci co PS5",
                     "Telefonul trebuie să fie în\naceeași rețea cu PS5", "A telefon legyen a PS5-tel\nazonos hálózaton",
                     "Telefon PS5 ile\naynı ağda olmalı", "Телефон должен быть в той\nже сети, что и PS5",
                     "Телефон має бути в тій\nсамій мережі, що й PS5" },
    [T_NO_ADDR] = { "No network address found", "Keine Netzwerkadresse gefunden", "Sin dirección de red", "Aucune adresse réseau",
                    "Nessun indirizzo di rete", "Sem endereço de rede", "Geen netwerkadres gevonden", "Brak adresu sieciowego",
                    "Nicio adresă de rețea", "Nincs hálózati cím", "Ağ adresi bulunamadı", "Сетевой адрес не найден",
                    "Мережеву адресу не знайдено" },

    [T_PLAY] = { "Play", "Abspielen", "Reproducir", "Lire", "Riproduci", "Reproduzir", "Afspelen", "Odtwórz", "Redă", "Lejátszás", "Çal",
                 "Играть", "Грати" },
    [T_SEEK] = { "Seek", "Spulen", "Avanzar", "Avancer", "Avanti", "Avançar", "Spoelen", "Przewiń", "Derulează", "Tekerés", "Sar",
                 "Перемотка", "Перемотка" },
    [T_CHANGE] = { "Change", "Ändern", "Cambiar", "Modifier", "Cambia", "Alterar", "Wijzigen", "Zmień", "Schimbă", "Módosítás", "Değiştir",
                   "Изменить", "Змінити" },
    [T_BACK] = { "Back", "Zurück", "Atrás", "Retour", "Indietro", "Voltar", "Terug", "Wstecz", "Înapoi", "Vissza", "Geri", "Назад", "Назад" },
    [T_TAB] = { "Tab", "Tab", "Pestaña", "Onglet", "Scheda", "Separador", "Tabblad", "Zakładka", "Filă", "Lap", "Sekme", "Вкладка",
                "Вкладка" },
    [T_ADD] = { "Add", "Hinzufügen", "Añadir", "Ajouter", "Aggiungi", "Adicionar", "Toevoegen", "Dodaj", "Adaugă", "Hozzáad", "Ekle",
                "Добавить", "Додати" },
    [T_LISTEN] = { "Listen", "Anhören", "Escuchar", "Écouter", "Ascolta", "Ouvir", "Luisteren", "Posłuchaj", "Ascultă", "Hallgatás",
                   "Dinle", "Слушать", "Слухати" },
    [T_OPEN] = { "Open", "Öffnen", "Abrir", "Ouvrir", "Apri", "Abrir", "Openen", "Otwórz", "Deschide", "Megnyitás", "Aç", "Открыть",
                 "Відкрити" },
    [T_REMOVE] = { "Remove", "Entfernen", "Eliminar", "Supprimer", "Rimuovi", "Remover", "Verwijderen", "Usuń", "Elimină", "Eltávolítás",
                   "Kaldır", "Удалить", "Видалити" },
    [T_VIEW_IS] = { "View: %s", "Ansicht: %s", "Vista: %s", "Vue : %s", "Vista: %s", "Vista: %s", "Weergave: %s", "Widok: %s",
                    "Vizualizare: %s", "Nézet: %s", "Görünüm: %s", "Вид: %s", "Вигляд: %s" },
    [T_SOURCE_IS] = { "Source: %s", "Quelle: %s", "Fuente: %s", "Source : %s", "Fonte: %s", "Fonte: %s", "Bron: %s", "Źródło: %s",
                      "Sursă: %s", "Forrás: %s", "Kaynak: %s", "Источник: %s", "Джерело: %s" },
    [T_VIEW] = { "View", "Ansicht", "Vista", "Vue", "Vista", "Vista", "Weergave", "Widok", "Vizualizare", "Nézet", "Görünüm", "Вид",
                 "Вигляд" },
    [T_SOURCE] = { "Source", "Quelle", "Fuente", "Source", "Fonte", "Fonte", "Bron", "Źródło", "Sursă", "Forrás", "Kaynak", "Источник",
                   "Джерело" },
    [T_K_PAUSE] = { "Pause", "Pause", "Pausa", "Pause", "Pausa", "Pausa", "Pauze", "Pauza", "Pauză", "Szünet", "Duraklat", "Пауза",
                    "Пауза" },
    [T_LESS_MORE] = { "Less, more", "Weniger, mehr", "Menos, más", "Moins, plus", "Meno, più", "Menos, mais", "Minder, meer",
                      "Mniej, więcej", "Mai puțin, mai mult", "Kevesebb, több", "Azalt, artır", "Меньше, больше", "Менше, більше" },
    /* %s: where the plate with the two stick buttons goes */
    [T_PRESS_VOL] = { "Press %s: Volume", "%s drücken: Lautstärke", "Pulsa %s: volumen", "Clic %s : volume", "Premi %s: volume",
                      "Prima %s: volume", "Druk %s in: volume", "Wciśnij %s: głośność", "Apasă %s: volum", "%s lenyomása: hangerő",
                      "%s bas: ses", "Нажать %s: звук", "Тисни %s: звук" },
    [T_FAVORITE] = { "Favorite", "Favorit", "Favorito", "Favori", "Preferito", "Favorito", "Favoriet", "Ulubione", "Favorit", "Kedvenc",
                     "Favori", "Избранное", "Обране" },

    [T_LOADING] = { "Loading...", "Wird geladen…", "Cargando…", "Chargement…", "Caricamento…", "A carregar…", "Laden…", "Ładowanie…",
                    "Se încarcă…", "Betöltés…", "Yükleniyor…", "Загрузка…", "Завантаження…" },
    [T_NO_FAVS] = { "No favorites yet: triangle marks one", "Noch keine Favoriten: Dreieck markiert einen",
                    "Aún no hay favoritos: el triángulo marca uno", "Pas encore de favoris : triangle en ajoute un",
                    "Ancora nessun preferito: il triangolo ne aggiunge uno", "Ainda sem favoritos: o triângulo marca um",
                    "Nog geen favorieten: driehoek markeert er een", "Brak ulubionych: trójkąt dodaje utwór",
                    "Încă nu ai favorite: triunghiul adaugă unul", "Még nincs kedvenc: a háromszög felvesz egyet",
                    "Henüz favori yok: üçgen bir tane ekler", "Избранного пока нет: треугольник добавляет",
                    "Обраного ще немає: трикутник додає" },
    [T_FAV_FULL] = { "Favorites are full: remove one first", "Favoriten sind voll. Entferne zuerst einen.",
                     "Favoritos llenos. Quita primero uno.", "Favoris pleins. Retire d'abord un titre.",
                     "Preferiti pieni. Rimuovine prima uno.", "Favoritos cheios. Remova primeiro um.",
                     "Favorieten zijn vol. Verwijder er eerst een.", "Ulubione są pełne. Najpierw usuń jeden.",
                     "Favoritele sunt pline. Elimină unul.", "A kedvencek megteltek. Törölj egyet.",
                     "Favoriler dolu. Önce birini kaldır.", "Избранное заполнено. Удалите одно.",
                     "Обране заповнене. Видаліть одне." },
    [T_NOT_RUNNING] = { "The radio player is not running", "Der Radio-Player läuft nicht", "El reproductor de radio no está en marcha",
                        "Le lecteur radio ne tourne pas", "Il lettore radio non è in esecuzione", "O leitor de rádio não está a correr",
                        "De radiospeler draait niet", "Odtwarzacz radia nie działa", "Playerul radio nu rulează", "A rádiólejátszó nem fut",
                        "Radyo oynatıcı çalışmıyor", "Радиоплеер не запущен", "Радіоплеєр не запущено" },
    [T_ASKING] = { "Asking the directory...", "Verzeichnis wird abgefragt…", "Consultando el directorio…", "Interrogation de l'annuaire…",
                   "Consulto l'elenco…", "A consultar o diretório…", "Catalogus wordt geraadpleegd…", "Pytam katalog…",
                   "Se interoghează catalogul…", "A katalógus lekérdezése…", "Dizine soruluyor…", "Запрос к каталогу…",
                   "Запит до каталогу…" },
    [T_DIR_NO_ANSWER] = { "The directory does not answer", "Das Verzeichnis antwortet nicht", "El directorio no responde",
                          "L'annuaire ne répond pas", "L'elenco non risponde", "O diretório não responde", "De catalogus reageert niet",
                          "Katalog nie odpowiada", "Catalogul nu răspunde", "A katalógus nem válaszol", "Dizin yanıt vermiyor",
                          "Каталог не отвечает", "Каталог не відповідає" },
    [T_NO_MORE] = { "No more stations here", "Hier gibt es keine weiteren Sender", "No hay más emisoras aquí", "Plus de stations ici",
                    "Nessun'altra stazione qui", "Não há mais estações aqui", "Hier geen zenders meer", "Brak kolejnych stacji",
                    "Nu mai sunt posturi aici", "Itt nincs több adó", "Burada başka istasyon yok", "Больше станций нет",
                    "Більше станцій немає" },
    [T_STATION] = { "Station", "Sender", "Emisora", "Station", "Stazione", "Estação", "Zender", "Stacja", "Post", "Adó", "İstasyon",
                    "Станция", "Станція" },

    [T_ALL] = { "All", "Alle", "Todo", "Tout", "Tutti", "Tudo", "Alles", "Wszystko", "Tot", "Összes", "Tümü", "Все", "Усі" },
    [T_FOLDERS] = { "Folders", "Ordner", "Carpetas", "Dossiers", "Cartelle", "Pastas", "Mappen", "Foldery", "Foldere", "Mappák", "Klasörler",
                    "Папки", "Папки" },
    [T_ARTISTS] = { "Artists", "Interpreten", "Artistas", "Artistes", "Artisti", "Artistas", "Artiesten", "Wykonawcy", "Artiști", "Előadók",
                    "Sanatçılar", "Исполнители", "Виконавці" },
    [T_ALBUMS] = { "Albums", "Alben", "Álbumes", "Albums", "Album", "Álbuns", "Albums", "Albumy", "Albume", "Albumok", "Albümler", "Альбомы",
                   "Альбоми" },
    [T_GENRES] = { "Genres", "Genres", "Géneros", "Genres", "Generi", "Géneros", "Genres", "Gatunki", "Genuri", "Műfajok", "Türler", "Жанры",
                   "Жанри" },
    [T_PLAYLISTS] = { "Playlists", "Wiedergabelisten", "Listas", "Playlists", "Playlist", "Listas", "Playlists", "Playlisty", "Playlisturi",
                      "Lejátszási listák", "Çalma listeleri", "Плейлисты", "Плейлисти" },
    [T_N_TITLES] = { "%d title|%d titles", "%d Titel|%d Titel", "%d canción|%d canciones", "%d titre|%d titres", "%d brano|%d brani",
                     "%d faixa|%d faixas", "%d nummer|%d nummers", "%d utwór|%d utwory|%d utworów", "%d titlu|%d titluri|%d de titluri",
                     "%d dal|%d dal", "%d parça|%d parça", "%d композиция|%d композиции|%d композиций",
                     "%d композиція|%d композиції|%d композицій" },
    [T_N_STATIONS] = { "%d station|%d stations", "%d Sender|%d Sender", "%d emisora|%d emisoras", "%d station|%d stations",
                       "%d stazione|%d stazioni", "%d estação|%d estações", "%d zender|%d zenders", "%d stacja|%d stacje|%d stacji",
                       "%d post|%d posturi|%d de posturi", "%d adó|%d adó", "%d istasyon|%d istasyon", "%d станция|%d станции|%d станций",
                       "%d станція|%d станції|%d станцій" },

    [T_COUNTRY_IS] = { "Country: %s", "Land: %s", "País: %s", "Pays : %s", "Paese: %s", "País: %s", "Land: %s", "Kraj: %s", "Țară: %s",
                       "Ország: %s", "Ülke: %s", "Страна: %s", "Країна: %s" },
    [T_NEXT_COUNTRY] = { "Cross: the next country", "Kreuz: das nächste Land", "Equis: el siguiente país", "Croix : le pays suivant",
                         "Croce: il paese successivo", "Cruz: o país seguinte", "Kruis: het volgende land", "Krzyżyk: następny kraj",
                         "X: țara următoare", "X gomb: a következő ország", "Çarpı: sonraki ülke", "Крестик: следующая страна",
                         "Хрестик: наступна країна" },
    [T_MOST_POPULAR] = { "Most popular", "Am beliebtesten", "Más populares", "Les plus populaires", "Più popolari", "Mais populares",
                         "Populairst", "Najpopularniejsze", "Cele mai populare", "Legnépszerűbb", "En popüler", "Самые популярные",
                         "Найпопулярніші" },
    [T_C_ALL] = { "All countries", "Alle Länder", "Todos los países", "Tous les pays", "Tutti i paesi", "Todos os países", "Alle landen",
                  "Wszystkie kraje", "Toate țările", "Minden ország", "Tüm ülkeler", "Все страны", "Усі країни" },
    [T_C_DE] = { "Germany", "Deutschland", "Alemania", "Allemagne", "Germania", "Alemanha", "Duitsland", "Niemcy", "Germania",
                 "Németország", "Almanya", "Германия", "Німеччина" },
    [T_C_AT] = { "Austria", "Österreich", "Austria", "Autriche", "Austria", "Áustria", "Oostenrijk", "Austria", "Austria", "Ausztria",
                 "Avusturya", "Австрия", "Австрія" },
    [T_C_CH] = { "Switzerland", "Schweiz", "Suiza", "Suisse", "Svizzera", "Suíça", "Zwitserland", "Szwajcaria", "Elveția", "Svájc", "İsviçre",
                 "Швейцария", "Швейцарія" },
    [T_C_GB] = { "United Kingdom", "Vereinigtes Königreich", "Reino Unido", "Royaume-Uni", "Regno Unito", "Reino Unido", "Verenigd Koninkrijk",
                 "Wielka Brytania", "Regatul Unit", "Egyesült Királyság", "Birleşik Krallık", "Великобритания", "Велика Британія" },
    [T_C_US] = { "United States", "Vereinigte Staaten", "Estados Unidos", "États-Unis", "Stati Uniti", "Estados Unidos", "Verenigde Staten",
                 "Stany Zjednoczone", "Statele Unite", "Egyesült Államok", "Amerika Birleşik Devletleri", "США", "США" },
    [T_C_NL] = { "Netherlands", "Niederlande", "Países Bajos", "Pays-Bas", "Paesi Bassi", "Países Baixos", "Nederland", "Holandia",
                 "Țările de Jos", "Hollandia", "Hollanda", "Нидерланды", "Нідерланди" },
    [T_C_FR] = { "France", "Frankreich", "Francia", "France", "Francia", "França", "Frankrijk", "Francja", "Franța", "Franciaország", "Fransa",
                 "Франция", "Франція" },
    [T_C_IT] = { "Italy", "Italien", "Italia", "Italie", "Italia", "Itália", "Italië", "Włochy", "Italia", "Olaszország", "İtalya", "Италия",
                 "Італія" },
    [T_C_ES] = { "Spain", "Spanien", "España", "Espagne", "Spagna", "Espanha", "Spanje", "Hiszpania", "Spania", "Spanyolország", "İspanya",
                 "Испания", "Іспанія" },

    [T_REMOVED] = { "Removed %s", "%s entfernt", "Se ha eliminado %s", "Supprimé : %s", "Rimosso: %s", "Removido: %s", "%s verwijderd",
                    "Usunięto: %s", "Eliminat: %s", "Eltávolítva: %s", "Kaldırıldı: %s", "Удалено: %s", "Видалено: %s" },
    [T_PRESS_AGAIN] = { "Press again to remove", "Zum Entfernen noch einmal drücken", "Pulsa otra vez para eliminar",
                        "Appuie encore pour supprimer", "Premi di nuovo per rimuovere", "Prima de novo para remover",
                        "Druk nogmaals om te verwijderen", "Naciśnij ponownie, aby usunąć", "Apasă din nou pentru a elimina",
                        "Nyomd meg újra az eltávolításhoz", "Kaldırmak için tekrar bas", "Нажмите ещё раз, чтобы удалить",
                        "Натисніть ще раз, щоб видалити" },
    [T_CHECKING] = { "Checking %s", "%s wird geprüft", "Comprobando %s", "Vérification : %s", "Verifica: %s", "A verificar: %s",
                     "%s wordt gecontroleerd", "Sprawdzanie: %s", "Se verifică: %s", "Ellenőrzés: %s", "Kontrol ediliyor: %s", "Проверка: %s",
                     "Перевірка: %s" },
    [T_LISTENING] = { "Listening to %s", "Du hörst %s", "Escuchando %s", "Écoute : %s", "In ascolto: %s", "A ouvir: %s",
                      "Je luistert naar %s", "Słuchasz: %s", "Asculți: %s", "Most hallgatod: %s", "Dinleniyor: %s", "Слушаете: %s",
                      "Слухаєте: %s" },
    [T_ADDED] = { "Added %s", "%s hinzugefügt", "Se ha añadido %s", "Ajouté : %s", "Aggiunto: %s", "Adicionado: %s", "%s toegevoegd",
                  "Dodano: %s", "Adăugat: %s", "Hozzáadva: %s", "Eklendi: %s", "Добавлено: %s", "Додано: %s" },
    [T_ALREADY] = { "%s is in your list already", "%s ist schon in deiner Liste", "%s ya está en tu lista", "%s est déjà dans ta liste",
                    "%s è già nella tua lista", "%s já está na sua lista", "%s staat al in je lijst", "%s jest już na liście",
                    "%s este deja în listă", "%s már szerepel a listádon", "%s zaten listende", "%s уже есть в списке",
                    "%s вже є у списку" },
    [T_FULL] = { "Your list is full: remove a station first", "Deine Liste ist voll. Entferne zuerst einen Sender.",
                 "Tu lista está llena. Quita primero una emisora.", "Ta liste est pleine. Retire d'abord une station.",
                 "La tua lista è piena. Rimuovi prima una stazione.", "Lista cheia. Remova primeiro uma estação.",
                 "Je lijst is vol. Verwijder eerst een zender.", "Twoja lista jest pełna. Najpierw usuń stację.",
                 "Lista ta este plină. Elimină mai întâi un post.", "A listád megtelt. Előbb távolíts el egy adót.",
                 "Listen dolu. Önce bir istasyonu kaldır.", "Список полон. Сначала удалите станцию.",
                 "Список повний. Спершу видаліть станцію." },
    [T_NOT_WRITTEN] = { "The station list could not be written", "Die Senderliste ließ sich nicht speichern",
                        "No se pudo guardar la lista de emisoras", "Impossible d'enregistrer la liste des stations",
                        "Impossibile salvare l'elenco delle stazioni", "Não foi possível guardar a lista de estações",
                        "De zenderlijst kon niet worden opgeslagen", "Nie udało się zapisać listy stacji",
                        "Lista de posturi nu a putut fi salvată", "Az adólista nem menthető", "İstasyon listesi kaydedilemedi",
                        "Не удалось сохранить список станций", "Не вдалося зберегти список станцій" },
    [T_BY] = { "v%s by Corgan", "v%s von Corgan", "v%s por Corgan", "v%s par Corgan", "v%s di Corgan", "v%s por Corgan", "v%s door Corgan",
               "v%s, autor: Corgan", "v%s de Corgan", "v%s, készítette: Corgan", "v%s, yapımcı: Corgan", "v%s от Corgan", "v%s від Corgan" },
    [T_NOW_PLAYING] = { "NOW PLAYING", "LÄUFT GERADE", "SONANDO AHORA", "EN LECTURE", "IN RIPRODUZIONE", "A TOCAR", "SPEELT NU", "TERAZ GRA",
                        "SE REDĂ ACUM", "MOST SZÓL", "ŞİMDİ ÇALIYOR", "СЕЙЧАС ИГРАЕТ", "ЗАРАЗ ГРАЄ" },

    /* the radio wheel: the game's own font draws these (lang_for_game) */
    [T_SKIP] = { "Skip", "Überspringen", "Saltar", "Passer", "Salta", "Saltar", "Overslaan", "Pomiń", "Sari", "Ugrás", "Atla", "Пропустить",
                 "Пропустити" },
    [T_W_VOLUME] = { "Volume %d", "Lautstärke %d", "Volumen %d", "Volume %d", "Volume %d", "Volume %d", "Volume %d", "Głośność %d",
                     "Volum %d", "Hangerő %d", "Ses %d", "Громкость %d", "Гучність %d" },
    [T_CUSTOM] = { "Custom", "Eigener Sender", "Personalizada", "Personnalisée", "Personalizzata", "Personalizada", "Eigen zender", "Własna",
                   "Personalizat", "Egyéni", "Özel", "Своя", "Своя" },
    [T_NETWORK] = { "Network", "Netzwerk", "Red", "Réseau", "Rete", "Rede", "Netwerk", "Sieć", "Rețea", "Hálózat", "Ağ", "Сеть", "Мережа" },
    [T_WEB_FOLDER] = { "Web folder", "Webordner", "Carpeta web", "Dossier web", "Cartella web", "Pasta web", "Webmap", "Folder WWW",
                       "Folder web", "Webes mappa", "Web klasörü", "Веб-папка", "Веб-папка" },
    [T_PLAYLIST] = { "Playlist", "Wiedergabeliste", "Lista", "Playlist", "Playlist", "Lista", "Playlist", "Playlista", "Playlist",
                     "Lejátszási lista", "Çalma listesi", "Плейлист", "Плейлист" },
    [T_FAVORITES] = { "Favorites", "Favoriten", "Favoritos", "Favoris", "Preferiti", "Favoritos", "Favorieten", "Ulubione", "Favorite",
                      "Kedvencek", "Favoriler", "Избранное", "Обране" },
    /* the PS5's plain notice when the player loads: its version, then a second line */
    [T_LOADED] = { "Free Radio FM %s loaded", "Free Radio FM %s geladen", "Free Radio FM %s cargado", "Free Radio FM %s chargé",
                   "Free Radio FM %s caricato", "Free Radio FM %s carregado", "Free Radio FM %s geladen", "Załadowano Free Radio FM %s",
                   "Free Radio FM %s încărcat", "Free Radio FM %s betöltve", "Free Radio FM %s yüklendi", "Free Radio FM %s загружен",
                   "Free Radio FM %s завантажено" },
    [T_LOADED_HINT] = { "In GTA VI: L1 + R1 + right opens the menu", "In GTA VI: L1 + R1 + rechts öffnet das Menü",
                        "En GTA VI: L1 + R1 + derecha abre el menú", "Dans GTA VI : L1 + R1 + droite ouvre le menu",
                        "In GTA VI: L1 + R1 + destra apre il menu", "No GTA VI: L1 + R1 + direita abre o menu",
                        "In GTA VI: L1 + R1 + rechts opent het menu", "W GTA VI: L1 + R1 + w prawo otwiera menu",
                        "În GTA VI: L1 + R1 + dreapta deschide meniul", "A GTA VI-ban: L1 + R1 + jobbra megnyitja a menüt",
                        "GTA VI'da: L1 + R1 + sağ menüyü açar", "В GTA VI: L1 + R1 + вправо открывает меню",
                        "У GTA VI: L1 + R1 + праворуч відкриває меню" },
    /* the plain notice when a start ends because the other kind of build runs (instance.h) */
    [T_REFUSED] = { "Free Radio FM %s not started: another build of it is running", "Free Radio FM %s nicht gestartet: eine andere Ausgabe läuft schon",
                    "Free Radio FM %s no se inició: ya se ejecuta otra versión", "Free Radio FM %s non démarré : une autre version tourne déjà",
                    "Free Radio FM %s non avviato: è già in esecuzione un'altra versione", "Free Radio FM %s não iniciado: outra versão já está a correr",
                    "Free Radio FM %s niet gestart: er draait al een andere versie", "Nie uruchomiono Free Radio FM %s: działa już inna wersja",
                    "Free Radio FM %s nu a pornit: rulează deja altă versiune", "A Free Radio FM %s nem indult el: már fut egy másik változata",
                    "Free Radio FM %s başlatılmadı: başka bir sürümü zaten çalışıyor", "Free Radio FM %s не запущен: уже работает другая сборка",
                    "Free Radio FM %s не запущено: вже працює інша збірка" },
};

#ifdef _WIN32
#include "../pc/lang_pc.h"
#endif
static const char *tr_in(int lang, int key) {
#ifdef _WIN32
    const char *pc = tr_pc(lang, key);
    if (pc) return pc;
#endif
    const char *s = (unsigned)lang < LANGS ? TR[key][lang] : NULL;
    return s ? s : TR[key][L_EN];
}

/* The plural form a count takes: 0 one, 1 few or other, 2 many or other (as the forms stand in the table). */
static int tr_forms(int lang) { return lang == L_PL || lang == L_RO || lang == L_RU || lang == L_UK ? 3 : 2; }
static int tr_plural(int lang, int n) {
    int t = n % 10, h = n % 100;
    switch (lang) {
    case L_FR: return n > 1;
    case L_PL: return n == 1 ? 0 : t >= 2 && t <= 4 && (h < 12 || h > 14) ? 1 : 2;
    case L_RU: case L_UK: return t == 1 && h != 11 ? 0 : t >= 2 && t <= 4 && (h < 12 || h > 14) ? 1 : 2;
    case L_RO: return n == 1 ? 0 : n == 0 || (h >= 1 && h <= 19) ? 1 : 2;
    default: return n != 1;
    }
}

/* A text cut by a buffer's end loses the character it was cut in. */
static void utf8_cut(char *s) {
    size_t n = strlen(s), i = n;
    while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) i--;
    if (i == 0) return;
    unsigned char c = (unsigned char)s[i - 1];
    size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (n - (i - 1) < need) s[i - 1] = 0;
}
static void tr_fmt(char *out, size_t cap, const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(out, cap, fmt, a);
    va_end(a);
    if (n >= (int)cap) utf8_cut(out);
}
/* A counted text: the form for n, formatted with n. */
static void tr_count(char *out, size_t cap, int lang, int key, int n) {
    char f[96];
    const char *s = tr_in(lang, key);
    for (int k = tr_plural(lang, n); k > 0 && strchr(s, '|'); k--) s = strchr(s, '|') + 1;
    snprintf(f, sizeof f, "%.*s", (int)strcspn(s, "|"), s);
    tr_fmt(out, cap, f, n);
}

/* The language a settings text picks ("lang=de" on a line of its own), -1 for none, "auto" or one not in the table. */
static int lang_conf(const char *text) {
    for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        if (strncmp(p, "lang=", 5)) continue;
        size_t n = strcspn(p + 5, " \t\r\n");
        for (int i = 0; i < LANGS; i++) if (strlen(LANG_CODE[i]) == n && !strncmp(p + 5, LANG_CODE[i], n)) return i;
        return -1;
    }
    return -1;
}
/* The PS5's system language (SCE_SYSTEM_SERVICE_PARAM_ID_LANG) as one of ours, -1 for one the table lacks. */
static int lang_from_sce(int v) {
    static const signed char map[31] = { -1, L_EN, L_FR, L_ES, L_DE, L_IT, L_NL, L_PT, L_RU, -1, -1, -1, -1, -1, -1, -1, L_PL, L_PT,
                                         L_EN, L_TR, L_ES, -1, L_FR, -1, L_HU, -1, L_RO, -1, -1, -1, L_UK };
    return v >= 0 && v < 31 ? map[v] : -1;
}
/* The settings file's choice, else the system's, else English. sce: the system's value, -1 when it could not be read. */
static int lang_pick(const char *conf, int sce) {
    int l = lang_conf(conf);
    if (l < 0) l = lang_from_sce(sce);
    return l < 0 ? L_EN : l;
}
/* What the game's own font draws (the radio wheel): Latin letters only, so Cyrillic languages show English there. */
static int lang_for_game(int lang) { return lang == L_RU || lang == L_UK ? L_EN : lang; }
