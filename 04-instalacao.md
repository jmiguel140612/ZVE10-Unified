# Instalação do núcleo

**Ainda não existe instalador para a câmera real.** O que existe é a sequência em `zvu_check/instalar.py`, testada só numa câmera simulada em memória. Ligá-la ao USB é decisão da etapa 4, depois do backup e do Fastboot provados.

## Caminho escolhido: carregar só na RAM

Em vez de mudar a partida, o computador enviará os arquivos por USB para `/tmp_bt`, que fica na RAM, e `ram/entrar.c` os encaixa no programa da câmera já ligado. Tirar a energia apaga tudo. A partida nunca é alterada, então `dmode`, `preload` e `kemco.txt` ficam de fábrica.

**Situação: testado só em emulação. Nunca rodou numa câmera.**

O que o carregador faz:

1. Confere o firmware 2.03 e a biblioteca, e acha o único processo `im.elf`. O comando `entrar conferir` para aqui e não altera nada.
2. Congela todas as threads da câmera. Se alguma estiver dentro do código que vai mudar, solta e tenta de novo, até 40 vezes.
3. Pede memória nova, copia o núcleo e lê de volta para comparar.
4. Executa a instalação, que confere os bytes da câmera antes de trocar qualquer um.
5. Devolve os registradores e solta a câmera.

Nada é gravado em `/setting`. O conferidor recusa a biblioteca da RAM se ela citar essa pasta (`zvu_check binario --ram`).

| Função | Só na RAM |
| --- | --- |
| Dupla exposição, aba, trava de exposição, molduras, temperatura | Sim |
| Vídeo 4:2:2 em HD e 4K, com a trava de cada um | Sim |
| Menus de exposição, trava do balanço de branco, MFNR | Não: a câmera só monta esses menus ao ligar |
| Lembrar as escolhas da aba | Não: não grava nada |

Limites:

- **Não é risco zero.** O acesso por USB no 2.03 grava arquivos pequenos e temporários em `/tmp`, na memória interna. Código errado na RAM ainda pode travar a câmera ou estragar uma gravação em andamento.
- Precisa do computador e do cabo a cada vez que a câmera for ligada.
- **Visto na câmera em 29/12/2026, uma vez:** no 2.03, depois de fechar o modo de serviço e tirar o cabo, sem desligar, a imagem da lente voltou. É relato do dono; não foi testado tirar foto nem gravar nesse estado. O caminho parece viável.
- **Falta saber na câmera:** se os arquivos em `/tmp_bt` e o programa `im.elf` continuam os mesmos depois de fechar o modo de serviço.
- **Falta fazer:** o programa do computador que envia os arquivos para `/tmp_bt` e chama o carregador. 
- **Falta do backup:** as impressões das bibliotecas da câmera. Sem elas o núcleo recusa entrar.
- O teste usa o kernel 6.1 da Debian, num processador emulado. O da câmera é o 3.0.27.

O [zv-e10-re](https://github.com/qn06142/zv-e10-re) (`mods/mlv2/deploy_zve10_ram.py`) relata o mesmo método funcionando numa ZV-E10 real, versão interna `30110_05`. O 2.03 é `30110_06`.

O restante deste documento descreve o caminho permanente, que fica guardado e não deve ser usado antes de cada módulo funcionar pela RAM.

## Como o núcleo entra na partida

Procedimento usado pelo ZVE10-Plugin, lido no código dele:

1. `/setting/mode/dmode` passa de `3` para `3p`. Quem grava é o `change_mode.sh`, programa da própria Sony.
2. `/setting/mode/preload` recebe a lista de bibliotecas. O iniciador só aceita listas que começam por uma de quatro bibliotecas de depuração da Sony. Usamos a `libmcheckb.so`, que não existe na câmera e é ignorada pelo carregador, seguida da nossa.
3. `/setting/kemco.txt` passa de `warm.mode=2` para `warm.mode=0`, um byte. Sem isso a partida rápida pula o iniciador.

Nada é gravado em `/tmp`, `/etc`, `/usr`, `/system` nem na imagem de partida rápida.

## Ordem e proteção

| Passo | Se falhar aqui |
| --- | --- |
| Conferir firmware, binário, arquivos de fábrica e ausência de outros projetos | Nada foi alterado |
| Guardar os três originais no computador | Nada foi alterado |
| Copiar biblioteca, motor da dupla exposição (se escolhido), estado, escolhas da aba e lista de módulos | Nada é carregado; tudo é apagado |
| `change_mode.sh` | Volta ao original |
| `warm.mode=0`, por último | Volta ao original |

Cada gravação é lida de volta e comparada. A remoção segue a ordem inversa do risco: primeiro o modo de partida, depois o resto.

## O que a simulação mostrou

Foram simulados defeitos e falta de energia em cada gravação, antes, no meio e depois dela.

- Defeito de gravação: a instalação voltou aos bytes originais em todos os casos.
- **Falta de energia: há um ponto sem saída por software.** Se a câmera apagar no meio da troca do `dmode`, ela pode não ligar. Na remoção, o mesmo vale para a restauração do `kemco.txt`. A saída é regravar `/setting` pelo Pico (etapa 3).

Por isso: bateria cheia, sem mexer no cabo, e só depois de a etapa 3 estar provada.

O modelo de partida vem de relatos dos projetos. Ele não prova o comportamento da câmera.

## Ensaio com o seu backup

Usa os arquivos de partida reais do backup, sem tocar na câmera nem alterar o backup:

```powershell
python -m zvu_check ensaiar "CAMINHO_DO_BACKUP" "CAMINHO_DA_LIBZVU"
```

Se o ensaio recusar, algum arquivo da câmera é diferente do que os projetos descrevem. Nesse caso não instale.

## Dúvidas abertas

- Se, após remover, a primeira partida rápida ainda traz o núcleo guardado na imagem antiga. Retirar a bateria por alguns segundos força a partida completa, segundo um relato no 2.03.
- Se o `change_mode.sh` da câmera grava exatamente `3p` com quebra de linha. O instalador confere e desfaz se for diferente.
- Se a biblioteca pode ser carregada de `/setting`. O Plugin usa `/log`; as duas são FAT, mas não achei relato com `/setting`.
