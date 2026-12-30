Need for Speed Most Wanted (2005)  ·  Unlimited 1.1.1
Загрузка и установка

Требуется установленная оригинальная игра для Windows версии 1.3. Если вам нужны
дополнения из Full Edition, сначала прочитайте последний раздел.

Standard Edition 1.1.1  ·  GitHub  ·  1,09 ГБ
─────────────────────────────────────────────

1. Откройте DOWNLOAD.url и скачайте установщик Standard Edition для установки или
   обновления Unlimited.
   NFSMW-Unlimited-Standard-Setup.exe

2. Откройте PowerShell в папке загрузки. Сравните результат с контрольной суммой
   EXE-файла в SHA256SUMS.txt (SHA256-GITHUB.url). Если значения различаются,
   скачайте файл заново перед установкой.

   PowerShell  ·  SHA-256
   (Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash

3. Закройте игру и создайте резервную копию сохранений. Запустите EXE-файл Standard
   Edition и укажите папку игры с файлом speed.exe. Чтобы сохранить текущие ролики,
   оставьте поле для видео пустым.

4. Запустите игру привычным ярлыком. Для графики Xbox 360 выберите DirectX 9,
   включите эффекты Xbox 360 в настройках видео и перезапустите игру.

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt

Full Edition 1.1.0  ·  Дополнительные материалы  ·  Google Drive  ·  14,22 ГБ
─────────────────────────────────────────────────────────────────────────────

Это предыдущее издание включает текстуры 8K, обновлённые автомобили, саундтрек Xbox
360 и 32 сцены в 4K. Если Full Edition уже установлена, установите только Standard
Edition.

Скачайте оба файла по ссылке FULL.url и сохраните их в одной папке под исходными
именами. Сравните обе контрольные суммы со значениями по ссылке SHA256-FULL.url.
Если обе совпадают, сначала запустите EXE-файл Full Edition, а затем установите
Standard 1.1.1 в ту же папку игры.

(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
