# Catálogo local: contrato público

`~/.cache/Perspicio/PStore/catalog.db` é um SQLite 3 que a PStore cria e refaz sozinha. Outros aplicativos do Perspicio OS
podem consultá-lo **só para leitura**, sem abrir a PStore e sem internet. Só o que está nesta página é estável.

| Item | Conteúdo |
|---|---|
| `meta`, chave `api` | versão do contrato: `1`. Sem a chave, o catálogo é de uma PStore anterior ao contrato |
| visão `api1_apps` | `id`, `key` (aceito por `pstore --app=`), `name`, `summary`, `icon` (caminho, ou `theme:nome`), `package` (pacote DEB, ou nulo), `formats` (`deb,flatpak,appimage`; nulo = sem oferta), `installed` (0 ou 1) |
| tabela `search` | FTS5 sem conteúdo: `name`, `alt`, `keywords`, `summary`. O `rowid` é o `id` da visão |

Regras para quem consulta:

- Abrir com `mode=ro`; nunca gravar, nem criar o arquivo quando ele não existe.
- Conferir `api` antes. Um número desconhecido não deve ser interpretado.
- Soltar a leitura logo: a PStore grava no mesmo arquivo. Se estiver ocupado, tentar depois.
- O arquivo é trocado inteiro quando o catálogo é refeito: conferir se ainda é o mesmo antes de reaproveitar a conexão.

Colunas novas podem ser acrescentadas à visão. Tirar ou mudar o sentido de uma delas exige `api2_apps` e `api = 2`.
