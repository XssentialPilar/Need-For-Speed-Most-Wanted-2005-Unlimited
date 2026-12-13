// The library uses the game's rendering and focus. Its Unicode text is rasterized
// as a cached layer so track names are independent of the current game language.
static bool g_discxOpen = false;
static bool g_discxRouteReady = false;
static bool g_discxShuffle = false;
static auto g_discxRepeat = unlimited_discx::Repeat::All;
static int g_discxVolume = 100;
static HWND g_discxWindow = nullptr;
static bool g_discxClosing = false;
static bool g_discxMouseDown = false;
static bool g_discxOwnsCursor = false;
static POINT g_discxPointer{-1, -1};
static ULONGLONG g_discxOpenedAt = 0;
static bool g_discxBackPending = false;
static bool g_discxStartupComplete = false;
static int g_discxWheel = 0;
static void* g_discxOwner = nullptr;
static MenuInput g_discxInput{};
static POINT g_discxClick{};
static bool g_discxClicked = false;
static unsigned g_discxRevision = 0;
static IDirect3DTexture9* g_discxTextLayer = nullptr;

enum class DiscFacet { Songs, Albums, Artists, Composers, Lists };
static DiscFacet g_discxFacet = DiscFacet::Songs;
static std::wstring g_discxGroup;
static bool g_discxInGroup = false;
static unlimited_discx::Catalog g_discxCatalog;
static std::vector<size_t> g_discxTracks;
static std::vector<std::wstring> g_discxGroups;
static size_t g_discxRow = 0, g_discxTop = 0;

struct DiscText {
    const wchar_t *songs, *albums, *artists, *composers, *unknown, *status, *empty,
                  *decoderMissing, *failed, *groupHelp, *songHelp, *play, *pause,
                  *previous, *next, *stop, *shuffle, *repeat, *off, *all, *one,
                  *refresh, *back, *volume, *scanning, *tracks;
};

static const DiscText& DiscStrings() {
    static constexpr DiscText labels[] = {{
        L"Songs", L"Albums", L"Artists", L"Composers", L"Unknown", L"Now playing",
        L"Add audio files to UnlimitedMusic and select Refresh.",
        L"The Discx decoder is missing. Reinstall Unlimited to restore it.",
        L"Could not play the selected track.", L"Enter to browse  •  Esc to go back",
        L"Enter to play  •  Space to pause  •  Esc to go back",
        L"Play", L"Pause", L"Previous", L"Next", L"Stop", L"Shuffle", L"Repeat",
        L"Off", L"All", L"One", L"Refresh", L"Back", L"Volume", L"Scanning library…", L"tracks"
    }, {
        L"Titres", L"Albums", L"Artistes", L"Compositeurs", L"Inconnu", L"En cours de lecture",
        L"Ajoutez des fichiers audio à UnlimitedMusic, puis choisissez Actualiser.",
        L"Le décodeur Discx est introuvable. Réinstallez Unlimited.",
        L"Impossible de lire le titre sélectionné.", L"Entrée pour parcourir  •  Échap pour revenir",
        L"Entrée pour lire  •  Espace pour mettre en pause  •  Échap pour revenir",
        L"Lire", L"Pause", L"Précédent", L"Suivant", L"Arrêter", L"Aléatoire", L"Répétition",
        L"Non", L"Tout", L"Un titre", L"Actualiser", L"Retour", L"Volume", L"Analyse de la bibliothèque…", L"titres"
    }, {
        L"Titel", L"Alben", L"Interpreten", L"Komponisten", L"Unbekannt", L"Aktuelle Wiedergabe",
        L"Audiodateien in UnlimitedMusic ablegen und Aktualisieren wählen.",
        L"Der Discx-Decoder fehlt. Installiere Unlimited erneut.",
        L"Der ausgewählte Titel konnte nicht abgespielt werden.", L"Enter: Öffnen  •  Esc: Zurück",
        L"Enter: Abspielen  •  Leertaste: Pause  •  Esc: Zurück",
        L"Abspielen", L"Pause", L"Zurück", L"Weiter", L"Stopp", L"Zufall", L"Schleife",
        L"Aus", L"Alle", L"Ein Titel", L"Aktualisieren", L"Zurück", L"Lautstärke", L"Bibliothek wird eingelesen…", L"Titel"
    }, {
        L"Brani", L"Album", L"Artisti", L"Compositori", L"Sconosciuto", L"In riproduzione",
        L"Aggiungi i file audio a UnlimitedMusic e seleziona Aggiorna.",
        L"Il decoder Discx è mancante. Reinstalla Unlimited.",
        L"Impossibile riprodurre il brano selezionato.", L"Invio per sfogliare  •  Esc per tornare",
        L"Invio per ascoltare  •  Spazio per la pausa  •  Esc per tornare",
        L"Riproduci", L"Pausa", L"Precedente", L"Successivo", L"Stop", L"Casuale", L"Ripeti",
        L"No", L"Tutti", L"Uno", L"Aggiorna", L"Indietro", L"Volume", L"Lettura della libreria…", L"brani"
    }, {
        L"Canciones", L"Álbumes", L"Artistas", L"Compositores", L"Desconocido", L"En reproducción",
        L"Añade canciones a UnlimitedMusic y selecciona Actualizar.",
        L"Falta el decodificador de Discx. Reinstala Unlimited para recuperarlo.",
        L"No se pudo reproducir la pista seleccionada.", L"Intro para explorar  •  Esc para volver",
        L"Intro para reproducir  •  Espacio para pausar  •  Esc para volver",
        L"Reproducir", L"Pausar", L"Anterior", L"Siguiente", L"Detener", L"Aleatorio", L"Repetir",
        L"No", L"Todo", L"Una", L"Actualizar", L"Atrás", L"Volumen", L"Leyendo biblioteca…", L"pistas"
    }, {
        L"Nummers", L"Albums", L"Artiesten", L"Componisten", L"Onbekend", L"Wordt afgespeeld",
        L"Zet audiobestanden in UnlimitedMusic en kies Vernieuwen.",
        L"De Discx-decoder ontbreekt. Installeer Unlimited opnieuw.",
        L"Het geselecteerde nummer kan niet worden afgespeeld.", L"Enter: Openen  •  Esc: Terug",
        L"Enter: Afspelen  •  Spatie: Pauze  •  Esc: Terug",
        L"Afspelen", L"Pauze", L"Vorige", L"Volgende", L"Stop", L"Willekeurig", L"Herhalen",
        L"Uit", L"Alles", L"Eén", L"Vernieuwen", L"Terug", L"Volume", L"Bibliotheek wordt ingelezen…", L"nummers"
    }, {
        L"Låtar", L"Album", L"Artister", L"Kompositörer", L"Okänd", L"Spelas nu",
        L"Lägg ljudfiler i UnlimitedMusic och välj Uppdatera.",
        L"Discx-avkodaren saknas. Installera om Unlimited.",
        L"Det gick inte att spela den valda låten.", L"Enter: Bläddra  •  Esc: Tillbaka",
        L"Enter: Spela  •  Mellanslag: Paus  •  Esc: Tillbaka",
        L"Spela", L"Paus", L"Föregående", L"Nästa", L"Stopp", L"Blanda", L"Repetera",
        L"Av", L"Alla", L"En", L"Uppdatera", L"Tillbaka", L"Volym", L"Läser in biblioteket…", L"låtar"
    }, {
        L"Numre", L"Album", L"Kunstnere", L"Komponister", L"Ukendt", L"Afspilles nu",
        L"Læg lydfiler i UnlimitedMusic, og vælg Opdater.",
        L"Discx-dekoderen mangler. Geninstaller Unlimited.",
        L"Det valgte nummer kunne ikke afspilles.", L"Enter: Gennemse  •  Esc: Tilbage",
        L"Enter: Afspil  •  Mellemrum: Pause  •  Esc: Tilbage",
        L"Afspil", L"Pause", L"Forrige", L"Næste", L"Stop", L"Bland", L"Gentag",
        L"Fra", L"Alle", L"Én", L"Opdater", L"Tilbage", L"Lydstyrke", L"Indlæser bibliotek…", L"numre"
    }, {
        L"곡", L"앨범", L"아티스트", L"작곡가", L"알 수 없음", L"재생 중",
        L"UnlimitedMusic에 오디오 파일을 넣고 새로 고침을 선택하세요.",
        L"Discx 디코더가 없습니다. Unlimited를 다시 설치하세요.",
        L"선택한 곡을 재생할 수 없습니다.", L"Enter: 탐색  •  Esc: 뒤로",
        L"Enter: 재생  •  Space: 일시 정지  •  Esc: 뒤로",
        L"재생", L"일시 정지", L"이전", L"다음", L"정지", L"셔플", L"반복",
        L"끄기", L"전체", L"한 곡", L"새로 고침", L"뒤로", L"음량", L"라이브러리 검색 중…", L"곡"
    }, {
        L"歌曲", L"專輯", L"演出者", L"作曲者", L"未知", L"正在播放",
        L"將音訊檔案放入 UnlimitedMusic，然後選擇重新整理。",
        L"缺少 Discx 解碼器。請重新安裝 Unlimited。",
        L"無法播放選取的歌曲。", L"Enter：瀏覽  •  Esc：返回",
        L"Enter：播放  •  空白鍵：暫停  •  Esc：返回",
        L"播放", L"暫停", L"上一首", L"下一首", L"停止", L"隨機", L"重複",
        L"關閉", L"全部", L"單曲", L"重新整理", L"返回", L"音量", L"正在掃描音樂庫…", L"首歌曲"
    }, {
        L"Utwory", L"Albumy", L"Wykonawcy", L"Kompozytorzy", L"Nieznany", L"Teraz odtwarzane",
        L"Dodaj pliki dźwiękowe do UnlimitedMusic i wybierz Odśwież.",
        L"Brakuje dekodera Discx. Zainstaluj Unlimited ponownie.",
        L"Nie można odtworzyć wybranego utworu.", L"Enter: Przeglądaj  •  Esc: Wróć",
        L"Enter: Odtwórz  •  Spacja: Wstrzymaj  •  Esc: Wróć",
        L"Odtwórz", L"Wstrzymaj", L"Poprzedni", L"Następny", L"Zatrzymaj", L"Losowo", L"Powtarzaj",
        L"Nie", L"Wszystkie", L"Jeden", L"Odśwież", L"Wróć", L"Głośność", L"Skanowanie biblioteki…", L"utw."
    }, {
        L"Kappaleet", L"Albumit", L"Esittäjät", L"Säveltäjät", L"Tuntematon", L"Nyt soi",
        L"Lisää äänitiedostot UnlimitedMusic-kansioon ja valitse Päivitä.",
        L"Discx-dekooderi puuttuu. Asenna Unlimited uudelleen.",
        L"Valittua kappaletta ei voitu toistaa.", L"Enter: Selaa  •  Esc: Takaisin",
        L"Enter: Toista  •  Välilyönti: Tauko  •  Esc: Takaisin",
        L"Toista", L"Tauko", L"Edellinen", L"Seuraava", L"Pysäytä", L"Satunnainen", L"Toisto",
        L"Pois", L"Kaikki", L"Yksi", L"Päivitä", L"Takaisin", L"Äänenvoimakkuus", L"Luetaan musiikkikirjastoa…", L"kpl"
    }};
    static_assert(std::size(labels) == std::size(kControlText));
    return labels[ControlLanguage()];
}

#include "discx_playlists.inc"

static const wchar_t* DiscGroupTag(const unlimited_discx::Track& track) {
    switch (g_discxFacet) {
    case DiscFacet::Albums: return track.metadata.album;
    case DiscFacet::Artists: return track.metadata.artist;
    case DiscFacet::Composers: return track.metadata.composer;
    default: return L"";
    }
}

static int CompareDiscText(const wchar_t* a, const wchar_t* b) {
    return CompareStringOrdinal(a, -1, b, -1, TRUE) - CSTR_EQUAL;
}

struct DiscAlbumOrder {
    bool operator()(const std::wstring& left, const std::wstring& right) const {
        return CompareDiscText(left.c_str(), right.c_str()) < 0;
    }
};

struct DiscAlbum {
    std::wstring artist;
    unsigned tracks = 0;
    std::shared_ptr<unlimited_discx::ArtworkSources> sources;
};

static std::map<std::wstring, DiscAlbum, DiscAlbumOrder> g_discxAlbums;

static void BuildDiscAlbums() {
    g_discxAlbums.clear();
    if (!g_discxCatalog.tracks) return;
    for (const auto& track : *g_discxCatalog.tracks) {
        auto& album = g_discxAlbums[track.metadata.album];
        if (!album.tracks) album.artist = track.metadata.artist;
        else if (CompareDiscText(album.artist.c_str(), track.metadata.artist)) album.artist.clear();
        ++album.tracks;
        if (!track.hasArtwork || !track.metadata.album[0]) continue;
        if (!album.sources) album.sources = std::make_shared<unlimited_discx::ArtworkSources>();
        album.sources->push_back(track.path);
    }
}

static const DiscAlbum* DiscFindAlbum(const std::wstring& name) {
    const auto found = g_discxAlbums.find(name);
    return found == g_discxAlbums.end() ? nullptr : &found->second;
}

static bool DiscShowsGroups() { return g_discxFacet != DiscFacet::Songs && !g_discxInGroup; }
static bool DiscEditingList() { return g_discxFacet == DiscFacet::Lists && g_discxInGroup && g_discxList >= 0; }
static bool DiscLists() { return g_discxFacet == DiscFacet::Lists && !g_discxInGroup; }
static std::shared_ptr<const unlimited_discx::Tracks> DiscTrackSource() {
    return DiscEditingList() ? g_discxListTracks : g_discxCatalog.tracks;
}
static size_t DiscRows() { return DiscShowsGroups() ? g_discxGroups.size() : g_discxTracks.size(); }
static constexpr unsigned discRowsOnScreen = 4;
static bool g_discxReordering = false;

static void RebuildDiscRows() {
    g_discxTracks.clear();
    g_discxGroups.clear();
    g_discxRow = g_discxTop = 0;
    ++g_discxRevision;
    if (DiscLists()) {
        for (const auto& list : g_discxLists.lists) g_discxGroups.push_back(list.name);
        return;
    }
    if (DiscEditingList()) {
        static const unlimited_discx::Tracks empty;
        g_discxListTracks = unlimited_discx::ResolvePlaylist(g_discxLists.lists[g_discxList],
            g_discxCatalog.tracks ? *g_discxCatalog.tracks : empty);
        for (size_t i = 0; i < g_discxListTracks->size(); ++i) g_discxTracks.push_back(i);
        return;
    }
    if (!g_discxCatalog.tracks) return;
    const auto& tracks = *g_discxCatalog.tracks;
    if (DiscShowsGroups()) {
        if (g_discxFacet == DiscFacet::Albums) {
            for (const auto& entry : g_discxAlbums) g_discxGroups.push_back(entry.first);
            return;
        }
        for (const auto& track : tracks) g_discxGroups.emplace_back(DiscGroupTag(track));
        std::sort(g_discxGroups.begin(), g_discxGroups.end(),
            [](const auto& a, const auto& b) { return CompareDiscText(a.c_str(), b.c_str()) < 0; });
        const auto end = std::unique(g_discxGroups.begin(), g_discxGroups.end(),
            [](const auto& a, const auto& b) { return CompareDiscText(a.c_str(), b.c_str()) == 0; });
        g_discxGroups.erase(end, g_discxGroups.end());
        return;
    }
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (!g_discxInGroup || CompareDiscText(g_discxGroup.c_str(), DiscGroupTag(tracks[i])) == 0)
            g_discxTracks.push_back(i);
    }
    std::stable_sort(g_discxTracks.begin(), g_discxTracks.end(), [&](size_t a, size_t b) {
        const auto& left = tracks[a].metadata;
        const auto& right = tracks[b].metadata;
        if (g_discxInGroup && g_discxFacet == DiscFacet::Albums) {
            const auto l = tracks[a].number, r = tracks[b].number;
            const auto ld = l.disc ? l.disc : 1u, rd = r.disc ? r.disc : 1u;
            if (ld != rd) return ld < rd;
            const auto lt = l.track ? l.track : UINT_MAX, rt = r.track ? r.track : UINT_MAX;
            if (lt != rt) return lt < rt;
        }
        int order = CompareDiscText(left.title, right.title);
        if (!order) order = CompareDiscText(left.artist, right.artist);
        if (!order) order = CompareDiscText(tracks[a].path.c_str(), tracks[b].path.c_str());
        return order < 0;
    });
}

static void DiscSetFacet(DiscFacet facet) {
    g_discxReordering = false;
    if (facet == DiscFacet::Lists && g_discxAdding) {
        g_discxAdding = false;
        g_discxFacet = facet;
        g_discxInGroup = true;
        g_discxGroup = g_discxLists.lists[g_discxList].name;
        g_discxActionFocus = -1;
        RebuildDiscRows();
        return;
    }
    g_discxFacet = facet;
    g_discxInGroup = false;
    if (!g_discxAdding) g_discxList = -1;
    g_discxActionFocus = -1;
    g_discxConfirmDelete = false;
    RebuildDiscRows();
}

static void DiscSetRow(ptrdiff_t row) {
    const auto length = DiscRows();
    if (!length) return;
    const auto index = static_cast<size_t>(std::clamp<ptrdiff_t>(row, 0, length - 1));
    if (index == g_discxRow) return;
    g_discxRow = index;
    g_discxConfirmDelete = false;
    if (index < g_discxTop) g_discxTop = index;
    if (index >= g_discxTop + discRowsOnScreen) g_discxTop = index + 1 - discRowsOnScreen;
    ++g_discxRevision;
}

static void DiscChooseRow() {
    if (g_discxRow >= DiscRows()) return;
    if (DiscShowsGroups()) {
        if (DiscLists()) g_discxList = static_cast<int>(g_discxRow);
        g_discxGroup = g_discxGroups[g_discxRow];
        g_discxInGroup = true;
        RebuildDiscRows();
    } else if (const auto tracks = DiscTrackSource()) {
        const auto index = g_discxTracks[g_discxRow];
        if (!g_discxAdding) {
            if (unlimited_discx::Play(tracks, g_discxTracks, index))
                g_discxPlayingList = DiscEditingList() ? g_discxList : -1;
            return;
        }
        auto edited = g_discxLists;
        auto& entries = edited.lists[g_discxList].entries;
        const auto key = unlimited_discx::TrackKey((*tracks)[index]);
        if (std::none_of(entries.begin(), entries.end(), [&](const auto& row) {
            return CompareDiscText(row.relativePath.c_str(), key.c_str()) == 0;
        })) {
            entries.push_back({key, unlimited_discx::Placement::Both});
            if (SaveDiscLists(std::move(edited)) && g_discxList == g_discxPlayingList)
                unlimited_discx::RefreshPlayingList(unlimited_discx::ResolvePlaylist(g_discxLists.lists[g_discxList], *tracks));
        }
    }
}

static void DiscChangePlacement(int delta) {
    if (!DiscEditingList() || g_discxRow >= DiscRows()) return;
    auto edited = g_discxLists;
    auto& mode = edited.lists[g_discxList].entries[g_discxRow].placement;
    mode = static_cast<unlimited_discx::Placement>((static_cast<int>(mode) + delta + 4) % 4);
    const auto keep = g_discxRow;
    if (SaveDiscLists(std::move(edited))) {
        RebuildDiscRows();
        DiscSetRow(keep);
        if (g_discxList == g_discxPlayingList) unlimited_discx::RefreshPlayingList(g_discxListTracks);
    }
}

static void DiscCommitName() {
    const auto first = g_discxName.find_first_not_of(L" ");
    if (first == std::wstring::npos) return;
    const auto name = g_discxName.substr(first, g_discxName.find_last_not_of(L" ") - first + 1);
    auto edited = g_discxLists;
    if (g_discxRename) edited.lists[g_discxList].name = name;
    else edited.lists.push_back({name, {}});
    if (!SaveDiscLists(std::move(edited))) return;
    if (!g_discxRename) g_discxList = static_cast<int>(g_discxLists.lists.size()) - 1;
    g_discxNameEdit = false;
    g_discxFacet = DiscFacet::Lists;
    g_discxInGroup = true;
    g_discxGroup = name;
    g_discxActionFocus = -1;
    RebuildDiscRows();
}

enum class DiscEdit { Back, Open, Listen, Pick, Create, Add, Remove, Reorder, Up, Down, Rename, Delete, Startup };
static void DiscBack();

static std::vector<DiscEdit> DiscEdits() {
    if (g_discxReordering) return {DiscEdit::Reorder};
    if (g_discxAdding) return {DiscEdit::Back, DiscShowsGroups() ? DiscEdit::Open : DiscEdit::Pick};
    if (DiscLists()) return {DiscEdit::Back, DiscEdit::Open, DiscEdit::Create};
    if (!DiscEditingList()) return {DiscEdit::Back, DiscShowsGroups() ? DiscEdit::Open : DiscEdit::Listen};

    std::vector<DiscEdit> edits{DiscEdit::Back, DiscEdit::Add};
    if (DiscRows()) {
        edits.push_back(DiscEdit::Listen);
        edits.push_back(DiscEdit::Remove);
        if (DiscRows() > 1) edits.push_back(DiscEdit::Reorder);
    }
    edits.insert(edits.end(), {DiscEdit::Rename, DiscEdit::Startup, DiscEdit::Delete});
    return edits;
}

static void EditDiscList(DiscEdit action) {
    if (action == DiscEdit::Back) { DiscBack(); return; }
    if (action == DiscEdit::Open || action == DiscEdit::Listen || action == DiscEdit::Pick) {
        DiscChooseRow();
        return;
    }
    if (action == DiscEdit::Reorder) {
        if (DiscEditingList() && DiscRows() > 1) {
            g_discxReordering = !g_discxReordering;
            g_discxActionFocus = -1;
            ++g_discxRevision;
        }
        return;
    }
    if (action == DiscEdit::Create || action == DiscEdit::Rename) {
        g_discxRename = action == DiscEdit::Rename;
        if (g_discxRename && !DiscEditingList()) return;
        g_discxNameEdit = true;
        g_discxNameSelected = true;
        g_discxName = g_discxRename ? g_discxLists.lists[g_discxList].name
            : std::wstring(DiscListStrings().lists) + L" " + std::to_wstring(g_discxLists.lists.size() + 1);
        ++g_discxRevision;
        return;
    }
    if (!DiscEditingList()) return;
    if (action == DiscEdit::Add) {
        g_discxAdding = true;
        DiscSetFacet(DiscFacet::Songs);
        return;
    }
    auto edited = g_discxLists;
    auto& entries = edited.lists[g_discxList].entries;
    size_t row = g_discxRow;
    if (action == DiscEdit::Startup) edited.startup = edited.startup == g_discxList ? -1 : g_discxList;
    else if (action == DiscEdit::Delete) {
        if (!g_discxConfirmDelete) { g_discxConfirmDelete = true; ++g_discxRevision; return; }
        edited.lists.erase(edited.lists.begin() + g_discxList);
        if (edited.startup == g_discxList) edited.startup = -1;
        else if (edited.startup > g_discxList) --edited.startup;
    } else {
        if (row >= entries.size()) return;
        if (action == DiscEdit::Remove) entries.erase(entries.begin() + row);
        else if (action == DiscEdit::Up && row) { std::swap(entries[row], entries[row - 1]); --row; }
        else if (action == DiscEdit::Down && row + 1 < entries.size()) { std::swap(entries[row], entries[row + 1]); ++row; }
        else return;
    }
    if (!SaveDiscLists(std::move(edited))) return;
    if (action == DiscEdit::Delete) {
        if (g_discxPlayingList == g_discxList) {
            g_discxPlayingList = -1;
            unlimited_discx::Stop();
        } else if (g_discxPlayingList > g_discxList) --g_discxPlayingList;
        DiscSetFacet(DiscFacet::Lists);
    } else {
        const auto top = g_discxTop;
        RebuildDiscRows();
        if (DiscRows() > discRowsOnScreen) g_discxTop = std::min(top, DiscRows() - discRowsOnScreen);
        // Rebuild starts at row zero. Force the selection update even when a track moved to zero.
        g_discxRow = DiscRows();
        DiscSetRow(row);
        if (!DiscRows()) g_discxRow = 0;
        if (action != DiscEdit::Startup && g_discxPlayingList == g_discxList)
            unlimited_discx::RefreshPlayingList(g_discxListTracks);
    }
}

static float NativeDiscGain(void* sound) {
    if (!sound) return 1.f;
    auto* data = At<uint8_t*>(static_cast<uint8_t*>(sound), 0x24);
    if (!data) return 1.f;
    const auto mode = At<int>(static_cast<uint8_t*>(sound), 0x70);
    const auto gain = At<float>(data, 0) * At<float>(data, mode == 1 ? 8 : 12);
    return std::isfinite(gain) ? gain : 1.f;
}

// Pathfinder is shared by licensed music and the interactive score. Keep its
// scene decisions, volume graph and events, and replace only the licensed output.
static thread_local bool g_muteDiscCarrier = false;

static int __cdecl Hook_DiscPathVolume(int track, int volume) {
    return ((int(__cdecl*)(int, int))0x82d560)(track, g_muteDiscCarrier ? 0 : volume);
}

static bool DiscLicensedBus(uint8_t* path) {
    const unsigned phase = At<unsigned>(path, 0x150);
    return At<int>(0x8f86fc) && phase <= 1 && (At<unsigned>(path, 0x114) & 0xc04) == 4 &&
           At<int>(path, 0x13c) == 0 && At<int>(path, 0x148) == 0 && At<int>(path, 0x60) != 3;
}

static void FASTCALL Hook_DiscProcessPathfinder(uint8_t* path, void*) {
    const auto process = (void(THISCALL*)(void*))0x4f6ea0;
    if (!unlimited_discx::Selected()) {
        process(path);
        return;
    }
    const bool previous = g_muteDiscCarrier;
    g_muteDiscCarrier = At<int>(path, 0x13c) == 0 && At<int>(path, 0x148) == 0;
    process(path);
    g_muteDiscCarrier = previous;

    // Read the logical bus on every update. PATH_volume only runs while the
    // silent stock track has a live voice, so it cannot clock Discx playback.
    const auto* movie = At<void*>(0x91cb10);
    const bool playingMovie = movie && ((bool(THISCALL*)(const void*))0x4df9d0)(movie);
    const auto* outputs = At<const unsigned*>(path, 0x10);
    if (!DiscLicensedBus(path) || !outputs || playingMovie ||
        NativeDiscGain(At<void*>(0x911fa8)) <= 0.f) {
        unlimited_discx::SetGameMix(0, 0);
        return;
    }
    const unsigned volume = (outputs[0] >> (At<unsigned>(path, 0x150) * 16)) & 0x7fff;
    const unsigned cutoff = (outputs[4] >> 16) & 0x7fff;
    unlimited_discx::SetGameMix((volume * 100 + 0x3fff) / 0x7fff, cutoff);
}

struct TraxPlaylist {
    unsigned mask, remaining, count;
    int last, current, order;
};

static void FASTCALL Hook_DiscUpdatePathfinder(uint8_t* path, void*, float elapsed) {
    const auto update = (void(THISCALL*)(void*, float))0x4e79a0;
    auto* sound = At<uint8_t*>(0x911fa8);
    auto* settings = sound ? At<uint8_t*>(sound, 0x24) : nullptr;
    if (!settings || !unlimited_discx::Selected()) {
        update(path, elapsed);
        return;
    }
    auto& mode = At<int>(settings, 0x2c);
    const auto originalMode = mode;
    mode = unlimited_discx::Enabled() ? 1 : 0;
    // A profile with every stock song disabled still has a licensed mix bus.
    // Supply a silent carrier for that audio context without changing its list.
    auto* playlists = reinterpret_cast<TraxPlaylist*>(0x8f2080);
    std::array<TraxPlaylist, 2> originals{};
    unsigned temporary = 0;
    for (unsigned i = 0; mode && i < originals.size(); ++i) {
        if (playlists[i].mask) continue;
        originals[i] = playlists[i];
        playlists[i].mask = playlists[i].remaining = playlists[i].count = 1;
        temporary |= 1u << i;
    }
    update(path, elapsed);
    // DMIX normally keys its inputs to the native stream's packet status.
    // Keep the licensed input active while our own stream supplies the music.
    if (mode && DiscLicensedBus(path)) {
        if (auto* inputs = At<unsigned*>(path, 0xc)) {
            inputs[6] = 0x7fff;
            inputs[7] = inputs[8] = 0;
        }
    }
    for (unsigned i = 0; i < originals.size(); ++i)
        if (temporary & (1u << i)) playlists[i] = originals[i];
    mode = originalMode;
}

static void FASTCALL Hook_DiscPathEvent(uint8_t* path, void*, const uint8_t* event) {
    const auto handle = (void(THISCALL*)(void*, const void*))0x4e7bc0;
    if (!unlimited_discx::Selected() || !event || *reinterpret_cast<const int*>(event + 0x14) != -1) {
        handle(path, event);
        return;
    }
    if (unlimited_discx::PlayingInGameMix()) unlimited_discx::Next();
}

static bool InstallDiscMusicRouting() {
    constexpr uintptr_t process = 0x899ba8, update = 0x899ba4;
    constexpr uintptr_t event = 0x4f88d7; // Pathfinder5 message handler pointer.
    if (At<uintptr_t>(process) != 0x4f6ea0 || At<uintptr_t>(update) != 0x4e79a0 ||
        At<uintptr_t>(event) != 0x4e7bc0 || !PatchCall(0x4f7040, (void*)Hook_DiscPathVolume, 0x82d560))
        return false;
    void* proc = (void*)Hook_DiscProcessPathfinder;
    void* tick = (void*)Hook_DiscUpdatePathfinder;
    void* skip = (void*)Hook_DiscPathEvent;
    WriteMem(process, &proc, sizeof(proc));
    WriteMem(update, &tick, sizeof(tick));
    WriteMem(event, &skip, sizeof(skip));
    return true;
}

static void ApplyDiscVolume() {
    const auto gain = std::clamp(NativeDiscGain(At<void*>(0x911fa8)), 0.f, 1.f);
    unlimited_discx::SetPreviewGain(g_discxOpen ? gain : -1.f);
    const auto percent = static_cast<int>(gain * 100.f + .5f);
    if (g_discxVolume != percent) {
        g_discxVolume = percent;
        ++g_discxRevision;
    }
}

extern "C" bool UnlimitedRestoreLegacyTrax();

static void UpdateDiscStartup() {
    using namespace unlimited_discx;
    const auto flow = *G::pGameFlowState;
    if (flow == 3 || flow == 6)
        SetContext(g_discxOpen ? Context::Preview : flow == 6 ? Context::Race : Context::Menu);
    if (flow != 3 || !g_discxWindow) return;
    auto* frontend = At<void*>(0x91cadc);
    const auto isTop = (bool(THISCALL*)(void*, const char*))0x516b90;
    if (!frontend || isTop(frontend, "MW_LS_Splash.fng") ||
        !(isTop(frontend, "MainMenu.fng") || isTop(frontend, "MainMenu_Sub.fng"))) return;
    static bool rotationChecked = false;
    if (!rotationChecked) rotationChecked = UnlimitedRestoreLegacyTrax();
    if (g_discxStartupComplete) return;
    if (Selected() || !g_discxRouteReady || !UsesDiscxAtStartup()) { g_discxStartupComplete = true; return; }
    const auto catalog = Library();
    if (!catalog.tracks) {
        if (!catalog.scanning) StartScan();
        return;
    }
    if (catalog.scanning) return;
    LoadDiscLists();
    auto tracks = catalog.tracks;
    const auto list = g_discxLists.startup;
    if (list >= 0) tracks = ResolvePlaylist(g_discxLists.lists[list], *catalog.tracks);
    std::vector<size_t> order;
    for (size_t i = 0; i < tracks->size(); ++i) if ((*tracks)[i].available) order.push_back(i);
    if (list < 0) std::sort(order.begin(), order.end(), [&](size_t l, size_t r) {
        return CompareDiscText((*tracks)[l].path.c_str(), (*tracks)[r].path.c_str()) < 0;
    });
    if (order.empty()) g_discxStartupComplete = true;
    else if (Play(tracks, order, order.front())) {
        g_discxStartupComplete = true;
        g_discxPlayingList = list;
    }
}

static constexpr size_t carouselReactsToInput = 0x57;
static constexpr size_t carouselMousePressed = 0x128;
static constexpr size_t carouselPreviousMessage = 0x138;
static constexpr size_t packageInputEnabled = 0x28;

static void UpdateDiscWindowAudio() {
    unlimited_discx::SetOutputActive(g_discxWindow && !g_discxClosing &&
        !IsIconic(g_discxWindow) && IsWindowVisible(g_discxWindow) && GameHasFocus());
}

static void __cdecl DrawNativeDiscCursor(int x, int y) {
    if (!g_discxOpen) reinterpret_cast<void(__cdecl*)(int, int)>(0x56fdb0)(x, y);
}

extern "C" bool UnlimitedScrollVideoOptions(int delta);

static LRESULT CALLBACK DiscWindowEvents(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
                                         UINT_PTR id, DWORD_PTR) {
    switch (message) {
    case WM_SYSCOMMAND:
        if ((wparam & 0xfff0) == SC_RESTORE && IsIconic(window)) {
            const auto result = DefSubclassProc(window, message, wparam, lparam);
            if (IsIconic(window)) return DefWindowProcW(window, message, wparam, lparam);
            return result;
        }
        break;
    case WM_ACTIVATEAPP:
    case WM_ACTIVATE:
    case WM_SIZE: {
        if ((message == WM_ACTIVATEAPP && !wparam) ||
            (message == WM_ACTIVATE && LOWORD(wparam) == WA_INACTIVE) ||
            (message == WM_SIZE && wparam == SIZE_MINIMIZED)) unlimited_discx::SetOutputActive(false);
        const auto result = DefSubclassProc(window, message, wparam, lparam);
        UpdateDiscWindowAudio();
        if (IsIconic(window) || !GameHasFocus()) {
            g_discxMouseDown = g_discxClicked = g_discxBackPending = false;
            g_discxWheel = 0;
            g_discxInput = {};
        }
        return result;
    }
    case WM_CLOSE:
        // The game may show a confirmation or otherwise keep the window alive.
        // Silence the ring while its close handler runs and stop when it is destroyed.
        if (!g_discxClosing) {
            g_discxClosing = true;
            UpdateDiscWindowAudio();
            const auto result = DefSubclassProc(window, message, wparam, lparam);
            if (g_discxWindow == window) {
                g_discxClosing = false;
                UpdateDiscWindowAudio();
            }
            return result;
        }
        break;
    case WM_DESTROY:
    case WM_NCDESTROY:
        if (g_discxWindow == window) {
            g_discxClosing = true;
            UpdateDiscWindowAudio();
            // The mixer and queue have process lifetime. A recreated window
            // must not turn a temporary output pause into a permanent Stop.
            if (message == WM_NCDESTROY) g_discxWindow = nullptr;
        }
        if (message == WM_NCDESTROY) RemoveWindowSubclass(window, DiscWindowEvents, id);
        break;
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        g_discxMouseDown = false;
        break;
    case WM_MOUSEWHEEL:
        if (g_discxOpen) {
            g_discxWheel += GET_WHEEL_DELTA_WPARAM(wparam);
            return 0;
        }
        if (UnlimitedScrollVideoOptions(GET_WHEEL_DELTA_WPARAM(wparam))) return 0;
        break;
    case WM_SETCURSOR:
        if (g_discxOpen && g_discxOwnsCursor && LOWORD(lparam) == HTCLIENT) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        if (g_discxOpen) {
            const POINT point{static_cast<short>(LOWORD(lparam)), static_cast<short>(HIWORD(lparam))};
            if (point.x != g_discxPointer.x || point.y != g_discxPointer.y) UnlimitedPadPrompts::NotifyKeyboard();
            g_discxPointer = point;
        }
        break;
    case WM_LBUTTONDOWN:
        UnlimitedPadPrompts::NotifyKeyboard();
        if (g_discxOpen) g_discxMouseDown = true;
        break;
    case WM_LBUTTONUP:
        if (g_discxOpen && g_discxMouseDown) {
            g_discxClick = {static_cast<short>(LOWORD(lparam)), static_cast<short>(HIWORD(lparam))};
            g_discxClicked = true;
        }
        g_discxMouseDown = false;
        break;
    case WM_KEYDOWN:
        if (!(lparam & (1L << 30))) UnlimitedPadPrompts::NotifyKeyboard();
        if (wparam == VK_RETURN && UnlimitedPadPrompts::HandleSplashEnter((lparam & (1L << 30)) != 0))
            return 0;
        if (g_discxOpen && wparam == VK_ESCAPE) {
            if ((lparam & (1L << 30)) == 0) g_discxInput.back = true;
            return 0;
        }
        break;
    case WM_CHAR:
        if (g_discxOpen && g_discxNameEdit) {
            if (g_discxNameSelected && (wparam == VK_BACK || (wparam >= 32 && wparam != 127))) {
                g_discxName.clear();
                g_discxNameSelected = false;
            }
            if (wparam == VK_BACK && !g_discxName.empty()) {
                const auto last = g_discxName.back();
                g_discxName.pop_back();
                if (last >= 0xdc00 && last <= 0xdfff && !g_discxName.empty() &&
                    g_discxName.back() >= 0xd800 && g_discxName.back() <= 0xdbff) g_discxName.pop_back();
            } else if (wparam >= 32 && wparam != 127 && g_discxName.size() < 64) {
                wchar_t result = static_cast<wchar_t>(wparam);
                if (!IsWindowUnicode(window) && wparam <= 0xff) {
                    const char input = static_cast<char>(wparam);
                    MultiByteToWideChar(CP_ACP, 0, &input, 1, &result, 1);
                }
                g_discxName.push_back(result);
            }
            ++g_discxRevision;
            return 0;
        }
        break;
    }
    // Deliver both mouse edges to the native window procedure. Navigation is
    // intercepted at the Options notification handler while the library owns it.
    return DefSubclassProc(window, message, wparam, lparam);
}

static void SetDiscGameWindow(HWND window) {
    if (window == g_discxWindow) return;
    if (g_discxWindow) RemoveWindowSubclass(g_discxWindow, DiscWindowEvents, 1);
    g_discxWindow = window && SetWindowSubclass(window, DiscWindowEvents, 1, 0) ? window : nullptr;
    g_discxClosing = false;
    UpdateDiscWindowAudio();
}

static bool OpenDiscScreen(void* owner) {
    if (*G::pGameFlowState != 3 || !Dev() || g_discxOpen || !g_discxWindow) return false;
    g_discxOpen = true;
    g_discxOpenedAt = GetTickCount64();
    if (g_discxOwnsCursor) SetCursor(nullptr);
    g_discxStartupComplete = true;
    LoadDiscLists();
    unlimited_discx::SetContext(unlimited_discx::Context::Preview);
    ApplyDiscVolume();
    g_discxOwner = owner;
    At<uint8_t>(static_cast<uint8_t*>(owner), carouselReactsToInput) = false;
    g_discxInput = {};
    g_discxMouseDown = g_discxClicked = g_discxBackPending = false;
    g_discxWheel = 0;
    ++g_discxRevision;
    PollPads();
    SyncInputState();
    const auto library = unlimited_discx::Library();
    if (!library.tracks) unlimited_discx::StartScan();
    return true;
}

static void ReleaseDiscArtwork();

static void CloseDiscScreen(bool restoreCarousel) {
    auto* owner = static_cast<uint8_t*>(g_discxOwner);
    if (restoreCarousel && owner) {
        // The library bypasses the stock Options exit animation. Discard any
        // deferred activation and restore the carousel's input state directly.
        for (size_t field = carouselPreviousMessage; field <= carouselPreviousMessage + 12; field += 4)
            At<uint32_t>(owner, field) = 0;
        At<uint8_t>(owner, carouselMousePressed) = false;
        At<uint8_t>(owner, carouselReactsToInput) = true;

        // The FNG button runs SetInputProcessing(false) before its notification
        // reaches the carousel. Our library owns the matching input handoff.
        auto* frontend = At<void*>(0x91cadc);
        const auto* name = At<const char*>(owner, 0x10);
        using FindPackage = uint8_t*(THISCALL*)(void*, const char*);
        if (auto* package = frontend && name ? ((FindPackage)0x516af0)(frontend, name) : nullptr)
            At<uint8_t>(package, packageInputEnabled) = true;
    }
    g_discxOpen = false;
    g_discxNameEdit = g_discxConfirmDelete = g_discxReordering = false;
    g_discxActionFocus = -1;
    unlimited_discx::SetContext(*G::pGameFlowState == 6 ? unlimited_discx::Context::Race : unlimited_discx::Context::Menu);
    unlimited_discx::SetPreviewGain(-1.f);
    g_discxOwner = nullptr;
    g_discxInput = {};
    g_discxMouseDown = g_discxClicked = g_discxBackPending = false;
    g_discxWheel = 0;
    if (g_discxTextLayer) { g_discxTextLayer->Release(); g_discxTextLayer = nullptr; }
    ReleaseDiscArtwork();
}

static bool RouteDiscMenuMessage(void* owner, uint32_t msg) {
    if (!g_discxOpen || owner != g_discxOwner) return false;
    switch (msg) {
    case 0x911ab364: g_discxInput.back = true; return true;
    case 0x406415e3: // Accept
    case 0xb5af2461: // Start
        g_discxInput.accept = true;
        return true;
    case 0x72619778: g_discxInput.up = true; return true;
    case 0x911c0a4b: g_discxInput.down = true; return true;
    case 0x9120409e: g_discxInput.left = true; return true;
    case 0xb5971bf1: g_discxInput.right = true; return true;
    case G::BUTTON_PRESSED:
    case 0xf459b307: // Mouse press and release belong to the library window.
    case 0x7eabca56:
    case 0x936a6a7f: // Icon release generated from the native mouse update.
    case 0xc12e9e27:
    case 0xc2f8fcc8:
    case 0xebfcda65:
        return true;
    default: return false;
    }
}

struct DiscArtTexture {
    std::shared_ptr<const unlimited_discx::AlbumArt> picture;
    IDirect3DTexture9* texture = nullptr;
    unsigned used = 0;
};

static std::array<DiscArtTexture, 8> g_discxArtworkTextures;
static unsigned g_discxArtFrame = 0;

static void ReleaseDiscArtwork() {
    for (auto& entry : g_discxArtworkTextures) {
        if (entry.texture) entry.texture->Release();
        entry = {};
    }
}

struct DiscBox {
    float x, y, w, h;
    bool Hits(float mx, float my) const { return mx >= x && mx < x + w && my >= y && my < y + h; }
};
struct DiscViewport {
    float width, height;
};

static DiscViewport DiscClientViewport() {
    RECT rect{};
    if (!g_discxWindow || IsIconic(g_discxWindow) || !GetClientRect(g_discxWindow, &rect)) return {};
    return {static_cast<float>(rect.right - rect.left), static_cast<float>(rect.bottom - rect.top)};
}

static float g_discxRenderX = 1.f, g_discxRenderY = 1.f;

static DWORD DiscOpacity(DWORD color, float amount) {
    return (static_cast<DWORD>(float(color >> 24) * amount + .5f) << 24) | (color & 0xffffff);
}

static void DiscRect(float x, float y, float w, float h, DWORD color) {
    UIRect(x * g_discxRenderX, y * g_discxRenderY, w * g_discxRenderX, h * g_discxRenderY, color);
}

static void DrawDiscVertices(D3DPRIMITIVETYPE type, unsigned primitiveCount, UIV* vertices, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        auto& vertex = vertices[i];
        vertex.x = (vertex.x + .5f) * g_discxRenderX - .5f;
        vertex.y = (vertex.y + .5f) * g_discxRenderY - .5f;
    }
    Dev()->DrawPrimitiveUP(type, primitiveCount, vertices, sizeof(UIV));
}

struct DiscLayout {
    float scale;
    DiscBox panel, seek, volume;
    bool albumView, compact;
    static constexpr int firstRow = 230, lastRowBottom = 666;
    int RowStep() const { return compact && albumView ? 88 : 110; }
    int RowTop() const { return compact && albumView ? 315 : firstRow; }
    int RowHeight() const { return RowStep() - 4; }
    int HeadingTop() const { return RowTop() - 42; }
    int CoverTop() const { return compact ? 186 : firstRow; }
    int CoverSize() const { return compact ? 86 : 372; }
    static constexpr int firstTab = 100, tabStep = 259, tabWidth = 252;
    static constexpr int firstButton = 44, buttonStep = 168, buttonWidth = 160;
    static constexpr int transportButtons = 7;

    int RowLeft() const { return albumView && !compact ? 486 : 44; }
    DiscBox Tab(int i) const { return Box(firstTab + tabStep * i, 128, tabWidth, 47); }
    DiscBox TabStep(bool forward) const { return Box(forward ? 1398 : 44, 128, 48, 47); }
    int RowY(int i) const { return RowTop() + RowStep() * i; }
    DiscBox Row(int i) const { return Box(RowLeft(), RowY(i), 1410 - RowLeft(), RowHeight()); }
    DiscBox Edit(int i, int count) const {
        const int step = std::min(250, 1402 / count);
        return Box(44 + step * i, 806, step - 4, 53);
    }
    DiscBox Place(int i, bool forward) const {
        return Box(forward ? 1354 : 1061, RowY(i) + (RowHeight() - 46) / 2, 48, 46);
    }
    DiscBox ScrollStep(bool forward) const { return Box(1421, forward ? lastRowBottom - 30 : RowTop(), 25, 30); }
    DiscBox Button(int i) const { return Box(firstButton + i * buttonStep, 749, buttonWidth, 42); }
    DiscBox Box(float x, float y, float w, float h) const {
        return {panel.x + x * scale, panel.y + y * scale, w * scale, h * scale};
    }
};

static DiscLayout DiscScreenLayout(float width, float height) {
    const float margin = std::clamp(std::min(width, height) * .038f, 8.f, 52.f);
    const float scale = std::max(0.f, std::min((width - margin * 2) / 1500.f, (height - margin * 2) / 900.f));
    const bool compact = width < 1050.f || width < height * 1.37f;
    DiscLayout layout{scale, {(width - 1500 * scale) * .5f, (height - 900 * scale) * .5f, 1500 * scale, 900 * scale},
                      {}, {}, g_discxFacet == DiscFacet::Albums, compact};
    layout.seek = layout.Box(44, 728, 1402, 20);
    layout.volume = layout.Box(1229, 754, 217, 31);
    return layout;
}

static bool DiscMouse(const DiscViewport& area, float& x, float& y) {
    POINT point{};
    if (!GameHasFocus() || !GetCursorPos(&point) || !ScreenToClient(g_discxWindow, &point)) return false;
    x = static_cast<float>(point.x);
    y = static_cast<float>(point.y);
    return x >= 0 && x < area.width && y >= 0 && y < area.height;
}

static void DiscAction(int action, const unlimited_discx::Playback& now) {
    switch (action) {
    case 0: unlimited_discx::Previous(); break;
    case 1:
        if (now.playing) unlimited_discx::Pause();
        else if (!DiscShowsGroups() && !g_discxAdding) DiscChooseRow();
        break;
    case 2: unlimited_discx::Next(); break;
    case 3: unlimited_discx::Stop(); break;
    case 4:
        g_discxShuffle = !g_discxShuffle;
        unlimited_discx::SetShuffle(g_discxShuffle);
        ++g_discxRevision;
        break;
    case 5:
        g_discxRepeat = static_cast<unlimited_discx::Repeat>((static_cast<int>(g_discxRepeat) + 1) % 3);
        unlimited_discx::SetRepeat(g_discxRepeat);
        ++g_discxRevision;
        break;
    case 6: unlimited_discx::StartScan(); break;
    }
}

static void DiscBack() {
    if (g_discxNameEdit) {
        g_discxNameEdit = false;
        ++g_discxRevision;
    } else if (g_discxReordering) EditDiscList(DiscEdit::Reorder);
    else if (g_discxAdding) DiscSetFacet(DiscFacet::Lists);
    else if (g_discxInGroup) {
        const auto album = g_discxFacet == DiscFacet::Albums ? DiscFindAlbum(g_discxGroup) : nullptr;
        if (album) {
            const auto selected = g_discxAlbums.find(g_discxGroup);
            const auto index = std::distance(g_discxAlbums.begin(), selected);
            DiscSetFacet(DiscFacet::Albums);
            DiscSetRow(index);
        } else DiscSetFacet(g_discxFacet);
    } else CloseDiscScreen(true);
}

static void UpdateDiscScreen(const DiscLayout& layout, const unlimited_discx::Playback& now) {
    const auto catalog = unlimited_discx::Library();
    if (catalog.tracks != g_discxCatalog.tracks || catalog.scanning != g_discxCatalog.scanning ||
        catalog.errors != g_discxCatalog.errors || catalog.codecAvailable != g_discxCatalog.codecAvailable) {
        const bool updated = catalog.tracks != g_discxCatalog.tracks;
        g_discxCatalog = catalog;
        if (updated) {
            BuildDiscAlbums();
            RebuildDiscRows();
        }
        else ++g_discxRevision;
    }
    std::array<WORD, std::size(g_padPrev)> previousPads{};
    std::copy(std::begin(g_padPrev), std::end(g_padPrev), previousPads.begin());
    PollPads();
    auto input = g_discxInput;
    g_discxInput = {};
    const auto direct = ReadMenuInput();
    input.up |= direct.up; input.down |= direct.down;
    input.left |= direct.left; input.right |= direct.right;
    input.accept |= direct.accept; input.back |= direct.back;
    input.clear = direct.clear;
    WORD pressed = 0;
    for (size_t i = 0; i < previousPads.size(); ++i)
        pressed |= g_padNow[i].Gamepad.wButtons & ~previousPads[i];
    if (input.back || g_discxBackPending) {
        const bool backHeld = KeyDown(VK_ESCAPE) || std::any_of(std::begin(g_padNow), std::end(g_padNow),
            [](const XINPUT_STATE& pad) { return (pad.Gamepad.wButtons & XINPUT_GAMEPAD_B) != 0; });
        // Let the native event queue drain before handing it the next Back press.
        if (g_discxBackPending && !input.back && !backHeld) {
            g_discxBackPending = false;
            DiscBack();
        }
        else g_discxBackPending = true;
        return;
    }
    if (g_discxNameEdit) {
        if (input.accept) DiscCommitName();
        if (!g_discxClicked) return;
        g_discxClicked = false;
        const float x = static_cast<float>(g_discxClick.x), y = static_cast<float>(g_discxClick.y);
        if (layout.Box(455, 479, 274, 45).Hits(x, y)) DiscBack();
        if (layout.Box(771, 479, 274, 45).Hits(x, y)) DiscCommitName();
        return;
    }
    const auto actions = DiscEdits();
    const int actionCount = static_cast<int>(actions.size());
    const int focusCount = actionCount + layout.transportButtons;
    const int direction = int(input.down) - int(input.up);
    const int wheelSteps = g_discxWheel / WHEEL_DELTA;
    g_discxWheel %= WHEEL_DELTA;
    const auto stepFacet = [](int delta) {
        DiscSetFacet(static_cast<DiscFacet>((static_cast<int>(g_discxFacet) + delta + 5) % 5));
    };
    if (g_discxActionFocus >= focusCount) {
        g_discxActionFocus = -1;
        ++g_discxRevision;
    }
    if (g_discxReordering) {
        if (input.accept) {
            EditDiscList(DiscEdit::Reorder);
            g_discxClicked = false;
            return;
        }
        if (direction) EditDiscList(direction < 0 ? DiscEdit::Up : DiscEdit::Down);
    } else {
        if (KeyPressed(VK_TAB) || (pressed & XINPUT_GAMEPAD_Y)) {
            g_discxActionFocus = g_discxActionFocus < 0 ? 0 : g_discxActionFocus < actionCount ? actionCount : -1;
            ++g_discxRevision;
        }
        if (g_discxActionFocus >= 0) {
            const int delta = int(input.down || input.right) - int(input.up || input.left);
            if (delta) {
                g_discxActionFocus = (g_discxActionFocus + delta + focusCount) % focusCount;
                ++g_discxRevision;
            }
            if (input.accept) {
                if (g_discxActionFocus >= actionCount) DiscAction(g_discxActionFocus - actionCount, now);
                else {
                    const auto action = actions[g_discxActionFocus];
                    g_discxActionFocus = -1;
                    ++g_discxRevision;
                    EditDiscList(action);
                }
                return;
            }
        } else {
            const bool previousTab = (pressed & XINPUT_GAMEPAD_LEFT_SHOULDER) || KeyPressed(VK_OEM_4);
            const bool nextTab = (pressed & XINPUT_GAMEPAD_RIGHT_SHOULDER) || KeyPressed(VK_OEM_6);
            const int horizontal = int(input.right) - int(input.left);
            if (previousTab != nextTab) { stepFacet(nextTab ? 1 : -1); return; }
            if (horizontal) {
                if (DiscEditingList()) DiscChangePlacement(horizontal);
                else { stepFacet(horizontal); return; }
            }
            const int delta = direction - 3 * wheelSteps +
                int(discRowsOnScreen) * (int(KeyPressed(VK_NEXT)) - int(KeyPressed(VK_PRIOR)));
            if (delta) DiscSetRow(static_cast<ptrdiff_t>(g_discxRow) + delta);
            if (input.accept) { DiscChooseRow(); return; }
            if (input.clear) {
                if (DiscEditingList()) EditDiscList(DiscEdit::Remove);
                else DiscAction(3, now);
                return;
            }
            if (KeyPressed('1') && DiscEditingList() && DiscRows() > 1) {
                EditDiscList(DiscEdit::Reorder);
                g_discxClicked = false;
                return;
            }
        }
        if (KeyPressed(VK_SPACE)) DiscAction(1, now);
        if (KeyPressed('S')) DiscAction(4, now);
        if (KeyPressed('R')) DiscAction(5, now);
        if (KeyPressed(VK_F5)) DiscAction(6, now);
    }

    if (!g_discxClicked) return;
    g_discxClicked = false;
    const float x = static_cast<float>(g_discxClick.x), y = static_cast<float>(g_discxClick.y);
    for (int i = 0; i < actionCount; ++i) {
        if (layout.Edit(i, actionCount).Hits(x, y)) {
            g_discxActionFocus = -1;
            ++g_discxRevision;
            EditDiscList(actions[i]);
            return;
        }
    }
    if (g_discxReordering) {
        const auto visible = static_cast<int>(g_discxRow - g_discxTop);
        if (layout.Place(visible, false).Hits(x, y)) EditDiscList(DiscEdit::Up);
        else if (layout.Place(visible, true).Hits(x, y)) EditDiscList(DiscEdit::Down);
        return;
    }
    if (layout.TabStep(false).Hits(x, y)) { stepFacet(-1); return; }
    if (layout.TabStep(true).Hits(x, y)) { stepFacet(1); return; }
    for (int i = 0; i < 5; ++i) if (layout.Tab(i).Hits(x, y)) { DiscSetFacet(static_cast<DiscFacet>(i)); return; }
    if (DiscRows() > discRowsOnScreen) {
        if (layout.ScrollStep(false).Hits(x, y)) { DiscSetRow(static_cast<ptrdiff_t>(g_discxRow) - 1); return; }
        if (layout.ScrollStep(true).Hits(x, y)) { DiscSetRow(static_cast<ptrdiff_t>(g_discxRow) + 1); return; }
    }
    for (unsigned i = 0; i < discRowsOnScreen; ++i) {
        if (layout.Row(i).Hits(x, y) && g_discxTop + i < DiscRows()) {
            if (g_discxActionFocus >= 0) ++g_discxRevision;
            g_discxActionFocus = -1;
            DiscSetRow(g_discxTop + i);
            if (DiscEditingList() && layout.Place(i, false).Hits(x, y)) DiscChangePlacement(-1);
            else if (DiscEditingList() && layout.Place(i, true).Hits(x, y)) DiscChangePlacement(1);
            else if (DiscShowsGroups() || g_discxAdding) DiscChooseRow();
            return;
        }
    }
    if (layout.seek.Hits(x, y) && now.playing && now.duration > 0)
        unlimited_discx::Seek(now.duration * (x - layout.seek.x) / layout.seek.w);
    for (int i = 0; i < layout.transportButtons; ++i)
        if (layout.Button(i).Hits(x, y)) { DiscAction(i, now); return; }
}

struct DiscTextSurface {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    HFONT normal = nullptr, bold = nullptr, title = nullptr, number = nullptr;
    uint32_t* bits = nullptr;
    int width = 0, height = 0;
    float factor = 1.f;

    HFONT trackTitle = nullptr, prompt = nullptr, albumTitle = nullptr, small = nullptr;

    DiscTextSurface(int w, int h) : width(w), height(h), factor(w / 1500.f) {
        dc = CreateCompatibleDC(nullptr);
        if (!dc) return;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* buffer = nullptr;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &buffer, nullptr, 0);
        if (!bitmap || !buffer) return;
        bits = static_cast<uint32_t*>(buffer);
        previous = SelectObject(dc, bitmap);
        memset(bits, 0, size_t(width) * height * 4);
        SetBkMode(dc, TRANSPARENT);
        normal = MakeFont(20, FW_NORMAL);
        bold = MakeFont(22, FW_BOLD);
        title = MakeFont(69, FW_HEAVY, L"Arial Black", true);
        number = MakeFont(42, FW_HEAVY, L"Bahnschrift", true);
        trackTitle = MakeFont(27, FW_BOLD);
        albumTitle = MakeFont(27, FW_HEAVY);
        small = MakeFont(17, FW_SEMIBOLD);
        prompt = MakeFont(18, FW_BOLD, L"Segoe UI Symbol");
    }

    ~DiscTextSurface() {
        if (previous) SelectObject(dc, previous);
        if (bitmap) DeleteObject(bitmap);
        if (title) DeleteObject(title);
        if (number) DeleteObject(number);
        if (trackTitle) DeleteObject(trackTitle);
        if (albumTitle) DeleteObject(albumTitle);
        if (small) DeleteObject(small);
        if (prompt) DeleteObject(prompt);
        if (bold) DeleteObject(bold);
        if (normal) DeleteObject(normal);
        if (dc) DeleteDC(dc);
    }

    HFONT MakeFont(int size, int weight, const wchar_t* preferred = nullptr, bool italic = false) const {
        const auto language = ControlLanguage();
        const auto* face = preferred ? preferred : language == 8 ? L"Malgun Gothic" :
                           language == 9 ? L"Microsoft JhengHei" : L"Segoe UI";
        return CreateFontW(-std::max(7, static_cast<int>(size * factor)), 0, 0, 0, weight, italic, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    }

    void Label(int x, int y, int w, int h, const wchar_t* text, DWORD color,
               HFONT font = nullptr, UINT align = DT_LEFT) const {
        if (!text || !*text || !bits) return;
        RECT rect{LONG(x * factor), LONG(y * factor), LONG((x + w) * factor), LONG((y + h) * factor)};
        SetTextColor(dc, RGB((color >> 16) & 255, (color >> 8) & 255, color & 255));
        const auto old = SelectObject(dc, font ? font : normal);
        DrawTextW(dc, text, -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX | align);
        SelectObject(dc, old);
    }

    void WrappedLabel(int x, int y, int w, int h, const wchar_t* text, DWORD color,
                      HFONT font, bool center) const {
        const int flags = DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX | (center ? DT_CENTER : DT_LEFT);
        RECT box{LONG(x * factor), LONG(y * factor), LONG((x + w) * factor), LONG((y + h) * factor)};
        const auto old = SelectObject(dc, font);
        SetTextColor(dc, RGB((color >> 16) & 255, (color >> 8) & 255, color & 255));
        auto measure = box;
        int measured = DrawTextW(dc, text, -1, &measure, flags | DT_CALCRECT);
        if ((measured > box.bottom - box.top || measure.right > box.right) && font != small) {
            SelectObject(dc, small);
            measure = box;
            measured = DrawTextW(dc, text, -1, &measure, flags | DT_CALCRECT);
        }
        if (center && measured > 0 && measured < box.bottom - box.top)
            box.top += (box.bottom - box.top - measured) / 2;
        if (measured > box.bottom - box.top || measure.right > box.right)
            DrawTextW(dc, text, -1, &box, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX |
                (center ? DT_CENTER : DT_LEFT));
        else DrawTextW(dc, text, -1, &box, flags);
        SelectObject(dc, old);
    }

    bool Upload() {
        if (!bits) return false;
        GdiFlush();
        if (g_discxTextLayer) {
            D3DSURFACE_DESC desc{};
            if (FAILED(g_discxTextLayer->GetLevelDesc(0, &desc)) || desc.Width != unsigned(width) || desc.Height != unsigned(height)) {
                g_discxTextLayer->Release();
                g_discxTextLayer = nullptr;
            }
        }
        if (!g_discxTextLayer && FAILED(Dev()->CreateTexture(width, height, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8,
                                                          D3DPOOL_DEFAULT, &g_discxTextLayer, nullptr))) return false;
        D3DLOCKED_RECT surface{};
        if (FAILED(g_discxTextLayer->LockRect(0, &surface, nullptr, D3DLOCK_DISCARD))) return false;
        for (int y = 0; y < height; ++y) {
            const auto* source = bits + y * width;
            auto* dest = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(surface.pBits) + y * surface.Pitch);
            for (int x = 0; x < width; ++x) {
                // Preserve the submitted RGB and coverage on a transparent DIB.
                const auto rgb = source[x] & 0xffffff;
                const auto alpha = std::max({rgb & 255, (rgb >> 8) & 255, (rgb >> 16) & 255});
                dest[x] = (alpha << 24) | rgb;
            }
        }
        return SUCCEEDED(g_discxTextLayer->UnlockRect(0));
    }
};

static const wchar_t* DiscKnown(const wchar_t* value) {
    return value && *value ? value : DiscStrings().unknown;
}

static std::wstring DiscTime(double total) {
    const unsigned seconds = static_cast<unsigned>(std::clamp(total, 0., 864000.));
    wchar_t value[24]{};
    swprintf(value, std::size(value), L"%u:%02u", seconds / 60, seconds % 60);
    return value;
}

static void DiscStripes(const DiscBox& area, float scale, DWORD color) {
    const float pitch = 27 * scale, stroke = 9 * scale;
    const float right = area.x + area.w, bottom = area.y + area.h;
    // Clip each stripe against the panel edges, keeping its angle at the sides.
    struct Point { float x, y; };
    const auto clip = [](std::array<Point, 8>& polygon, int count, float edge, bool keepRight) {
        if (!count) return 0;
        const auto inside = [&](Point p) { return keepRight ? p.x >= edge : p.x <= edge; };
        std::array<Point, 8> result{};
        int size = 0;
        auto previous = polygon[count - 1];
        for (int i = 0; i < count; ++i) {
            const auto point = polygon[i];
            if (inside(previous) != inside(point)) {
                const float t = (edge - previous.x) / (point.x - previous.x);
                result[size++] = {edge, previous.y + t * (point.y - previous.y)};
            }
            if (inside(point)) result[size++] = point;
            previous = point;
        }
        polygon = result;
        return size;
    };
    std::array<UIV, 660> vertices;
    unsigned count = 0;
    // The phase is shared between rows, so the hatching continues across gaps.
    const float first = std::floor((area.x + area.y) / pitch) * pitch - bottom;
    for (float x = first; x < right && count + 12 <= vertices.size(); x += pitch) {
        std::array<Point, 8> polygon{{{x + area.h, area.y}, {x + area.h + stroke, area.y},
                                     {x + stroke, bottom}, {x, bottom}}};
        const int leftCount = clip(polygon, 4, area.x, true);
        const int size = clip(polygon, leftCount, right, false);
        for (int i = 1; i + 1 < size; ++i)
            for (const auto& point : {polygon[0], polygon[i], polygon[i + 1]})
                vertices[count++] = {point.x, point.y, 0, 1, color, 0, 0};
    }
    if (!count) return;
    auto* device = Dev();
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    DrawDiscVertices(D3DPT_TRIANGLELIST, count / 3, vertices.data(), count);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
}

struct DiscNavigationText {
    const wchar_t *open, *listen, *reorder, *done, *actions;
};

static const DiscNavigationText& DiscNavigationStrings() {
    static constexpr DiscNavigationText labels[]{
        {L"Browse", L"Listen", L"Reorder", L"Done", L"Actions"},
        {L"Ouvrir", L"Écouter", L"Réordonner", L"Terminé", L"Actions"},
        {L"Öffnen", L"Anhören", L"Sortieren", L"Fertig", L"Aktionen"},
        {L"Apri", L"Ascolta", L"Riordina", L"Fine", L"Azioni"},
        {L"Abrir", L"Escuchar", L"Reordenar", L"Hecho", L"Acciones"},
        {L"Openen", L"Luisteren", L"Herschikken", L"Gereed", L"Acties"},
        {L"Öppna", L"Lyssna", L"Ändra ordning", L"Klar", L"Åtgärder"},
        {L"Åbn", L"Lyt", L"Omarranger", L"Færdig", L"Handlinger"},
        {L"열기", L"듣기", L"순서 변경", L"완료", L"작업"},
        {L"開啟", L"試聽", L"重新排序", L"完成", L"操作"},
        {L"Otwórz", L"Odsłuchaj", L"Zmień kolejność", L"Gotowe", L"Działania"},
        {L"Avaa", L"Kuuntele", L"Järjestä", L"Valmis", L"Toiminnot"},
    };
    static_assert(std::size(labels) == std::size(kControlText));
    return labels[ControlLanguage()];
}

struct DiscPromptText {
    const wchar_t *accept, *back, *remove, *actions, *previous, *next;
};

static DiscPromptText DiscPrompts(UnlimitedPadPrompts::Style style) {
    using UnlimitedPadPrompts::Style;
    if (style == Style::PlayStation) return {L"×", L"○", L"□", L"△", L"L1", L"R1"};
    if (style == Style::Xbox) return {L"A", L"B", L"X", L"Y", L"LB", L"RB"};
    return {L"↵", L"Esc", L"Del", L"Tab", L"‹", L"›"};
}

static const wchar_t* DiscEditLabel(DiscEdit edit) {
    const auto& text = DiscListStrings();
    const auto& nav = DiscNavigationStrings();
    switch (edit) {
    case DiscEdit::Back: return DiscStrings().back;
    case DiscEdit::Open: return nav.open;
    case DiscEdit::Listen: return nav.listen;
    case DiscEdit::Pick:
    case DiscEdit::Add: return text.add;
    case DiscEdit::Create: return text.create;
    case DiscEdit::Remove: return text.remove;
    case DiscEdit::Reorder: return g_discxReordering ? nav.done : nav.reorder;
    case DiscEdit::Up: return text.up;
    case DiscEdit::Down: return text.down;
    case DiscEdit::Rename: return text.rename;
    case DiscEdit::Delete: return g_discxConfirmDelete ? text.confirm : text.erase;
    case DiscEdit::Startup: return g_discxLists.startup == g_discxList ? text.library : text.startup;
    }
    return L"";
}

// Panel artwork has its own texture cache. HUD record icons use a separate crop.
static bool DrawDiscCover(DiscBox box, const std::shared_ptr<const unlimited_discx::AlbumArt>& picture,
                          unsigned opacity = 255) {
    if (!picture) return false;
    auto* device = Dev();
    auto entry = std::find_if(g_discxArtworkTextures.begin(), g_discxArtworkTextures.end(),
        [&](const auto& slot) { return slot.picture == picture; });
    if (entry == g_discxArtworkTextures.end()) {
        entry = std::min_element(g_discxArtworkTextures.begin(), g_discxArtworkTextures.end(),
            [](const auto& left, const auto& right) { return left.used < right.used; });
        IDirect3DTexture9* texture = nullptr;
        if (FAILED(device->CreateTexture(picture->width, picture->height, 1, D3DUSAGE_DYNAMIC,
            D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, nullptr))) return false;
        D3DLOCKED_RECT locked{};
        if (FAILED(texture->LockRect(0, &locked, nullptr, D3DLOCK_DISCARD))) {
            texture->Release();
            return false;
        }
        for (unsigned y = 0; y < picture->height; ++y)
            memcpy(static_cast<uint8_t*>(locked.pBits) + y * locked.Pitch,
                picture->pixels.data() + y * picture->width, picture->width * sizeof(uint32_t));
        if (FAILED(texture->UnlockRect(0))) {
            texture->Release();
            return false;
        }
        if (entry->texture) entry->texture->Release();
        *entry = {picture, texture, g_discxArtFrame};
    }
    entry->used = g_discxArtFrame;
    const float scale = std::min(box.w / picture->width, box.h / picture->height);
    const float w = scale * picture->width, h = scale * picture->height;
    const float x = box.x + (box.w - w) * .5f - .5f, y = box.y + (box.h - h) * .5f - .5f;
    const DWORD white = (opacity << 24) | 0xffffff;
    UIV quad[]{{x,y,0,1,white,0,0}, {x+w,y,0,1,white,1,0},
                     {x,y+h,0,1,white,0,1}, {x+w,y+h,0,1,white,1,1}};
    device->SetTexture(0, entry->texture);
    DrawDiscVertices(D3DPT_TRIANGLESTRIP, 2, quad, std::size(quad));
    return true;
}

static void DiscGradient(const DiscBox& area, float cut, DWORD topLeft, DWORD topRight,
                         DWORD bottomLeft, DWORD bottomRight) {
    auto* device = Dev();
    device->SetTexture(0, nullptr);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    const float left = area.x - .5f, top = area.y - .5f;
    const float right = left + area.w, bottom = top + area.h;
    UIV quad[]{{left+cut,top,0,1,topLeft,0,0}, {right,top,0,1,topRight,0,0},
               {left,bottom,0,1,bottomLeft,0,0}, {right-cut,bottom,0,1,bottomRight,0,0}};
    DrawDiscVertices(D3DPT_TRIANGLESTRIP, 2, quad, std::size(quad));
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
}

static void DiscSlant(const DiscBox& area, float cut, DWORD start, DWORD end, bool vertical = false) {
    DiscGradient(area, cut, start, vertical ? start : end, vertical ? end : start, end);
}

static void DiscCoverPlaceholder(const DiscBox& box) {
    auto* device = Dev();
    device->SetTexture(0, nullptr);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    constexpr float tau = 6.283185307f;
    constexpr unsigned segments = 64;
    constexpr float radius[] = {.41f,.37f,.33f,.29f,.25f,.21f,.14f,.019f};
    constexpr DWORD colors[] = {0xff716043,0xff3e382d,0xff4c4130,0xff3e382d,
                                0xff4c4130,0xff3e382d,0xffae8747,0xffae8747};
    const float cx = box.x + box.w * .5f, cy = box.y + box.h * .5f;
    for (unsigned i = 0; i < std::size(radius); ++i) {
        UIV ring[segments + 1];
        for (unsigned j = 0; j <= segments; ++j) {
            const float angle = tau * j / segments;
            ring[j] = {cx + std::cos(angle) * box.w * radius[i],
                       cy + std::sin(angle) * box.h * radius[i],0,1,colors[i],0,0};
        }
        DrawDiscVertices(D3DPT_LINESTRIP, segments, ring, std::size(ring));
    }
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
}

struct DiscPoint { float x, y; };

static void DiscInk(bool solid) {
    auto* device = Dev();
    device->SetTexture(0, nullptr);
    device->SetTextureStageState(0, D3DTSS_COLOROP, solid ? D3DTOP_SELECTARG2 : D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, solid ? D3DTOP_SELECTARG2 : D3DTOP_MODULATE);
}

static void DiscTransportIcon(const DiscBox& box, int action, bool playing, DWORD color) {
    using Segment = DiscPoint[2];
    static constexpr Segment previous[] = {{{2,2},{2,14}},{{13,2},{5,8}},{{5,8},{13,14}},{{13,14},{13,2}}};
    static constexpr Segment play[] = {{{5,2},{14,8}},{{14,8},{5,14}},{{5,14},{5,2}}};
    static constexpr Segment pause[] = {{{6,2},{6,14}},{{11,2},{11,14}}};
    static constexpr Segment next[] = {{{14,2},{14,14}},{{3,2},{11,8}},{{11,8},{3,14}},{{3,14},{3,2}}};
    static constexpr Segment stop[] = {{{4,4},{12,4}},{{12,4},{12,12}},{{12,12},{4,12}},{{4,12},{4,4}}};
    static constexpr Segment shuffle[] = {{{1,4},{5,4}},{{5,4},{11,12}},{{11,12},{15,12}},{{12,9},{15,12}},
        {{12,15},{15,12}},{{1,12},{5,12}},{{5,12},{11,4}},{{11,4},{15,4}},{{12,1},{15,4}},{{12,7},{15,4}}};
    static constexpr Segment repeat[] = {{{1,8},{1,4}},{{1,4},{14,4}},{{11,1},{14,4}},{{11,7},{14,4}},
        {{15,8},{15,12}},{{15,12},{2,12}},{{5,9},{2,12}},{{5,15},{2,12}}};
    static constexpr Segment refresh[] = {{{13,4},{11,2}},{{11,2},{5,2}},{{5,2},{2,6}},{{2,6},{2,10}},{{2,10},{6,14}},
        {{6,14},{11,14}},{{11,14},{14,11}},{{14,1},{14,6}},{{14,6},{9,6}}};
    const Segment* sets[] = {previous, playing ? pause : play, next, stop, shuffle, repeat, refresh};
    const unsigned sizes[] = {std::size(previous), playing ? std::size(pause) : std::size(play), std::size(next),
        std::size(stop), std::size(shuffle), std::size(repeat), std::size(refresh)};
    UIV lines[20];
    unsigned count = 0;
    for (unsigned i = 0; i < sizes[action]; ++i) {
        for (const auto point : sets[action][i])
            lines[count++] = {box.x + point.x * box.w / 16.f - .5f, box.y + point.y * box.h / 16.f - .5f, 0,1,color,0,0};
    }
    DiscInk(true);
    DrawDiscVertices(D3DPT_LINELIST, count / 2, lines, count);
    DiscInk(false);
}

static void DrawDiscPointer(float x, float y, float size, bool pressed) {
    static constexpr DiscPoint tip{0,0}, base{0,14}, notch{4,10}, heel{7,16}, toe{9,15}, split{6,9}, nose{12,9};
    static constexpr DiscPoint points[] = {tip,base,notch, tip,notch,split, tip,split,nose,
                                            notch,heel,toe, notch,toe,split};
    DiscInk(true);
    for (const bool shadow : {true, false}) {
        UIV vertices[std::size(points)];
        const float offset = shadow ? 1.5f : 0.f, scale = (shadow ? size + 1.5f : size) / 17.f;
        const DWORD ink = shadow ? 0xe0000000 : pressed ? 0xffffc268 : 0xfff6ecd8;
        for (unsigned i = 0; i < std::size(points); ++i)
            vertices[i] = {x + points[i].x * scale + offset, y + points[i].y * scale + offset,0,1,ink,0,0};
        DrawDiscVertices(D3DPT_TRIANGLELIST, std::size(vertices) / 3, vertices, std::size(vertices));
    }
    DiscInk(false);
}

static float DiscSmooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

struct DiscFocusMotion {
    float from = 0.f, target = 0.f;
    ULONGLONG time = 0;
    float Update(float value, ULONGLONG now, bool snap) {
        const float current = from + (target - from) * DiscSmooth(float(now - time) / 145.f);
        if (snap || !time) { from = target = value; time = now; return value; }
        if (value != target) { from = current; target = value; time = now; }
        return current;
    }
};

static void DrawDiscTextLayer(const DiscBox& panel) {
    const float top = panel.y - .5f, bottom = top + panel.h;
    const float x = panel.x - .5f, right = x + panel.w;
    constexpr DWORD ink = 0xffffffff;
    UIV vertices[]{{x,top,0,1,ink,0,0}, {right,top,0,1,ink,1,0},
                   {x,bottom,0,1,ink,0,1}, {right,bottom,0,1,ink,1,1}};
    DrawDiscVertices(D3DPT_TRIANGLESTRIP, 2, vertices, std::size(vertices));
}

static void DrawDiscScreen(const DiscViewport& area, const DiscLayout& layout, const unlimited_discx::Playback& now) {
    g_discxRenderX = g_uiW / area.width;
    g_discxRenderY = g_uiH / area.height;
    const auto& words = DiscStrings();
    const auto& lists = DiscListStrings();
    const auto& navigation = DiscNavigationStrings();
    const auto actions = DiscEdits();
    const int actionCount = static_cast<int>(actions.size());
    const auto tracks = DiscTrackSource();
    const auto& panel = layout.panel;
    const auto style = UnlimitedPadPrompts::CurrentStyle();
    const auto prompts = DiscPrompts(style);
    const bool editing = DiscEditingList();
    const bool groups = DiscShowsGroups();
    const size_t rows = DiscRows();
    const auto discAt = [&](size_t row) {
        const auto disc = (*tracks)[g_discxTracks[row]].number.disc;
        return disc ? disc : 1u;
    };
    const bool multiDisc = !groups && tracks && rows > 1 && g_discxFacet == DiscFacet::Albums &&
        g_discxInGroup && discAt(0) != discAt(rows - 1);
    const auto discHeading = [&](size_t row) {
        return multiDisc && (row == g_discxTop || discAt(row) != discAt(row - 1));
    };
    const bool albumView = layout.albumView && rows > 0;
    const auto* albumName = !albumView ? nullptr : groups ? &g_discxGroups[g_discxRow] : &g_discxGroup;
    const auto* album = albumName ? DiscFindAlbum(*albumName) : nullptr;
    const auto artwork = [](const DiscAlbum* item) {
        return item ? unlimited_discx::BrowseArtwork(item->sources) : nullptr;
    };
    ++g_discxArtFrame;
    const auto clock = GetTickCount64();
    const bool opening = clock - g_discxOpenedAt < 145;
    const auto fade = DiscSmooth(float(clock - g_discxOpenedAt) / 145.f);
    static DiscFocusMotion tabMotion;
    static DiscFacet previousFacet = DiscFacet::Songs;
    static bool previousGroup = false, previousCompact = false;
    static ULONGLONG lastFrame = 0;
    static std::array<float, discRowsOnScreen> rowHover{};
    static std::array<float, 5> tabHover{};
    static std::array<float, DiscLayout::transportButtons> buttonHover{};
    static std::array<float, 8> actionHover{};
    const bool sectionChangedNow = previousFacet != g_discxFacet || previousGroup != g_discxInGroup ||
        previousCompact != layout.compact;
    const float hoverStep = std::min(1.f, float(clock - lastFrame) / 135.f);
    lastFrame = clock;
    const auto hover = [&](float& amount, bool hit) {
        amount = std::clamp(amount + (hit ? hoverStep : -hoverStep), 0.f, 1.f);
        return DiscSmooth(amount);
    };
    const auto selectedTab = tabMotion.Update(float(static_cast<int>(g_discxFacet)), clock, opening);
    previousFacet = g_discxFacet;
    previousGroup = g_discxInGroup;
    previousCompact = layout.compact;
    float mouseX = 0, mouseY = 0;
    const bool mouse = style == UnlimitedPadPrompts::Style::Keyboard && DiscMouse(area, mouseX, mouseY);
    const auto actionPrompt = [&](int i) -> const wchar_t* {
        if (i == g_discxActionFocus || g_discxReordering) return prompts.accept;
        if (actions[i] == DiscEdit::Back) return prompts.back;
        if (g_discxActionFocus >= 0 || !rows) return nullptr;
        if (actions[i] == DiscEdit::Open || actions[i] == DiscEdit::Listen || actions[i] == DiscEdit::Pick)
            return prompts.accept;
        if (actions[i] == DiscEdit::Remove) return prompts.remove;
        if (actions[i] == DiscEdit::Reorder && style == UnlimitedPadPrompts::Style::Keyboard) return L"1";
        return nullptr;
    };
    const auto rect = [](const DiscBox& box, DWORD color) { DiscRect(box.x, box.y, box.w, box.h, color); };

    DiscRect(0, 0, area.width, area.height, (static_cast<DWORD>(134 * fade) << 24) | 0x050604);
    // Dim the underlying carousel labels before painting our own transport and prompts.
    const auto lowerFade = layout.Box(0, 574, 0, 106);
    DiscSlant({0, lowerFade.y, area.width, lowerFade.h}, 0, 0x000b0b09, 0xf70b0b09, true);
    const float footerTop = lowerFade.y + lowerFade.h;
    DiscRect(0, footerTop, area.width, area.height - footerTop, 0xf70b0b09);
    DiscSlant(layout.Box(0, 3, 1500, 105), 0, 0xed10110d, 0x8510110d);
    DiscSlant(layout.Box(44, 19, 281, 76), 38 * layout.scale, 0xec74552a, 0x00272013);
    DiscStripes(layout.Box(326, 36, 172, 36), layout.scale, 0x467a5e34);
    rect(layout.Box(44, 106, 1402, 2), 0xc1b69251);
    rect(layout.Box(44, 176, 1402, 1), 0xd66b593c);

    for (int i = 0; i < 5; ++i) {
        const auto tab = layout.Tab(i);
        const float glow = hover(tabHover[i], mouse && tab.Hits(mouseX, mouseY));
        if (glow > 0) DiscSlant(tab, 0, 0x00191912, DiscOpacity(0x6d635034, glow), true);
    }
    const float tabX = DiscLayout::firstTab + DiscLayout::tabStep * selectedTab;
    DiscSlant(layout.Box(tabX, 128, DiscLayout::tabWidth, 47), 17 * layout.scale, 0xd7644826, 0x16322519);
    DiscSlant(layout.Box(tabX + 18, 171, DiscLayout::tabWidth - 36, 3), 0, 0xffdda756, 0x96826a3b);
    rect(layout.TabStep(false), 0x84202017);
    rect(layout.TabStep(true), 0x84202017);

    if (albumView) {
        const int y = layout.CoverTop();
        const int edge = layout.CoverSize();
        const auto frame = layout.Box(44, y, edge, edge);
        if (!layout.compact) rect(layout.Box(44, y + edge + 6, edge, 1), 0xa67f673d);
        rect(layout.Box(49, y + 5, edge, edge), 0xa5000000);
        DiscSlant(frame, 0, 0xffc0a16e, 0xff785c36, true);
        const auto mat = layout.Box(47, y + 3, edge - 6, edge - 6);
        rect(mat, 0xff141412);
        const auto picture = artwork(album);
        static std::shared_ptr<const unlimited_discx::AlbumArt> currentPicture, leavingPicture;
        static ULONGLONG pictureAt = 0;
        if (currentPicture != picture || opening) {
            leavingPicture = picture && !opening ? currentPicture : nullptr;
            currentPicture = picture;
            pictureAt = clock;
        }
        const auto opacity = static_cast<unsigned>(255 * DiscSmooth(float(clock - pictureAt) / 200.f));
        if (opacity < 255 && leavingPicture) DrawDiscCover(mat, leavingPicture);
        else leavingPicture.reset();
        if (!DrawDiscCover(mat, picture, opacity)) DiscCoverPlaceholder(mat);
    }

    const int left = layout.RowLeft();
    if (sectionChangedNow || opening) rowHover.fill(0.f);
    for (unsigned i = 0; i < discRowsOnScreen && i + g_discxTop < rows; ++i) {
        const auto rowBox = layout.Row(i);
        const auto y = layout.RowY(i);
        const auto glow = hover(rowHover[i], mouse && rowBox.Hits(mouseX, mouseY));
        rect(rowBox, 0xd7151613);
        if (g_discxTop + i == g_discxRow) {
            const DWORD trim = g_discxReordering ? 0xfff5cf88 : 0xffe8b55d;
            DiscSlant(rowBox, 0, 0xee57401f, 0xe0282115);
            DiscStripes(layout.Box(left, y, 109, layout.RowHeight()), layout.scale, 0x32cca15c);
            rect(layout.Box(left, y, 4, layout.RowHeight()), trim);
            rect(layout.Box(1388, y + layout.RowHeight() - 2, 22, 2), trim);
            rect(layout.Box(1408, y + layout.RowHeight() - 22, 2, 22), trim);
        } else if (glow > 0) {
            DiscSlant(rowBox, 0, DiscOpacity(0x75624e2f, glow), DiscOpacity(0x41252118, glow));
        }
        rect(layout.Box(left, y + layout.RowHeight() - 1, 1410 - left, 1), 0x626c5a3b);
    }
    for (unsigned i = 0; i < discRowsOnScreen && i + g_discxTop < rows; ++i) {
        const auto row = g_discxTop + i;
        const auto y = layout.RowY(i);
        if (albumView && groups) {
            const int edge = layout.compact ? 64 : 84;
            const auto thumbnail = layout.Box(left + 15, y + (layout.RowHeight() - edge) / 2, edge, edge);
            rect(thumbnail, 0xff151511);
            if (!DrawDiscCover(thumbnail, artwork(DiscFindAlbum(g_discxGroups[row]))))
                DiscCoverPlaceholder(thumbnail);
        }
        if (discHeading(row)) rect(layout.Box(left + 111, y + 1, 1292 - left, 1), 0x90d7ae58);
        if (editing) {
            const bool current = row == g_discxRow;
            rect(layout.Box(1042, y + 23, 1, 63), current ? 0xff9a763d : 0xff37372d);
            if (current) {
                rect(layout.Place(i, false), 0xa16b4c1d);
                rect(layout.Place(i, true), 0xa16b4c1d);
            }
        }
    }
    if (rows > discRowsOnScreen) {
        const float scrollTop = layout.RowTop() + 37.f, scrollHeight = DiscLayout::lastRowBottom - 37.f - scrollTop;
        const float height = std::max(22.f, scrollHeight * discRowsOnScreen / rows);
        const float top = scrollTop + (scrollHeight - height) * g_discxTop / (rows - discRowsOnScreen);
        rect(layout.Box(1431, scrollTop, 3, scrollHeight), 0xff37362f);
        rect(layout.Box(1429, top, 7, height), 0xffba8f42);
    }

    if (sectionChangedNow) actionHover.fill(0.f);
    rect(layout.Box(44, 695, 1402, 99), 0xed12130f);
    rect(layout.Box(44, 694, 1402, 2), 0xa0715732);
    const auto progress = layout.Box(44, 738, 1402, 3);
    rect(progress, 0xff4b4433);
    if (now.playing && now.duration > 0)
        DiscSlant({progress.x, progress.y, progress.w * static_cast<float>(std::clamp(now.position / now.duration, 0., 1.)),
                  progress.h}, 0, 0xffac7533, 0xffffce7e);
    if (now.playing && !now.album.empty()) {
        const auto box = layout.Box(46, 700, 32, 32);
        rect(box, 0xff161612);
        DrawDiscCover(box, artwork(DiscFindAlbum(now.album)));
    }
    rect({layout.volume.x, layout.volume.y + layout.volume.h - 3 * layout.scale, layout.volume.w, 3 * layout.scale}, 0xff3d362a);
    rect({layout.volume.x, layout.volume.y + layout.volume.h - 3 * layout.scale,
          layout.volume.w * g_discxVolume / 100, 3 * layout.scale}, 0xff98743b);
    for (int i = 0; i < layout.transportButtons; ++i) {
        const auto button = layout.Button(i);
        const bool focused = actionCount + i == g_discxActionFocus;
        const bool enabled = i == 4 && g_discxShuffle;
        const auto glow = hover(buttonHover[i], mouse && button.Hits(mouseX, mouseY));
        rect(button, 0xe11b1c16);
        if (focused || enabled || glow > 0) {
            const float intensity = focused || enabled ? 1.f : glow;
            DiscSlant(button, 0, DiscOpacity(0xc85e4825, intensity), DiscOpacity(0xa92b2315, intensity), true);
            rect({button.x, button.y + button.h - 2 * layout.scale, button.w, 2 * layout.scale},
                 DiscOpacity(0xffc3964d, intensity));
        }
        DiscTransportIcon(layout.Box(DiscLayout::firstButton + i * DiscLayout::buttonStep + 10, 760, 20, 20),
                          i, now.playing && !now.paused, focused || enabled ? 0xffffca66 : 0xffe5d8bb);
    }
    rect(layout.Box(44, 796, 1402, 1), 0x9677623a);
    for (int i = 0; i < actionCount; ++i) {
        const auto action = layout.Edit(i, actionCount);
        const bool focused = i == g_discxActionFocus || g_discxReordering;
        const auto glow = hover(actionHover[i], mouse && action.Hits(mouseX, mouseY));
        const float intensity = focused ? 1.f : glow;
        if (intensity > 0)
            DiscSlant(action, 12 * layout.scale, DiscOpacity(0xc15e4424, intensity), DiscOpacity(0x7b332719, intensity));
        if (i) rect({action.x, action.y + 17 * layout.scale, layout.scale, 19 * layout.scale}, 0xff4b412c);
        if (actionPrompt(i)) {
            rect({action.x + 8 * layout.scale, action.y + 12 * layout.scale, 39 * layout.scale, 29 * layout.scale}, 0xffb5a27b);
            rect({action.x + 9 * layout.scale, action.y + 13 * layout.scale, 37 * layout.scale, 27 * layout.scale}, 0xff171711);
        }
    }
    if (g_discxNameEdit) {
        rect(panel, 0xb0000000);
        rect(layout.Box(415, 319, 670, 233), 0xff262622);
        rect(layout.Box(415, 319, 670, 4), 0xffc99036);
        rect(layout.Box(455, 396, 590, 59), 0xff100f0c);
        rect(layout.Box(455, 479, 274, 45), 0xff383429);
        rect(layout.Box(771, 479, 274, 45), 0xff705021);
    }

    static unsigned revision = ~0u;
    static std::filesystem::path lastTrack;
    static int second = -1, lastWidth = 0, lastLanguage = -1;
    static auto lastStyle = UnlimitedPadPrompts::Style::Keyboard;
    static bool wasPaused = false, wasFailed = false, wasPlaying = false, lastCompact = false;
    const int width = std::clamp(static_cast<int>(panel.w), 640, 2048);
    const int seconds = static_cast<int>(std::clamp(now.position, 0., 864000.));
    if (!g_discxTextLayer || lastTrack != now.path || revision != g_discxRevision || lastWidth != width ||
        second != seconds || lastCompact != layout.compact || lastLanguage != ControlLanguage() || lastStyle != style ||
        wasPaused != now.paused || wasFailed != now.failed || wasPlaying != now.playing) {
        DiscTextSurface surface(width, width * 3 / 5);
        if (surface.bits) {
            constexpr DWORD light = 0xfff3efe5, dim = 0xffcac2af, accent = 0xffffca66, muted = 0xffafa691;
            if (g_discxNameEdit) {
                surface.Label(455, 340, 590, 44, lists.name, accent, surface.bold);
                surface.Label(471, 396, 555, 59, (g_discxName + L"▏").c_str(), light, surface.bold);
                surface.Label(455, 479, 274, 45, words.back, light, surface.bold, DT_CENTER);
                surface.Label(771, 479, 274, 45, prompts.accept, light, surface.prompt, DT_CENTER);
            } else {
                surface.Label(55, 9, 405, 93, L"DISCX", light, surface.title);
                const wchar_t* tabs[] = {words.songs, words.albums, words.artists, words.composers, lists.lists};
                if (!g_discxReordering) {
                    const auto hint = std::wstring(prompts.actions) + L"   " + navigation.actions;
                    surface.Label(1125, 35, 318, 39, hint.c_str(), dim, surface.normal, DT_RIGHT);
                }
                surface.Label(44, 128, 48, 47, prompts.previous, dim, surface.prompt, DT_CENTER);
                surface.Label(1398, 128, 48, 47, prompts.next, dim, surface.prompt, DT_CENTER);
                for (int i = 0; i < 5; ++i)
                    surface.Label(DiscLayout::firstTab + DiscLayout::tabStep * i + 8, 128, DiscLayout::tabWidth - 16, 43,
                                  tabs[i], i == static_cast<int>(g_discxFacet) ? accent : dim, surface.bold, DT_CENTER);

                const auto section = g_discxAdding ? std::wstring(lists.add) + L"  /  " + g_discxLists.lists[g_discxList].name :
                    g_discxInGroup ? std::wstring(DiscKnown(g_discxGroup.c_str())) : std::wstring(tabs[static_cast<int>(g_discxFacet)]);
                if (!(albumView && layout.compact && g_discxInGroup))
                    surface.Label(left, layout.HeadingTop(), (editing ? 1023 : 1410) - left, 36, section.c_str(), dim, surface.bold);
                if (editing) surface.Label(1061, layout.HeadingTop(), 341, 36, g_discxReordering ? navigation.reorder : lists.place,
                                           g_discxReordering ? accent : dim, surface.bold, DT_CENTER);
                if (albumView) {
                    const int x = layout.compact ? 44 + layout.CoverSize() + 18 : 44;
                    const int width = layout.compact ? 1410 - x : layout.CoverSize();
                    const int titleTop = layout.CoverTop() + (layout.compact ? 6 : layout.CoverSize() + 15);
                    surface.WrappedLabel(x, titleTop, width, layout.compact ? 48 : 65,
                                         DiscKnown(albumName->c_str()), light, surface.albumTitle, false);
                    if (album) {
                        auto detail = std::to_wstring(album->tracks) + L" " + (album->tracks == 1 ? lists.track : words.tracks);
                        if (!album->artist.empty()) detail = album->artist + L"  /  " + detail;
                        surface.Label(x, layout.compact ? layout.CoverTop() + 56 : layout.HeadingTop(), width, 36,
                                      detail.c_str(), muted, surface.small);
                    }
                }
                if (!groups || albumView || g_discxCatalog.errors) {
                    std::wstring count;
                    if (!groups) count = std::to_wstring(rows) + L" " + words.tracks;
                    else if (albumView) count = std::to_wstring(rows) + L" " + words.albums;
                    if (g_discxCatalog.errors) count += L"  ! " + std::to_wstring(g_discxCatalog.errors);
                    surface.Label(1228, 84, 218, 20, count.c_str(), muted, nullptr, DT_RIGHT);
                }
                if (rows > discRowsOnScreen) {
                    surface.Label(1421, layout.RowTop(), 25, 30, L"▴", accent, surface.prompt, DT_CENTER);
                    surface.Label(1421, 636, 25, 30, L"▾", accent, surface.prompt, DT_CENTER);
                }
                for (unsigned i = 0; i < discRowsOnScreen && i + g_discxTop < rows; ++i) {
                    const auto row = g_discxTop + i;
                    const auto y = layout.RowY(i);
                    const bool chosen = row == g_discxRow;
                    const auto color = chosen ? accent : light;
                    const int textLeft = left + (layout.compact && groups && albumView ? 95 : 119);
                    if (groups) {
                        if (albumView) {
                            const auto* item = DiscFindAlbum(g_discxGroups[row]);
                            surface.Label(textLeft, y + 8, 1340 - textLeft, 37, DiscKnown(g_discxGroups[row].c_str()), color, surface.trackTitle);
                            if (item) {
                                auto detail = std::to_wstring(item->tracks) + L" " + (item->tracks == 1 ? lists.track : words.tracks);
                                if (!item->artist.empty()) detail = item->artist + L"   /   " + detail;
                                surface.Label(textLeft, y + 46, 1340 - textLeft, 28, detail.c_str(), dim);
                            }
                            surface.Label(1363, y, 39, layout.RowHeight(), L"›", color, surface.trackTitle, DT_CENTER);
                        } else {
                            surface.Label(left + 52, y, DiscLists() ? 970 : 1225, layout.RowHeight(),
                                          DiscKnown(g_discxGroups[row].c_str()), color, surface.trackTitle);
                            surface.Label(left + 3, y, 44, layout.RowHeight(), L"›", color, surface.trackTitle, DT_CENTER);
                            if (DiscLists()) {
                                const auto& list = g_discxLists.lists[row];
                                const auto detail = std::to_wstring(list.entries.size()) + L" " + words.tracks;
                                surface.Label(1110, y + 17, 281, 32, detail.c_str(), dim, nullptr, DT_RIGHT);
                                if (static_cast<int>(row) == g_discxLists.startup)
                                    surface.Label(1110, y + 51, 281, 31, lists.startup, accent, nullptr, DT_RIGHT);
                            }
                        }
                    } else if (tracks) {
                        const auto& track = (*tracks)[g_discxTracks[row]];
                        const auto number = editing ? static_cast<unsigned>(row + 1) : track.number.track;
                        wchar_t index[16]{};
                        if (number) swprintf(index, std::size(index), L"%02u", number);
                        else wcscpy(index, L"–");
                        const bool heading = discHeading(row);
                        surface.Label(left + 1, y + (heading ? 29 : 0), 100, heading ? layout.RowHeight() - 29 : layout.RowHeight(),
                                      index, color, surface.number, DT_CENTER);
                        if (heading) {
                            const auto label = std::wstring(lists.disc) + L" " + std::to_wstring(discAt(row));
                            surface.Label(left + 5, y + 7, 93, 27, label.c_str(), accent, nullptr, DT_CENTER);
                        }
                        const auto nameColor = now.playing && track.path == now.path ? accent : color;
                        const int textWidth = (editing ? 1023 : 1387) - textLeft;
                        const bool tight = layout.RowHeight() < 100;
                        surface.Label(textLeft, y + (tight ? 5 : 8), textWidth, 34, track.metadata.title, nameColor, surface.trackTitle);
                        surface.Label(textLeft, y + (tight ? 38 : 44), textWidth, tight ? 23 : 27,
                                      track.available ? DiscKnown(track.metadata.artist) : lists.missing, dim, surface.bold);
                        std::wstring detail;
                        if (!albumView) detail = DiscKnown(track.metadata.album);
                        if (track.metadata.composer[0] && (g_discxFacet == DiscFacet::Composers || chosen)) {
                            if (!detail.empty()) detail += L"  /  ";
                            detail += track.metadata.composer;
                        }
                        surface.Label(textLeft, y + (tight ? 61 : 71), textWidth, tight ? 21 : 28, detail.c_str(), muted);
                        if (editing) {
                            const bool moving = g_discxReordering && chosen;
                            const int placementTop = y + (layout.RowHeight() - 46) / 2;
                            surface.Label(1061, placementTop, 48, 46, moving ? L"↑" : L"‹", color, surface.trackTitle, DT_CENTER);
                            const auto placement = static_cast<unsigned>(track.placement);
                            surface.Label(1110, placementTop, 242, 46, moving ? navigation.reorder : lists.contexts[placement],
                                          chosen ? accent : dim, surface.bold, DT_CENTER);
                            surface.Label(1354, placementTop, 48, 46, moving ? L"↓" : L"›", color, surface.trackTitle, DT_CENTER);
                        }
                    }
                }
                if (!rows) {
                    const auto* message = g_discxCatalog.scanning ? words.scanning :
                        editing ? lists.empty : DiscLists() ? lists.create :
                        !g_discxCatalog.codecAvailable ? words.decoderMissing : words.empty;
                    surface.Label(54, 234, 1320, 63, message, dim, surface.bold);
                }

                if (now.playing) surface.Label(92, 699, 248, 35, words.status, dim);
                const auto track = now.artist.empty() ? now.title : now.title + L" — " + now.artist;
                surface.Label(now.failed ? 44 : 344, 699, 850, 35, now.failed ? words.failed : track.c_str(), accent, surface.bold);
                const auto time = DiscTime(now.position) + L" / " + DiscTime(now.duration);
                surface.Label(1202, 699, 244, 35, time.c_str(), light, nullptr, DT_RIGHT);
                const std::wstring repeat = std::wstring(words.repeat) + L" " +
                    (g_discxRepeat == unlimited_discx::Repeat::All ? words.all :
                     g_discxRepeat == unlimited_discx::Repeat::One ? words.one : words.off);
                const wchar_t* buttons[] = {words.previous, now.playing && !now.paused ? words.pause : words.play,
                    words.next, words.stop, words.shuffle, repeat.c_str(), words.refresh};
                for (int i = 0; i < layout.transportButtons; ++i)
                    surface.WrappedLabel(DiscLayout::firstButton + DiscLayout::buttonStep * i + 33, 749,
                                         DiscLayout::buttonWidth - 38, 42, buttons[i], light, surface.small, true);
                const auto volume = std::wstring(words.volume) + L" " + std::to_wstring(g_discxVolume) + L"%";
                surface.Label(1229, 753, 217, 29, volume.c_str(), dim, surface.small, DT_CENTER);
                const int actionStep = std::min(250, 1402 / actionCount);
                for (int i = 0; i < actionCount; ++i) {
                    const int x = 44 + actionStep * i;
                    const auto* glyph = actionPrompt(i);
                    if (glyph) surface.Label(x + 8, 818, 39, 29, glyph, light, surface.prompt, DT_CENTER);
                    const int inset = glyph ? 51 : 6;
                    surface.WrappedLabel(x + inset, 809, actionStep - inset - 8, 47, DiscEditLabel(actions[i]),
                                         i == g_discxActionFocus ? accent : light, surface.small, true);
                }
                if (g_discxSaveFailed) surface.Label(44, 865, 1402, 27, lists.saveFailed, accent);
            }
            if (surface.Upload()) {
                revision = g_discxRevision;
                lastTrack = now.path;
                lastWidth = width;
                second = seconds;
                lastLanguage = ControlLanguage();
                lastStyle = style;
                lastCompact = layout.compact;
                wasPaused = now.paused;
                wasPlaying = now.playing;
                wasFailed = now.failed;
            }
        }
    }

    if (g_discxTextLayer) {
        Dev()->SetTexture(0, g_discxTextLayer);
        Dev()->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
        DrawDiscTextLayer(panel);
        Dev()->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    }
    if (g_discxOwnsCursor && mouse)
        DrawDiscPointer(mouseX, mouseY, std::clamp(23.f * layout.scale, 17.f, 32.f), g_discxMouseDown);
}
