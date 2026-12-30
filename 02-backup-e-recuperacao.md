# Backup e recuperação da câmera

Data: 29/12/2026. Alvo: ZV-E10 de primeira geração, firmware 2.03, NTSC, sem plugins. Computadores: PC com Windows e MacBook Air M5.

**Plano: usar o Mac nas etapas 2 e 3.** O autor validou o Fastboot em macOS, e no Mac o backup dispensa a troca de driver. O PC fica com a segunda cópia. O modelo M5 não aparece nos relatos que li.

**Só a leitura do backup (etapa 2) foi iniciada na câmera; o resto deste roteiro não foi executado por nós.** Ele vem da leitura do [zv-e10-toolkit](https://github.com/dino2048/zv-e10-toolkit) (commit `695365a`) e dos relatos nas issues. Cada parte que toca na câmera precisa de autorização própria.

## 1. Dá para recuperar a câmera?

**Provavelmente sim, se três coisas existirem antes do problema:** backup completo desta câmera, um Raspberry Pi Pico montado e a entrada em Fastboot já testada com a câmera boa. Não é garantia.

| Situação | Tem volta? | Como | Evidência |
| --- | --- | --- | --- |
| Plugin trava, mas a câmera ainda abre o modo de serviço por USB | Sim | Apagar os nossos arquivos por USB | Descrito no toolkit; caso real numa ZV-1 |
| Não liga, tela preta, sem USB útil | Provável | Pico, Fastboot, devolver a partição alterada | Autor do toolkit relata recuperação na ZV-E10 e uso dessa entrada numa câmera 2.03 |
| Mesma situação, sem backup próprio | Não conte com isso | Não use o backup de outra câmera | O toolkit não valida restauração entre câmeras |
| Dano em `boot0`, `boot1` ou na tabela de partições | Sem ferramenta validada | Assistência técnica | O toolkit exclui esses casos |
| Defeito físico | Não por software | Assistência técnica | n/a |

### O que ainda pode dar errado

- **O Fastboot só foi validado em macOS.** Em Windows, o autor não garante. Por isso a etapa 3 será feita no Mac.
- **Um dono de ZV-E10 não conseguiu entrar** ([toolkit #8](https://github.com/dino2048/zv-e10-toolkit/issues/8)). Ele usou outras placas (RK3588 e ESP32), não o Pico. Não encontrei o desfecho.
- **Os dois donos do caso #59 ainda esperavam as peças** no último comentário que li. Esse caso não prova que a recuperação funcionou.
- O caso completo publicado, com gravação, conferência e religamento, é de uma ILCE-6100, com o mesmo processador.
- Contar com o atualizador oficial da Sony para reviver a câmera seria aposta: não achei caso confirmado.

## 2. Regras do projeto que saem disso

1. **Tudo o que gravarmos fica numa única partição, `nflasha2` (`/setting`).** Desfazer passa a ser devolver uma partição de 20 MB.
2. **Não gravar em `/tmp` nem em `/etc`.** Eles dividem uma partição de 12 MB na memória interna, com cerca de 1 MB livre num caso medido. Isso descarta o método `/etc/ld.so.preload` do Dino para o nosso carregador.
3. **Não zerar a imagem de partida rápida (WBI, `nflasha5`).** Há contradição entre os projetos: o Dino relata ter zerado o cabeçalho no 2.02 e no 2.03 com sucesso; a documentação do Astra diz que isso impede a câmera de ligar. A alternativa a estudar é `warm.mode=0`, um arquivo em `/setting`. Ela mantém a regra 1, mas ainda não foi confirmada por nós.
4. **Antes de ativar a carga na partida, testar o binário no carregador da própria câmera**, num programa comum, pelo modo de serviço. Se falhar ali, só aquele programa para. É a defesa que faltou no #59.
5. **Nenhuma gravação antes de a seção 4 estar concluída.**

## 3. Etapa 2: backup

**Risco: baixo, não zero.** A leitura não altera partições de sistema. O modo de serviço envia três arquivos temporários para `/tmp/jiritsu`, na memória interna, e os apaga ao fechar. Se a sessão cair, eles ficam lá; o toolkit tem uma ferramenta para limpar. A pasta vazia `/tmp/jiritsu` pode permanecer. Segundo o toolkit, a própria autenticação da Sony também pode atualizar dois arquivos dela, `/setting/.etools` e `/setting/.hasp`. Portanto não é um método sem nenhuma gravação.

### No Mac

Instale o [Homebrew](https://brew.sh) se ainda não tiver. Depois, no Terminal:

```sh
xcode-select --install
brew install libusb android-platform-tools python
git clone https://github.com/dino2048/zv-e10-toolkit.git
cd zv-e10-toolkit && git checkout --detach 695365af03ae4208cb4fc5356403b0233fa04cb8
cd linux && ./scripts/setup.sh
./scripts/run_terminal.sh --backend jiritsu --firmware 2.03 --owner-authorized-exec --idle-timeout 3600
```

O macOS pede a senha de administrador para acessar o USB. Em outra janela, na mesma pasta, espere `ready` e peça as duas leituras:

```sh
.venv/bin/python -B host/zve10_terminal_client.py --timeout 7200 --request-json '{"action":"raw-backup","passes":2,"chunk_kib":4096}'
.venv/bin/python -B host/zve10_terminal_client.py --request-json '{"action":"close"}'
```

O endereço da sessão aparece como `SESSION_DIR`. O backup fica dentro dela, numa pasta `raw-backup-DATA`. Essa pasta é o `CAMINHO_DO_BACKUP` dos comandos abaixo.

Os quatro primeiros comandos, até `setup.sh`, não usam a câmera e podem ser feitos antes. Eles baixam programas da internet.

As regras de "Fazer" e "Conferir", abaixo, valem igual. Deixe o Mac na tomada e sem suspender: `caffeinate -d` em outra janela. No Mac, pule o Zadig.

### Antes

- 5 GB livres no PC e, de preferência, outro disco para a segunda cópia.
- Bateria cheia. Cerca de 15 minutos por leitura; são duas.
- Cartão SD fora da câmera.
- Câmera no modo USB **Armazenamento em massa** (Mass Storage), não em automático nem MTP.
- PC sem suspender durante o processo.
- Só no Windows: driver `libusb-win32` instalado pelo Zadig para dois dispositivos: `054C:0D95` e, depois, `054C:0336`. **Confira o nome antes de clicar em Replace Driver**: trocar o driver do dispositivo errado desativa outro aparelho do PC. Enquanto ele estiver ativo, a câmera não aparece como disco. É reversível pelo Gerenciador de Dispositivos.

### No Windows: preparar o toolkit (sem câmera)

Isto baixa programas de terceiros. Rode fora da pasta deste repositório.

```powershell
git clone https://github.com/dino2048/zv-e10-toolkit.git
```

```powershell
git -C zv-e10-toolkit checkout --detach 695365af03ae4208cb4fc5356403b0233fa04cb8
```

Leia `linux\scripts\setup-windows.ps1` e siga a seção Windows de `linux\README.md`. Em 29/12/2026 a instalação funcionou neste PC com Python 3.15.2 e o autoteste passou (26 verificações). Ainda sem câmera.

### Fazer

Siga "Windows 2.03 backup" em `linux\README.md`, sem mudanças:

1. abrir a sessão com `--owner-authorized-exec`, **nunca** com `--owner-authorized-write`;
2. esperar `ready`;
3. pedir `raw-backup` com `passes = 2`;
4. pedir `close` e só continuar com `state=closed`, `service_returned=true` e `loader_files_removed=true`;
5. desligar, tirar o cabo e a bateria por 5 segundos.

**Pare e não repita** se houver erro de USB, tamanho diferente do esperado ou `loader_files_removed` falso.

### Conferir

```powershell
python -m zvu_check backup "CAMINHO_DO_BACKUP" --relatorio
```

O conferidor recalcula as somas, compara as duas leituras por partição e reprova qualquer diferença fora de `/setting`, `/tmp`, `/etc` e `/log`. Com `--relatorio`, gera o `offline-verification.json` pedido pela restauração. O formato foi conferido lendo o código do toolkit; ainda não foi testado com ele.

### Se a conexão cair no meio

Aconteceu na primeira tentativa, em 29/12/2026: a leitura 1 da `nflasha` terminou, e o USB caiu aos 27% da leitura 2. Causa não identificada. O que foi feito:

1. desligar a câmera, tirar o cabo e a bateria por 10 segundos;
2. `sudo .venv/bin/python -B host/zve10_loader_workspace.py inspect --firmware 2.03`, que mostrou os três arquivos temporários ainda na câmera;
3. o mesmo comando com `reset --confirm-cold-boot`, que os apagou (`reset-ok`), e religar de novo sem bateria por 10 segundos;
4. nova sessão, com uma leitura só (`"passes":1`), usada junto com a leitura 1 da sessão que caiu:

```sh
python3 -m zvu_check backup "PASTA_NOVA" --outra "PASTA_QUE_CAIU" --relatorio
```

Na primeira conferência, `nflasha4` e `nflasha6` reprovaram. O mapa não dizia o que eram. Pela pesquisa do [zve10-re](https://github.com/cokeenet/zve10-re), a primeira guarda ajustes e fica aberta para escrita pelo programa da câmera; a segunda é a própria `/tmp/jiritsu`, onde o toolkit põe os arquivos temporários. A câmera foi religada entre as duas leituras, então ambas podiam mudar. O conferidor passou a tratá-las como áreas que mudam e a mostrar em que blocos estão as diferenças.

Nesse caso `nflashaB0` e `nflashaB1` ficam com uma leitura só. O toolkit confere cada bloco com a câmera durante a cópia.

Depois copie a pasta para outro disco e rode o conferidor também na cópia.

Com o backup aprovado, estas conferências só leem a pasta e dizem o que serve nesta câmera:

```powershell
python -m zvu_check bibliotecas "CAMINHO_DO_BACKUP"
```

```powershell
python -m zvu_check dupla "CAMINHO_DO_BACKUP"
```

```powershell
python -m zvu_check video "CAMINHO_DO_BACKUP"
```

Pedem Python 3.11 ou mais novo. No Mac, use `python3`, com a pasta deste projeto copiada do PC.

**Nunca publique o backup.** Ele contém número de série, dados de Wi-Fi e código da Sony. Uma pasta `backup...` dentro deste repositório é ignorada pelo Git, mas o lugar certo é fora dele.

## 4. Etapa 3: provar a recuperação

Sem gravar nenhuma partição.

### Peças

| Peça | Detalhe |
| --- | --- |
| Raspberry Pi Pico | **RP2040, com pinos soldados.** Não o Pico 2; não ESP32 |
| Placa USB-C **macho** de 24 pinos | Pinos A e B expostos; encaixa direto na câmera |
| Protoboard de 400 pontos | |
| Resistor de 470 Ω | 1 obrigatório, 2 recomendados |
| Resistor de 5,1 kΩ | 1 |
| Fios macho-fêmea e macho-macho | 6 e 2, com sobra |
| 2 cabos USB de dados | Um para o Pico, um USB-C para a câmera |
| Multímetro | Recomendado, para conferir curtos |

### Ligação

| Pico | Passa por | Placa USB-C |
| --- | --- | --- |
| Pino 40, VBUS | direto | VBUS (A4, A9, B4 ou B9) |
| Pino 38, GND | direto | GND (A1, A12, B1 ou B12), **não SGND** |
| Pino 34, GP28 | 470 Ω recomendado | A7 (D−) |
| Pino 32, GP27 | **470 Ω obrigatório** | A6 (D+) |
| GND | 5,1 kΩ | A5 e B5 juntos |

Trocar VBUS por outro pino pode danificar a câmera. Montar tudo desligado e conferir com o multímetro antes de encaixar. Guia com fotos: `fastboot\docs\beginner-assembly.md`, no toolkit.

### Provas, nesta ordem

1. Pico no PC, sem câmera: `inspect_pico.py` responde.
2. Com a câmera: `reset_only.py` a reinicia e ela volta ao normal.
3. Injeção do `stage1`, que fica só na memória volátil. Trocar o cabo para o PC em até 30 segundos.
4. `fastboot devices` mostra `ZVE10-fastboot`.
5. Ler `nflasha7` e comparar com o backup. Ela é montada só para leitura, então deve ser igual.
6. `fastboot reboot`: a câmera volta ao normal.

**A etapa só conta como pronta com os seis itens feitos no computador que será usado na recuperação.**

## 5. Se a câmera não ligar

1. **Pare.** Não reinstale nem tente outro plugin.
2. Tire a bateria por 30 segundos e o cartão SD. Tente ligar uma vez.
3. Se o modo de serviço abrir por USB, crie `/setting/zvu/DESLIGADO` ou remova a carga na partida. Não precisa do Pico.
4. Se não abrir, entre em Fastboot e **leia** `nflasha2` antes de qualquer gravação. Guarde essa cópia: ela mostra o que falhou.
5. Prepare sem câmera: `restore_rescue.py --partitions nflasha2 --prepare-only`.
6. Só então restaure `nflasha2`, e nenhuma outra, com conferência da leitura.
7. **Nunca** grave `boot0`, `boot1` ou o backup de outra câmera.

Restaurar `nflasha2` também devolve os ajustes da câmera ao estado do dia do backup.
