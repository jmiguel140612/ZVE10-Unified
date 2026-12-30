# Instalação do núcleo

**Ainda não existe instalador para a câmera real.** O que existe é a sequência em `zvu_check/instalar.py`, testada só numa câmera simulada em memória. Ligá-la ao USB é decisão da etapa 4, depois do backup e do Fastboot provados.

## Alternativa em estudo: carregar só na RAM

Em vez de mudar a partida, o computador envia a biblioteca por USB para `/tmp_bt`, que fica na RAM, e a encaixa no programa da câmera já ligado. Tirar a energia apaga tudo.

- **Prova:** o [zv-e10-re](https://github.com/qn06142/zv-e10-re) (`mods/mlv2/deploy_zve10_ram.py`) relata isso funcionando numa ZV-E10 real, versão interna `30110_05`. O 2.03 desta câmera é `30110_06`.
- **Vantagem:** não toca em `dmode`, `preload` nem `kemco.txt`. O ponto sem saída por falta de energia, descrito abaixo, deixa de existir.
- **Custo:** precisa do computador e do cabo a cada vez que a câmera for ligada.
- **Não é risco zero:** o acesso por USB no 2.03 grava arquivos pequenos e temporários em `/tmp`, na memória interna. Código errado na RAM ainda pode travar a câmera ou estragar uma gravação em andamento.
- **Falta resolver:** o nosso núcleo ainda não sabe entrar num programa já ligado; não sabemos se, no 2.03, a câmera volta a fotografar depois do modo de serviço sem tirar a bateria. O roteiro do zv-e10-toolkit manda tirá-la, o que apagaria tudo.

Se funcionar, os testes de cada módulo devem começar por aqui.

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
