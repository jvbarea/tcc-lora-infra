# Diagnóstico da monografia e fatos de referência (08/11/2026)

Documento de passagem de bastão: tudo o que um modelo (ou uma pessoa) precisa
saber para continuar a fase de monografia e defesa sem reler a conversa que o
gerou. O plano de trabalho está em `plano-monografia-defesa.md`.

## 1. De onde veio o que está aqui

- Monografia lida na íntegra em 08/11: cópia do Prism em
  `../implementacao-tcc/monografia/` (Cap1 a Cap6, `main.tex`, `.bib`,
  `figuras/`). O Prism é a fonte da verdade e não é acessível daqui; a cópia é
  só leitura. Antes de cada rodada de edição, baixar a versão atual do Prism
  para essa pasta.
- Implementação: este repositório (`tcc-lora-infra`), ramo
  `ascon-e-medidas-de-tempo` (6 commits acima de `main`, não enviados ao
  GitHub). Pendentes de commit: `firmware/radio_burst/`, `docs/apresentacao/`,
  `data/ascon-2026-10-12.csv`, `analise/ascon-2026-10-12-metricas.txt`.
  `ascon_Felipe/` fica fora do git (a cópia usada está em `firmware/libs/`).
- Material de estudo já escrito: `docs/dossie-tcc.md` (estado, argumentos,
  modelo de ameaça, lacunas; 3.400 palavras), `docs/resumo-4-meses-infra.md`
  (resumo de 1 página, estado de 20/09), `docs/decisoes/001` a `013` (ADRs),
  `docs/tempo-no-ar.md`, `docs/metodologia-energia.md`,
  `docs/revisao-tcc/parte1` a `parte5` (trechos já entregues e aplicados).
- O repositório `../implementacao-tcc/` é a versão inicial do projeto; só a
  pasta `monografia/` dele interessa agora.

## 2. Estrutura atual da monografia

| Cap. | Título | Palavras | Dono principal |
|---|---|---|---|
| 1 | Introdução | 1.300 | grupo |
| 2 | Aspectos Conceituais | 6.300 | 2.1 João, 2.2 Felipe, 2.3 Celso |
| 3 | Método do trabalho | 5.900 | 3.1 João, 3.2 Celso (3.2.5 Felipe), 3.3 Felipe |
| 4 | Especificação de Requisitos | 2.500 | 4.1 João, 4.2 Celso, 4.3 Felipe |
| 5 | Desenvolvimento do Trabalho | 4.500 | 5.1.1, 5.1.4, 5.2 João; 5.1.2, 5.3 Felipe; 5.1.3 Celso |
| 6 | Considerações Preliminares | 700 | grupo (segurança já tem parágrafos) |

A estrutura é a usual (Introdução, Conceitos, Método, Especificação,
Desenvolvimento, Considerações) e não há estrutura imposta pelo orientador.
Três lacunas de forma: não há capítulo de resultados separado (os resultados
estão dentro do Cap. 5), não há seção de trabalhos relacionados, e o Cap. 6
ainda se chama "Preliminares". O título do trabalho diz "Redes LoRaWAN" e
"TinyML"; a implementação é LoRa ponto a ponto e o TinyML é trabalho futuro.

## 3. Problemas encontrados (todos os capítulos)

Localização por subseção, parágrafo e primeiras palavras, nunca por linha.

| Onde | Problema | Dono |
|---|---|---|
| Cap. 1, 1.3 Justificativa, parágrafo único "A relevância deste trabalho" | "modelos de, modelos de" repetido | João |
| Cap. 1, 1.4 Organização, parágrafo "O Capítulo 3" | promete "materiais e o protocolo de coleta adotados na avaliação do enlace LoRa" no Cap. 3, que não os tem mais | João |
| Cap. 2, 2.1.8, parágrafo "O LoRaWAN permanece como modelo de referência" | descreve o cabeçalho do quadro v2 (identificador e contador em claro); no v3 o cabeçalho em claro é versão e identificador, e o contador vai no pacote da biblioteca | João |
| Cap. 2, fim do arquivo | linha solta "entrar no mestrado de engenharia mecânica" | remover (Celso) |
| Cap. 2, 2.3.3, último parágrafo; Cap. 4, 4.2, parágrafo 1 | "Seção 7.3": não existe capítulo 7 | Celso |
| Cap. 2, 2.3.1 ("seção 3.2.1.1", "3.2.3.3", "3.2.3.4", "3.2.1"); Cap. 3, 3.2.2 ("Seção 3.2.1.2"); Cap. 3, 3.2.3.2 ("Seção 2.3.2"); Cap. 5, 5.3.4 ("Seção 2.2.2", "Seção 3.4.4", que não existe: energia é 3.3.4) | números de seção escritos à mão | Celso, Felipe |
| Cap. 3, 3.2 | título "Especificação de Requisitos e Revisão Bibliográfica" não corresponde ao conteúdo (datasets, detecção, biblioteca Ascon) | grupo |
| Cap. 3, 3.2.3 e 3.2.4 | duas subseções com o mesmo título "Procedimentos de Treinamento e Avaliação" | Celso |
| Cap. 3 | não há método da infraestrutura (bancada, parâmetros, protocolo de coleta, métricas, marcos); a tabela de parâmetros está no Cap. 5 | João (decisão T1.4) |
| Cap. 3, 3.3.4, parágrafo 1 | "não incluindo o consumo da transmissão via rádio": o firmware `radio_burst` existe para isso | João (se medir) |
| Cap. 4, 4.1.3 tabela de rastreabilidade | desatualizada (ver seção 4) | João |
| Cap. 4 | requisitos renumeram por frente: RF1 existe no enlace, na detecção e na segurança | grupo |
| Cap. 4, 4.3 rastreabilidade, linha RNF8; Cap. 5, 5.3.3, parágrafo "Os tamanhos intermediários" | "87 ms para 43 bytes" (23 B de payload do Tour Perret); o enlace real leva 26 B em 61,7 ms | Felipe (sinalizar) |
| Cap. 5, 5.1 | título "Atividades Previstas", mas infra e segurança estão no passado; detecção toda no futuro | grupo, Celso |
| Cap. 5, 5.1.1 | descreve só o caminho AES; "dezoito testes"; suítes "pendentes" | João |
| Cap. 5, 5.1.4, parágrafo 1 e tabela de marcos | "marcos definidos no Capítulo 3" (não estão mais lá); marco 7 "Ascon pendente" | João |
| Cap. 5, 5.2 | faltam as coletas de 08/10 e 12 a 13/10; dois parágrafos da Discussão com causa errada (ver seção 4) | João |
| Cap. 5, 5.3.5, último parágrafo | "A execução da biblioteca nas placas ainda não foi realizada": as coletas de 08/10 e 12 a 13/10 são essa execução (6.468 quadros, 0 falhas de autenticação) | Felipe (sinalizar) |
| Cap. 6 | título; parágrafo 1 diz que o esforço foi "fundamentação teórica"; não há conclusões da infraestrutura | grupo, João |
| `main.tex` | título e resumo com LoRaWAN e TinyML | grupo |
| `.bib` | citados sem entrada: `heltec_wifi_lora_32_v3`, `semtech_sx1262` (João, Cap. 5 5.1.1). `dworkin2007gcm` já existe (conferido na compilação de 08/11) | João |
| `.bib` | entradas nunca citadas: alkhayyal2024, espressif2025mbedtls, lorawan103, lorawan11, nist_lwc_project, pandey2025 (inofensivo) | ninguém |
| travessões | Cap. 2: 1, Cap. 3: 9, Cap. 6: 6 | autores |

Todas as figuras referenciadas existem em `figuras/`. Todos os `\ref` apontam
para `\label` existentes.

## 4. O que está desatualizado na parte de infraestrutura

Fatos corretos, para substituir o que o texto diz hoje.

**Dois caminhos de segurança, não um.** Quadro v2 (26 B, AES-128-GCM,
cabeçalho de 6 B em claro, chave única no cabeçalho compartilhado, contador em
`fcnt_store` em blocos de 32) continua como linha de base e compila
(`-e node`, `-e gateway`). Quadro v3 (26 B, AsconSecure do Felipe, ADR-013) é
o padrão desde 08/10: cabeçalho de 2 B em claro e autenticado (versão 3,
identificador), pacote da biblioteca com contador de 4 B, 4 B cifrados
(temperatura e luminosidade) e tag de 16 B. Chave por nó, gerada na própria
placa no provisionamento e guardada na NVS; o gateway guarda a de cada nó
(`node_keys.h`, fora do git). O contador da biblioteca é o FCnt do log. O nó
cifra o quadro seguinte logo depois de cada transmissão, fora do caminho
cronometrado. O gateway guarda na NVS o maior contador aceito por nó. Suíte
`test_ascon_link`: 14 de 14 na placa B em 07/10.

**Medidas de tempo por quadro.** O gateway lê a linha de tempo que a biblioteca
imprime e envia, no objeto HTTP (nunca na linha serial de 12 campos),
`aead_cycles`, `aead_us` (só a decifragem), `sec_call_us` (tag, anti-replay e
gravação na NVS) e `delivery_ms`. Backend com 27 testes, migração por
`ADD COLUMN`, agregados em SQL, dashboard com três gráficos de tempo.

**Tabela de rastreabilidade (Cap. 4, 4.1.3), linhas a mudar.**
RF3: 6.007 quadros em 12 a 13/10. RF6: exercitado em 13/10 às 03h08 (queda do
Wi-Fi): o gateway manteve os 512 mais recentes e descartou do reenvio os mais
antigos; nenhum quadro se perdeu porque RF8 (registro serial) permitiu
recuperar 3.575 pelo `replay_csv.py`. RF8: evidência de 13/10. RF11: heartbeat
HTTP no ar desde 08/10 (669 no banco). RF12: v3 com anti-replay persistido na
NVS e `test_ascon_link`. RNF7: Ascon no ar desde 08/10. RF1 e RNF1 continuam
parciais (dados sintéticos; nó sem modo de repouso).

**Discussão do Cap. 5, dois parágrafos com causa errada.**
"Tempo no ar": os ~7 ms entre o calculado (61,7 ms) e o medido (69 ms) não
são cifragem. A diferença é a mesma com o quadro de 10 B sem cifra (48 contra
41,2 ms); a maior parte é a espera padrão de 5 ms do RadioLib para o TCXO,
porque o rádio volta ao standby RC depois de cada transmissão.
"Cadência": o desvio de 1,56 ms em 24/09 vem da gravação do contador na NVS:
os 13 intervalos de 5.004 ms caem em fcnt múltiplo de 32 e os 12 de 4.996 ms
no quadro seguinte. No caminho Ascon o nó cifra depois do TX e o desvio caiu
para 0,80 ms. Sobra um degrau de 2 ms em parte dos múltiplos de 32 (hipótese:
reserva de contadores da biblioteca deslocando a fase do laço de 2 ms do nó;
não confirmada).

**Limitações do Cap. 5.** "Janela anti-replay em memória volátil" e "todos os
nós compartilhariam uma mesma chave" valem só para o caminho AES. No caminho
Ascon: chave por nó e contador aceito persistido no gateway. Continuam
valendo: dados sintéticos, nó sem repouso, SNR saturado em bancada, coleta só
de tráfego normal (não treina detector), energia do nó não medida.

## 5. Dependências entre as frentes

O que uma frente fornece e a outra consome. Nenhuma está escrita como
interface no texto hoje.

| Interface | Fornece | Consome | Onde está no texto |
|---|---|---|---|
| Quadro v3 de 26 B; teto de 29 B de aplicação (51 menos 2 menos 20) | infra e segurança | as duas | Cap. 2 2.1.8 (v2), Cap. 5 5.3.5 (20 B); slide do Felipe diz 31 B |
| Contador da biblioteca é o FCnt do log e a variável FCnt dos modelos | segurança | infra, detecção | não explicitado |
| Provisionamento equivale ao ABP | segurança | infra | Cap. 2 2.1.8 |
| Anti-replay persistido na NVS do gateway | segurança | infra | Cap. 5 5.3.5 |
| Linha de tempo da biblioteca vira `aead_cycles`, `aead_us`, `sec_call_us` | segurança | infra | ausente |
| Os 12 metadados de recepção são as variáveis candidatas | infra | detecção | Cap. 4 RNF10 |
| As coletas de 08/10 e 12 a 13/10 são a execução da biblioteca no ar | infra | segurança | Cap. 5 5.3.5 diz que não foi feita |
| 23 B (Tour Perret) nas medidas do Felipe; 4 B no enlace | detecção, segurança | infra | inconsistência 87 ms contra 61,7 ms |

Pedidos já identificados ao Felipe: `ASCON_SECURE_MAX_PAYLOAD` deveria ser 29
para o nosso enlace; um acessor para os dois tempos, em vez de ler a linha de
log; a versão com instrumentação de tempo não está no GitHub dele; a gravação
na NVS dentro do caminho cronometrado.

## 6. Números de referência

| Medida | Valor | Fonte |
|---|---|---|
| Rádio | 916,8 MHz (canal 8, AU915), SF7, BW 125 kHz, CR 4/5, preâmbulo 8, sync 0x12, 5 dBm em bancada, período 5 s | `firmware/libs/lora_contract/src/protocol.h` |
| Tempo no ar 26 B | 61,7 ms em SF7 (48 símbolos de payload); 1.646,6 ms em SF12 | `tools/time_on_air.py`, `docs/tempo-no-ar.md` |
| Tempo no ar 10 B | 41,2 ms em SF7 | idem |
| `transmit()` medido no nó | 69 ms (26 B), 48 ms (10 B) | logs do nó |
| Coleta 23/08, v1 (10 B em claro) | 989 quadros, 82,3 min, perda 0, 5.000,00 ± 1,00 ms (4.999 a 5.001), RSSI −24,7 dBm (mín −39), SNR faixa 2,25 dB | `data/baseline.csv`, `analise/baseline-metricas.txt` |
| Coleta 24/09, v2 (AES-GCM) | 857 quadros, 71,5 min, 33 pulados por reinício, perda 0, 4.999,98 ± 1,56 ms (4.996 a 5.004), RSSI −33,4 dBm (mín −47), SNR faixa 2,50 dB, 857 de 857 ao vivo | `data/integracao-2026-09-24.csv`, `analise/integracao-2026-09-24-metricas.txt` |
| Coleta 01/10, v2 | 667 quadros, 55 min, papéis trocados (gateway era a placa B): usar só como secundária | banco, sessão `b054573C6-s1` |
| Coleta 08/10, v3 (primeira Ascon no ar) | 461 quadros (08h57 a 09h38), perda 0, auth 0, replay 0, crc 0, decifragem 222,6 µs média | `data/ascon-2026-10-08.csv`, sessão `b89D9C53D-s1` |
| Coleta 12 a 13/10, v3 (noturna) | 6.007 quadros (fcnt 1.189 a 7.195), 500,5 min (23h45 a 08h06), perda 0, pulados 0, 4.999,99 ± 0,80 ms (4.998 a 5.002; 2.347 de 6.006 em 5.000 exatos), RSSI −28,0 dBm (−30 a −27), SNR 12,84 dB (11,75 a 14,25) | `data/ascon-2026-10-12.csv`, `analise/ascon-2026-10-12-metricas.txt`, sessão `b47456179-s1` |
| Tempos no gateway, 12 a 13/10 | decifragem 215,0 µs média (51.600 ciclos; 207,6 a 319,0); validação inteira 3,72 ms (3,09 a 25,2); entrega 159 ms média (32 a 4.440) nos 2.432 quadros ao vivo | idem; banco |
| Queda do Wi-Fi, 13/10 03h08 | hotspot caiu (motivo 45); 2.432 quadros ao vivo, 3.575 recuperados do log serial, nenhum perdido no ar; emenda de 5,000 s entre o último ao vivo e o primeiro recuperado | `logs/device-monitor-261012-234529.log` |
| Cifragem no nó, 12 a 13/10 | 187,4 µs média (44.980 ciclos; 175,2 a 208,8; n = 5.983); chamada inteira 306 µs média, mediana 209 µs, máx 25,3 ms (reserva na NVS a cada 32) | `logs/device-monitor-261012-234503.log` |
| Rajadas do Felipe, ESP32 clássico, 23 B, 20.000 operações | Ascon cifra 23,72 µs, decifra 25,52; AES-GCM 51,10 e 52,70; controle 27,40 | `logs/device-monitor-261008-102452.log` |
| Energia, slides do Felipe (ESP32 clássico, 23 B) | Ascon 2,2 µJ por cifragem, AES-GCM 3,2 µJ; tag de 16 B ≈ 10 mJ de transmissão (estimativa dele, provavelmente a 22 dBm) | `docs/apresentacao/estado-atual-2026-10.html` |
| Diferença rajada × operação real | 24 µs em laço contra 187 a 222 µs em operação; hipótese: código frio no cache a cada 5 s; chips diferentes | a explicar junto com o Felipe |
| Backend | 27 testes; 669 heartbeats no banco | `backend/` |

Por que 24/09 difere de 12/10 em RSSI: posição das antenas; não é efeito de
rede.

## 7. Estado do hardware (pendência crítica)

Placa A `B446D609AF70` (`SER=0001`) é o gateway; placa B `4815D409AF70`
(`SER=` vazio) é o nó. Em 22/10, na bancada de energia, o shunt esqueceu e a
fonte foi a 1 A; depois disso a placa plugada na COM6 (`SER=0001`, ou seja, a
A) não respondeu à serial, ao esptool nem ao modo de gravação manual, e o pino
3V3 mediu 0 V no USB (regulador suspeito). O João afirmou que só a placa B foi
à bancada, o que contradiz o `SER` visto; a inconsistência não foi resolvida.
Numa segunda tentativa, a montagem na protoboard entrou em curto (0,3 V e
0,2 A em corrente constante). Estado atual das duas placas: desconhecido.
Duas placas novas foram compradas e chegam na semana de 09/11, o que garante
a demonstração e permite um terceiro transmissor (nó intruso) para mostrar
replay e tag inválida recusados ao vivo. Página da bancada (ligações,
conferência com multímetro, contas):
https://claude.ai/artifact/UDMbinbHe3yzt8zecG3zaC

## 8. Motivação e uso real: o argumento

O que o texto já tem (Cap. 4, 4.3, parágrafo 1) é o ponto mais forte e está
subaproveitado: no LoRaWAN 1.0.x a integridade do payload não é fim a fim. O
Network Server tem a chave que calcula o MIC e pode alterar o conteúdo cifrado
em trânsito sem conseguir lê-lo; como a cifra é em modo contador, inverter um
bit do texto cifrado inverte o bit correspondente da leitura do sensor, e o
Application Server não percebe. A própria especificação recomenda segurança
adicional na aplicação para quem precisa de integridade fim a fim.

Três enquadramentos possíveis, do mais defensável ao mais ambicioso:

1. **AEAD na camada de aplicação sobre LoRaWAN (o que foi construído).**
   Confidencialidade e integridade fim a fim, independentes do operador da
   rede, implantáveis hoje em qualquer rede LoRaWAN (TTN, operadoras) sem mudar
   o protocolo, ao custo de 20 B por quadro. A bancada ponto a ponto mede esse
   custo (tempo no ar, tempos de processamento, energia). Uso real: sensores
   em rede de terceiros em que o operador não é confiável para integridade:
   medição de água e energia, agronegócio, cadeia do frio, telemetria
   industrial. É o enquadramento recomendado para o texto e para a feira.
2. **Detecção de anomalias nos metadados de recepção.** Funciona sem decifrar
   o payload, logo é compatível com a cifra fim a fim: o operador ou a própria
   empresa detecta jamming, replay, reinícios e falhas de dispositivo olhando
   RSSI, SNR, FCnt e intervalo entre chegadas. É o que os 12 campos do gateway
   entregam. Depende de a frente de detecção produzir resultados.
3. **Ascon no lugar do AES dentro do LoRaWAN (ideia do João).** É uma mudança
   de protocolo na camada MAC, decisão da LoRa Alliance, não algo que o grupo
   implanta. Nuances que a banca pode cobrar: o LoRaWAN usa AES-CTR mais
   AES-CMAC com MIC de 4 B, e os dois rodam no bloco AES, que aceleradores de
   hardware atendem bem; a comparação do Felipe é contra o AES-GCM (GHASH em
   software, custo do DMA) e não se transfere direto para CTR mais CMAC. A
   favor do Ascon: resistência a canal lateral por projeto, um primitivo só
   para cifra e autenticação, código pequeno, desempenho em MCUs sem AES em
   hardware. Contra: tag de 16 B contra MIC de 4 B, a menos que se trunque
   (o NIST admite 32 bits ou mais com análise; o LoRaWAN já aceita o nível de
   32 bits do MIC, o que é um bom argumento). Cabe como seção de discussão e
   perspectiva, com literatura verificada, não como o que foi feito.

Regra para a literatura: qualquer artigo sobre "Ascon em LoRaWAN" ou
"integridade fim a fim no LoRaWAN" só entra no texto depois de busca na web e
conferência do DOI. Nunca citar de memória.

Para a feira (15/12): escolher um cenário concreto dos listados no item 1,
e a demonstração é o enlace ao vivo (nó, gateway, dashboard em tela cheia,
contadores de replay, tag e CRC, tempos por quadro). Sem uma terceira placa,
não há demonstração de adulteração ao vivo; os resultados de
`test_ascon_link` e a bateria de 4.907 adulterações do Felipe cobrem isso em
slide. Plano de contingência se o rádio falhar: `tools/replay_csv.py` alimenta
o dashboard a partir de `data/ascon-2026-10-12.csv`.
