# Changelog

## 0.1.1 — 2026-12-21

Integração do Perspicio OS. A interface não mudou.

- Catálogo nativo com os 12 aplicativos atuais: Fine, Vox, PImage, PText, PMedia, PPDF, PShot, PCalc, PZip, Pulse, PConfig e PStore.
- Iris, Textus e Audire saíram do catálogo. Quem ainda tiver um desses pacotes o vê, e abre, na linha do nome novo.
- O catálogo não guarda versões: a instalada vem do gerenciador de pacotes.
- Com o PConfig instalado, as atualizações do sistema são abertas nele; a PStore atualiza só os aplicativos.
- “Foi instalado” e “foi removido” só aparecem depois de conferir o estado real do sistema.
- Um app nativo só pode ser instalado a partir do futuro repositório do Perspicio OS, nunca de um pacote de mesmo nome.

## 0.1.0 — 2026-12-20

Primeira versão.

- Catálogo unificado de DEB (APT) e Flatpak: cada aplicativo aparece uma vez, com os formatos abaixo do nome.
- Pesquisa local por nome, categoria e formato (SQLite), sem depender da internet.
- Instalação, remoção e atualização, individual ou em conjunto, com progresso e cancelamento.
- Confirmação com tudo o que será instalado, atualizado ou removido junto.
- Seção de apps nativos do Perspicio OS, a partir de um catálogo local.
- Gerenciador de AppImages locais: importação, menu do KDE, substituição, remoção e duplicidades.
- Fontes de aplicativos e configurações no menu ⋯.
