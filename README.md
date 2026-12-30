# ZVE10 Unified

Um pacote modular de funções novas para a **Sony ZV-E10 de primeira geração, firmware 2.03**, reunindo os melhores projetos da comunidade. O firmware da Sony continua na câmera. O nosso código entra por USB, só na RAM, com a câmera já ligada, e some ao tirar a energia.

> **Ainda não instale nada daqui na câmera.** Nada foi testado por nós em câmera real, nem o núcleo nem os módulos.

## Funções

| Situação | Significado |
| --- | --- |
| **Integrada** | O código já está aqui e passa nos testes no computador. Falta a câmera |
| **Na fila** | Funciona no projeto de origem, segundo o autor. Ainda não está aqui |
| **Em espera** | Tem falha aberta ou risco que precisa ser resolvido antes |
| **Fora** | Não entra, pelo motivo indicado |

### Foto

| Função | Situação | Origem |
| --- | --- | --- |
| Dupla exposição de 24 MP com fantasma no visor e 7 modos | **Integrada** ([detalhes](nucleo/dupla/LEIAME.md)). Liga pelo menu ou pela lixeira | Custom LUT |
| Velocidade mínima com ISO automático | **Integrada** | ZV-E10-Mods |
| Medição pontual ligada ao foco, trava de exposição no disparador, ajuste padrão de exposição | **Integrada** | ZV-E10-Mods |
| Trava do balanço de branco no disparador e nos botões | **Integrada** | ZV-E10-Mods |
| Redução de ruído com 4 fotos (MFNR) | **Integrada** | ZV-E10-Mods |
| Velocidade mínima conforme a distância focal | Em espera: grava código no processador de imagem. A versão fixa, acima, já atende | Plugin |
| Bracketing de foco | Em espera: há relato de que a escolha do ponto não cancela o disparo | Custom LUT, Plugin |
| Bracketing de filtros: a mesma foto em 2 ou 3 estilos | Na fila | Plugin |
| Mostrar o ponto de foco na reprodução | Na fila | Plugin |
| Guia de poses no visor | Na fila | Plugin |
| RAW de 14 bits em rajada | Fora: o próprio autor pede para não usar | Plugin |
| Super rajada | Não existe ainda: é só um plano do autor | Plugin |

### Cor

| Função | Situação | Origem |
| --- | --- | --- |
| Filtros direto no JPEG e no vídeo, importados pelo cartão | Em espera: o motor do Custom LUT troca até 8 trechos de código do processador de imagem, na memória. Precisa de testes próprios antes. Só um dos dois motores pode ficar ativo | Custom LUT ou Plugin |
| Calibração da tela, sem alterar os arquivos | Na fila | Custom LUT, Plugin |
| LUT de monitoração para Log e HLG | Na fila | Plugin |
| Ajuste de cor por toque | Na fila | Plugin |

### Vídeo

| Função | Situação | Origem |
| --- | --- | --- |
| 1080p em 4:2:2, 8 bits, 100 Mb/s, de todo o quadro ou da leitura em 4.9K | **Integrada, bloqueada de fábrica**. Só aparece liberada com `video=1` na lista de módulos. Risco maior: troca código do processador de imagem, só na memória. Use com 24p ou 30p. **A câmera não reproduz esses vídeos**, só o computador | Plugin |
| 4K em 4:2:2, 8 bits, cerca de 100 Mb/s, 24p, 25p e 30p | **Integrada, experimental e bloqueada de fábrica** (`video4k=1`). Troca nove pontos de tabela do codificador, nenhum código. O autor relata um vídeo assim na A7 III. Na ZV-E10, outro projeto relata um 4K de 230 Mb/s com a mesma tabela, mas não em 4:2:2. Confira antes com `zvu_check video` | [bionz-x-research](https://github.com/ivica00/bionz-x-research) (`cine422`, E0824), [zv-e10-re](https://github.com/qn06142/zv-e10-re) (`bitrate_boost`) |
| 4K a 60 quadros | Fora por enquanto: no modo 4K o sensor lê cada linha em cerca de 11,7 µs (840 ciclos a 72 MHz). As 2160 linhas levam 25 ms, o que dá no máximo uns 40 quadros por segundo. Exigiria um modo novo do sensor | cálculo nosso, com medidas de [zv-e10-re](https://github.com/qn06142/zv-e10-re) (`B5_UHD.md`) |
| Vídeo de 10 bits | Fora: são 8 bits reais num arquivo de 10 | Plugin |
| 4K a 150 Mb/s | Em espera: altera o código do processador de imagem, na memória | Plugin |
| Travar a exposição durante a gravação | **Integrada**. Liga na aba do menu | Plugin |
| Molduras de proporção na tela: 9:16, 4:5, 1:1 e 2.39:1 | **Integrada**. Liga na aba do menu | Plugin, Custom LUT |
| Open Gate 3:2 | Em espera: a câmera reinicia no 2.03 (#181, aberta) | Plugin |
| Vídeo RAW de 12 bits pelo USB | Na fila. Exige computador ligado e não grava no cartão | Plugin |

### Controles e sistema

| Função | Situação | Origem |
| --- | --- | --- |
| Aba "ZVE10 Unified" no menu da câmera, que lembra as escolhas ao desligar | **Integrada** | Custom LUT |
| Desligar após 3 partidas com falha | **Integrada** | nosso núcleo |
| Conferir firmware e bytes antes de agir | **Integrada** | nosso núcleo |
| Carregar só na RAM: some ao tirar a energia | **Integrada**, é o caminho escolhido ([detalhes](04-instalacao.md)). Testada num Linux ARM emulado. Na câmera, a imagem da lente voltou depois do modo de serviço sem desligar; o núcleo ainda não foi carregado nela | nosso núcleo, ideia de [zv-e10-re](https://github.com/qn06142/zv-e10-re) |
| Instalar e remover com volta automática | Só na câmera simulada ([detalhes](04-instalacao.md)) | nosso núcleo |
| Toque nos menus e na reprodução | Na fila | Custom LUT, Plugin |
| Funções novas na alavanca de zoom | Na fila | Custom LUT, Plugin |
| Seletor de modos virtual e pular o S&Q | Na fila | Plugin |
| Enviar fotos por Wi-Fi: álbum no navegador e FTP | Na fila | Plugin |
| Som do obturador personalizado | Na fila | Plugin |
| Temperatura do corpo na tela, com erro estimado de 2 a 3 graus | **Integrada**. Liga na aba do menu | Plugin |
| Wi-Fi de 5 GHz | Em espera: o canal precisa respeitar as regras do Brasil | ZV-E10-Mods, Plugin |
| Girar ISO, obturador e abertura com a câmera na vertical | Na fila. A leitura da posição existe no Plugin. As funções que dão os valores foram achadas pelo nome, em pesquisa de outro modelo; o formato precisa ser lido no `viewUnified2.so` do backup | Plugin, [bionz-x-research](https://github.com/ivica00/bionz-x-research) |
| Interface das câmeras novas (ZV-1M2, ZV-E10 II) | Fora: grava uma imagem inteira do sistema. O próprio autor proíbe o uso por quem não é desenvolvedor, por risco de inutilizar a câmera | Astra |

### Menor risco primeiro

A regra do projeto é o menor risco possível de inutilizar a câmera. Nenhum risco aqui é zero.

| Nível | O que entra | Pior caso esperado |
| --- | --- | --- |
| 1 | `entrar conferir`: só lê, pela RAM | Nada é alterado no programa da câmera |
| 2 | Aba, trava, molduras e temperatura, pela RAM | Travamento; tirar a bateria desfaz |
| 3 | Dupla exposição de 24 MP, que usa um módulo do kernel | Reinício da câmera e perda da foto |
| 4 | Vídeo 4K 4:2:2: só tabelas | Vídeo estragado ou travamento; trava própria |
| 5 | Vídeo HD 4:2:2: troca código do processador de imagem | O mesmo, com chance maior; trava própria |
| Depois | Instalação permanente, só para os menus de exposição | Câmera que não liga: Pico |
| Nunca | Trocar o sistema, a partida rápida ou as áreas `boot` | Câmera que não liga |

Só se passa ao nível seguinte depois de o anterior funcionar na câmera. Uma função que falha volta a ficar bloqueada.

### Ordem de trabalho

Escolhida para esporte, retrato, vídeo e marketing:

1. dupla exposição de 24 MP;
2. filtros de cor;
3. envio de fotos por Wi-Fi.

**Por que não usar um projeto pronto como base:** o Plugin é o mais completo, mas a dupla exposição dele chega só a cerca de 6 MP e tem reinícios relatados. O Custom LUT tem a de 24 MP, mas carrega pelo `/etc/ld.so.preload`, onde uma falha pode impedir a câmera de ligar. O nosso núcleo usa o carregamento do Plugin e recebe o melhor de cada um.

**Extra, no computador:** [ferramentas/dupla-exposicao.html](ferramentas/dupla-exposicao.html) junta duas fotos já tiradas.

## Estado

| Etapa | Conteúdo | Situação |
| --- | --- | --- |
| 0 | Mapa de recursos e verificador de conflitos | pronta |
| 1 | Base de compilação, com testes offline | pronta |
| 2 | Backup completo da câmera | feito e conferido em 30/12/2026; falta a segunda cópia em outro disco |
| 3 | Recuperação por Pico testada | roteiro pronto; teste a fazer |
| 4 | Carregar só na RAM, na câmera | pronto em emulação; câmera a fazer |
| 5 | Um módulo por vez | menus de exposição e motor de dupla exposição testados no computador; câmera a fazer |

- [01-auditoria-e-arquitetura.md](01-auditoria-e-arquitetura.md): análise dos projetos, riscos e arquitetura.
- [02-backup-e-recuperacao.md](02-backup-e-recuperacao.md): como salvar a câmera antes e recuperá-la depois.
- [03-fusao.md](03-fusao.md): o que foi integrado de cada projeto e a comparação das duplas exposições.
- [04-instalacao.md](04-instalacao.md): como o núcleo entra só na RAM, e o caminho permanente guardado para depois.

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
python -m zvu_check video PASTA
python -m zvu_check ensaiar PASTA LIBZVU
python -m zvu_check impressoes PASTA
python -m unittest discover -s testes -t .
```

`verificar` termina com código 0 (sem conflito conhecido), 1 (reprovado) ou 2 (erro). **Aprovado não quer dizer seguro na câmera**: o mapa vem da leitura do código e pode não conter endereços calculados durante a execução.

## Núcleo e compilação

O núcleo em `nucleo/` carrega, confere processo e firmware 2.03, conta partidas e para de agir após 3 seguidas sem confirmação. Uma partida é confirmada depois de 20 segundos ligada. Criar `/setting/zvu/DESLIGADO` o desativa. Módulos só ligam se pedidos em `/setting/zvu/modulos`.

Ele só reescreve dois arquivos pequenos que o instalador deixa prontos: o de estado, com 3 bytes, e o das escolhas da aba, com 6. Nunca cria, aumenta ou apaga arquivos na câmera.

A compilação ocorre só no GitHub Actions, com compilador e pacotes de versão fixa. Cada envio passa por:

1. testes do verificador e da lógica do núcleo;
2. duas compilações, que precisam sair idênticas;
3. checagem estrutural por lista fechada (`python -m zvu_check binario ARQUIVO`);
4. carga real pela glibc 2.11.3 ARM em emulação, incluindo falhas simuladas;
5. os módulos contra uma imitação do menu, incluindo o recuo diante de bytes diferentes;
6. o motor de dupla exposição contra um hardware falso, com defeito em cada chamada;
7. a aba do menu e o botão da lixeira numa câmera imitada;
8. a entrada só na RAM, com essa câmera já ligada, dentro de um Linux ARM completo emulado.

**Limite conhecido:** desligar a câmera antes de 20 segundos, três vezes seguidas, também faz o núcleo parar. Ele não distingue isso de travamento. O efeito é só ficar inativo até o estado ser refeito.

**O que isso não cobre:** o kernel, o hardware e o `im.elf` verdadeiro da câmera. A glibc do teste é 2.11.3; a da câmera, 2.11.2.

## Organização

- `modulos/`: um manifesto por recurso, com o que ele altera, o que controla e as falhas conhecidas.
- `mapa/`: firmwares, partições e endereços citados por mais de um projeto.
- `ferramentas/`: dupla exposição e gerador do mapa.
- `terceiros/`: código de outros autores, sem alterações.
- `nucleo/`, `ram/` e `ci/`: o núcleo, o carregador só na RAM e os scripts que os compilam e testam.
- `zvu_check/` e `testes/`: o verificador e seus testes.

Níveis: **A** relatado em câmera sem falha básica em aberto; **B** funciona, com ressalvas; **C** só offline; **D** teórico.

## O que nunca entra no repositório

Backups da câmera (contêm número de série e senhas de Wi-Fi), firmware da Sony, binários, fotos de teste e arquivos `.env`. O `.gitignore` e um teste automático cuidam disso.

## Créditos e licença

GPL-3.0. Os endereços e bytes nos manifestos vêm de:

- [nolan2628/ZVE10-Plugin](https://github.com/nolan2628/ZVE10-Plugin) (GPL-3.0)
- [dino2048/ZV-E10-Custom-LUT](https://github.com/dino2048/ZV-E10-Custom-LUT) e [ZV-E10-Mods](https://github.com/dino2048/ZV-E10-Mods) (GPL-3.0). O código dos menus de exposição é do ZV-E10-Mods, e o motor de dupla exposição deriva do Custom-LUT
- [qn06142/zv-e10-re](https://github.com/qn06142/zv-e10-re) (MIT)
- [dino2048/zv-e10-toolkit](https://github.com/dino2048/zv-e10-toolkit) (MIT): tabela de partições e método de backup e recuperação. Nenhum código incluído.

Projeto independente, sem relação com a Sony.
