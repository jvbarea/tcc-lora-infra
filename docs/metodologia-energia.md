# Metodologia de medição de energia

> **Aviso (26/11/2026):** este é o protocolo original, com o firmware
> `power_bench`, alimentação pelo conector de bateria e leitura no amperímetro
> da fonte. Ele não chegou a ser executado. A medição feita em 26/11 usou o
> `firmware/radio_burst`, alimentação pelo pino 3V3, shunt de 1 Ω e
> osciloscópio, no mesmo método da frente de criptografia. O que foi medido e
> como está em `docs/medicao-energia-2026-11-26.md`. Os dois princípios da
> seção 1 continuam valendo.

Protocolo de bancada para medir o consumo das placas. Escrito para ser
reproduzível: quem seguir estes passos com os mesmos instrumentos deve chegar
aos mesmos números.

**Firmware:** `firmware/power_bench/`
**Instrumentos:** fonte de bancada, osciloscópio, multímetro
**Requer apenas uma placa.** Os estados de TX transmitem sem receptor do outro
lado — o que se mede é o consumo do transmissor.

---

## 1. Os dois princípios

Toda a metodologia se apoia em duas ideias. Elas são o que permite medir com
instrumentos comuns aquilo que normalmente exigiria um perfilador dedicado.

### Atribuição por diferença

Não é possível isolar subsistemas fisicamente: são duas placas sem reserva e não
se corta trilha. Então mede-se o consumo em **estados conhecidos** e atribui-se
cada subsistema pela **diferença entre dois estados que só divergem nele**.

| Diferença | O que isola |
|---|---|
| `radio_standby − radio_sleep` | custo do rádio ocioso |
| `radio_rx − radio_standby` | custo de manter o receptor ligado |
| `tx_sf7 − radio_standby` | custo de transmitir |
| `tx_sf12 − tx_sf7` | efeito do spreading factor |
| `ascon − baseline_loop` | custo da cifragem Ascon |
| `aes_gcm − aes_ctr` | custo do GHASH |

É a mesma técnica de custo *marginal* que a frente de criptografia usa para
isolar o GHASH em ciclos (ver `revisao-aes-hardware-check.md`) — mesmo princípio,
aplicado a energia. O TCC passa a ter uma metodologia única nas duas frentes.

### Repetição em vez de captura de burst

Uma cifragem Ascon dura microssegundos: capturar uma isoladamente é inviável.
Repetindo 100 000 vezes num laço, a operação passa a durar segundos, e **a
leitura lenta do amperímetro da fonte de bancada basta**.

Isso derruba o requisito de instrumentação de "perfilador de 100 kHz" para
"qualquer coisa que leia corrente média" — e dá um número mais estável que uma
captura única de osciloscópio, porque promedia o ruído em vez de amostrá-lo uma
vez.

---

## 2. Montagem

### Alimentar pelo JST, não pelo USB

```
   fonte de bancada                     placa
   +3,7 V  o───────────────────────────o  JST +
                                          (conector de bateria)
    GND    o──────┬──[ shunt 1 Ω ]──────o  JST −
                  │
                  │   ┌─────────────────┐
                  └───┤ ponta do osciloscópio (CH1)
                      │ garra de terra no lado da FONTE
                      └─────────────────┘

   USB: DESCONECTADO
```

O caminho USB inclui o CP2102 e o circuito de carga, que **não existem no
cenário de implantação**. Medir ali inflaria todos os números e não descreveria
o nó em campo.

### Shunt

**1 Ω, 1%, metal film.** Com essa escolha, **1 mV lido = 1 mA**.

| Corrente esperada | Tensão no shunt | Legível? |
|---|---|---|
| TX a 5 dBm (~25–40 mA) | 25–40 mV | sim, em 10 mV/div |
| CPU acordada (~40–50 mA) | 40–50 mV | sim |
| Sleep profundo (~µA) | ~µV | **não** — usar multímetro |

Um shunt maior daria mais sinal, mas começaria a afundar a alimentação nos picos
de corrente. Com 1 Ω a queda é de ~40 mV, desprezível diante de 3,7 V.

> ### Armadilha de laço de terra — leia antes de ligar
>
> Com o shunt no lado baixo, o GND da placa fica flutuando acima do GND da
> fonte. Se a placa estiver **também** ligada ao PC por USB e a garra de terra do
> osciloscópio tocar outro ponto de terra, forma-se um laço que
> **curto-circuita o shunt**. A medição vai a zero (ou a um valor absurdo) **sem
> nenhum aviso** — parece que funcionou.
>
> Durante as medições: **USB desconectado**, e a garra de terra do osciloscópio
> apenas no lado da fonte.
>
> Verificação de sanidade antes de confiar em qualquer número: com a placa
> desligada a leitura tem que ser **exatamente zero**.

### Sem serial, como saber em que estado a placa está

O USB está desconectado, então não há serial. Cada estado se anuncia com
**(índice + 1) pulsos curtos** no pino marcador, que serve também de gatilho no
osciloscópio.

**Pino marcador: GPIO 2.** Confira na serigrafia da placa que ele está exposto no
header antes de ligar a ponta.

Um trem **contínuo** de pulsos a 10 Hz significa **falha na inicialização do
rádio** — nesse caso os estados 1 a 5 estariam medindo outra coisa. Pare e
investigue.

---

## 3. Os nove estados

O firmware percorre os estados em laço, cada um mantido por 10 s (os de
criptografia rodam 100 000 iterações e duram o que durarem).

| # | Pulsos | Estado | CPU | Rádio |
|---|---|---|---|---|
| 1 | 1 | `radio_sleep` | ociosa | sleep |
| 2 | 2 | `radio_standby` | ociosa | standby |
| 3 | 3 | `radio_rx` | ociosa | recepção contínua |
| 4 | 4 | `tx_sf7` | ociosa | TX contínuo, SF7 |
| 5 | 5 | `tx_sf12` | ociosa | TX contínuo, SF12 |
| 6 | 6 | `ascon` | **100%** | standby |
| 7 | 7 | `aes_gcm` | **100%** | standby |
| 8 | 8 | `aes_ctr` | **100%** | standby |
| 9 | 9 | `baseline_loop` | **100%** | standby |

> **Duas linhas de base diferentes, e confundi-las invalida o resultado.**
> Os estados 1–5 deixam a CPU no caminho ocioso do FreeRTOS; os estados 6–9 são
> laços fechados com a CPU a 100%. Por isso o grupo de criptografia tem a
> **própria** base — o estado 9, que roda o mesmo laço com a mesma preparação de
> entrada, sem a chamada da cifra. Subtrair um estado de CPU ocupada de uma base
> de CPU ociosa produziria um número que mistura custo de cifra com custo de CPU
> acordada.

**O estado 6 está indisponível** até a biblioteca do Ascon chegar da frente de
criptografia. O firmware o pula e registra a ausência. Compilar com
`-D HAVE_ASCON` quando ela existir.

---

## 4. Procedimento

### 4.1 Conferir a sequência antes de montar a bancada

Com o USB ligado e a placa na bancada **ainda não montada**:

```powershell
py -m platformio run -d firmware/power_bench -e power_bench_debug -t upload --upload-port COM6
py -m platformio device monitor -p COM6 -b 115200
```

A variante de depuração imprime a duração de cada estado, o número de quadros
transmitidos e o tempo por operação criptográfica. Serve para **calibrar**:
se um estado de cripto durar muito menos que alguns segundos, aumente
`CRYPTO_ITERATIONS` em `src/main.cpp`.

**Esta variante não serve para medir** — a serial consome e o USB altera a
alimentação.

### 4.2 Gravar a variante de medição

```powershell
py -m platformio run -d firmware/power_bench -e power_bench -t upload --upload-port COM6
```

Depois **desconecte o USB** e alimente pelo JST.

### 4.3 Corrente por estado (fonte de bancada)

Para cada estado, conte os pulsos, espere o amperímetro acomodar e anote:

| Estado | I (mA) | Observação |
|---|---|---|
| `radio_sleep` | | |
| `radio_standby` | | |
| `radio_rx` | | |
| `tx_sf7` | | média, inclui os intervalos entre quadros |
| `tx_sf12` | | |
| `ascon` | | |
| `aes_gcm` | | |
| `aes_ctr` | | |
| `baseline_loop` | | |

### 4.4 Sleep profundo (multímetro)

Só depois que a Fase 3 do plano implementar deep sleep no nó. Multímetro em
série, escala de µA.

> Atenção à **tensão de burden** do multímetro na escala de µA: ela pode derrubar
> a alimentação e reiniciar a placa. Se isso acontecer, meça a queda sobre um
> shunt maior com o voltímetro em vez de usar o amperímetro.

### 4.5 Forma de onda da transmissão (osciloscópio)

No estado 4 (`tx_sf7`), disparar no flanco de subida da corrente. Registrar:

- corrente de pico durante o TX;
- duração do burst — deve bater com os ~41 ms teóricos / 48 ms medidos do
  Marco 3;
- a **área sob a curva**, que é a carga por transmissão.

Repetir no estado 5 (`tx_sf12`). O tempo no ar em SF12 é cerca de 20× o de SF7:
o contraste deve ser evidente e vira resultado do texto.

---

## 5. Como calcular

Sendo `V` a tensão de alimentação (3,7 V) e `I` em ampères:

**Energia por transmissão**, pela via da repetição:

```
E_tx = (I_txSF7 − I_radio_standby) × V × t_estado / n_quadros
```

`n_quadros` vem da variante de depuração (secção 4.1). Valide contra a
integração da área no osciloscópio: as duas vias têm que convergir.

**Energia por operação criptográfica:**

```
E_op = (I_cripto − I_baseline_loop) × V × t_estado / CRYPTO_ITERATIONS
```

**Autonomia estimada**, depois do deep sleep:

```
Q_ciclo = I_sleep × (T_periodo − t_tx) + I_tx × t_tx      [em A·s]
autonomia = capacidade_bateria [A·s] / Q_ciclo × T_periodo
```

---

## 6. O que fazer com os números

Além das tabelas, há duas perguntas que a medição responde e que mudam o texto
do TCC.

**O rádio em standby é o maior desperdício do firmware atual?** O nó hoje deixa
o SX1262 em `STANDBY` após transmitir, e nunca dorme. Se
`radio_standby − radio_sleep` for da ordem de alguns mA, essa única linha
(`radio.sleep()`) é a maior economia disponível no projeto.

**A criptografia pesa no orçamento energético?** Compare `E_op` com `E_tx`. É
provável que a cifragem fique **duas a três ordens de grandeza abaixo** de uma
transmissão. Se for o caso, "o Ascon economiza energia" é argumento fraco *para
esta aplicação*, e a justificativa precisa se deslocar para pegada de memória,
tamanho de código e independência de acelerador AES em hardware.

Melhor descobrir isso com número na mão do que na arguição. **A medição é para
testar a hipótese, não para confirmá-la.**
