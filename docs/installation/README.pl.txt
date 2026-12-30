Need for Speed Most Wanted (2005)  ·  Unlimited 1.1.1
Pobieranie i instalacja

Wymagana jest zainstalowana oryginalna gra w wersji 1.3 dla systemu Windows. Jeśli
chcesz zainstalować dodatki z Full Edition, przeczytaj najpierw ostatnią sekcję.

Standard Edition 1.1.1  ·  GitHub  ·  1,09 GB
─────────────────────────────────────────────

1. Otwórz DOWNLOAD.url i pobierz instalator Standard Edition, aby zainstalować lub
   zaktualizować Unlimited.
   NFSMW-Unlimited-Standard-Setup.exe

2. Otwórz PowerShell w folderze pobierania. Porównaj wynik z wartością podaną dla
   pliku EXE w SHA256SUMS.txt (SHA256-GITHUB.url). Jeśli wartości się różnią,
   pobierz plik ponownie przed instalacją.

   PowerShell  ·  SHA-256
   (Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash

3. Zamknij grę i wykonaj kopię zapasową zapisów gry. Uruchom plik EXE z edycji
   Standard i wybierz folder gry zawierający speed.exe. Pozostaw pole filmów puste,
   aby zachować obecne filmy.

4. Uruchom grę ze zwykłego skrótu. Aby użyć renderera Xbox 360, wybierz DirectX 9,
   włącz efekty Xbox 360 w opcjach obrazu i uruchom grę ponownie.

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt

Full Edition 1.1.0  ·  Opcjonalne dodatki  ·  Google Drive  ·  14,22 GB
───────────────────────────────────────────────────────────────────────

Ta starsza edycja zawiera tekstury 8K, odświeżone pojazdy, ścieżkę dźwiękową z Xbox
360 i 32 sceny w 4K. Jeśli masz już Full Edition, zainstaluj tylko Standard
Edition.

Pobierz oba pliki przez FULL.url i zachowaj ich oryginalne nazwy w tym samym
folderze. Porównaj oba wyniki z wartościami podanymi w SHA256-FULL.url. Jeśli obie
sumy się zgadzają, uruchom najpierw plik EXE z edycji Full, a następnie zainstaluj
Standard 1.1.1 w tym samym folderze gry.

(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
