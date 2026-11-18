# Guia de instalação e gravação das placas (Windows)

Passo a passo para quem está com uma ou as duas placas em mãos: instalar as
ferramentas, descobrir qual placa é qual, gravar o firmware e ver o enlace
funcionando. Leva cerca de 40 minutos na primeira vez, a maior parte em
downloads.

Sessão completa de coleta, com rede e servidor em detalhe:
[`docs/runbook-integracao.md`](docs/runbook-integracao.md).

## Antes de ligar qualquer placa

- **Antena conectada antes de energizar, sempre.** Sem a antena IPEX o
  amplificador do SX1262 degrada de forma permanente.
- Cabo USB-C **de dados**. Cabo só de carga acende a placa e não cria porta.
- Só USB ou powerbank. Nada de fonte de bancada no pino 3V3 sem combinar
  antes: foi assim que duas placas pararam em 22/10.
- **Nunca rodar `-t erase`** na placa do nó: apaga a chave do Ascon. Gravar
  firmware por cima não apaga nada.

## 1. Instalar as ferramentas

Em um PowerShell:

```powershell
winget install Git.Git
winget install Python.Python.3.12
winget install Microsoft.VisualStudioCode
```

Feche e abra o terminal, e instale o PlatformIO pelo Python:

```powershell
py -m pip install -U platformio
py -m platformio --version
```

Todos os comandos deste guia usam `py -m platformio`. É a forma que funciona
igual em qualquer máquina, sem depender do PATH.

**Driver da placa.** O USB-C vai para uma ponte CP2102. O Windows costuma
instalar o driver sozinho. Se a placa não aparecer no passo 4, instale o
"CP210x Universal Windows Driver" do site da Silicon Labs e reconecte.

## 2. Clonar e abrir no VS Code

Clone **fora do OneDrive, Google Drive ou Dropbox**: a sincronização briga
com os arquivos de compilação.

```powershell
mkdir C:\dev
cd C:\dev
git clone https://github.com/jvbarea/tcc-lora-infra.git
cd tcc-lora-infra
code .
```

O VS Code sugere duas extensões. A **C/C++** dá realce de sintaxe e
navegação no código. A **PlatformIO IDE** é opcional: só é necessária para
quem quiser botões de compilar, gravar e monitor. Este guia não depende dela:
todos os comandos são para o terminal integrado (`` Ctrl+` ``), na raiz do
repositório.

Com a raiz aberta, o editor pode sublinhar `#include` em vermelho. Não é erro
de compilação: a raiz não é um projeto PlatformIO, os projetos estão em
`firmware/node`, `firmware/gateway` e os outros. Quem quiser os botões e o
realce completo abre a pasta do projeto, e não a raiz: *File > Open Folder* em
`firmware/node` ou `firmware/gateway`. A extensão traz um PlatformIO próprio,
que pode ter versão diferente do instalado pelo `py`; em caso de
comportamento estranho, use o terminal.

## 3. Primeira compilação

```powershell
py -m platformio run -d firmware/node
py -m platformio run -d firmware/gateway
```

Não precisa de placa conectada. A primeira vez baixa o compilador e as
bibliotecas (cerca de 2 GB em `%USERPROFILE%\.platformio`) e leva vários
minutos. As seguintes levam segundos. Sem `-e`, o que compila é o caminho
Ascon, que é o padrão. Termina com `SUCCESS` nos dois.

Na compilação do gateway aparecem dois avisos, `node_keys.h ausente` e
`wifi_secrets.h ausente`. São esperados neste ponto: os dois arquivos são
criados no passo 6, e só quem vai gravar o gateway precisa deles.

## 4. Descobrir qual placa você tem

Conecte **uma placa por vez**.

```powershell
py -m platformio device list
```

Procure a entrada `Silicon Labs CP210x USB to UART Bridge (COMn)` e anote o
`COMn`. O número muda ao trocar de porta USB; confira sempre.

Leia o MAC de fábrica, sem gravar nada (troque `COM6` pela sua porta):

```powershell
py -m platformio pkg exec -p tool-esptoolpy -- esptool.py --port COM6 read_mac
```

| O esptool mostra | Placa | Papel | Firmware |
|---|---|---|---|
| `68:ee:8f:69:32:8c` | N1 | **gateway** | `firmware/gateway` |
| `68:ee:8f:c4:1e:1c` | N2 | **nó**, `dev_id` 1, já com chave | `firmware/node` |
| `70:af:09:d6:46:b4` | A (antiga) | sem papel, estado não verificado | |
| `70:af:09:d4:15:48` | B (antiga) | sem papel, estado não verificado | |

As placas são fisicamente idênticas e o campo `SER` da porta não as distingue.
Só o MAC decide. Vale colar uma etiqueta.

Se o `read_mac` falhar com `Failed to connect`: segure o botão **PRG**, toque
em **RST**, solte o PRG, e repita o comando.

## 5. Se você está com o nó (N2)

A chave do Ascon já está gravada na memória da placa desde 16/11. Basta
gravar o firmware (troque a porta):

```powershell
py -m platformio run -d firmware/node -t upload --upload-port COM11
py -m platformio device monitor -p COM11 -b 115200
```

Esperado no monitor:

```
=== TCC LoRa — role: NODE (Ascon, AsconSecure) ===
efuse MAC:  1C1EC48FEE68
dev_id:     1
...
radio OK: 916.8 MHz SF7 BW125 CR4/5 TX5dBm sync0x12
...
[node] tx fcnt=... temp=... lux=... em 69 ms
asconSecure: cifra 4 B: ... ciclos (... us) | chamada inteira: ...
```

As duas últimas linhas se repetem a cada 5 segundos. O `efuse MAC` confirma
que é a N2.

Feche o monitor com `Ctrl+C`. Para coletar, o nó fica **no powerbank, sem
monitor aberto**: abrir o monitor reinicia a placa e o contador salta.

Sinais de problema:

- `[node] placa sem chave` no monitor, ou o LED piscando duas vezes longas:
  a memória foi apagada. Avise o João antes de qualquer coisa; é preciso
  provisionar de novo e trocar o arquivo de chaves do gateway.
- `radio FALHOU`: a linha seguinte diz a causa provável.

## 6. Se você está com o gateway (N1)

O gateway precisa de dois arquivos que **não estão no repositório**, porque
ele é público.

**a) Chave do nó: `firmware/gateway/src/node_keys.h`.** Peça ao João, que
envia o arquivo direto para você. Salve nesse caminho exato. Não cole o
conteúdo em chat de grupo, e-mail, issue ou commit. Sem esse arquivo o
firmware compila com chaves de exemplo e rejeita todos os quadros.

Alternativa, se você também tiver a N2 na mão: grave `firmware/provision`
nela, abra o monitor, copie o bloco entre as marcas `--- 8< ---` para o
`node_keys.h` (modelo em `node_keys.h.example`, sem a linha
`#define NODE_KEYS_EXAMPLE 1`) e depois regrave `firmware/node` na N2. O
provisionamento reimprime a mesma chave; não gera outra.

**b) Wi-Fi e servidor: `firmware/gateway/src/net/wifi_secrets.h`.** Copie o
modelo e preencha:

```powershell
copy firmware\gateway\src\net\wifi_secrets.h.example firmware\gateway\src\net\wifi_secrets.h
```

```c
#define WIFI_SSID      "<nome da rede>"
#define WIFI_PASS      "<senha>"
#define BACKEND_URL    "http://<ip-do-seu-notebook>:8000/frames"
#define BACKEND_TOKEN  "dev-token"
```

A rede tem de ser **2,4 GHz** (o ESP32 não fala 5 GHz) e ter internet, para o
gateway acertar o relógio por NTP. Hotspot de celular funciona, forçando
2,4 GHz nas opções. O IP do notebook sai de `ipconfig`, adaptador Wi-Fi,
linha IPv4, e pode mudar a cada sessão.

**c) Servidor.** Uma vez:

```powershell
py -m venv backend\.venv
backend\.venv\Scripts\python -m pip install -e "backend[test]"
```

Sempre que for usar:

```powershell
cd backend
.venv\Scripts\python -m uvicorn app.main:app --host 0.0.0.0 --port 8000
```

Abra `http://localhost:8000/` para o painel. Para o gateway alcançar o
servidor, libere a porta no firewall, uma vez (abre o pedido de
administrador):

```powershell
Start-Process powershell -Verb RunAs -ArgumentList '-NoProfile','-Command','New-NetFirewallRule -DisplayName "lora-backend" -Direction Inbound -Protocol TCP -LocalPort 8000 -Action Allow -Profile Any; pause'
```

Teste antes de ligar a placa: no navegador do celular, na mesma rede,
`http://<ip-do-notebook>:8000/health` tem de responder. Se não responder, o
problema é rede ou firewall, não a placa.

**d) Gravar e observar** (em outro terminal, na raiz do repositório):

```powershell
py -m platformio run -d firmware/gateway -t upload --upload-port COM6
py -m platformio device monitor -p COM6 -b 115200
```

Esperado, em até 30 segundos:

```
# === TCC LoRa — role: GATEWAY (Ascon, AsconSecure) ===
# gateway_id: 8C32698FEE68 | quadro v3 (26 B) | aead: ascon128a (AsconSecure)
# no 1 registrado (chave do provisionamento)
# wifi conectado ip=...
# ntp sincronizado
# vivo, uptime 30 s, rx 0, replay 0, auth 0, crc 0 | uplink: ... | wifi ok ntp ok
```

O gateway funciona sozinho: sem o nó por perto, `rx` fica em 0 e o resto
continua valendo. Sem Wi-Fi, a serial registra tudo do mesmo jeito.

## 7. O enlace completo

Com as duas placas ligadas a poucos metros (nó no powerbank), o monitor do
gateway mostra, a cada 5 segundos:

```
# asconSecure: decifra 4 B: ... ciclos (... us) | chamada inteira: ...
{"dev_id":1,"fcnt":...,"rssi":-28.0,"snr":12.75,...,"temp_c":...,"lux":...}
```

Está certo quando: uma linha `{...}` a cada 5 s; no `# vivo`, `replay 0,
auth 0, crc 0` e `entregues` igual a `rx`; e os gráficos andando em
`http://localhost:8000/`.

Linhas que começam com `{` são dados; todas as outras começam com `#`. Não
use o filtro `time` do monitor, que quebra essa regra.

Para gravar a sessão em arquivo e analisar depois:

```powershell
py -m platformio device monitor -p COM6 -b 115200 -f log2file
py tools/analyze_log.py logs/<arquivo>.log --csv data/<nome>.csv
```

## 8. Testes na placa (opcional)

As suítes de teste **sobrescrevem o firmware**; depois de rodar, regrave o
gateway ou o nó. Rode no gateway, que não guarda chave:

```powershell
py -m platformio test -d firmware/gateway -f test_board --upload-port COM6
```

Esperado: `17 test cases: 17 succeeded`. Se ficar parado em `Testing...`,
`Ctrl+C` e abra o monitor: o resultado aparece em uns 10 segundos.

## Problemas comuns

| Sintoma | Causa provável | O que fazer |
|---|---|---|
| Placa não aparece no `device list` | cabo só de carga, ou driver | trocar o cabo; instalar o driver CP210x |
| `Failed to connect` ao gravar | placa fora do modo de gravação | segurar PRG, tocar RST, soltar PRG, gravar de novo |
| `could not open port` | o monitor está aberto em outro terminal | fechar o monitor (`Ctrl+C`) |
| Monitor mudo | porta errada ou velocidade errada | conferir a porta; `-b 115200` |
| `REJEITADO ... tag invalida` em todo quadro | `node_keys.h` não é o da N2, ou não existe | pedir o arquivo de novo; conferir o caminho |
| `AVISO: NODE_KEYS_EXAMPLE definido` | compilou com as chaves de exemplo | criar o `node_keys.h`; apagar a linha `NODE_KEYS_EXAMPLE` |
| `quadro versao N descartado` | nó e gateway em caminhos diferentes | gravar os dois sem `-e` |
| `wifi off` para sempre | rede em 5 GHz, ou nome e senha errados | forçar 2,4 GHz; conferir `wifi_secrets.h` |
| `wifi ok ntp --` por mais de 1 min | rede sem internet | ligar os dados móveis do hotspot |
| `wifi ok ntp ok`, `falhas` sobe, `entregues` 0 | IP do servidor errado ou firewall | `ipconfig`; teste do `/health` pelo celular |
| `rx 0` com o nó ligado | nó sem antena, longe, ou sem chave | conferir antena e o monitor do nó |
| Tela OLED apagada | normal, o firmware não usa a tela | nada |

## O que nunca vai para o git

`wifi_secrets.h`, `node_keys.h`, o banco `backend/*.db` e os registros
brutos em `logs/` já estão no `.gitignore`. O repositório é público: antes
de qualquer commit, `git status` e conferir que nenhum deles aparece.
