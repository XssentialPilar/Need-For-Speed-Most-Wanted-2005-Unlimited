Need for Speed Most Wanted (2005)  ·  Unlimited 1.1.1
Download und Installation

Das Originalspiel für Windows muss in Version 1.3 installiert sein. Wenn Sie die
Extras der Full Edition wünschen, lesen Sie zuerst den letzten Abschnitt.

Standard Edition 1.1.1  ·  GitHub  ·  1,09 GB
─────────────────────────────────────────────

1. Öffnen Sie DOWNLOAD.url und laden Sie das Installationsprogramm der Standard
   Edition herunter, um Unlimited zu installieren oder zu aktualisieren.
   NFSMW-Unlimited-Standard-Setup.exe

2. Öffnen Sie PowerShell im Downloadordner. Vergleichen Sie das Ergebnis mit dem
   Wert für die EXE in SHA256SUMS.txt (SHA256-GITHUB.url). Bei Abweichungen laden
   Sie die Datei vor der Installation erneut herunter.

   PowerShell  ·  SHA-256
   (Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash

3. Beenden Sie das Spiel und sichern Sie Ihre Spielstände. Starten Sie die EXE der
   Standard Edition und wählen Sie den Spielordner mit speed.exe. Lassen Sie das
   Videofeld leer, um Ihre Videos zu behalten.

4. Starten Sie das Spiel über Ihre gewohnte Verknüpfung. Für die Xbox-360-Grafik
   wählen Sie DirectX 9, aktivieren die Xbox-360-Effekte in den Videooptionen und
   starten das Spiel neu.

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt

Full Edition 1.1.0  ·  Optionale Extras  ·  Google Drive  ·  14,22 GB
─────────────────────────────────────────────────────────────────────

Diese ältere Ausgabe enthält 8K-Texturen, überarbeitete Fahrzeuge, den
Xbox-360-Soundtrack und 32 Szenen in 4K. Wenn die Full Edition bereits installiert
ist, benötigen Sie nur die Standard Edition.

Laden Sie beide Dateien über FULL.url herunter. Speichern Sie sie unter ihren
Originalnamen im selben Ordner. Vergleichen Sie beide Ergebnisse mit den Werten in
SHA256-FULL.url. Stimmen beide überein, starten Sie zuerst die EXE der Full
Edition. Installieren Sie dann Standard 1.1.1 im selben Spielordner.

(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
