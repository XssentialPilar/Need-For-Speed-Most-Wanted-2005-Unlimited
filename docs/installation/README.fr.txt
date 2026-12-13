Most Wanted Unlimited v1.1.0

Téléchargement et installation

1. Choisissez un paquet. Les trois nécessitent le jeu original Most Wanted (2005) pour PC Windows en version 1.3.
• Édition compacte (777 Mo). Téléchargez NFSMW-Unlimited-Compact-Setup.exe depuis GitHub pour installer Unlimited ou le mettre à jour.
• Édition complète (14,22 Go). Téléchargez NFSMW-Unlimited-Setup.exe et NFSMW-Unlimited-Setup-1.bin depuis Google Drive. Placez les deux fichiers dans le même dossier. Cette édition ajoute les textures 8K, la bande originale Xbox 360, 69 cinématiques NTSC localisées et 209 fichiers de véhicules remastérisés.
   32 scènes en 4K · Voix selon les vidéos installées (ES / EN) · HEVC 3840 × 2160 · 30 FPS
• Mise à jour console (591 Mo). Téléchargez NFSMW-Unlimited-Console-Update.exe depuis GitHub si Unlimited dispose déjà du pack de textures Xbox 360.
2. Vérifiez le SHA-256 de chaque fichier téléchargé. Utilisez SHA256-GITHUB.url pour l’édition compacte et la mise à jour console, et SHA256-FULL.url pour les deux fichiers de l’édition complète. Remplacez le nom de fichier d’exemple dans la commande PowerShell ci-dessous.
3. Fermez le jeu et sauvegardez vos parties. Lancez l’EXE choisi et sélectionnez le dossier du jeu contenant speed.exe. Pour l’édition complète, lancez l’EXE depuis le même dossier que le BIN correspondant.
4. Lancez le jeu avec votre raccourci habituel. Pour utiliser le moteur de rendu Xbox 360, sélectionnez DirectX 9, activez les effets Xbox 360 dans les options vidéo, puis relancez le jeu.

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
