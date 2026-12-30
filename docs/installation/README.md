# Unlimited 1.1.1 · Download and installation

[Download Standard Edition 1.1.1](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe) · [SHA-256 checksums](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt) · [Download all 12 guides](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Download-Guide.zip)

## Standard Edition 1.1.1

Use this single 1.09 GB installer for a new installation or an update. You need the original Windows PC game, Need for Speed Most Wanted (2005), version 1.3. If you want the optional [Full Edition extras](#full-edition-110), read that section before installing.

1. Download `NFSMW-Unlimited-Standard-Setup.exe` and `SHA256SUMS.txt`.
2. Open PowerShell in the download folder and run the command below. Compare the result with the installer entry in `SHA256SUMS.txt`. If they differ, download the installer again.
3. Close the game and back up your saves. Run the Standard EXE and choose the game folder containing `speed.exe`. Leave the optional video field blank to keep your current videos.
4. Start the game with your usual shortcut. To use the Xbox 360 renderer, select DirectX 9, enable Xbox 360 effects in Video and restart the game.

```powershell
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash
```

## Localized guides

The ZIP includes this index, 12 text guides and four Windows shortcuts. Extract the ZIP before using the shortcuts. Each guide also includes the direct links.

| Language | Guide |
| --- | --- |
| Dansk | [Download og installation](README.da.txt) |
| Deutsch | [Download und Installation](README.de.txt) |
| English | [Download and installation](README.en.txt) |
| Español | [Descarga e instalación](README.es.txt) |
| Français | [Téléchargement et installation](README.fr.txt) |
| Italiano | [Download e installazione](README.it.txt) |
| 日本語 | [ダウンロードとインストール](README.ja.txt) |
| Nederlands | [Downloaden en installeren](README.nl.txt) |
| Polski | [Pobieranie i instalacja](README.pl.txt) |
| Português | [Download e instalação](README.pt.txt) |
| Русский | [Загрузка и установка](README.ru.txt) |
| Svenska | [Nedladdning och installation](README.sv.txt) |

## Full Edition 1.1.0

[Optional Full Edition files on Google Drive](https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link) · [SHA-256 for both files](https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt)

This earlier 14.22 GB release includes 8K textures, 209 remastered vehicle files, the Xbox 360 soundtrack and 32 distinct 4K scenes across 69 localized video files. If Full is already installed, just run Standard 1.1.1.

To add these extras, download `NFSMW-Unlimited-Setup.exe` and `NFSMW-Unlimited-Setup-1.bin` into the same folder. Keep their original names. Verify both hashes in PowerShell against the Full Edition checksums. If both match, run the Full EXE first. Then install Standard 1.1.1 in the same game folder to update Unlimited.

```powershell
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash
```
