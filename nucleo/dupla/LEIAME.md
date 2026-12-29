# Dupla exposição de 24 MP na câmera

Você faz a primeira foto, vê ela como fantasma no visor, faz a segunda, e a câmera salva a mistura em 24 MP no lugar da segunda foto. A primeira também fica salva.

**Situação: compila e passa nos testes contra hardware falso. Nunca rodou em câmera.** O motor original é do [ZV-E10-Custom-LUT](https://github.com/dino2048/ZV-E10-Custom-LUT) (GPL-3.0), e o autor relata que funciona. A nossa versão tem mudanças que ele não testou.

## O que falta para usar

| Falta | Depende de |
| --- | --- |
| Impressões das 25 funções internas | backup da câmera: `python -m zvu_check impressoes PASTA` |
| Programa do misturador (17.284 bytes) | é código da Sony, por isso não está aqui; vem do projeto original |
| Botão para armar e desvio na gravação da foto | núcleo aprovado na câmera |
| Teste real | etapas 2 a 4 |

Sem as impressões o módulo compila, mas recusa armar.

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
| Vinha junto do motor de cor | Módulo separado; ao carregar, só desvia uma chamada do sistema |

O segundo e o terceiro problemas vêm da leitura do código. Não sei se já ocorreram em câmera.

## Como foi testado

`testes/dupla/sim.c` troca o hardware por um falso e provoca erro, silêncio e resposta atrasada em **cada** chamada, uma por vez. Depois confere que:

- a foto ficou idêntica à original ou com a mistura completa;
- toda a memória foi devolvida, ou ficou retida de propósito;
- nada devolvido voltou a ser usado;
- após um erro simples, a próxima dupla exposição funciona.

O teste não prova que os endereços, os registradores e os formatos da câmera estão certos. Isso só o backup e a câmera mostram.

## Limites

- Só JPEG, disparo único. Em RAW ou RAW+JPEG não funciona.
- As duas fotos precisam ter o mesmo tamanho e a mesma orientação.
- Modos: média, somar, clarear, escurecer, tela, multiplicar e média ponderada.
- Uma falha no kernel reinicia a câmera inteira.
