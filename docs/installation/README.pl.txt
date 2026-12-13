Most Wanted Unlimited v1.1.0

Pobieranie i instalacja

1. Wybierz pakiet. Wszystkie trzy wymagają oryginalnej wersji Most Wanted (2005) dla Windows na PC w wersji 1.3.
• Edycja kompaktowa (777 MB). Pobierz NFSMW-Unlimited-Compact-Setup.exe z GitHuba, aby zainstalować lub zaktualizować Unlimited.
• Edycja pełna (14,22 GB). Pobierz NFSMW-Unlimited-Setup.exe i NFSMW-Unlimited-Setup-1.bin z Dysku Google. Zapisz oba pliki w tym samym folderze. Ta edycja dodaje tekstury 8K, ścieżkę dźwiękową z Xbox 360, 69 zlokalizowanych filmów NTSC i 209 odświeżonych plików pojazdów.
   32 sceny w 4K · Dubbing zależy od zainstalowanych filmów (ES / EN) · HEVC 3840 × 2160 · 30 FPS
• Aktualizacja konsolowa (591 MB). Pobierz NFSMW-Unlimited-Console-Update.exe z GitHuba, jeśli w Unlimited jest już zainstalowany pakiet tekstur Xbox 360.
2. Sprawdź sumę SHA-256 każdego pobranego pliku instalacyjnego. Użyj SHA256-GITHUB.url dla edycji kompaktowej i aktualizacji konsolowej lub SHA256-FULL.url dla obu plików edycji pełnej. Zastąp przykładową nazwę pliku w poniższym poleceniu PowerShell.
3. Zamknij grę i zrób kopię zapisów. Uruchom wybrany plik EXE i wskaż folder gry zawierający speed.exe. W edycji pełnej pliki EXE i BIN muszą znajdować się w tym samym folderze.
4. Uruchom grę ze zwykłego skrótu. Aby użyć renderera Xbox 360, wybierz DirectX 9, włącz efekty Xbox 360 w opcjach obrazu i uruchom grę ponownie.

PowerShell
# Full
Get-FileHash -LiteralPath '.\NFSMW-Unlimited-Setup.exe', '.\NFSMW-Unlimited-Setup-1.bin' -Algorithm SHA256
# Compact
Get-FileHash -LiteralPath '.\NFSMW-Unlimited-Compact-Setup.exe' -Algorithm SHA256
# Console Update
Get-FileHash -LiteralPath '.\NFSMW-Unlimited-Console-Update.exe' -Algorithm SHA256

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/tag/v1.1.0

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.0/SHA256SUMS.txt

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
