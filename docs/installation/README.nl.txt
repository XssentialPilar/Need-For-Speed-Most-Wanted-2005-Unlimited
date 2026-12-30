Need for Speed Most Wanted (2005)  ·  Unlimited 1.1.1
Downloaden en installeren

Je hebt het originele spel voor Windows nodig, versie 1.3. Lees eerst het laatste
onderdeel als je de extra’s van de Full Edition wilt installeren.

Standard Edition 1.1.1  ·  GitHub  ·  1,09 GB
─────────────────────────────────────────────

1. Open DOWNLOAD.url en download het installatieprogramma van de Standard Edition
   om Unlimited te installeren of bij te werken.
   NFSMW-Unlimited-Standard-Setup.exe

2. Open PowerShell in de downloadmap. Vergelijk het resultaat met de waarde voor
   het EXE-bestand in SHA256SUMS.txt (SHA256-GITHUB.url). Download het bestand bij
   een afwijking opnieuw voordat je het installeert.

   PowerShell  ·  SHA-256
   (Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash

3. Sluit het spel en maak een back-up van je spelvoortgang. Start het EXE-bestand
   van de Standard Edition en kies de spelmap met speed.exe. Laat het videoveld
   leeg om je huidige video’s te behouden.

4. Start het spel via je gebruikelijke snelkoppeling. Selecteer DirectX 9, schakel
   Xbox 360-effecten in bij de video-opties en start het spel opnieuw om de Xbox
   360-renderer te gebruiken.

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt

Full Edition 1.1.0  ·  Optionele extra’s  ·  Google Drive  ·  14,22 GB
──────────────────────────────────────────────────────────────────────

Deze oudere editie bevat 8K-texturen, vernieuwde voertuigen, de Xbox 360-soundtrack
en 32 scènes in 4K. Als de Full Edition al is geïnstalleerd, heb je alleen de
Standard Edition nodig.

Download beide bestanden via FULL.url en bewaar ze onder hun oorspronkelijke naam
in dezelfde map. Vergelijk beide resultaten met de waarden in SHA256-FULL.url. Als
beide kloppen, start je eerst het EXE-bestand van de Full Edition. Installeer
daarna Standard 1.1.1 in dezelfde spelmap.

(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
