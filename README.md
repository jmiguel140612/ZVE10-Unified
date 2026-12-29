# ZVE10 Unified

Pesquisa para uma versão modular dos mods da comunidade para a **Sony ZV-E10 de primeira geração, firmware 2.03**.

> **Não instale nada daqui na câmera.** Tudo roda só no computador. Nada foi testado por nós em câmera real, nem o núcleo nem os módulos.

**Dupla exposição no computador:** abra [ferramentas/dupla-exposicao.html](ferramentas/dupla-exposicao.html) no navegador. Não depende da câmera.

## Estado

| Etapa | Conteúdo | Situação |
| --- | --- | --- |
| 0 | Mapa de recursos e verificador de conflitos | pronta |
| 1 | Base de compilação, com testes offline | pronta |
| 2 | Backup completo da câmera | roteiro e conferidor prontos; backup a fazer |
| 3 | Recuperação por Pico testada | roteiro pronto; teste a fazer |
| 4 | Núcleo vazio na câmera | a fazer |
| 5 | Um módulo por vez | menus de exposição integrados e testados em emulação; câmera a fazer |

- [01-auditoria-e-arquitetura.md](01-auditoria-e-arquitetura.md): análise dos projetos, riscos e arquitetura.
- [02-backup-e-recuperacao.md](02-backup-e-recuperacao.md): como salvar a câmera antes e recuperá-la depois.
- [03-fusao.md](03-fusao.md): o que foi integrado de cada projeto e a comparação das duplas exposições.
- [04-instalacao.md](04-instalacao.md): como o núcleo entrará na partida e o que a simulação mostrou.

## Usar o verificador

Precisa de Python 3.11 ou mais novo. Não há dependências.

```
python -m zvu_check listar
python -m zvu_check verificar cor.lut_dino exposicao.menus_dino
python -m zvu_check pares
python -m zvu_check projetos
python -m zvu_check backup PASTA
python -m zvu_check bibliotecas PASTA
python -m zvu_check dupla PASTA
python -m zvu_check ensaiar PASTA LIBZVU
python -m unittest discover -s testes -t .
```

`verificar` termina com código 0 (sem conflito conhecido), 1 (reprovado) ou 2 (erro). **Aprovado não quer dizer seguro na câmera**: o mapa vem da leitura do código e pode não conter endereços calculados durante a execução.

## Núcleo e compilação

O núcleo em `nucleo/` carrega, confere processo e firmware 2.03, conta partidas e para de agir após 3 seguidas sem confirmação. Uma partida é confirmada depois de 20 segundos ligada. Criar `/setting/zvu/DESLIGADO` o desativa. Módulos só ligam se pedidos em `/setting/zvu/modulos`.

Ele só reescreve um arquivo de 3 bytes que já precisa existir. Nunca cria, aumenta ou apaga arquivos na câmera.

A compilação ocorre só no GitHub Actions, com compilador e pacotes de versão fixa. Cada envio passa por:

1. testes do verificador e da lógica do núcleo;
2. duas compilações, que precisam sair idênticas;
3. checagem estrutural por lista fechada (`python -m zvu_check binario ARQUIVO`);
4. carga real pela glibc 2.11.3 ARM em emulação, incluindo falhas simuladas;
5. os módulos contra uma imitação do menu, incluindo o recuo diante de bytes diferentes.

**Limite conhecido:** desligar a câmera antes de 20 segundos, três vezes seguidas, também faz o núcleo parar. Ele não distingue isso de travamento. O efeito é só ficar inativo até o estado ser refeito.

**O que isso não cobre:** o kernel, o hardware e o `im.elf` verdadeiro da câmera. A glibc do teste é 2.11.3; a da câmera, 2.11.2.

## Organização

- `modulos/`: um manifesto por recurso, com o que ele altera, o que controla e as falhas conhecidas.
- `mapa/`: firmwares, partições e endereços citados por mais de um projeto.
- `ferramentas/`: dupla exposição e gerador do mapa.
- `terceiros/`: código de outros autores, sem alterações.
- `nucleo/` e `ci/`: o núcleo e os scripts que o compilam e testam.
- `zvu_check/` e `testes/`: o verificador e seus testes.

Níveis: **A** relatado em câmera sem falha básica em aberto; **B** funciona, com ressalvas; **C** só offline; **D** teórico.

## O que nunca entra no repositório

Backups da câmera (contêm número de série e senhas de Wi-Fi), firmware da Sony, binários, fotos de teste e arquivos `.env`. O `.gitignore` e um teste automático cuidam disso.

## Créditos e licença

GPL-3.0. Os endereços e bytes nos manifestos vêm de:

- [nolan2628/ZVE10-Plugin](https://github.com/nolan2628/ZVE10-Plugin) (GPL-3.0)
- [dino2048/ZV-E10-Custom-LUT](https://github.com/dino2048/ZV-E10-Custom-LUT) e [ZV-E10-Mods](https://github.com/dino2048/ZV-E10-Mods) (GPL-3.0). O código dos menus de exposição é do ZV-E10-Mods
- [qn06142/zv-e10-re](https://github.com/qn06142/zv-e10-re) (MIT)
- [dino2048/zv-e10-toolkit](https://github.com/dino2048/zv-e10-toolkit) (MIT): tabela de partições e método de backup e recuperação. Nenhum código incluído.

Projeto independente, sem relação com a Sony.
