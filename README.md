# PStore — Perspicio Store

**Your apps. Your choice.** Loja de aplicativos nativa do Perspicio OS: rápida, minimalista, sem anúncios, sem contas e sem rastreamento.

![Início](docs/imagens/inicio.png)

## Instalar (Debian 13)

A Perspicio UI (`qml6-module-perspicio-ui`) precisa estar instalada. Depois, na pasta da PStore:

```sh
./build-deb.sh
sudo apt install ../pstore_0.1.10_amd64.deb
```

Na primeira vez, clique em **Atualizar catálogos**. O pacote `appstream` faz o APT baixar a lista de aplicativos; os ícones vêm do `apt-config-icons`.

Para desenvolver sem empacotar: `./build.sh`.

## O que ela faz

- Mostra cada aplicativo uma única vez, com os formatos `DEB`, `Flatpak` e `AppImage` abaixo do nome. Formatos diferentes só se juntam quando o identificador AppStream ou o `.desktop` é idêntico, nunca pela semelhança dos nomes.
- Antes de qualquer mudança, simula a operação e mostra tudo o que vem junto.
- Gerencia AppImages **locais** em `~/Applications`. Não pesquisa nem baixa AppImages. Os metadados vêm do próprio arquivo, sem executá-lo, e a confirmação de abertura vale para o conteúdo (SHA-256): arquivo alterado pede confirmação de novo, também pelo menu do sistema.
- Nunca roda como root: o PackageKit e o Flatpak pedem a autorização pelo Polkit.

O Flathub só é adicionado se você pedir, em **⋯ › Fontes de aplicativos**. Os repositórios do APT são só para consulta.

## Organização do código

| Pasta | Conteúdo |
|---|---|
| `src/backend` | `pstore-backend`: programa auxiliar sem Qt e sem privilégios. Lê a AppStream, agrupa os formatos, grava o SQLite e usa a libflatpak |
| `src/core` | Catálogo, PackageKit (D-Bus), AppImages e listagem de pastas do seletor de arquivos, sem interface |
| `src/app` | Ponte com o QML: operações, listas, configurações |
| `qml` | Interface, com a Perspicio UI |
| `data/native.json` | Base local dos apps nativos, complementada pelo índice APT em `src/core/nativecatalog`. Não guarda versões. Ícone: `assets/icons/native/<pacote>.svg` ou, na falta dele, o do catálogo AppStream do repositório |

**Repositório do Perspicio OS:** os apps nativos são instalados e atualizados a partir dele quando está entre as fontes do APT. A PStore lê X-PStore-Name e a descrição nas listas locais do APT com Origin Perspicio OS em segundo plano. O PackageKit determina versões e disponibilidade. A loja preserva os dados e a ordem da base local, ignora duplicatas e nomes antigos e nunca altera fontes.

**PStore e PConfig:** a PStore cuida dos aplicativos; as atualizações do sistema são abertas no PConfig quando ele está instalado.

Licença MIT. Testes, desempenho e limitações: [docs/RELATORIO.md](docs/RELATORIO.md). Para consultar o catálogo de outro aplicativo: [docs/CATALOGO.md](docs/CATALOGO.md).
