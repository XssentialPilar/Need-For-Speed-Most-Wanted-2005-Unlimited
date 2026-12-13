struct DiscListText {
    const wchar_t *lists, *create, *add, *remove, *rename, *erase, *up, *down, *startup,
                  *library, *place, *disc, *track, *missing, *name, *confirm, *saveFailed, *empty;
    const wchar_t* contexts[4];
};

static const DiscListText& DiscListStrings() {
    static constexpr DiscListText text[]{
        {L"Playlists", L"New playlist", L"Add tracks", L"Remove track", L"Rename", L"Delete list", L"Move up", L"Move down",
         L"Startup list", L"Use library", L"Play in", L"Disc", L"Track", L"File unavailable", L"Playlist name", L"Confirm delete",
         L"Could not save playlists", L"Add tracks to this playlist", {L"Off", L"Menu", L"Race", L"Both"}},
        {L"Listes de lecture", L"Nouvelle liste", L"Ajouter des titres", L"Retirer", L"Renommer", L"Supprimer", L"Monter", L"Descendre",
         L"Liste au démarrage", L"Bibliothèque", L"Jouer dans", L"Disque", L"Piste", L"Fichier indisponible", L"Nom de la liste",
         L"Confirmer la suppression", L"Échec de l’enregistrement", L"Ajoutez des titres", {L"Non", L"Menu", L"Course", L"Les deux"}},
        {L"Playlists", L"Neue Liste", L"Titel hinzufügen", L"Titel entfernen", L"Umbenennen", L"Liste löschen", L"Nach oben", L"Nach unten",
         L"Startliste", L"Bibliothek verwenden", L"Abspielen in", L"CD", L"Titel", L"Datei fehlt", L"Name der Liste",
         L"Löschen bestätigen", L"Liste konnte nicht gespeichert werden", L"Titel zur Liste hinzufügen", {L"Aus", L"Menü", L"Rennen", L"Beides"}},
        {L"Playlist", L"Nuova playlist", L"Aggiungi brani", L"Rimuovi", L"Rinomina", L"Elimina", L"Sposta su", L"Sposta giù",
         L"Playlist all'avvio", L"Usa libreria", L"Riproduci in", L"Disco", L"Traccia", L"File non disponibile", L"Nome playlist",
         L"Conferma eliminazione", L"Salvataggio non riuscito", L"Aggiungi brani alla playlist", {L"No", L"Menu", L"Gara", L"Entrambi"}},
        {L"Listas", L"Nueva lista", L"Añadir pistas", L"Quitar pista", L"Renombrar", L"Eliminar lista", L"Subir", L"Bajar",
         L"Lista al iniciar", L"Usar biblioteca", L"Sonará en", L"Disco", L"Pista", L"Archivo no disponible", L"Nombre de la lista",
         L"Confirmar borrado", L"No se pudieron guardar las listas", L"Añade pistas a esta lista", {L"Desactivado", L"Menú", L"Carrera", L"Ambos"}},
        {L"Afspeellijsten", L"Nieuwe lijst", L"Nummers toevoegen", L"Verwijder nummer", L"Hernoem", L"Verwijder lijst", L"Omhoog", L"Omlaag",
         L"Lijst bij opstarten", L"Gebruik bibliotheek", L"Afspelen in", L"Disc", L"Nummer", L"Bestand ontbreekt", L"Naam van lijst",
         L"Verwijderen bevestigen", L"Opslaan mislukt", L"Voeg nummers toe", {L"Uit", L"Menu", L"Race", L"Beide"}},
        {L"Spellistor", L"Ny spellista", L"Lägg till låtar", L"Ta bort låt", L"Byt namn", L"Ta bort lista", L"Flytta upp", L"Flytta ned",
         L"Lista vid start", L"Använd bibliotek", L"Spela i", L"Skiva", L"Spår", L"Filen saknas", L"Listans namn",
         L"Bekräfta borttagning", L"Kunde inte spara", L"Lägg till låtar", {L"Av", L"Meny", L"Lopp", L"Båda"}},
        {L"Afspilningslister", L"Ny liste", L"Tilføj numre", L"Fjern nummer", L"Omdøb", L"Slet liste", L"Flyt op", L"Flyt ned",
         L"Liste ved start", L"Brug bibliotek", L"Afspil i", L"Disk", L"Spor", L"Filen mangler", L"Listens navn",
         L"Bekræft sletning", L"Kunne ikke gemme", L"Tilføj numre", {L"Fra", L"Menu", L"Løb", L"Begge"}},
        {L"재생목록", L"새 목록", L"곡 추가", L"곡 제거", L"이름 변경", L"목록 삭제", L"위로", L"아래로",
         L"시작 재생목록", L"라이브러리 사용", L"재생 위치", L"디스크", L"트랙", L"파일 없음", L"재생목록 이름",
         L"삭제 확인", L"저장할 수 없습니다", L"목록에 곡을 추가하세요", {L"끄기", L"메뉴", L"레이스", L"모두"}},
        {L"播放清單", L"新增清單", L"加入歌曲", L"移除歌曲", L"重新命名", L"刪除清單", L"上移", L"下移",
         L"啟動播放清單", L"使用音樂庫", L"播放位置", L"光碟", L"曲目", L"檔案不存在", L"清單名稱",
         L"確認刪除", L"無法儲存清單", L"將歌曲加入這個清單", {L"關閉", L"選單", L"競速", L"兩者"}},
        {L"Listy odtwarzania", L"Nowa lista", L"Dodaj utwory", L"Usuń utwór", L"Zmień nazwę", L"Usuń listę", L"W górę", L"W dół",
         L"Lista startowa", L"Użyj biblioteki", L"Odtwarzaj w", L"Płyta", L"Utwór", L"Brak pliku", L"Nazwa listy",
         L"Potwierdź usunięcie", L"Nie udało się zapisać", L"Dodaj utwory do listy", {L"Wył.", L"Menu", L"Wyścig", L"Oba"}},
        {L"Soittolistat", L"Uusi lista", L"Lisää kappaleita", L"Poista kappale", L"Nimeä uudelleen", L"Poista lista", L"Siirrä ylös", L"Siirrä alas",
         L"Aloitussoittolista", L"Käytä kirjastoa", L"Soita kohteessa", L"Levy", L"Raita", L"Tiedosto puuttuu", L"Listan nimi",
         L"Vahvista poisto", L"Tallennus epäonnistui", L"Lisää kappaleita listaan", {L"Pois", L"Valikko", L"Kilpailu", L"Molemmat"}},
    };
    static_assert(std::size(text) == std::size(kControlText));
    return text[ControlLanguage()];
}

static unlimited_discx::Playlists g_discxLists;
static std::shared_ptr<const unlimited_discx::Tracks> g_discxListTracks;
static bool g_discxListsLoaded = false, g_discxAdding = false, g_discxSaveFailed = false;
static bool g_discxNameEdit = false, g_discxNameSelected = false, g_discxRename = false, g_discxConfirmDelete = false;
static int g_discxList = -1, g_discxActionFocus = -1, g_discxPlayingList = -1;
static std::wstring g_discxName;

static void LoadDiscLists() {
    if (!g_discxListsLoaded) {
        g_discxLists = unlimited_discx::ReadPlaylists();
        g_discxListsLoaded = true;
    }
}

static bool SaveDiscLists(unlimited_discx::Playlists edited) {
    g_discxSaveFailed = !unlimited_discx::WritePlaylists(edited);
    ++g_discxRevision;
    if (g_discxSaveFailed) return false;
    g_discxLists = std::move(edited);
    return true;
}
