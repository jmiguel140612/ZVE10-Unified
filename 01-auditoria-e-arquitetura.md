# ZVE10 Unified: auditoria dos repositórios e arquitetura

Data: 29/12/2026. Alvo: Sony ZV-E10 de primeira geração, firmware 2.03 (`30110_06.2026060501`).

## Como ler este documento

A auditoria foi feita por leitura: código, histórico, branches, releases e issues. **Nada foi compilado, executado ou enviado à câmera.** Os testes dos próprios projetos também não foram rodados. Por isso, "confirmado" aqui significa sempre "confirmado por alguém, com a fonte indicada".

| Nível | Significado |
| --- | --- |
| **A** | Autor relata teste em câmera real e não achei relato aberto que contradiga o básico |
| **B** | Funciona para alguns, com falhas relatadas e em aberto |
| **C** | Só testado em emulação ou análise offline |
| **D** | Ideia ou caminho teórico |
| **X** | A evidência aponta que não é possível, ou não é o que o nome sugere |

Commits analisados:

| Repositório | Commit | Licença |
| --- | --- | --- |
| nolan2628/ZVE10-Plugin | `0a875f7` (após a v1.1.4) | GPL-3.0 |
| dino2048/ZV-E10-Custom-LUT | `80c00a6` (após a v0.6.6) | GPL-3.0 |
| dino2048/ZV-E10-Mods | `0fe8b92` (após a v0.3.5) | GPL-3.0 |
| nolan2628/ZVE10-Astra-Public | `7e459aa` | GPL-3.0 |
| dino2048/zv-e10-toolkit | `695365a` | MIT, com ressalva (seção 7) |
| qn06142/zv-e10-re | `a942040` | MIT |

Também consultei `ivica00/bionz-x-research` (`c9acb6d`), que não estava na lista. É a origem declarada do código de 4.9K, 10 bits e Open Gate do plugin do Nolan.

## 1. Conclusões principais

1. **Não há vídeo interno de 10 bits reais em nenhum dos projetos.** O modo "10-bit 4:2:2" grava conteúdo de 8 bits num contêiner de 10. O próprio autor diz isso.
2. **O único vídeo com mais de 8 bits reais é RAW de 12 bits enviado por USB a um computador.** Não grava no cartão.
3. **"4.9K" é a leitura do sensor, não a resolução do arquivo.** O arquivo sai em 1080p ou 4K.
4. **O Open Gate 3:2 usa o sensor inteiro, mas grava 1080p.** No firmware 2.03, há relatos abertos de reinício só de abrir a aba, inclusive na v1.1.4.
5. **LUTs, dupla exposição, bracketing de foco, velocidade mínima com ISO automático e MFNR são a parte mais madura** e a mais útil para foto esportiva e retrato.
6. **Os plugins do Nolan e o Custom LUT do Dino não devem ser instalados juntos.** Eles alteram os mesmos pontos da memória e não detectam um ao outro.
7. **"Só em RAM" não significa sem risco.** A instalação grava na memória interna, e já houve câmera que só voltou com hardware externo.

## 2. O que cada projeto realmente implementa

### 2.1 ZVE10-Plugin (Nolan)

Uma biblioteca carregada dentro do processo principal da câmera (`im.elf`), com menu próprio desenhado sobre a tela. É o projeto mais amplo e o mais ativo: 154 commits desde 25/11/2026.

- **Pontos fortes:** módulos ligáveis na compilação, conferência dos bytes originais antes de alterar, releitura após gravar, e testes que rodam no computador.
- **Pontos fracos:** ritmo muito alto de mudanças e muitas falhas recentes de travamento ao acordar da suspensão (#152, #180, #192, #193). As correções entraram entre 28 e 29/12 e ainda têm pouco uso.
- **README otimista:** afirma que todo item marcado com ✅ foi verificado em hardware, mas há falhas abertas em itens com esse selo (#181, #175, #161).

### 2.2 ZV-E10 Custom LUT (Dino)

Adiciona uma sétima aba ao menu original. Um módulo de kernel aplica o visual em quatro etapas do processador de imagem: matriz 3×3, curva de 96 pontos, croma de 24 termos e grade de cor 5×9×9.

- Vale para visualização, JPEG e vídeo. **Não carrega `.cube` diretamente**: o computador ajusta parâmetros nativos que se aproximam da LUT.
- Perfis de imagem (PP) e efeitos têm prioridade. Com PP ativo, o visual não é aplicado.
- Inclui dupla exposição de 24 MP e bracketing de foco.
- A issue #24 lista falhas achadas offline, como o JPEG principal falhar enquanto a prévia aparece correta.

### 2.3 ZV-E10 Mods (Dino)

Pequeno e conservador: reativa funções que a Sony deixou no firmware, usando os menus originais.

- Velocidade mínima com ISO automático, ponto de medição ligado ao foco, trava de balanço de branco, MFNR e Wi-Fi de 5 GHz.
- MFNR foi confirmado em câmera **no 2.03**. No 2.02, só offline.
- Com MFNR ligado, os ISOs 50, 64 e 80 desaparecem da lista.

### 2.4 ZVE10 Astra Public (Nolan)

Tenta levar o menu da ZV-1M2 para a ZV-E10. **É outra categoria de risco: grava uma imagem de sistema inteira.** Relatos em câmera real (#6, #7) mostram o menu novo falhando ao assumir, embora visualização, foco e disparo funcionem. O autor proíbe o uso por usuário final. Não agrega nenhum recurso da sua lista.

### 2.5 zv-e10-toolkit (Dino)

Não é modificação: é a **infraestrutura de backup e recuperação**, e a peça mais importante para o projeto.

- Backup completo da memória interna via USB, com leitura e gravação validadas no 2.03 em Windows.
- Recuperação quando a câmera não liga, usando um Raspberry Pi Pico. O autor relata que a entrada por esse caminho funciona no 2.03.
- **Limites:** não restaura `boot0`/`boot1`, tabela de partições nem defeito físico. O Fastboot foi validado em macOS; **em Windows, não**.

### 2.6 zv-e10-re (qn06142)

Pesquisa, documentação e experimentos, não um plugin de uso diário.

- **Resultado mais relevante:** vídeo RAW 3840×2160, 12 bits, 23,976 fps por USB 3.0 (~398 MB/s), com exportação para CinemaDNG. A medição publicada cobre 101 quadros (cerca de 4 segundos).
- Assume o controle do sensor fora do funcionamento normal e reinicia a câmera ao terminar. Não é um modo de filmagem comum.
- Dos módulos portados, os autores relatam teste em câmera para o carregador, `BitrateBoost` e `IsoMinSS`. `SLog3Ext`, `MovieNR`, `Arrivederci`, `DcvSoft` e `PhotonBin6MP` são só offline.
- O repositório de origem considera o porte para 2.03 **ainda não qualificado**, por faltar a evidência bruta do teste.
- `docs/CURRENT_STATUS.md` é de 28/11 e ainda diz que não há captura RAW contínua. O README e o relatório de 26/12 são mais novos.
- As branches extras já estão contidas na `master`: não há trabalho oculto nelas.

## 3. Os recursos que você pediu

| Recurso | Nível | O que é de fato | Melhor fonte |
| --- | --- | --- | --- |
| 10 bits reais, interno | **X** | Ver seção 4 | nenhuma |
| "10-bit 4:2:2" interno | **B** | 8 bits em contêiner de 10; ganho real é o 4:2:2 | Nolan |
| RAW 12 bits HD e 3:2 por USB | **B** | Até 30 fps, exige PC, sem cartão | Nolan |
| RAW 12 bits 4K por USB | **B** | 23,976 fps, experimental, testado pelo autor | qn06142 |
| 4.9K → 1080p 4:2:2 | **B** | Sobreamostragem; o arquivo é 1080p | Nolan |
| 4.9K → 4K a 150 Mbps | **B** | 8 bits 4:2:0, só taxa maior | Nolan |
| Open Gate 3:2 | **B**, instável no 2.03 | Leitura 1996×1332, arquivo 1920×1080 marcado como 3:2 | Nolan |
| Open Gate em 4K | **D** | Existe para a a6400; não achei porte funcional para a ZV-E10 | ivica00 |
| Dupla exposição | **B** | Funciona, com falhas abertas nas duas versões | Dino (24 MP) |
| LUTs personalizadas | **A** (Dino), **B** (Nolan) | Aproximação nativa, não `.cube` direto. No Nolan, tela preta ao acordar mesmo com quase só o filtro ligado (#192) | Dino |
| Curva S-Log3 estendida | **C** | Só emulação; o ganho pode ser nulo | qn06142 |
| Bracketing de foco | **B** | Passo e pouso variam com a lente | Dino (malha fechada) |
| Bracketing de filme (2 ou 3 visuais) | **B** | Um disparo por visual | Nolan |
| Bracketing de exposição novo | nenhum | Nenhum dos seis anuncia melhoria no recurso original | nenhuma |
| Velocidade mínima com ISO auto | **A** | Função da própria Sony reativada | Dino Mods |
| Velocidade mínima por distância focal | **B** | Não vale para vídeo | Nolan |
| MFNR (4 quadros, só JPEG) | **A** no 2.03 | Função da própria Sony reativada | Dino Mods |
| RAW de 14 bits em rajada | **B**, evitar | Autor pediu para não usar (#161): verdes nas sombras | Nolan |
| Trava de AWB/AE gravando | **B** | Recurso recente | Nolan |
| Taxa de vídeo maior | **B** | A 200 Mbps, um quadro pode sair com base cinza (#138) | Nolan / qn06142 |

**Para o seu uso.** Em esporte, o maior ganho imediato é a velocidade mínima com ISO automático. Em retrato e marketing, são LUTs, dupla exposição e trava de branco. O vídeo experimental é o que mais trava e o que menos entrega em relação ao nome.

## 4. Por que não há 10 bits reais no vídeo interno

São quatro evidências na mesma direção:

1. **Declaração do autor.** As notas da v1.1.4 dizem que o vídeo "10-bit" grava "8-bit content inside a 10-bit container".
2. **O próprio código.** Em `src/zvp_hires.c`, o ajuste nº 5 define a largura de entrada como 1920 → 3840 bytes por linha. São 2 bytes por pixel, exatamente o tamanho de 4:2:2 em 8 bits. Em 10 bits seriam 4800 bytes (compactado) ou 7680.
3. **Câmera com o mesmo chip.** A auditoria E0815 da a6400, que usa o mesmo processador segundo os projetos, não achou nenhum caminho programado pelo firmware que leve mais de 8 bits do processamento à memória de vídeo.
4. **Câmera da mesma geração.** A E0824, sobre a A7 III, chega à mesma conclusão por análise de instruções.

O sensor entrega 11 ou 12 bits em vídeo. A redução para 8 acontece no processamento, **antes** do codificador. Mudar o codificador não recupera o que já foi perdido.

**Limite desta conclusão:** não encontrei uma auditoria igualmente completa feita na ZV-E10. O autor da E0824 deixa uma única brecha: uma leitura de memória durante a gravação. Considero improvável que ela mude o resultado.

**Atenção ao testar:** olhar os dois bits finais de um arquivo não prova nada. A compressão espalha valores de 8 bits por toda a faixa de 10. A prova precisa vir do buffer antes do codificador.

## 5. 4.9K e Open Gate em detalhe

**4.9K.** A leitura de 4896×2760 já é a usada pela Sony no 4K a 30p, segundo a tabela de modos do mesmo sensor na a6400 (E0739). O plugin desvia uma etapa de compressão e entrega 1080p 4:2:2 a partir dela. O benefício plausível é um 1080p mais nítido e com mais cor. O 4:2:2 não toca na câmera, só no computador.

**Open Gate.** O modo soma pixels em blocos 3×3 e lê 1996×1332 de toda a área do sensor. O arquivo é gravado em 1920×1080 e marcado para ser exibido em 3:2, o que equivale a 1620×1080. Conferi a conta de tempo: com 2425 linhas, a taxa é 23,976 fps, como o código afirma.

**Estabilidade no 2.03:**

- #181 (aberta): a câmera reinicia ao abrir a aba Open Gate, antes de escolher qualquer opção. Três usuários relatam o mesmo, e o autor da issue repetiu na v1.1.4.
- #175 (aberta, relatada no 2.02): reinício ao iniciar gravação com RAW 14 bits + 10-bit 4:2:2 + Open Gate.
- #47 (fechada): a câmera entrou em ciclo de reinício, entre 16 e 20 vezes, porque o modo que falhava era reaplicado a cada partida.
- Dois commits (`1b84faf`, `8561510`) tentam corrigir #175 e #181 e **já fazem parte da v1.1.4**. Como o reinício foi relatado de novo nessa versão, a correção não resolveu ao menos esse caso.

## 6. Conflitos medidos entre os projetos

Comparei os endereços e deslocamentos citados no código-fonte de cada projeto. Isso indica disputa pelo mesmo ponto, não prova a falha. Endereços calculados durante a execução podem escapar.

| Par | Resultado | Decisão |
| --- | --- | --- |
| Plugin × Custom LUT | 41 endereços do processador de imagem em comum: 38 na calibração de tela, 2 no gancho de cor, 1 é o cabeçalho de identificação | **Nunca juntos** |
| Plugin × Custom LUT (toque) | 26 deslocamentos iguais no código de toque no menu | **Nunca juntos** |
| Plugin × Custom LUT (pasta) | Ambos usam `/setting/zvc` | Desinstalar um pode afetar o outro |
| Plugin × Mods | Mesmo byte do menu de 5 GHz (`0xD778E4`) e mesmas três chaves de Wi-Fi | Só um controla o Wi-Fi |
| Plugin × IsoMinSS (qn06142) | Mesmo ponto da exposição automática | Só um controla a velocidade mínima |
| 4.9K × BitrateBoost | Alteram os mesmos trechos da tabela do codificador | Mutuamente exclusivos |
| 4.9K × Open Gate | Bytes diferentes, mesmas linhas (12 a 14) da tabela | Combinação só após teste próprio |
| Custom LUT × Mods | Nada em comum no processador de imagem. Na interface, os dois citam a mesma tabela de nós do menu (`0xFAB968`) e a mesma função (`0xB8E0CB`); o Mods altera uma entrada dessa tabela. O autor, que é o mesmo, relata convivência | Compatíveis segundo o autor; testar o menu juntos |

Nenhum dos dois plugins grandes procura pelo outro antes de se instalar.

*Correção de 29/12/2026: a primeira versão dizia que Custom LUT e Mods não tinham nenhum endereço em comum. O mapa automático da etapa 0 achou os dois acima.*

## 7. Riscos

### 7.1 O que fica gravado

Mesmo os projetos "só em RAM" gravam itens permanentes:

- arquivos em `/setting` ou `/log` e a configuração que os carrega na partida;
- a **invalidação da imagem de partida rápida (WBI)**. Sem ela, a câmera restaura um estado salvo e ignora o plugin, mesmo sem bateria. O Dino zera 512 bytes de `nflasha5`; o Nolan usa um comando do próprio sistema. Segundo o Dino, a imagem não volta sozinha, e a partida a frio fica um pouco mais lenta. **A documentação do Astra contradiz isso** e afirma que zerar esse cabeçalho impede a câmera de ligar;
- no Plugin, chaves de configuração de vídeo em câmeras NTSC.

### 7.2 Níveis de falha

| Falha | Exemplo | Recuperação |
| --- | --- | --- |
| Reinício isolado | #181 | Automática |
| Ciclo de reinício | #47 | Tirar a bateria; proteção interna |
| Teclas sem resposta | #159 | Tirar a bateria; nem sempre resolve na hora |
| Clipe perdido | #55 (fechada) | Nenhuma |
| **Não liga, sem USB** | #59, toolkit #13 | **Pico + backup prévio** |
| Dano em `boot0`/`boot1` ou partições | nenhum caso visto | Sem ferramenta nos projetos |

**O caso #59 é o mais importante.** Uma biblioteca compilada com a ferramenta errada passou na verificação e impediu a câmera de ligar. A falha ocorreu antes de qualquer proteção do plugin rodar. Tirar o cartão não ajudou. Aconteceu justamente com alguém compilando uma versão própria, que é o que este projeto fará.

### 7.3 Particularidades do 2.03

- O acesso antigo por USB está bloqueado em algumas unidades; é preciso usar o canal Jiritsu.
- Em unidades de varejo, o plugin não carrega até a imagem de partida rápida ser descartada (#37, #85).
- O `av-cam.bin` (processador de imagem) é relatado como idêntico entre 2.02 e 2.03. O `libObj.so` (interface) é **diferente**. Código de interface testado só no 2.02 não deve ser presumido compatível.

### 7.4 Segurança e licenças

- **Golpe na issue #191 do Plugin:** um usuário alerta para um comentário que se passava por solução e instalava malware. Nunca execute comandos colados em comentários.
- Unir os projetos obriga a publicar o resultado sob **GPL-3.0**, mantendo os avisos MIT.
- Parte do Fastboot do toolkit deriva de um repositório sem licença de redistribuição declarada. Use como ferramenta externa; não incorpore o código.
- Os autores do Plugin pedem que não se criem instaladores de um clique. A instalação guiada, passo a passo, respeita isso e é mais segura.

### 7.5 Correções de 29/12/2026, segunda leitura

- **`/tmp` não é memória RAM.** Na ZV-E10 ele fica na partição interna `nflasha10`, junto de `/etc`, com pouco espaço livre. A primeira versão do nosso núcleo gravava um registro ali; foi corrigida.
- **Zerar a WBI é ponto de contradição** entre os projetos. O nosso não fará isso.
- **A entrada em Fastboot funciona no 2.03** segundo o autor do toolkit, que diz tê-la usado numa câmera com essa versão ([toolkit #8](https://github.com/dino2048/zv-e10-toolkit/issues/8)). A mesma issue traz um dono que não conseguiu, usando outras placas.

O plano completo está em [02-backup-e-recuperacao.md](02-backup-e-recuperacao.md).

## 8. Arquitetura proposta

### 8.1 Decisão central

Não juntar os binários existentes. Criar **um único carregador, com um único dono para cada recurso da câmera**.

**Base recomendada: fork do ZVE10-Plugin.** Já tem módulos ligáveis, camada de acesso ao hardware isolada, testes no computador e proteção de partida. O carregamento atinge só o processo principal, enquanto o método do Dino (`/etc/ld.so.preload`) é lido por todos os processos.

Do Dino entram, reescritos como módulos: menus de exposição, MFNR, bracketing de foco em malha fechada e, após comparação, dupla exposição e motor de LUT.

### 8.2 Camadas

```text
Computador
  verificador de conflitos | testes offline | backup | instalação guiada
------------------------------- USB -------------------------------
Câmera (im.elf)
  Interface       um só dono do menu e do toque
  Módulos         foto | vídeo | cor | exposição | diagnóstico
  Gerenciador     dependências, exclusões, modo de teste
  Registro        quem controla cada endereço, gancho, tecla e arquivo
  Acesso seguro   identifica firmware, confere, altera, relê, desfaz
  Partida         proteção de partida e desligamento de emergência
```

### 8.3 Registro de recursos

Cada módulo declara o que toca. O verificador roda no computador e recusa conflitos **antes** de gerar o binário. Exemplo com dados reais do Open Gate:

```yaml
id: video.opengate32
nivel: B
firmware:
  "2.03": { av_cam_sha256: "bc6cba98..." }
altera:
  - { alvo: av-cam, endereco: 0x0394DE4E, original: "0a13", novo: "0413" }
recursos: [sensor.modo, encoder.linhas_12_14, lcd.proporcao]
exclui: [video.bitrate_boost, foto.raw14]
exige_modo: [filme, XAVC_S_HD]
```

### 8.4 Regras que saem das falhas observadas

1. **Bytes originais diferentes do esperado: não altera nada.** Sem opção de forçar.
2. **Recurso experimental nunca volta sozinho após reinício.** Evita o ciclo do #47.
3. **O período de teste precisa cobrir iniciar, gravar, parar e salvar.** No #175, a proteção de 10 segundos venceu antes de a gravação começar.
4. **Um recurso experimental por vez.**
5. **Compilador fixo e conferência estrutural do binário.** Só passar no verificador atual não basta (#59).
6. **Pasta própria, `/setting/zvu`**, sem reutilizar as dos outros projetos. Nenhuma gravação fora da partição `/setting`.
7. **Detectar plugins existentes e recusar a instalação** se houver algum.

### 8.5 Módulos e ordem

| Ordem | Módulo | Origem | Motivo |
| --- | --- | --- | --- |
| 1 | Núcleo, registro e diagnóstico | Nolan + novo | Tudo depende dele |
| 2 | Exposição: velocidade mínima, MFNR (integrado, ver [03-fusao.md](03-fusao.md)) | Dino Mods | Funções da Sony, mais úteis em esporte |
| 3 | Cor: um motor de LUT | comparar os dois; o do Dino larga na frente | Falhas ao acordar no do Nolan |
| 4 | Dupla exposição e bracketing | comparar os dois | Úteis, com falhas conhecidas |
| 5 | Vídeo: 4.9K → 1080p 4:2:2, 8 bits | Nolan | Sem o rótulo de 10 bits |
| 6 | Open Gate 3:2 | Nolan | Só após o #181 ser entendido |
| Fora | RAW 4K por USB | qn06142 | Ferramenta separada; não convive com a câmera normal |
| Fora | Astra, RAW 14 bits | Nolan | Risco alto, ganho baixo hoje |

O modo "10-bit" pode existir, mas deve aparecer como **"4:2:2, 8 bits em contêiner de 10"**.

## 9. Etapas e critérios de avanço

| Etapa | Toca na câmera? | Só avança se |
| --- | --- | --- |
| **0. Mapa de recursos e verificador** | Não | Os conflitos da seção 6 forem detectados automaticamente |
| **1. Base de compilação** | Não | Testes offline passarem e o binário tiver a mesma estrutura de um oficial |
| **2. Backup** | Leitura do conteúdo; o modo de serviço cria arquivos temporários | Duas leituras completas, com diferenças explicadas |
| **3. Recuperação pronta** | Sim, sem gravar partições | O Pico entrar em Fastboot e ler uma partição **antes** de precisar dele |
| **4. Núcleo vazio** | Sim, grava | 20 partidas e 20 suspensões sem falha, e remoção completa testada |
| **5. Um módulo por vez** | Sim | Roteiro próprio de cada módulo |

As etapas 3 a 5 exigem sua autorização explícita, uma a uma. Sem a etapa 3 concluída, eu não recomendaria gravar nada compilado por nós.

## 10. O que ainda não se sabe

- A causa exata do reinício no #181.
- Se a ZV-E10 tem algum caminho de vídeo acima de 8 bits não auditado.
- Qual dupla exposição dá melhor resultado: a do Dino usa o hardware e entrega 24 MP; a do Nolan decodifica os JPEGs por software. Falta comparar os arquivos.
- Qual motor de LUT tem menor erro de cor. Cada projeto mede de um jeito.
- Quanto tempo o RAW 4K por USB se sustenta além dos 101 quadros publicados.

## 11. Fontes principais

- [Plugin: 4.9K](https://github.com/nolan2628/ZVE10-Plugin/blob/0a875f742a5c0803f4e38976b6ce450a4cb287cf/src/zvp_hires.c) e [Open Gate](https://github.com/nolan2628/ZVE10-Plugin/blob/0a875f742a5c0803f4e38976b6ce450a4cb287cf/src/zvp_opengate.c)
- Issues do Plugin: [#47](https://github.com/nolan2628/ZVE10-Plugin/issues/47), [#59](https://github.com/nolan2628/ZVE10-Plugin/issues/59), [#85](https://github.com/nolan2628/ZVE10-Plugin/issues/85), [#138](https://github.com/nolan2628/ZVE10-Plugin/issues/138), [#161](https://github.com/nolan2628/ZVE10-Plugin/issues/161), [#175](https://github.com/nolan2628/ZVE10-Plugin/issues/175), [#181](https://github.com/nolan2628/ZVE10-Plugin/issues/181)
- [Custom LUT: arquitetura](https://github.com/dino2048/ZV-E10-Custom-LUT/blob/80c00a61623f7106696a3828e88e1348795cac4d/docs/technical.en.md) e [issue #24](https://github.com/dino2048/ZV-E10-Custom-LUT/issues/24)
- [Toolkit: recuperação](https://github.com/dino2048/zv-e10-toolkit/blob/main/fastboot/docs/recovery.md) e [validação](https://github.com/dino2048/zv-e10-toolkit/blob/main/linux/docs/validation.md)
- [zv-e10-re: RAW 4K de 12 bits](https://github.com/qn06142/zv-e10-re/blob/master/docs/hardware/ZVE10_4K_12BIT_BAYER_USB3_SHOWCASE.md)
- `ivica00/bionz-x-research`, em `docs/evidence`: E0739 (modos do sensor), E0812, E0815 e E0824
