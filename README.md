# ZVE10 Unified

Pesquisa para uma versão modular dos mods da comunidade para a **Sony ZV-E10 de primeira geração, firmware 2.03**.

> **Nada aqui instala ou altera a câmera.** O projeto está na etapa 0: um verificador que roda só no computador. Nenhum módulo foi testado por nós em câmera real.

## Estado

| Etapa | Conteúdo | Situação |
| --- | --- | --- |
| 0 | Mapa de recursos e verificador de conflitos | pronta |
| 1 | Base de compilação, com testes offline | a fazer |
| 2 | Backup completo da câmera | a fazer |
| 3 | Recuperação por Pico testada | a fazer |
| 4 | Núcleo vazio na câmera | a fazer |
| 5 | Um módulo por vez | a fazer |

A análise dos projetos, os riscos e a arquitetura estão em [01-auditoria-e-arquitetura.md](01-auditoria-e-arquitetura.md).

## Usar o verificador

Precisa de Python 3.11 ou mais novo. Não há dependências.

```
python -m zvu_check listar
python -m zvu_check verificar cor.lut_dino exposicao.menus_dino
python -m zvu_check pares
python -m zvu_check projetos
python -m unittest discover -s testes -t .
```

`verificar` termina com código 0 (sem conflito conhecido), 1 (reprovado) ou 2 (erro). **Aprovado não quer dizer seguro na câmera**: o mapa vem da leitura do código e pode não conter endereços calculados durante a execução.

## Organização

- `modulos/`: um manifesto por recurso, com o que ele altera, o que controla e as falhas conhecidas.
- `mapa/`: identificação dos firmwares e endereços citados por mais de um projeto.
- `ferramentas/`: gera o mapa a partir de clones locais.
- `zvu_check/` e `testes/`: o verificador e seus testes.

Níveis: **A** relatado em câmera sem falha básica em aberto; **B** funciona, com ressalvas; **C** só offline; **D** teórico.

## O que nunca entra no repositório

Backups da câmera (contêm número de série e senhas de Wi-Fi), firmware da Sony, binários, fotos de teste e arquivos `.env`. O `.gitignore` e um teste automático cuidam disso.

## Créditos e licença

GPL-3.0. Os endereços e bytes nos manifestos vêm de:

- [nolan2628/ZVE10-Plugin](https://github.com/nolan2628/ZVE10-Plugin) (GPL-3.0)
- [dino2048/ZV-E10-Custom-LUT](https://github.com/dino2048/ZV-E10-Custom-LUT) e [ZV-E10-Mods](https://github.com/dino2048/ZV-E10-Mods) (GPL-3.0)
- [qn06142/zv-e10-re](https://github.com/qn06142/zv-e10-re) (MIT)

Projeto independente, sem relação com a Sony.
