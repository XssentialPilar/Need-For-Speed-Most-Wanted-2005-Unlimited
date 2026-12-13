Most Wanted Unlimited v1.1.0

Download und Installation

1. Wähle ein Paket. Alle drei setzen das Originalspiel Most Wanted (2005) für Windows-PC in Version 1.3 voraus.
• Kompaktausgabe (777 MB). Lade NFSMW-Unlimited-Compact-Setup.exe von GitHub herunter, um Unlimited neu zu installieren oder zu aktualisieren.
• Vollausgabe (14,22 GB). Lade NFSMW-Unlimited-Setup.exe und NFSMW-Unlimited-Setup-1.bin von Google Drive herunter. Lege beide Dateien im selben Ordner ab. Dazu gehören 8K-Texturen, der Xbox-360-Soundtrack, 69 lokalisierte NTSC-Zwischensequenzen und 209 überarbeitete Fahrzeugdateien.
   32 Szenen in 4K · Tonspuren je nach installierten Videos (ES / EN) · HEVC 3840 × 2160 · 30 FPS
• Konsolenupdate (591 MB). Lade NFSMW-Unlimited-Console-Update.exe von GitHub herunter, wenn deine Unlimited-Installation bereits das Xbox-360-Texturpaket enthält.
2. Prüfe den SHA-256-Wert jeder heruntergeladenen Installationsdatei. Verwende SHA256-GITHUB.url für die Kompaktausgabe und das Konsolenupdate und SHA256-FULL.url für beide Dateien der Vollausgabe. Ersetze den Beispieldateinamen im PowerShell-Befehl unten.
3. Beende das Spiel und sichere deine Spielstände. Starte die gewählte EXE und wähle den Spielordner mit speed.exe. Bei der Vollausgabe müssen EXE und zugehörige BIN im selben Ordner liegen.
4. Starte das Spiel über deine gewohnte Verknüpfung. Für den Xbox-360-Renderer wähle DirectX 9, aktiviere die Xbox-360-Effekte in den Videooptionen und starte das Spiel neu.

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
