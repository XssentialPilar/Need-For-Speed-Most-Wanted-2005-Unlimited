Most Wanted Unlimited v1.1.0

Загрузка и установка

1. Выберите пакет. Для всех трёх нужна оригинальная игра Most Wanted (2005) для Windows на ПК, версия 1.3.
• Компактное издание (777 МБ). Скачайте NFSMW-Unlimited-Compact-Setup.exe с GitHub, чтобы установить или обновить Unlimited.
• Полное издание (14,22 ГБ). Скачайте NFSMW-Unlimited-Setup.exe и NFSMW-Unlimited-Setup-1.bin с Google Диска. Сохраните оба файла в одной папке. В издание входят текстуры 8K, саундтрек Xbox 360, 69 локализованных роликов NTSC и 209 обновлённых файлов автомобилей.
   32 сцены в 4K · Озвучка зависит от установленных роликов (ES / EN) · HEVC 3840 × 2160 · 30 FPS
• Консольное обновление (591 МБ). Скачайте NFSMW-Unlimited-Console-Update.exe с GitHub, если в Unlimited уже установлен пакет текстур Xbox 360.
2. Проверьте сумму SHA-256 каждого загруженного файла. Откройте SHA256-GITHUB.url для компактного издания или обновления и SHA256-FULL.url для обоих файлов полного издания. Подставьте нужное имя файла в команду PowerShell ниже.
3. Закройте игру и сделайте резервную копию сохранений. Запустите выбранный EXE и укажите папку игры с файлом speed.exe. Для полного издания запускайте EXE из папки с соответствующим BIN.
4. Запустите игру привычным ярлыком. Для графики Xbox 360 выберите DirectX 9, включите эффекты Xbox 360 в настройках видео и перезапустите игру.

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
