# Relatório técnico — PStore

## 0.1.4

Ambiente de teste: Ubuntu 25.04 em contêiner com KDE Frameworks, PackageKit 1.3.0, Perspicio UI 0.1.1 do repositório oficial e o DEB compilado contra o Qt 6.8.2, a versão do Debian 13. Não é o Debian 13 em hardware físico. Os AppImages de teste foram montados com o runtime oficial `type2-runtime`. Como o contêiner não tem FUSE, a execução usou `APPIMAGE_EXTRACT_AND_RUN=1`. O pendrive foi simulado com uma imagem ext4 montada em `/media/ana/PENDRIVE`.

| Item | Resultado |
|---|---|
| Testes automáticos (5 conjuntos, 2 novos casos de catálogo, 3 de AppImages, 5 do seletor, 2 nativos) | Todos passam |
| Seletor: pasta pessoal, Downloads, sistema de arquivos e pendrive | Aparecem; navegação por clique, duplo clique e teclado |
| Seletor nos temas claro e escuro | Cores da Perspicio UI nos dois |
| Importar do pendrive (copiar) | Arquivo em `~/Applications`; original intacto no pendrive |
| Substituir pela ficha, com o mesmo seletor | Versão nova no lugar; a antiga na lixeira; nova confirmação pedida |
| Pesquisa “vlc” com o AppImage do VLC (`org.videolan.vlc`) | Uma ficha, com AppImage instalado e DEB não instalado, cada um com sua versão, origem e ações |
| Pesquisa “gimp” com um AppImage que só tem `gimp.desktop` | Duas fichas: o nome parecido não junta |
| Ficha de AppImage com AppStream embutido | Desenvolvedor, licença, descrição e página oficial; campos ausentes não aparecem |
| Fichas de nativos (instalado, não instalado, com atualização) | Origem “Perspicio OS”, versões do APT, Instalar/Atualizar/Abrir/Remover conforme o estado |
| Primeira abertura pela loja | Pergunta; depois de confirmar, executa |
| Pelo menu, arquivo confirmado | Abre direto em cerca de 0,04 s, sem janela |
| Pelo menu, arquivo alterado depois da confirmação | Não executa; a janela avisa que o arquivo foi alterado |
| Remover pela ficha | Atalho do menu apagado, arquivo na lixeira, original em Downloads preservado |
| AppImage importado por versão anterior | Metadados lidos de novo em segundo plano, uma vez |
| Abertura da janela | Cerca de 0,3 s, como na 0.1.2 |

Observações:

- O menu passa a abrir AppImages sempre por `pstore --run-appimage`. Antes, depois da primeira confirmação, ele apontava direto para o arquivo, e uma alteração passaria sem aviso. O caminho rápido não cria a janela: confere a assinatura do arquivo e, só se ela mudou, a soma SHA-256. Com isso, os AppImages dependem da PStore instalada para abrir pelo menu.
- Os textos do diálogo genérico do Qt apareciam em inglês. O seletor próprio resolve isso. Além disso, as traduções do Qt são carregadas quando o pacote de traduções (`qt6-translations-l10n`) está instalado. Isso não acrescenta dependência.
- Capturas de tela de AppImages vêm do AppStream embutido como endereços da web. Elas seguem a mesma opção “Capturas de tela” das outras fichas.

## 0.1.2

Mesmo ambiente da 0.1.1 (Ubuntu 25.04 em contêiner, PackageKit 1.3.0, DEB compilado contra o Qt 6.8.2). O repositório real `perspicio-apt` foi servido localmente, com a chave oficial em `Signed-By`, porque o endereço `perspicioos.github.io` não é acessível daqui. A assinatura foi conferida (`Good signature`) e a origem informada pelo PackageKit foi `perspicio_os-alpha-main`.

| Item | Resultado |
|---|---|
| Testes automáticos (4 conjuntos) | Todos passam |
| Repositório fora das fontes | Aviso “não está entre as fontes”; nada para instalar |
| Configurado, sem lista e sem conexão | Aviso com “Atualizar catálogos”; erro claro ao tentar; nada muda |
| Conexão de volta | Aviso some; versões e origem “Perspicio OS” aparecem |
| Instalar PCalc (pacote real, assinado) | Funcionou |
| PImage sobre o Iris instalado | Confirmação mostra o Iris sendo removido; funcionou |
| Atualizar Pulse 0.0.9 → 0.1.0 | Funcionou; listado como aplicativo, enquanto o sistema foi para “Abrir no PConfig” |
| Abrir e remover PCalc | Funcionou |

### Correção antes da publicação

Problema: com todos os aplicativos nativos já instalados na versão do repositório, a seção dizia que a lista não tinha sido baixada. Causa: nesse caso o PackageKit devolve só o pacote instalado, e a PStore contava apenas os pacotes ainda não instalados. Sem nenhum, ela concluía que o repositório não respondia. URL, Suite e Codename não participavam do erro.

Correção: o estado do repositório vem das listas em `/var/lib/apt/lists`. O APT só grava essas listas depois de conferir a assinatura. O repositório é reconhecido pelo campo `Origin: Perspicio OS` do `InRelease`, e os `Packages` do mesmo repositório dão as versões publicadas. Um pacote oferecido pelo PackageKit é aceito se a origem for a oficial ou se a versão dele constar nessas listas.

| Situação | Resultado |
|---|---|
| Todos os nativos instalados e atualizados | Sem aviso; Abrir e Remover |
| PCalc não instalado | “Perspicio OS · 0.1.0” e Instalar |
| Pulse 0.0.9 instalado | “0.0.9 → 0.1.0” e Atualizar |
| Listas apagadas | Aviso de lista não baixada; “Atualizar catálogos” baixa a lista e o aviso some |
| Fonte com `Enabled: no` depois de `URIs:` | Aviso de repositório fora das fontes |

Limitação: listas guardadas compactadas (`Acquire::GzipIndexes`, comum em contêineres e incomum no desktop) não são lidas. Nesse caso vale só a origem informada pelo PackageKit, e o estado do repositório continua correto quando há algo a instalar.

Limitação: um repositório adicionado pelo administrador com o mesmo campo Origin seria tratado como oficial. A PStore não acrescenta fontes, e o APT só aceita listas com assinatura válida.

## 0.1.1

Compilada e testada num ambiente Ubuntu 25.04 em contêiner, com glibc 2.41, PackageKit 1.3.0, AppStream 1.0.4, Flatpak 1.16.0 e Qt do sistema 6.8.3. **Não foi um Debian 13.** O DEB foi compilado contra o Qt 6.8.2, a versão do Debian 13, e as dependências saíram com nomes e versões existentes nele.

| Item | Resultado |
|---|---|
| Testes automáticos (agora 4 conjuntos, com o catálogo nativo) | Todos passam |
| Instalar o DEB e atualizar por cima da 0.1.0 | Funcionou |
| 12 apps nativos, com a versão lida do gerenciador de pacotes | Conferido com pacotes de teste, não com os reais |
| Pacote antigo (`textus`) ainda instalado | Aparece e abre na linha do PText |
| Pacote de outro autor chamado `pulse` | Não é confundido com o Pulse |
| Atualizações do sistema | Com o PConfig, o botão executa `pconfig updates`; sem ele, a PStore continua atualizando |
| Instalar e remover DEB pelo PackageKit 1.3 | Funcionou |
| Serviço de pacotes que diz ter instalado sem instalar | A PStore confere e mostra a falha |
| Abrir até a primeira imagem | 222 a 340 ms (5 aberturas), como na 0.1.0 |

Pendências:

- O ícone do PImage foi redesenhado a partir de uma captura do ícone instalado, porque o SVG original não está no repositório `pimage`.
- Debian 13, Plasma, Wayland e os aplicativos nativos reais não foram testados aqui.

O restante deste documento é da 0.1.0.

---

# PStore 0.1.0

## Ambiente de teste

Não foi um Debian 13 com KDE. Foi um contêiner Ubuntu 24.04 sem placa de vídeo (2 núcleos), com Qt 6.8.4, PackageKit 1.2.8, AppStream 1.0.2 e Flatpak 1.14.6 reais, usuário comum, tela virtual X11 e a Perspicio UI 0.1.0 original. O catálogo do APT foi o real do Ubuntu (2.260 aplicativos). O Flathub não é acessível dali: o Flatpak foi testado com um repositório local assinado, de aplicativos fictícios (`tests/flatpak-fixture.sh`).

## Testado

| Item | Resultado |
|---|---|
| Testes automáticos (agrupamento, catálogo, AppImages) | 3 conjuntos, todos passam |
| Agrupamento: VLC e GIMP em DEB + Flatpak | Um resultado cada; “VLC Notes” e nomes iguais sem outra prova ficam separados |
| Instalar e remover DEB pela interface (galculator) | Funcionou |
| Atualizar DEB pela interface (vim, com 2 pacotes associados) | Funcionou |
| Instalar, atualizar (1.0 → 2.0) e remover Flatpak pela interface | Funcionou, em instalação do usuário |
| Cancelar uma instalação durante o download (Blender) | Funcionou; nada ficou instalado |
| Autorização negada pelo Polkit | Mensagem clara; nada mudou |
| Operação que removeria um pacote essencial | Recusada |
| AppImage: importar, abrir, duplicidade, substituir, remover | Funcionou, com o original preservado. A execução usou o modo de extração, porque o ambiente não oferece FUSE |
| AppImage malicioso com ícone apontando para fora | Ignorado, sem ler o arquivo de fora |
| Temas claro e escuro, janela mínima, primeira abertura, sem catálogo | Conferidos por imagem |
| Regras de empacotamento Debian | O pacote é gerado; aquele binário usa bibliotecas do ambiente de teste e **não serve** para o Debian 13 |

## Desempenho (neste ambiente)

| Medida | Valor |
|---|---|
| Abrir até a primeira imagem | 227 a 284 ms (6 aberturas, com os arquivos já em cache do sistema) |
| Montar o catálogo completo | 0,55 s, em processo separado (59 MB, devolvidos ao terminar) |
| Conferir se o catálogo mudou | cerca de 10 ms |
| Pesquisa, 2.265 aplicativos | mediana de 0,13 a 1,5 ms; pior caso 9,8 ms |
| Memória parada (PSS) | 164 MB; 182 MB depois de rolar o Explorar |
| CPU parada, 10 s | 0 ms |

A memória inclui o desenho por software, feito pelo processador por falta de placa de vídeo. No computador real deve ser diferente; vale medir.

## Não testado

- Debian 13, KDE Plasma, Wayland e o desfoque do KWin.
- Janela de senha do Polkit no KDE. As recusas e permissões foram testadas por regra.
- Flathub real: catálogo, instalação no sistema, botão **Adicionar Flathub** e ligar/desligar fontes.
- PackageKit 1.3 e Flatpak 1.16, versões mais novas que as usadas aqui.
- **Atualizar tudo** com muitos pacotes.
- Capturas de tela: os endereços não são acessíveis daqui. Só foi visto que, sem rede, a área some.
- Arrastar e soltar um AppImage; importar foi testado pela linha de comando.
- Entrada do AppImage no menu do KDE: o arquivo `.desktop` foi conferido, o menu não.
- AppImages do tipo 1 e de outras arquiteturas; repositório próprio do Perspicio OS.

## Limitações conhecidas

- O tamanho mostrado para DEB é o do pacote, sem as dependências. Elas aparecem na confirmação.
- Alguns pacotes do Debian usam identificadores antigos. Uma tabela curta e conferida cobre 9 casos; outros podem aparecer separados do Flatpak, o que é preferível a juntar aplicativos diferentes.
- Pacotes que fazem perguntas durante a instalação usam a resposta padrão.
- Remover um Flatpak não remove as bases compartilhadas que sobrarem.
- Os componentes de interface novos (etiqueta de formato, cartão, seletor, ícones de traço) aguardam aprovação visual para a Perspicio UI.
- Na Perspicio UI, um clique num botão de diálogo também aciona o botão que estiver atrás dele. A PStore se protege desativando o fundo; a biblioteca não foi alterada.
