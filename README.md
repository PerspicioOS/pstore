# PStore — Perspicio Store

**Your apps. Your choice.** Loja de aplicativos nativa do Perspicio OS: rápida, minimalista, sem anúncios, sem contas e sem rastreamento.

![Início](docs/imagens/inicio.png)

## Instalar (Debian 13)

A Perspicio UI (`qml6-module-perspicio-ui`) precisa estar instalada. Depois, na pasta da PStore:

```sh
./build-deb.sh
sudo apt install ../pstore_0.1.0_amd64.deb
```

Na primeira vez, clique em **Atualizar catálogos**. O pacote `appstream` faz o APT baixar a lista de aplicativos; os ícones vêm do `apt-config-icons`.

Para desenvolver sem empacotar: `./build.sh`.

## O que ela faz

- Mostra cada aplicativo uma única vez, com os formatos `DEB` e `Flatpak` abaixo do nome.
- Antes de qualquer mudança, simula a operação e mostra tudo o que vem junto.
- Gerencia AppImages **locais** em `~/Applications`. Não pesquisa nem baixa AppImages.
- Nunca roda como root: o PackageKit e o Flatpak pedem a autorização pelo Polkit.

O Flathub só é adicionado se você pedir, em **⋯ › Fontes de aplicativos**. Os repositórios do APT são só para consulta.

## Organização do código

| Pasta | Conteúdo |
|---|---|
| `src/backend` | `pstore-backend`: programa auxiliar sem Qt e sem privilégios. Lê a AppStream, agrupa os formatos, grava o SQLite e usa a libflatpak |
| `src/core` | Catálogo, PackageKit (D-Bus) e AppImages, sem interface |
| `src/app` | Ponte com o QML: operações, listas, configurações |
| `qml` | Interface, com a Perspicio UI |
| `data/native.json` | Catálogo dos apps nativos |

**Repositório próprio no futuro:** quando houver um repositório APT assinado cuja origem contenha “perspicio”, com metadados AppStream, a instalação dos apps nativos é liberada sozinha.

Licença MIT. Testes, desempenho e limitações: [docs/RELATORIO.md](docs/RELATORIO.md).
