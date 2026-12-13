Most Wanted Unlimited v1.1.0

Download e instalação

1. Escolha um pacote. Os três precisam do Most Wanted (2005) original para PC com Windows, versão 1.3.
• Edição compacta (777 MB). Baixe NFSMW-Unlimited-Compact-Setup.exe no GitHub para instalar ou atualizar o Unlimited.
• Edição completa (14,22 GB). Baixe NFSMW-Unlimited-Setup.exe e NFSMW-Unlimited-Setup-1.bin no Google Drive e guarde ambos na mesma pasta. Esta edição acrescenta texturas 8K, a trilha sonora do Xbox 360, 69 cenas NTSC localizadas e 209 arquivos remasterizados de veículos.
   32 cenas em 4K · Vozes conforme os vídeos instalados (ES / EN) · HEVC 3840 × 2160 · 30 FPS
• Atualização de console (591 MB). Baixe NFSMW-Unlimited-Console-Update.exe no GitHub se a sua instalação do Unlimited já tiver o pacote de texturas do Xbox 360.
2. Confira o SHA-256 de cada arquivo baixado. Use SHA256-GITHUB.url para a edição compacta ou a atualização de console e SHA256-FULL.url para os dois arquivos da edição completa. Troque o nome de exemplo no comando do PowerShell abaixo.
3. Feche o jogo e faça uma cópia dos seus saves. Execute o EXE escolhido e selecione a pasta do jogo que contém speed.exe. Na edição completa, execute o EXE na mesma pasta do BIN correspondente.
4. Abra o jogo pelo atalho de sempre. Para usar o renderizador do Xbox 360, selecione DirectX 9, ative os efeitos do Xbox 360 nas opções de vídeo e reinicie o jogo.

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
