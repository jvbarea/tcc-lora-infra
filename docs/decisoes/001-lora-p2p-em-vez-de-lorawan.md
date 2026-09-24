# ADR-001 — LoRa P2P em vez de LoRaWAN

- **Status:** aceito
- **Data:** 2026-08-22 (reavaliado em 2026-09-05, mantido)

## Contexto

O TCC trata de detecção de anomalias em redes LoRaWAN. A implementação precisa
produzir os metadados de recepção que alimentam os modelos — RSSI, SNR, FCnt,
inter-arrival time e data rate (seção 3.2.2).

O hardware disponível são duas placas Heltec WiFi LoRa 32 V3, cada uma com um
transceptor SX1262 de **canal único**. Um gateway LoRaWAN conforme é um
concentrador de **oito canais simultâneos** (SX1301/1302/1303).

## Alternativas consideradas

**A. LoRaWAN completo com gateway multicanal próprio.** Exige um concentrador
(R$ 800–1500) e um network server (ChirpStack ou The Things Stack). Não
disponível no momento da decisão. Tecnicamente é a alternativa mais forte e
permanece em aberto — ver "Quando reabrir".

**B. Gateway de canal único encaminhando para o TTN.** É um atalho conhecido e
foi descartado: escuta um canal e um SF de cada vez, o que faz o procedimento de
*join* falhar na maioria das tentativas (o servidor responde em canais que o
gateway não está ouvindo) e **força o uso de ABP**. O The Things Network proíbe
gateways de canal único na rede pública desde 2018, justamente pela degradação
que causam.

**C. Nó LoRaWAN usando gateway público de terceiro.** Depende de cobertura local
e esbarra na política de uso justo do TTN: ~30 s de tempo no ar por dispositivo
por dia. Com ~50 ms por quadro, isso limita a **um pacote a cada ~2,4 minutos** —
cerca de 25 vezes abaixo da cadência necessária para construir série temporal
densa. Além disso, não há controle sobre o ambiente: não se sabe o que mais está
no ar nem se o gateway saiu do ar.

**D. LoRa P2P entre as duas placas.** Escolhida.

## Decisão

Implementar **LoRa ponto-a-ponto**. O LoRaWAN entra no texto como **modelo de
referência conceitual**, não como implementação.

O argumento decisivo **não é a limitação de hardware**, e sim o desenho
experimental:

1. As variáveis de detecção são **metadados de recepção**, idênticos nas duas
   arquiteturas. Os modelos consomem as mesmas features independentemente de o
   MAC ser LoRaWAN.
2. Detecção de anomalias exige **anomalias rotuladas**. É preciso *causar* perda
   de pacote, deslocar o intervalo, derrubar o RSSI e repetir um FCnt sabendo
   exatamente quando e o quê. Isso só é possível controlando as duas pontas.
   Num gateway de terceiro não há verdade de campo.

A restrição de hardware por acaso concorda com o desenho correto.

## Consequências

**Positivas**
- Controle total do experimento e verdade de campo para os rótulos.
- Cadência alta (5 s) sem política de uso justo — 989 quadros em 82 min na
  primeira coleta, contra ~34 que o TTN permitiria.
- Reprodutibilidade: o ambiente é conhecido e o experimento repetível.
- Fortalece a justificativa do Ascon-128a: no LoRaWAN real já existe AES-128
  nativo na camada MAC, o que tornaria a contribuição redundante.

**Negativas**
- **Não reproduz superfícies de ataque específicas do LoRaWAN**: replay de
  join-accept, forja de MIC, manipulação de ADR, semântica de rejeição por FCnt
  no network server. Se o escopo incluir esses ataques, esta decisão é
  insuficiente e a lacuna precisa constar em *Limitações*.
- O texto precisa ser preciso o tempo todo sobre a distinção entre LoRa (PHY) e
  LoRaWAN (MAC). Um deslize de redação aqui é alvo fácil de banca.

## Quando reabrir

Se um gateway LoRaWAN de 8 canais ficar disponível (laboratório, orientador,
orçamento), a alternativa **A** passa a dominar: com ChirpStack auto-hospedado a
política de uso justo do TTN **não se aplica** — ela é do serviço gratuito, não
do protocolo — e se obtém LoRaWAN real *com* controle experimental e cadência
alta ao mesmo tempo. Neste cenário este ADR seria substituído.
