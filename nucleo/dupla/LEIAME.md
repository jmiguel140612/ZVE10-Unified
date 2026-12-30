# Dupla exposição de 24 MP na câmera

Você faz a primeira foto, vê ela como fantasma no visor, faz a segunda, e a câmera salva a mistura em 24 MP no lugar da segunda foto. A primeira também fica salva.

**Situação: compila e passa nos testes contra hardware falso. Nunca rodou em câmera.** O motor original é do [ZV-E10-Custom-LUT](https://github.com/dino2048/ZV-E10-Custom-LUT) (GPL-3.0), e o autor relata que funciona. A nossa versão tem mudanças que ele não testou.

## Como vai funcionar

1. No menu, abra a aba **ZVE10 Unified**, depois das abas da Sony.
2. Em **Dupla exposição**, aperte OK para ligar. Se não der, a linha diz o motivo, como "Use só JPEG".
3. Em **Modo de mistura**, cada OK passa para o próximo modo. **Repetir sempre** mantém a função ligada depois de cada par.
4. Feche o menu e tire as duas fotos.

Atalho: na tela de foto, a **lixeira** liga e desliga. Em vídeo, nos menus e na reprodução ela continua com a função da Sony. No canto da tela aparece **1/2** enquanto falta a primeira foto e **2/2** enquanto falta a segunda.

O motor só é carregado na primeira vez que você liga a função, nunca na partida. O modo escolhido volta para Média quando a câmera é desligada, porque o projeto não grava arquivos na câmera em uso.

## O que falta para usar

| Falta | Depende de |
| --- | --- |
| Impressões das 25 funções internas e de 25 pontos do menu | backup da câmera: `python -m zvu_check impressoes PASTA` |
| Programa do misturador (17.284 bytes) | é código da Sony, por isso não está aqui; vem do projeto original |
| Teste real | etapas 2 a 4 |

Sem as impressões tudo compila, mas a aba não aparece e o motor recusa armar.

## O que mudou em relação ao original

| Problema no original | Aqui |
| --- | --- |
| Chama endereços fixos sem conferir se o firmware é o certo | Confere a soma de cada função antes de armar |
| Se o hardware demora mais que o limite, devolve memória que ele ainda pode estar usando | A memória só é devolvida depois da resposta. Sem resposta, fica presa até reiniciar, e a função avisa e não arma de novo |
| Rascunho do fantasma gravado além do fim do bloco, quando a câmera entrega o tamanho mínimo aceito | Confere o tamanho e usa o caminho alternativo |
| Se a foto principal falha, a prévia e a miniatura mudam assim mesmo (#24) | As três mudam juntas ou nenhuma muda |
| A captura do fantasma pelo visor não era repetida se falhasse (#24) | Tenta por até 30 quadros |
| Se a mistura do visor para de funcionar, o último quadro fica congelado | Volta à imagem normal após 30 quadros |
| Tamanho da foto não era comparado com o da memória | Confere antes de decodificar |
| Dois pedidos simultâneos podiam entrar juntos | Trava atômica |
| Se não consegue ler o formato ou o disparo, liga mesmo assim | Recusa |
| Usa espaço vazio dentro das bibliotecas da Sony | O código fica na nossa biblioteca |
| Vinha junto do motor de cor | Módulo separado; ao carregar, só desvia uma chamada do sistema |

O segundo e o terceiro problemas vêm da leitura do código. Não sei se já ocorreram em câmera.

## Como foi testado

`testes/dupla/sim.c` troca o hardware por um falso e provoca erro, silêncio e resposta atrasada em **cada** chamada, uma por vez. Depois confere que:

- a foto ficou idêntica à original ou com a mistura completa;
- toda a memória foi devolvida, ou ficou retida de propósito;
- nada devolvido voltou a ser usado;
- após um erro simples, a próxima dupla exposição funciona.

O teste não prova que os endereços, os registradores e os formatos da câmera estão certos. Isso só o backup e a câmera mostram.

`ci/im_dupla.c` imita a câmera em volta: aba, molduras, temperatura, lixeira, disparo, menu aberto, vídeo, RAW, arquivo cortado e bytes diferentes.

## Limites

- Só JPEG, disparo único. Em RAW ou RAW+JPEG não funciona.
- As duas fotos precisam ter o mesmo tamanho e a mesma orientação.
- Modos: média, somar, clarear, escurecer, tela, multiplicar e média ponderada.
- Uma falha no kernel reinicia a câmera inteira.
