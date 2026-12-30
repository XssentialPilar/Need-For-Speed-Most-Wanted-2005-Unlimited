Need for Speed Most Wanted (2005)  ·  Unlimited 1.1.1
Téléchargement et installation

Le jeu original pour Windows en version 1.3 doit déjà être installé. Si vous
souhaitez les bonus de la Full Edition, lisez d’abord la dernière section.

Standard Edition 1.1.1  ·  GitHub  ·  1,09 Go
─────────────────────────────────────────────

1. Ouvrez DOWNLOAD.url et téléchargez le programme d’installation de Standard pour
   installer ou mettre à jour Unlimited.
   NFSMW-Unlimited-Standard-Setup.exe

2. Ouvrez PowerShell dans le dossier de téléchargement. Comparez le résultat de la
   commande à la ligne de l’EXE dans SHA256SUMS.txt (SHA256-GITHUB.url). En cas de
   différence, téléchargez à nouveau le fichier avant de l’installer.

   PowerShell  ·  SHA-256
   (Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash

3. Fermez le jeu et sauvegardez vos parties. Lancez l’EXE de Standard et
   sélectionnez le dossier du jeu qui contient speed.exe. Laissez le champ des
   vidéos vide pour conserver les vidéos actuelles.

4. Lancez le jeu avec votre raccourci habituel. Pour utiliser le moteur de rendu
   Xbox 360, sélectionnez DirectX 9, activez les effets Xbox 360 dans les options
   vidéo, puis relancez le jeu.

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt

Full Edition 1.1.0  ·  Contenu facultatif  ·  Google Drive  ·  14,22 Go
───────────────────────────────────────────────────────────────────────

Cette édition antérieure comprend les textures 8K, les véhicules remastérisés, la
bande originale Xbox 360 et 32 scènes en 4K. Si Full est déjà installée, installez
uniquement Standard.

Téléchargez les deux fichiers via FULL.url et conservez-les dans le même dossier
sans les renommer. Comparez les deux résultats aux valeurs de SHA256-FULL.url. Si
les deux correspondent, lancez d’abord l’EXE de Full, puis installez Standard 1.1.1
dans le même dossier du jeu.

(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
