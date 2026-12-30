Need for Speed Most Wanted (2005)  ·  Unlimited 1.1.1
Download e instalação

É necessário ter instalado o jogo original para Windows, versão 1.3. Se quiser os
extras da Full Edition, leia primeiro a última secção.

Standard Edition 1.1.1  ·  GitHub  ·  1,09 GB
─────────────────────────────────────────────

1. Abra DOWNLOAD.url e transfira o programa de instalação da Standard Edition para
   instalar ou atualizar o Unlimited.
   NFSMW-Unlimited-Standard-Setup.exe

2. Abra o PowerShell na pasta de transferências. Compare o resultado com o valor do
   EXE em SHA256SUMS.txt (SHA256-GITHUB.url). Se não coincidir, transfira novamente
   o ficheiro antes de o instalar.

   PowerShell  ·  SHA-256
   (Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Standard-Setup.exe').Hash

3. Feche o jogo e faça uma cópia de segurança das partidas guardadas. Execute o EXE
   da Standard Edition e escolha a pasta do jogo que contém speed.exe. Deixe o
   campo dos vídeos em branco para manter os atuais.

4. Inicie o jogo com o atalho habitual. Para usar os gráficos da Xbox 360,
   selecione DirectX 9, ative os efeitos da Xbox 360 nas opções de vídeo e reinicie
   o jogo.

DOWNLOAD.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/NFSMW-Unlimited-Standard-Setup.exe

SHA256-GITHUB.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/releases/download/v1.1.1/SHA256SUMS.txt

Full Edition 1.1.0  ·  Extras opcionais  ·  Google Drive  ·  14,22 GB
─────────────────────────────────────────────────────────────────────

Esta edição anterior inclui texturas 8K, veículos remasterizados, a banda sonora da
Xbox 360 e 32 cenas em 4K. Se já instalou a Full Edition, só precisa de instalar a
Standard Edition.

Transfira os dois ficheiros através de FULL.url e guarde-os na mesma pasta com os
nomes originais. Compare os dois resultados com os valores de SHA256-FULL.url. Se
ambos coincidirem, execute primeiro o EXE da Full Edition e depois instale a
Standard 1.1.1 na mesma pasta do jogo.

(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup.exe').Hash
(Get-FileHash -Algorithm SHA256 -LiteralPath '.\NFSMW-Unlimited-Setup-1.bin').Hash

FULL.url
https://drive.google.com/drive/folders/1DQrzy52llUevAgsKr4RMWC3SNps6bStw?usp=drive_link

SHA256-FULL.url
https://github.com/XssentialPilar/Need-For-Speed-Most-Wanted-2005-Unlimited/blob/main/docs/checksums/v1.1.0-full.txt
