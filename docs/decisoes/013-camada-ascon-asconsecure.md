# ADR-013: Camada Ascon com a biblioteca AsconSecure (quadro v3), AES-GCM mantido para comparação

- **Status:** aceito
- **Data:** 2026-10-01

## Contexto

A frente de criptografia (Felipe Korbes) entregou a biblioteca `AsconSecure`:
uma camada sobre o núcleo `ASCON` (fork do `ascon-suite`) que cifra e autentica
bytes, guarda chave e contador na NVS e recusa replay no receptor, com três
exemplos (`Provisionamento`, `Emissor`, `Receptor`). Ela não fala com o rádio.

O plano anterior ([ADR-012](012-formato-de-quadro-v2.md), bloco `HAVE_ASCON` de
`lora_contract/src/aead.h`) trocava só a primitiva dentro do quadro v2. Esse
bloco nunca foi compilado e supunha que `ascon128a_aead_encrypt` devolvesse
`int`; no núcleo real ela devolve `void`.

Decisão do usuário em 2026-10-01: focar no Ascon a partir da biblioteca e dos
exemplos do Felipe, sem baixar outra; manter o AES-GCM para comparação, sem
sobrescrevê-lo.

## Alternativas consideradas

- **Só a primitiva no quadro v2** (`aead.h`, `HAVE_ASCON`). Comparação mais
  pura com o AES (mesmo quadro, mesma chave, mesma janela anti-replay), mas
  descarta o que a frente de criptografia construiu: chave por nó, contador
  persistido e anti-replay persistido.
- **AsconSecure pelos atalhos `Pack`/`Open`.** O pacote não leva `dev_id` nem
  versão: o gateway não saberia de qual nó veio o quadro nem perceberia um nó
  no caminho errado.
- **AsconSecure pela camada crua `Wrap`/`Unwrap`, com o nosso cabeçalho como
  dado associado.** Escolhida. É o uso que o README da biblioteca indica para
  um enlace com cabeçalho próprio.

## Decisão

**Quadro v3, 26 bytes** (`firmware/libs/ascon_link/src/ascon_link.h`):

```
[versão 1][dev_id 1] [contador 4][dados cifrados 4][tag 16]
 cabeçalho do enlace  pacote da AsconSecure
```

O cabeçalho vai em claro e é autenticado como dado associado. O contador da
biblioteca é o `fcnt` do enlace (big-endian). Mesmo tamanho do v2, logo o mesmo
tempo no ar (61,7 ms em SF7).

**Dois caminhos em envs separados, com o AES intocado:**

| | Ascon (padrão, sem `-e`) | AES-GCM (comparação) |
|---|---|---|
| Nó | env `node_ascon`, `src/main_ascon.cpp` | env `node`, `src/main.cpp` |
| Gateway | env `gateway_ascon`, `src/main_ascon.cpp` | env `gateway`, `src/main.cpp` |
| Quadro | v3 (`ascon_link`) | v2 (`lora_contract/frame.h`) |
| Chave | por nó, gerada na própria placa (`firmware/provision`) | `NETWORK_KEY` em `protocol.h` |
| Contador | da AsconSecure: reserva de 32 na NVS | `fcnt_store.h`: teto de 32 na NVS |
| Anti-replay | da AsconSecure: tag, depois replay; último contador na NVS | `replay.h`: em RAM |

Uplink, log, `gateway_core` e backend são os mesmos nos dois caminhos. O nome
da cifra que o heartbeat reporta vem do env (`LINK_AEAD`). Os arquivos do
caminho AES não foram editados; só os `platformio.ini` ganharam envs e
`build_src_filter`.

**Bibliotecas copiadas sem modificação**, com `ORIGEM.md` em cada pasta:
`firmware/libs/ASCON` (núcleo, commit `50ca8f4` do repositório do Felipe) e
`firmware/libs/AsconSecure` (a cópia que ele enviou: o mesmo commit mais a
instrumentação de tempo). O PlatformIO resolve as duas em `firmware/libs`, sem
baixar nada do registro.

**Provisionamento.** `firmware/provision` é o exemplo `Provisionamento` dele. A
chave é gerada na placa do nó (gerador de hardware com o ADC como fonte de
entropia, mais o CTR_DRBG do mbedTLS) e fica na NVS do nó; o código do nó não
contém chave. O bloco impresso vai para `firmware/gateway/src/node_keys.h`,
fora do git, porque o repositório é público.

**Cifrar antes do instante agendado.** O nó cifra o quadro seguinte logo depois
de cada transmissão; no instante agendado, só o rádio trabalha. Motivo: o `Wrap`
grava a reserva do contador na NVS a cada 32 mensagens, a mesma técnica do
`fcnt_store`, e no caminho AES essa gravação, entre o instante agendado e o TX,
atrasava em ~4 ms o quadro com `fcnt` múltiplo de 32 (coleta de 24/09: os 13
intervalos de 5004 ms caem todos nesses quadros). Assim, nem a NVS nem o custo
da cifra entram no `inter_arrival_ms`. Custo: a leitura do sensor vai ao ar com
5 s de idade.

**Log da biblioteca no gateway por `DiagPrint`**, que prefixa `#` e usa o mutex
da serial: a convenção do log (`{` dado, `#` resto) continua valendo.

## Consequências

Positivas:

- Duas limitações declaradas deixam de valer no caminho Ascon: a chave única da
  rede (agora há uma por nó, como no ABP do LoRaWAN, em que cada dispositivo
  tem as suas) e a janela anti-replay só em RAM (agora persistida no gateway).
- O `inter_arrival_ms` do caminho Ascon não depende do custo da cifra nem das
  gravações na NVS.
- O caminho AES continua compilável e gravável sem nenhuma mudança de código.

Negativas, e como são tratadas:

- **A comparação AES × Ascon deixa de ser só de primitiva**: os caminhos também
  diferem em gestão de chave, persistência do contador e anti-replay. Para o
  custo da cifra, comparar só os ciclos da operação (a instrumentação
  `ASCON_SECURE_TIMING` mede a operação do Ascon separada da chamada inteira),
  nunca a chamada inteira, que inclui as gravações na NVS.
- **O gateway grava na flash a cada quadro aceito** (~9 ms segundo o README da
  biblioteca), depois de o rádio voltar a escutar e de o instante de recepção
  ser registrado. Desgaste: a NVS tem 5 páginas de 4 KB com 126 entradas cada;
  a um quadro a cada 5 s, cada página é apagada da ordem de 30 vezes por dia, o
  que, com os ~100 mil ciclos típicos da flash, dá anos de vida útil.
- **Nó e gateway precisam estar no mesmo caminho.** O gateway descarta uma
  versão de quadro diferente com diagnóstico explícito.
- **Provisionamento manual.** Apagar a flash inteira do nó (`pio run -t erase`)
  apaga a chave: provisionar de novo e trocar o bloco no gateway.
- **Teto de payload a combinar.** `ASCON_SECURE_MAX_PAYLOAD` está em 200 no
  `AsconSecure.h` do Felipe; o teto do nosso enlace é 29 bytes de aplicação
  (51 do DR0, menos 2 do cabeçalho, menos 20 da biblioteca).
- **O bloco `HAVE_ASCON` de `aead.h` fica obsoleto** e não compila contra o
  núcleo real. Não foi removido para não tocar no arquivo do caminho AES.

## Verificação

- Compilam (2026-10-01, reconfirmado em 2026-10-07): `provision`, `node_ascon`,
  `node`, `gateway_ascon` e `gateway`. O binário do gateway AES tem o mesmo
  tamanho de antes da mudança (777.505 bytes): o caminho de comparação não mudou.
- Fidelidade aos exemplos da biblioteca: `firmware/provision` é o exemplo
  `Provisionamento` com um `#include <Arduino.h>` a mais; nó e gateway seguem a
  ordem de chamadas do `Emissor` e do `Receptor` (`LogTo`, `Begin` ou
  `ReceiverBegin` e `AddPeer`, rádio, cifra ou decifra), trocando `Pack`/`Open`
  por `Wrap`/`Unwrap` para autenticar o cabeçalho; `node_keys.h` usa os nomes
  do bloco impresso (`NO_SENSOR`, `chaveNo`, `prefixoNo`).
- Suíte `firmware/tests/test_ascon_link` (14 testes, uma placa, sem rádio): ida
  e volta; adulteração de dados, tag, cabeçalho e contador; nó desconhecido;
  replay; quadro forjado com contador alto que não trava o legítimo.
  **Executada na placa B em 2026-10-07: 14 de 14 passaram**, na primeira
  execução da biblioteca no hardware. O executor de teste do PlatformIO ficou
  em `Testing...` sem mostrar nada; a saída foi lida abrindo o monitor serial
  com o firmware de teste já gravado.
- **No ar em 2026-10-08** (placa B provisionada, bloco colado, `gateway_ascon`
  e `node_ascon` gravados). Os critérios eram: quadros v3 com `fcnt` contínuo,
  `auth 0` e `replay 0` no heartbeat, e nenhum intervalo de 4996 ou 5004 ms
  nos quadros com `fcnt` múltiplo de 32. Resultado no adendo de 2026-10-08.
- Teste da tag: gateway gravado sem `node_keys.h` (chaves de exemplo) deve
  recusar todo quadro com `tag invalida` e subir o contador `auth`.
- Replay persistido: exige reenviar um quadro antigo depois de reiniciar o
  gateway, com um terceiro transmissor ou um firmware de captura e reenvio, que
  ainda não existe.

## Adendo 2026-10-08: no ar, e medidas de tempo por quadro

**No ar.** Sessão `b89D9C53D-s1`, gateway na placa A, 5 dBm, bancada. Parcial
com 413 quadros (`fcnt` 192 a 604, 34 minutos): nenhum quadro faltando, todos
entregues ao vivo, e o heartbeat com `replay 0`, `auth 0`, `crc 0`,
`post_failures 0` e `aead ascon128a`. Intervalo entre quadros: 399 de 412 em
5000 ms exatos, extremos 4998 e 5002 ms. Na coleta AES de 24/09 os extremos
eram 4996 e 5004 ms, a cada múltiplo de 32.

**Resíduo a investigar.** Os intervalos de 4996 e 5004 ms sumiram, mas sobrou
um degrau de 2 ms em 7 dos 12 quadros com `fcnt` múltiplo de 32 da sessão
(288, 352, 480 e 544 com 5002 ms; 384, 512 e 576 com 4998 ms). O degrau não é
devolvido no quadro seguinte: a fase da transmissão muda e fica. Hipótese, não
confirmada: a biblioteca reserva contadores de 32 em 32 (`COUNTER_WINDOW`) com
uma gravação na NVS, que cai dentro do `seal_next()` feito logo depois do TX;
ela não atrasa o quadro, mas muda o instante em que o laço do nó volta a
consultar o relógio, e o laço consulta de 2 em 2 ms (`delay(2)`). Se a hipótese
se confirmar, a correção é no laço do nó (esperar até o instante exato), não na
biblioteca.

**Medidas de tempo por quadro.** O gateway passa a enviar, junto de cada quadro,
quatro campos opcionais no objeto HTTP:

| Campo | O que mede | Origem |
|---|---|---|
| `aead_cycles` | ciclos de CPU só da operação de decifragem | linha de tempo da biblioteca (`ASCON_SECURE_TIMING`) |
| `aead_us` | a mesma operação, em microssegundos | ciclos divididos pela frequência da CPU |
| `sec_call_us` | a validação inteira: tag, anti-replay e gravação do contador na NVS | idem, "chamada inteira" |
| `delivery_ms` | idade do quadro quando o gateway monta o POST | relógio do gateway |

Decisões:

- **A linha serial não muda.** Os 12 campos do contrato da seção 3.2.2
  continuam sendo os únicos da linha `{`. As medidas vão só no objeto HTTP, que
  já era um superconjunto (ADR-008), e na linha `# asconSecure: decifra ...`,
  que já existia.
- **A medida é a da biblioteca, não uma segunda.** O gateway lê os números da
  linha de log que a AsconSecure já emite (`DiagPrint::on_line`), em vez de
  cronometrar por fora: o número que vai para o banco é o mesmo que a frente de
  criptografia reporta. Custo: depende do texto do log. Fica o pedido ao Felipe
  de um acessor para os dois valores.
- **Campo ausente quando não há medida.** O caminho AES não mede e envia só
  `delivery_ms`; o banco guarda `NULL`, nunca zero.
- **`delivery_ms` é do gateway.** Vai de `rx_ts_ms` até a montagem do POST, pelo
  relógio dele. O atraso até o banco (`ingest_delay_ms`, calculado no servidor)
  soma a rede e a diferença entre o relógio do gateway e o do servidor.

Valores da sessão acima, lidos do log (375 quadros): decifragem 222,7 µs em
média (53.449 ciclos; mínimo 214,9, máximo 351,5 µs); validação inteira 4,16 ms
em média (mínimo 0,97, máximo 24,2 ms). A diferença entre as duas é a gravação
do contador na flash, o que confirma a regra de comparar só os ciclos da
operação.

**Fora do alcance desta medida:** o tempo de cifragem no nó (o nó não envia
tempos; caberia só mudando o quadro), a latência do nó ao gateway (pede
osciloscópio nas duas placas) e ida e volta (não há downlink).

Verificação: `gateway_ascon` (803.861 bytes) e `gateway` compilam;
`test_gateway` ganhou dois testes do objeto HTTP com tempo e compila, mas ainda
não foi executado na placa; o backend tem 27 testes passando. O gateway com
esses campos **ainda não foi gravado**: os valores acima vêm do log serial.
