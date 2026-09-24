# ADR-011 — LoRaWAN 1.0.4 como modelo de referência

- **Status:** aceito
- **Data:** 2026-09-19

## Contexto

A implementação é LoRa P2P ([ADR-001](001-lora-p2p-em-vez-de-lorawan.md)), mas
o texto usa o LoRaWAN como **modelo de referência conceitual**: é dele que vêm
a estrutura de quadro que o protocolo v2 espelha, a semântica do frame counter e
o vocabulário de ameaças. É preciso fixar **qual versão** da especificação é a
referência, porque as diferenças entre elas tocam diretamente nas variáveis do
trabalho.

Terminologia: o que tem versão é o **LoRaWAN** (camada MAC, LoRa Alliance). O
**LoRa** é a modulação (PHY, Semtech) e não é versionado.

## Alternativas consideradas

- **LoRaWAN 1.0.2 / 1.0.3.** Amplamente implantadas, mas a 1.0.2 ainda admite
  `DevNonce` aleatório no *join* — brecha de replay corrigida depois. Usar como
  referência uma versão com defeito conhecido no ponto central do trabalho
  seria contraproducente.
- **LoRaWAN 1.1.** Mais forte: duas chaves-raiz, quatro chaves de sessão,
  contadores separados de downlink, `RJcount` para *rejoin*. Mas a adoção em
  campo é marginal — a esmagadora maioria dos dispositivos e redes é 1.0.x. Uma
  referência que quase não existe em produção enfraquece a relevância prática.
- **LoRaWAN 1.0.4.** Escolhida.

## Decisão

**LoRaWAN 1.0.4** é o modelo de referência. Motivos:

1. É a revisão **dominante em campo** e a base do que The Things Stack e
   ChirpStack tratam como padrão.
2. Corrige o `DevNonce`, que passa a ser **contador monotônico** — a mesma
   semântica que este trabalho adota para o `fcnt`.
3. Mantém a estrutura de quadro que o protocolo v2 espelha
   ([ADR-012](012-formato-de-quadro-v2.md)): FHDR com DevAddr e FCnt **em
   claro cobertos pelo MIC**, FRMPayload cifrado.
4. Manda **AES-128** (CMAC para o MIC, CTR para o payload) na camada MAC. É esse
   mandato que torna o Ascon inaplicável *dentro* do LoRaWAN — e, portanto, é o
   que justifica a implementação P2P como espaço de projeto onde a pergunta de
   pesquisa existe. O argumento principal do ADR-001 depende deste ponto.

O 1.1 entra no texto como **um parágrafo de contraste**: o que ele conserta
envolve exatamente o frame counter, que é variável de detecção.

## Consequências

- Todas as comparações "como o LoRaWAN faz" no texto e nos comentários referem-se
  à 1.0.4, e a especificação deve ser citada com essa versão.
- A janela anti-replay ([`replay.h`](../../firmware/libs/lora_contract/src/replay.h))
  não precisa do `MAX_FCNT_GAP` da 1.0.4: o FCnt de 16 bits no ar do LoRaWAN
  exige tolerância a wraparound; o `fcnt` de 32 bits deste trabalho não.
  Registrado no código.
- A ativação de referência é **OTAA**; ABP fica como contraste (chaves fixas,
  contador que precisa sobreviver a reboot — o mesmo problema que o nó deste
  trabalho enfrenta e resolve com persistência de `fcnt`).
