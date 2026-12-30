Need for Speed Most Wanted (2005)  ·  Unlimited 1.1.1
Descarga e instalación

Necesitas el juego original para Windows en su versión 1.3. Si quieres los extras
de Full Edition, lee primero el último apartado.

Standard Edition 1.1.1  ·  GitHub  ·  1,09 GB
─────────────────────────────────────────────

1. Abre DOWNLOAD.url y descarga el instalador de Standard para instalar Unlimited
   por primera vez o actualizarlo.
   NFSMW-Unlimited-Standard-Setup.exe

2. Abre PowerShell en la carpeta de descarga. Compara el resultado del comando con
   la línea del EXE en SHA256SUMS.txt (SHA256-GITHUB.url). Si no coincide, vuelve a
   descargar el archivo antes de instalarlo.

   PowerShell  ·  SHA-256
   (Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash

3. Cierra el juego y haz una copia de tus partidas. Ejecuta el EXE de Standard y
   selecciona la carpeta del juego que contiene speed.exe. Deja vacío el campo de
   vídeos para conservar los actuales.

4. Abre el juego desde tu acceso directo habitual. Para usar el renderizador de
   Xbox 360, selecciona DirectX 9, activa Efectos de Xbox 360 en Vídeo y reinicia
   el juego.

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt

Full Edition 1.1.0  ·  Extras opcionales  ·  Google Drive  ·  14,22 GB
──────────────────────────────────────────────────────────────────────

Esta edición anterior incluye texturas 8K, vehículos remasterizados, la banda
sonora de Xbox 360 y 32 escenas en 4K. Si ya tienes Full, solo tienes que instalar
Standard.

Descarga ambos archivos desde FULL.url y guárdalos en la misma carpeta sin
cambiarles el nombre. Compara los dos resultados con SHA256-FULL.url. Si ambos
coinciden, ejecuta primero el EXE de Full y luego instala Standard 1.1.1 en la
misma carpeta del juego.

(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
