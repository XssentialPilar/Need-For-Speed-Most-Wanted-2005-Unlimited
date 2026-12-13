Most Wanted Unlimited v1.1.0

ダウンロードとインストール

1. 用途に合うパッケージを選択します。いずれもオリジナルの Windows PC 版 Most Wanted (2005) バージョン 1.3 が必要です。
• コンパクト版（777 MB）。Unlimited を新規インストールまたは更新するには、GitHub から NFSMW-Unlimited-Compact-Setup.exe をダウンロードします。
• フル版（14.22 GB）。Google ドライブから NFSMW-Unlimited-Setup.exe と NFSMW-Unlimited-Setup-1.bin をダウンロードし、同じフォルダーに保存します。8K テクスチャ、Xbox 360 版の楽曲、各言語向けの NTSC カットシーン 69 ファイル、リマスターした車両データ 209 ファイルが追加されます。
   4K映像32本 · 音声はインストール済みの動画によって異なります (ES / EN) · HEVC 3840 × 2160 · 30 FPS
• コンソール版アップデート（591 MB）。Xbox 360 テクスチャパックを導入済みの Unlimited を更新するには、GitHub から NFSMW-Unlimited-Console-Update.exe をダウンロードします。
2. 各ファイルの SHA-256 を確認します。コンパクト版とアップデートは SHA256-GITHUB.url、フル版の 2 ファイルは SHA256-FULL.url を開いて確認します。下記の PowerShell コマンドでは、ファイル名を確認するファイルに置き換えてください。
3. ゲームを終了し、セーブデータをバックアップします。選んだ EXE を実行し、speed.exe があるゲームフォルダーを指定します。フル版の EXE は対応する BIN と同じフォルダーから実行します。
4. 通常のショートカットからゲームを起動します。Xbox 360 の描画を使うには DirectX 9 を選択し、ビデオ設定で Xbox 360 エフェクトを有効にしてゲームを再起動します。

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
