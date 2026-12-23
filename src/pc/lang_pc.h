/* The texts of src/player/lang.h that name the PS5, its nanoDNS or its buttons, for the PC. In LANG_CODE's order. */
static const char *tr_pc(int lang, int key) {
    static const char *const dns[LANGS] = { "Check your internet connection", "Prüfe deine Internetverbindung", "Revisa tu conexión a internet",
        "Vérifie ta connexion Internet", "Controlla la connessione a internet", "Verifique a ligação à Internet", "Controleer je internetverbinding",
        "Sprawdź połączenie z internetem", "Verifică conexiunea la internet", "Ellenőrizd az internetkapcsolatot", "İnternet bağlantını kontrol et",
        "Проверьте подключение к интернету", "Перевірте з'єднання з інтернетом" };
    static const char *const msg[LANGS] = { "Message on a new track", "Meldung bei neuem Titel", "Aviso en cada canción", "Notification par titre",
        "Notifica a ogni brano", "Mensagem em cada faixa", "Melding bij nieuw nummer", "Komunikat przy utworze", "Mesaj la piesă nouă",
        "Értesítés új számnál", "Yeni parçada bildirim", "Уведомление о треке", "Сповіщення про трек" };
    static const char *const same[LANGS] = { "The phone must be in the same\nnetwork as this PC", "Das Handy muss im selben\nNetzwerk sein wie dieser PC",
        "El móvil debe estar en la\nmisma red que este PC", "Le téléphone doit être sur\nle même réseau que ce PC",
        "Il telefono deve essere nella\nstessa rete di questo PC", "O telemóvel tem de estar\nna mesma rede que este PC",
        "De telefoon moet in hetzelfde\nnetwerk zitten als deze PC", "Telefon musi być w tej\nsamej sieci co ten PC",
        "Telefonul trebuie să fie în\naceeași rețea cu acest PC", "A telefon legyen ezzel a PC-vel\nazonos hálózaton", "Telefon bu PC ile\naynı ağda olmalı",
        "Телефон должен быть в той\nже сети, что и этот ПК", "Телефон має бути в тій\nсамій мережі, що й цей ПК" };
    static const char *const loaded[LANGS] = { "%s: menu  ·  Browser: 127.0.0.1:9180", "%s: Menü  ·  Browser: 127.0.0.1:9180",
        "%s: menú  ·  Navegador: 127.0.0.1:9180", "%s : menu  ·  Navigateur : 127.0.0.1:9180", "%s: menu  ·  Browser: 127.0.0.1:9180",
        "%s: menu  ·  Navegador: 127.0.0.1:9180", "%s: menu  ·  Browser: 127.0.0.1:9180", "%s: menu  ·  Przeglądarka: 127.0.0.1:9180",
        "%s: meniu  ·  Browser: 127.0.0.1:9180", "%s: menü  ·  Böngésző: 127.0.0.1:9180", "%s: menü  ·  Tarayıcı: 127.0.0.1:9180",
        "%s: меню  ·  Браузер: 127.0.0.1:9180", "%s: меню  ·  Браузер: 127.0.0.1:9180" };
    static const char *const country[LANGS] = { "Choose for the next country", "Auswählen für das nächste Land", "Elige para el siguiente país",
        "Choisis pour le pays suivant", "Scegli per il paese successivo", "Escolha para o país seguinte", "Kies voor het volgende land",
        "Wybierz, aby zmienić kraj", "Alege pentru țara următoare", "Válaszd a következő országhoz", "Sonraki ülke için seç",
        "Выберите для смены страны", "Виберіть, щоб змінити країну" };
    static const char *const favs[LANGS] = { "No favorites yet: mark one in the lists", "Noch keine Favoriten: Markiere einen in den Listen",
        "Aún no hay favoritos: marca uno en las listas", "Pas encore de favoris : marques-en un dans les listes",
        "Ancora nessun preferito: segnane uno negli elenchi", "Ainda sem favoritos: marque um nas listas",
        "Nog geen favorieten: markeer er een in de lijsten", "Brak ulubionych: oznacz coś na listach", "Niciun favorit încă: marchează unul în liste",
        "Még nincs kedvenc: jelölj meg egyet a listákban", "Henüz favori yok: listelerden birini işaretle",
        "Избранного пока нет: отметьте что-нибудь в списках", "Обраного ще немає: позначте щось у списках" };
    const char *const *t = key == T_CHECK_DNS ? dns : key == T_PS5_MSG ? msg : key == T_WEB_HINT ? same : key == T_LOADED_HINT ? loaded :
                           key == T_NEXT_COUNTRY ? country : key == T_NO_FAVS ? favs : NULL;
    return t ? t[(unsigned)lang < LANGS ? lang : L_EN] : NULL;
}
/* Under the QR code while Windows' firewall still keeps phones away: the button's name is the web page's (web/pc_phone.html). */
static const char *tr_phone_first(int lang) {
    static const char *const t[LANGS] = { "First time: on this PC open 127.0.0.1:9180\nand click “Connect the phone”",
        "Beim ersten Mal: Öffne am PC 127.0.0.1:9180\nund klicke auf „Handy verbinden“", "La primera vez: abre 127.0.0.1:9180 en este PC\ny haz clic en «Conectar el móvil»",
        "La première fois : ouvre 127.0.0.1:9180 sur ce PC\net clique sur « Connecter le téléphone »", "La prima volta: apri 127.0.0.1:9180 su questo PC\ne fai clic su «Collega il telefono»",
        "Da primeira vez: abra 127.0.0.1:9180 neste PC\ne clique em «Ligar o telemóvel»", "De eerste keer: open 127.0.0.1:9180 op deze PC\nen klik op ‘Telefoon verbinden’",
        "Za pierwszym razem: otwórz na PC 127.0.0.1:9180\ni kliknij „Połącz telefon”", "Prima dată: deschide 127.0.0.1:9180 pe acest PC\nși apasă „Conectează telefonul”",
        "Első alkalommal: nyisd meg a PC-n: 127.0.0.1:9180\nés kattints: „Telefon csatlakoztatása”", "İlk seferde: bu PC'de 127.0.0.1:9180 adresini aç\nve “Telefonu bağla” düğmesine tıkla",
        "В первый раз: откройте на ПК 127.0.0.1:9180\nи нажмите «Подключить телефон»", "Першого разу: відкрийте на ПК 127.0.0.1:9180\nі натисніть «Підключити телефон»" };
    return t[(unsigned)lang < LANGS ? lang : L_EN];
}
