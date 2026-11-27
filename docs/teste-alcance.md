# Teste de alcance

Roteiro de campo. O gateway fica fixo, com o notebook gravando a serial. O nó
anda, na bateria portátil, e é ligado em cada ponto de medição.

O que o teste responde: a que distância o SNR sai da saturação, a que
distância os quadros começam a se perder, e quanto o SF12 estende isso em
relação ao SF7. É o que a bancada não mostra.

## Configuração

| Parâmetro | Valor |
|---|---|
| Frequência, BW, CR | 916,8 MHz, 125 kHz, 4/5 (os das coletas) |
| Potência | 5 dBm (a das coletas); -9 dBm como reserva |
| SF | 7 na primeira passada, 12 na segunda |
| Quadro | v3, 26 bytes, Ascon-128a (o das coletas) |
| Período | 5 s |
| Quadros por religada | 32, depois o nó para e acende o LED |

A potência não sobe acima de 5 dBm neste teste. O `protocol.h` recusa compilar
com mais do que isso. Subir é decisão a discutir com o orientador antes, junto
com a leitura do Ato 14.448 da ANATEL para canal fixo de 125 kHz.

## Como o nó de alcance se comporta

Os ambientes `node_range*` são o `node_ascon` com duas diferenças:

- a cada energização o nó envia 32 quadros (2 min 45 s) e para, com o LED
  branco **aceso fixo**. LED fixo quer dizer "pode desligar";
- durante a rajada o LED pisca uma vez por quadro.

Os padrões de falha continuam os mesmos e são piscadas, nunca luz fixa: três
piscadas rápidas é rádio que não inicializou, duas longas é placa sem chave.

Por que 32: cada religada consome exatamente um bloco do contador. No registro
do gateway, todos os quadros de uma religada têm o mesmo `fcnt // 32`, e
religadas seguidas ocupam blocos seguidos. Um ponto em que nada chegou aparece
como bloco ausente, em vez de sumir. Por isso **toda religada precisa ser
anotada**, inclusive as acidentais.

| Ambiente do nó | SF | Potência | Gateway correspondente |
|---|---|---|---|
| `node_range` | 7 | 5 dBm | `gateway_ascon` (o de sempre) |
| `node_range_sf12` | 12 | 5 dBm | `gateway_ascon_sf12` |
| `node_range_low` | 7 | -9 dBm | `gateway_ascon` |
| `node_range_sf12_low` | 12 | -9 dBm | `gateway_ascon_sf12` |

## Material

- N1 (gateway) e N2 (nó), cada uma com a antena. Conferir as placas pelo MAC:
  `py -m platformio pkg exec -p tool-esptoolpy -- esptool.py --port COMx read_mac`
- Notebook com o repositório, o `node_keys.h` e o PlatformIO funcionando.
- Dois cabos USB, bateria portátil carregada.
- Celular com GPS para a distância, e a folha de campo.

## Antes de sair: ensaio de bancada

Em casa, com as duas placas na mesa. Substitua as portas pelas suas.

```powershell
# gateway (N1): já deve estar com gateway_ascon. Abrir o monitor gravando.
py -m platformio device monitor -p COM6 -b 115200 -f log2file

# nó (N2), em outro terminal
py -m platformio run -d firmware/node -e node_range -t upload --upload-port COM10
```

1. Tire o nó do USB e ligue na bateria. O LED pisca a cada 5 s.
2. Depois de 2 min 45 s o LED fica fixo. No monitor do gateway chegaram 32
   quadros com `fcnt` de um múltiplo de 32 até esse valor mais 31.
3. Desligue e ligue de novo, duas vezes. Cada religada tem que começar no
   múltiplo de 32 seguinte, sem pular bloco.
4. Feche o monitor e rode o script com uma folha de três linhas (modelo
   abaixo). Tem que dar 32 de 32 nas três.
5. Repita com SF12, gravando as duas pontas:

```powershell
py -m platformio run -d firmware/gateway -e gateway_ascon_sf12 -t upload --upload-port COM6
py -m platformio run -d firmware/node    -e node_range_sf12    -t upload --upload-port COM10
```

   O campo `sf` das linhas do gateway tem que sair 12.

6. Deixe as placas como vão começar o teste: gateway em `gateway_ascon`, nó em
   `node_range`.

A primeira compilação de cada ambiente novo demora, porque refaz o núcleo
Ascon inteiro. Compile em casa todos os que podem ser usados em campo, para
no local sobrar só a gravação:

```powershell
py -m platformio run -d firmware/node -e node_range -e node_range_sf12 -e node_range_low -e node_range_sf12_low
py -m platformio run -d firmware/gateway -e gateway_ascon -e gateway_ascon_sf12
```

## No local

**Gateway.** Fixo, a pelo menos 1,5 m do chão, antena na vertical, de
preferência em janela ou área aberta voltada para o trajeto. Abra o monitor
uma vez, com `-f log2file`, e **não feche até o fim da passada**: abrir a
serial reinicia a placa. Wi-Fi e backend são opcionais; o registro serial é o
dado.

**Nó.** Sempre na mesma altura, antena na vertical, afastado do corpo. Um
cabo de vassoura ou tripé resolve. Em cada ponto: parar, ligar, esperar o LED
fixo, desligar, anotar.

**Pontos.** O primeiro é ao lado do gateway, a 2 m, e serve de referência.
Depois a distância dobra: 25, 50, 100, 200, 400, 800 m, até o SF7 perder
quadros. Quem fica no gateway vê a perda na hora, pelos buracos no `fcnt`.

**Pontos de borda.** No primeiro ponto em que aparecer perda, faça três
religadas em vez de uma (96 quadros). É ali que a taxa de entrega precisa de
mais amostra.

**Quando parar.** Dois pontos seguidos sem nenhum quadro recebido. Anote
esses dois também: zero recebido é resultado.

**Se o enlace não cair no trajeto disponível.** Volte ao gateway, grave
`node_range_low` no nó e repita os pontos mais distantes. Em -9 dBm o sinal
chega 14 dB mais fraco.

## Segunda passada: SF12

De volta ao ponto do gateway:

```powershell
# fechar o monitor da primeira passada antes
py -m platformio run -d firmware/gateway -e gateway_ascon_sf12 -t upload --upload-port COM6
py -m platformio run -d firmware/node    -e node_range_sf12    -t upload --upload-port COM10
py -m platformio device monitor -p COM6 -b 115200 -f log2file
```

Mesmos pontos, na mesma ordem, e siga além do último ponto do SF7 até o SF12
perder quadros. Folha de campo nova.

## Folha de campo

Uma folha por passada, uma linha por religada, na ordem em que aconteceram.
Pode ser feita no Excel e salva como CSV.

```csv
religada,distancia_m,visada,hora,obs
1,2,sim,14:02,referencia ao lado do gateway
2,25,sim,14:07,
3,50,sim,14:12,
4,100,parcial,14:18,arvores
5,,,14:24,religada acidental: cabo soltou
6,200,nao,14:31,atras do predio
```

- `distancia_m` vazia marca uma religada que não é ponto de medição. Ela
  conta na ordem, mas fica fora da tabela.
- Religadas no mesmo ponto repetem a distância; o script soma.
- A distância vem do GPS do celular: marque o ponto do gateway e meça em linha
  reta até cada parada.

## Depois

```powershell
py tools/analyze_range.py logs/<registro-sf7>.log data/alcance-sf7-folha.csv --csv data/alcance-sf7.csv
py tools/analyze_range.py logs/<registro-sf12>.log data/alcance-sf12-folha.csv --csv data/alcance-sf12.csv
py analise/fig_alcance.py data/alcance-sf7.csv data/alcance-sf12.csv
```

O script imprime, por distância, enviados, recebidos, taxa de entrega com
intervalo de 95%, RSSI e SNR, e o expoente de perda de percurso ajustado nos
pontos com entrega de pelo menos 90%. Para uma passada em -9 dBm, acrescente
`--dbm -9`. A figura sai em `analise/figuras/alcance.png`.

Não use o `analyze_log.py` nem o painel para ler este teste: a regra de
reinício deles supõe que o nó volta em segundos, e depois de minutos
desligado ela conta como perdidos 32 quadros que nunca foram ao ar.

**Regrave as placas** ao terminar:

```powershell
py -m platformio run -d firmware/gateway -t upload --upload-port COM6
py -m platformio run -d firmware/node    -t upload --upload-port COM10
```

## Armadilhas

- **Nunca ligar sem a antena.**
- **Nó e gateway em SF diferentes** não se ouvem, e nada avisa. Se a primeira
  religada ao lado do gateway não chegar, é isso.
- **Reabrir o monitor do gateway** reinicia a placa. Os quadros continuam
  valendo, porque a conta é por `fcnt`, mas evite.
- **Bateria portátil que desliga sozinha** com consumo baixo: se o LED apagar
  antes de ficar fixo, anote a religada como acidental e repita.
- **Os dados deste teste não se misturam aos das coletas de bancada.** São
  outra condição de enlace, e o registro tem um reinício a cada ponto.
