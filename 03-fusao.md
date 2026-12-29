# Fusão dos projetos

Data: 29/12/2026. Estrelas consultadas no mesmo dia. **Nada daqui foi testado em câmera por nós.**

Estrela mede popularidade, não segurança. A escolha considera licença, compatibilidade com o 2.03, falhas relatadas e o que dá para isolar.

## 1. Situação de cada projeto

| Projeto | Estrelas | Licença | Decisão |
| --- | --- | --- | --- |
| ma1co/Sony-PMCA-RE | 3219 | MIT | Já é a base da comunicação USB do toolkit. Os aplicativos dele são para câmeras com Android; a ZV-E10 não é uma |
| nolan2628/ZVE10-Plugin | 1038 | GPL-3.0 | Maior fonte de recursos. Entra por partes: o binário inteiro disputa cor, tela, toque e pasta com o Custom LUT |
| nolan2628/ZVE10-Astra-Public | 249 | GPL-3.0 | Fora: altera o sistema, risco alto |
| dino2048/ZV-E10-Custom-LUT | 176 | GPL-3.0 | Candidato para cor e dupla exposição. Usa módulo de kernel |
| cokeenet/zve10-re | 141 | não comercial | Só referência. A licença não permite juntar o código ao nosso, que é GPL |
| dino2048/zv-e10-toolkit | 56 | MIT | Usado para backup e recuperação |
| dino2048/ZV-E10-Mods | 32 | GPL-3.0 | **Integrado** |
| qn06142/zv-e10-re | 32 | MIT | Referência de engenharia reversa |

Os demais resultados populares da busca são para outros modelos.

## 2. Integrado: menus de exposição

Origem: ZV-E10-Mods, commit `0fe8b92`. Foi o primeiro porque reativa menus da própria Sony, não usa módulo de kernel e confere os bytes antes de cada alteração.

| Chave em `/setting/zvu/modulos` | Efeito |
| --- | --- |
| `exposicao=1` | Velocidade mínima com ISO automático, medição pontual ligada ao foco, trava de exposição no disparador e ajuste padrão de exposição |
| `trava_awb=1` | Trava do balanço de branco no disparador |
| `mfnr=1` | Redução de ruído por vários quadros. Os ISOs 50, 64 e 80 somem da lista |

Sem o arquivo, nada é ligado. Linha desconhecida, repetida ou malformada desliga tudo.

Diferenças em relação ao original:

- só carrega no 2.03 e no processo principal, depois da proteção de partida do núcleo;
- não cria nem grava arquivos; o registro em `/tmp` do original é recusado;
- o Wi-Fi de 5 GHz fica fora: envolve regras de rádio de cada país e não ajuda nos seus usos.

O arquivo do autor entra sem alterações, com a soma conferida por teste. A adaptação está em `nucleo/mod_exposicao.c`.

**Testado:** em emulação, contra uma imitação do menu escrita por nós. Cobre ligar cada chave, ligar todas, modo seguro e recuo quando os bytes são diferentes.

**Não testado:** as bibliotecas reais da Sony e a câmera. Depois do backup, este comando confere se as bibliotecas são exatamente as que o autor usou:

```powershell
python -m zvu_check bibliotecas "CAMINHO_DO_BACKUP"
```

**Limite:** a partida é confirmada em 20 segundos. Se um módulo falhar só ao abrir o menu, o modo seguro não percebe. A câmera ainda liga, e o módulo pode ser desligado por USB.

## 3. Dupla exposição

### Para usar hoje, no computador

Abra `ferramentas/dupla-exposicao.html` no navegador. Junta dois JPEGs no tamanho original, com seis misturas, ajuste de luz, posição e tamanho. As fotos não saem do computador e os dados EXIF da primeira são mantidos. Fotos em Adobe RGB saem em sRGB.

Não mostra a primeira foto no visor ao fazer a segunda. Isso só um módulo na câmera faz.

### Na câmera: comparação

| | Custom LUT (Dino) | Plugin (Nolan) |
| --- | --- | --- |
| Resolução final | 24 MP | 1,7 MP no padrão; até cerca de 6 MP em HD |
| Quem mistura | Hardware da câmera | Processador, depois de gravar as duas fotos |
| Onde roda | **Módulo de kernel**, chamando funções internas do sistema de imagem | Processo principal |
| Imagem fantasma no visor | Sim | Sim |
| Resultado aparece na reprodução da câmera | Sim | Não ([#194](https://github.com/nolan2628/ZVE10-Plugin/issues/194)) |
| RAW | Não; exige só JPEG | Funciona com RAW+JPEG |
| Falhas relatadas | Fantasma some ou a mistura não sai ([#23](https://github.com/dino2048/ZV-E10-Custom-LUT/issues/23), aberta); se a gravação da foto principal falhar, a prévia muda e a foto não (#24, achado em simulação) | 4 reinícios em 11 tentativas em HD, no 2.02 ([#165](https://github.com/nolan2628/ZVE10-Plugin/issues/165)); fantasma desalinhado na vertical, no 2.03 ([#197](https://github.com/nolan2628/ZVE10-Plugin/issues/197)) |

**Escolha: a do Dino**, pela resolução. A do Nolan não atende a um trabalho de fotografia em 24 MP.

O preço é o risco: uma falha no kernel reinicia a câmera inteira, e a nossa proteção não alcança o kernel. Por isso, antes dela:

1. backup e recuperação pelo Pico concluídos;
2. núcleo vazio aprovado na câmera;
3. menus de exposição aprovados na câmera;
4. **feito:** motor separado do módulo de cor, em [nucleo/dupla](nucleo/dupla/LEIAME.md);
5. **feito no código, faltam os valores do backup:** conferência dos bytes de cada função interna que ele chama. O original usa endereços fixos sem essa conferência;
6. **feito:** corrigidas as duas falhas da #24 e outras achadas na leitura do código;
7. **feito:** aba no menu, atalho na lixeira e desvio na gravação da foto.

Depois do backup, este comando confere se o arquivo do sistema de imagem é o esperado e se o ponto do desvio está intacto:

```powershell
python -m zvu_check dupla "CAMINHO_DO_BACKUP"
```

Os 25 endereços internos que o motor chama estão em `mapa/dupla_exposicao.toml`. Todos caem dentro do `av-cam.bin`. Os projetos relatam a mesma soma desse arquivo no 2.02 e no 2.03, o que indica que o motor serve para os dois; confirmamos só com o seu backup.

## 4. Próximas fusões

| Ordem | Módulo | Depende de |
| --- | --- | --- |
| 1 | Menus de exposição | integrado; falta câmera |
| 2 | Dupla exposição de 24 MP | lista acima |
| 3 | Bracketing de foco (Dino) | corrigir a falha em que continua disparando sem trocar o foco (#24) |
| 4 | Cor: um motor de LUT | comparar erro de cor com as mesmas fotos |
| 5 | Vídeo 4.9K para 1080p 4:2:2, 8 bits | Plugin |
