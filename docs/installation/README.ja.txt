Need for Speed Most Wanted (2005)  ·  Unlimited 1.1.1
ダウンロードとインストール

Windows 版のオリジナルゲーム（バージョン 1.3）が必要です。
Full Edition の追加コンテンツを利用する場合は、先に最後の項目をお読みください。

Standard Edition 1.1.1  ·  GitHub  ·  1.09 GB
─────────────────────────────────────────────

1. DOWNLOAD.url を開き、Unlimited の新規インストールまたは更新に使う Standard Edition のインストーラーをダウンロードします。
   NFSMW-Unlimited-Standard-Setup.exe

2. ダウンロード先のフォルダーで PowerShell を開きます。
   下のコマンドの結果を SHA256SUMS.txt（SHA256-GITHUB.url）の EXE ファイルの値と照合します。
   一致しない場合は、インストールする前にファイルを再度ダウンロードしてください。

   PowerShell  ·  SHA-256
   (Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash

3. ゲームを終了し、セーブデータをバックアップします。
   Standard Edition の EXE を実行し、speed.exe があるゲームフォルダーを選択します。
   現在のムービーを残すには、ムービーの欄を空にします。

4. 通常のショートカットからゲームを起動します。
   Xbox 360 の描画を使うには DirectX 9 を選択し、ビデオ設定で Xbox 360 エフェクトを有効にしてゲームを再起動します。

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt

Full Edition 1.1.0  ·  追加コンテンツ（任意）  ·  Google Drive  ·  14.22 GB
────────────────────────────────────────────────────────────────

この旧版には 8K テクスチャ、リマスターされた車両、Xbox 360 版のサウンドトラック、32 シーンの 4K 映像が含まれています。
Full Edition を導入済みの場合は、Standard Edition のみをインストールしてください。

FULL.url から両方のファイルをダウンロードし、名前を変えずに同じフォルダーに保存します。
下のコマンドの結果を SHA256-FULL.url の値と照合します。
両方が一致したら、先に Full Edition の EXE を実行し、続いて同じゲームフォルダーに Standard 1.1.1 をインストールします。

(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
