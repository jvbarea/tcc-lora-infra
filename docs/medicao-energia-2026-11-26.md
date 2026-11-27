# Medição de energia do rádio e do quadro com cifra, 26/11/2026

Registro da sessão de bancada: o que foi medido, como, o que saiu e o que
ainda é aproximado. Os números deste documento saem de
`analise/energia_rajadas.py` sobre `data/energia-2026-11-26/leituras.csv`;
a saída do script está em `analise/energia-2026-11-26-resultados.txt`.

## Resultado em uma tabela

Placa N1, 3,1 V, quadro de 26 bytes, 916,8 MHz, BW 125 kHz.

| Caso | Corrente na rajada | Energia por quadro |
|---|---|---|
| Repouso (nó acordado, rádio em standby) | 43,5 mA | não se aplica |
| Controle: CPU ocupada, rádio parado | 72,8 mA | 6,2 mJ |
| TX SF7, 5 dBm, sem cifra | 102,3 mA | 12,5 mJ |
| TX SF7, 5 dBm, com Ascon-128a | 102,9 mA | 12,6 mJ |
| TX SF7, 5 dBm, com AES-128-GCM | 100,7 mA | 12,2 mJ |
| TX SF7, 14 dBm, sem cifra | 129,3 mA | 18,2 mJ |
| TX SF12, 5 dBm, sem cifra | 97 mA | 276 mJ |

A energia por quadro é a que o envio acrescenta ao repouso, com a placa
inteira: V × (corrente da rajada − repouso) × duração da rajada / número de
quadros.

## O que os números dizem

1. **A cifra não aparece na energia do quadro.** Sem cifra, com Ascon e com
   AES-GCM ficam em 12,2 a 12,6 mJ. A diferença entre eles (0,1 a 0,3 mJ) é
   menor que a diferença entre duas capturas do mesmo teste (2,3 mA, cerca
   de 0,5 mJ). Uma cifragem Ascon custa 2,2 µJ na medição da frente de
   criptografia, cerca de 5.700 vezes menos que o quadro.
2. **Metade da energia de um envio é o processador esperando.** O
   `transmit()` do RadioLib espera o fim do envio com a CPU ocupada. O
   controle isola isso: 6,2 mJ por quadro. O rádio em 5 dBm responde por
   6,3 mJ.
3. **O nó acordado domina o orçamento.** Em repouso a placa gasta 135 mW,
   ou 674 mJ a cada ciclo de 5 s. O envio de um quadro acrescenta 1,9%.
4. **Potência e fator de espalhamento custam caro.** De 5 para 14 dBm a
   parcela do rádio dobra (6,3 para 12,0 mJ). Em SF12 o quadro custa cerca
   de 22 vezes o de SF7, com corrente parecida: o que muda é o tempo no ar.

Estimativa, não medida: os 16 bytes da tag acrescentam 20,5 ms de tempo no
ar em SF7, o que dá cerca de 3,9 mJ por quadro.

## Montagem

- Placa: N1 (MAC `8C32698FEE68`), Heltec WiFi LoRa 32 V3, com a antena.
- Firmware: `firmware/radio_burst`, sete casos. A versão medida é a do
  diretório de trabalho de 26/11, com os casos 6 e 7 (cifra dentro da janela
  medida, chave de teste fixa). Precisa ser commitada junto com este
  registro para a medição ser reproduzível.
- Alimentação: fonte de bancada no pino 3V3, USB desconectado. Tensão na
  placa, com multímetro entre 3V3 e o GND da placa: 3,1 V.
- Shunt de 1 Ω entre o GND da placa e o GND da fonte: 1 mV lido é 1 mA.
- Osciloscópio Tektronix TBS1072B. CH1 no GPIO 4 (gatilho, 2 V/div), CH2 no
  shunt (50 mV/div, limite de banda ligado). Garras de terra no lado da
  fonte. Captura única, 1 s/div na maioria.

## Como a corrente saiu de cada captura

O firmware levanta o GPIO 4 durante a rajada e depois dá k pulsos, k igual
ao número do caso. Cada rajada de SF7 tem 50 quadros e dura cerca de 3,43 s.

A medida prevista era o Cursor Mean do CH2 com os cursores nas bordas do
retângulo do CH1. Isso só funcionou em uma captura (teste 6, 104 mA). Nas
outras o osciloscópio mostrou "?" e a conta usou a média da tela inteira:

```
media_tela × janela = I_rajada × T + I_repouso × (janela − T)
```

O repouso entra nessa conta. Há duas estimativas dele: 42,4 mA, lida em
uma captura, e 44,5 mA, deduzida da única captura com leitura direta da
rajada. O script usa o meio (43,45 mA) e imprime a faixa.

## O que é sólido e o que é aproximado

| Resultado | Confiança | Por quê |
|---|---|---|
| Sem cifra, Ascon e AES empatam | alta | comparação entre capturas feitas do mesmo jeito, na mesma sessão |
| Parcela do rádio (5 e 14 dBm) | boa, uns 8% | diferença entre duas rajadas; quase não depende do repouso |
| Energias absolutas por quadro | uns 5% | dependem do repouso, que não foi lido direto em todas |
| SF12 | uns 10% | tela ampliada depois da captura; conta feita supondo captura de 50 s |
| Tensão | 3,1 V para todos os casos | na rajada cai até 0,09 V no shunt, o que superestima a energia em até 3% |

Limites da sessão:

- Uma captura por teste, quando o roteiro pedia três. Só o teste 6 tem duas.
- O teste 5 (rádio dormindo) e a forma de um único quadro (tempo no ar pela
  largura do patamar de corrente) não foram medidos.
- Não há CSV das formas de onda. O registro bruto são as fotos da tela em
  `data/energia-2026-11-26/fotos/`, reduzidas para 2000 pixels de largura.
- O relógio do osciloscópio marcava 27/11, entre 00h59 e 01h41. Não foi
  conferido; as fotos levam essa hora no nome.
- A tolerância do shunt e a atenuação das pontas não foram anotadas. O
  repouso de 43,5 mA bate com os 43,1 mA medidos pela frente de criptografia
  no mesmo modelo de placa, o que indica escala certa.

Duas leituras descartadas, e por quê:

- A primeira foto do teste 3 (00h59) mostrava Cursor Mean de 85,7 mV. A
  tela estava ampliada depois da captura e esse valor não era a corrente da
  rajada. A média daquela captura (73,1 mV) coincide com a da captura usada
  (72,8 mV).
- Uma foto anotada na bancada como teste 5 tem rajada de transmissão e seis
  pulsos: é uma segunda captura do teste 6.

## Para a monografia

- Dá base medida, em energia, à conclusão de que o custo da camada de
  segurança está nos bytes transmitidos e não no algoritmo. Hoje ela se
  apoia no tempo no ar.
- O marco de energia deixa de ser "firmware pronto, não medido".
- A frente de criptografia declara que sua medição de energia não inclui o
  rádio. Esta é a medição do rádio.
- Os itens 2 e 3 dão número ao trabalho futuro de pôr o nó em repouso: é
  onde está quase toda a energia.

## Pendências

1. Repetir com três capturas por caso e salvar os CSVs do osciloscópio em
   pendrive, para a média sair exatamente da janela do CH1.
2. Ler o repouso direto, com os cursores no trecho antes da rajada.
3. Capturar o SF12 em 2,5 s/div sem ampliar depois.
4. Medir o rádio dormindo com multímetro em mV no shunt.
5. Capturar um quadro em 10 ms/div para medir o tempo no ar.
6. Caso com quadro de 10 bytes, para medir o custo da tag em vez de
   estimá-lo.
