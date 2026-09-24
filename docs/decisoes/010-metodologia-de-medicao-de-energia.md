# ADR-010 — Metodologia de medição de energia

- **Status:** aceito
- **Data:** 2026-09-19

## Contexto

O TCC precisa de números de energia para quatro perguntas: custo do
**Ascon-128a frente ao AES**, **autonomia do nó**, **custo por transmissão em
função do SF** e **consumo total da bancada**.

A primeira é a mais crítica, porque a justificativa do Ascon se apoia em
restrição de recursos.

Instrumentos disponíveis: multímetro, osciloscópio e fonte de bancada. Não há
perfilador de energia dedicado.

**Restrição que define o problema:** as grandezas de interesse estão em escalas
de tempo separadas por seis ordens de grandeza — uma cifragem dura
microssegundos, uma transmissão dezenas de milissegundos, e a corrente de sleep
precisa ser observada por horas. Nenhum instrumento disponível cobre essa faixa
sozinho.

## Alternativas consideradas

**A. Perfilador de energia dedicado** (Nordic PPK2, Otii Arc). Resolveria tudo:
amostragem a 100 kHz com resolução de µA cobre a faixa inteira. Custa em torno
de US$ 100 e não está disponível. Seria a escolha se estivesse.

**B. Capturar cada evento no osciloscópio.** Funciona para a transmissão, que
dura dezenas de milissegundos. **Não funciona para criptografia**: uma operação
de microssegundos exigiria disparo confiável num evento sem assinatura elétrica
distinta, e uma captura única traz o ruído daquela captura.

**C. ADC de bateria da própria placa** (`PIN_VBAT_ADC`, já declarado e nunca
usado). Mede **tensão**, não corrente. Só daria consumo através da curva de
descarga da bateria, que teria de ser caracterizada antes — uma incerteza nova
para medir outra. Descartada como instrumento primário; continua útil como
telemetria de campo.

**D. Atribuição por diferença entre estados, com repetição.** Escolhida.

## Decisão

Duas técnicas combinadas, implementadas em `firmware/power_bench/` e
documentadas em `../metodologia-energia.md`.

**1. Atribuição por diferença.** Subsistemas não podem ser isolados fisicamente
— são duas placas sem reserva e não se corta trilha. Mede-se o consumo em
estados conhecidos e atribui-se cada subsistema pela diferença entre dois
estados que só divergem nele. `tx_sf7 − radio_standby` isola a transmissão;
`aes_gcm − aes_ctr` isola o GHASH.

É a mesma técnica de custo marginal que a frente de criptografia já usa para
isolar o GHASH em **ciclos** (ver `../revisao-aes-hardware-check.md`). Aplicá-la
a **energia** dá ao TCC um único princípio metodológico atravessando as duas
frentes, em vez de dois métodos sem relação.

**2. Repetição em vez de captura de burst.** Operações rápidas demais para serem
capturadas são repetidas 100 000 vezes num laço. A operação passa a durar
segundos e a leitura lenta do amperímetro da fonte basta.

**Consequência prática:** o requisito de instrumentação cai de "perfilador de
100 kHz" para "qualquer coisa que leia corrente média". O equipamento
disponível passa a ser suficiente.

**3. Medir no conector de bateria (JST), não no USB.** O caminho USB inclui o
CP2102 e o circuito de carga, que não existem no cenário de implantação. Medir
ali inflaria todos os números e não descreveria o nó em campo.

## Consequências

**Positivas**

- Nenhum instrumento novo a comprar.
- O valor por repetição é mais estável que uma captura única: promedia o ruído
  em vez de amostrá-lo uma vez.
- Cada resultado é obtido por duas vias independentes — osciloscópio e
  repetição para a transmissão; energia e ciclos para a criptografia — e a
  convergência entre elas vira critério de aceite.

**Negativas**

- **Exige um firmware dedicado** (`firmware/power_bench/`), que não é firmware
  de operação: desliga LED e serial e percorre estados artificiais.
- **Sem serial durante a medição**, porque o USB precisa estar desconectado (ver
  a armadilha de laço de terra abaixo). O estado é sinalizado por pulsos num
  GPIO, e o operador conta pulsos no osciloscópio.
- **Duas linhas de base distintas**, porque os estados de rádio deixam a CPU
  ociosa e os de criptografia a ocupam a 100%. Subtrair através dos grupos
  produz número sem sentido. Daí existir o estado `baseline_loop`.
- **A corrente de sleep fica fora do alcance do osciloscópio** com shunt de 1 Ω
  (µA viram µV). Precisa do multímetro, e este introduz tensão de burden.
- **Autonomia exige alterar o nó antes** (deep sleep, `radio.sleep()`, `fcnt` em
  RTC memory). Com o firmware atual o ESP32 fica acordado o tempo todo e domina
  o consumo: a transmissão representaria menos de 0,5% do total, e o número não
  descreveria um nó LoRa.

**Risco de segurança de medição**

Com shunt no lado baixo, o GND da placa flutua acima do GND da fonte. USB ligado
ao PC mais garra de terra do osciloscópio em outro ponto forma um laço que
**curto-circuita o shunt**, e a leitura vai a zero sem aviso — com aparência de
medição válida. Mitigação: USB desconectado, garra de terra só no lado da fonte,
e verificação obrigatória de que a leitura é exatamente zero com a placa
desligada.

## O que a medição pode derrubar

É provável que a energia da criptografia fique duas a três ordens de grandeza
abaixo da de uma transmissão LoRa. Nesse caso "o Ascon economiza energia" deixa
de sustentar a escolha *para esta aplicação*, e a justificativa se desloca para
pegada de memória, tamanho de código e independência de acelerador AES em
hardware — vantagens reais e igualmente mensuráveis.

Este ADR registra que a medição é feita para **testar** essa hipótese, não para
confirmá-la.
