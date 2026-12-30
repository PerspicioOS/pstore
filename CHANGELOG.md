# Changelog

## 0.1.10 — 2026-12-30

- O catálogo local ganhou um contrato público, com número de versão: outros aplicativos, como o Scout, podem consultá-lo sem depender das tabelas internas. Está em `docs/CATALOGO.md`. O catálogo é refeito uma vez, na primeira abertura.

## 0.1.9 — 2026-12-30

- `pstore --app <identificador>` abre a página de um aplicativo do catálogo, também com a PStore já aberta. O `.desktop` declara `X-Perspicio-ShowApp=true`, para outros aplicativos saberem que podem pedir.

## 0.1.8 — 2026-12-29

- A aba Início mostra todos os aplicativos nativos do repositório. Antes ficava só com os que já vinham na PStore, porque o compilador de QML descartava as leituras que avisam a página das mudanças.
- O mesmo defeito foi corrigido em Apps nativos, Atualizações, AppImages e na ficha do aplicativo. Um teste novo recusa esse padrão no código.

## 0.1.7 — 2026-12-29

- Aplicativos nativos mostram ícone, descrição e capturas de tela antes de instalar, a partir do catálogo AppStream do repositório do Perspicio OS. Sem esse catálogo, tudo continua como antes.
- Inclui o ícone do PVault. Um nativo ainda sem ícone usa o ícone genérico de aplicativo, não mais o de imagem.

## 0.1.6 — 2026-12-26

- Descobre novos aplicativos nativos pelas listas locais do APT em segundo plano e preserva o catálogo original.

## 0.1.5 — 2026-12-26

- Adiciona o PEmoji ao catálogo de aplicativos nativos com ícone e descrição em português.

## 0.1.4 — 2026-12-24

- Seletor de arquivos próprio, no visual Liquid Glass da Perspicio UI (temas claro e escuro), com acesso direto à pasta pessoal, a Downloads, ao sistema de arquivos e aos dispositivos externos montados. É o mesmo para importar e para substituir AppImages, e mostra só AppImages ou todos os arquivos. Substitui o diálogo genérico do Qt, que tinha textos em inglês.
- Os textos do próprio Qt passam a usar o idioma do sistema quando a tradução está instalada.
- Fichas técnicas também para aplicativos nativos e AppImages: basta clicar na linha. É o mesmo componente dos DEB e Flatpak, com nome, ícone, versão, tamanho, descrição, desenvolvedor, licença, origem, página oficial e capturas de tela, só quando essas informações existem.
- AppImages: ações Abrir, Substituir e Remover na ficha; nome, descrição, licença, desenvolvedor, página e capturas lidos do AppStream embutido no arquivo, sem executá-lo. AppImages importados por versões anteriores são lidos de novo em segundo plano, uma vez.
- AppImages importados aparecem na pesquisa geral. DEB, Flatpak e AppImage do mesmo aplicativo ficam na mesma ficha só quando o identificador AppStream ou o nome do .desktop é idêntico; nomes parecidos não bastam. Cada formato mantém versão, estado, origem e ações próprios.
- Segurança: a confirmação de abertura de um AppImage fica ligada ao conteúdo do arquivo (SHA-256). Se o arquivo for substituído ou alterado, a PStore pede confirmação de novo, também quando ele é aberto pelo menu do sistema. Pelo menu, um arquivo já confirmado e inalterado abre direto, sem mostrar a janela da PStore.
- Testes novos: catálogo unificado (sem duplicar e sem associar por nome), AppStream embutido, confiança por conteúdo, migração dos dados da 0.1.3, seletor de arquivos e leitura das listas do APT.

## 0.1.3 — 2026-12-23

- Automated Debian builds and cryptographically verified build provenance.

## 0.1.2 — 2026-12-21

- Apps nativos: o repositório oficial do Perspicio OS é consultado pelo PackageKit, que usa as listas e as assinaturas já conferidas pelo APT. A seção não depende mais de metadados AppStream, que esse repositório não publica.
- Instalar, atualizar, remover e abrir cada aplicativo nativo conforme o estado real; a versão disponível vem do gerenciador de pacotes.
- A origem oficial aparece como “Perspicio OS”.
- Mensagens distintas para repositório fora das fontes, lista não baixada (sem conexão) e serviço de pacotes indisponível; o aviso some quando o repositório responde.
- Atualizações de aplicativos nativos ficam na PStore, mesmo com o PConfig instalado.
- Corrigida a leitura da origem de pacotes já instalados (“+manual:…”).
- Corrigido: com todos os aplicativos nativos instalados na versão do repositório, a seção dizia que a lista do repositório não tinha sido baixada. A disponibilidade agora vem das listas que o APT baixou e conferiu, identificadas pelo campo Origin (“Perspicio OS”), sem depender de URL, Suite ou Codename. As versões oferecidas pelo PackageKit também são conferidas nessas listas.
- Fontes deb822 com “Enabled: no” depois de “URIs:” passam a ser reconhecidas como desativadas.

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
