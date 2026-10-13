# Plano de revisão do texto do TCC: frente de infraestrutura

Escopo: as seções do texto que pertencem à frente de infraestrutura e camada
física (João). Segurança (Ascon) e Machine Learning são dos outros dois membros
e só entram aqui onde o texto deles afirma algo sobre a infraestrutura.

Princípio: **melhorar, não substituir.** A concepção original (arquitetura em
blocos, requisitos, integração progressiva) está de pé. O que muda é o *como*
(LoRa ponto a ponto no lugar de LoRaWAN) e a argumentação de cada escolha, com
os números medidos.

Fonte oficial do texto: projeto no Prism. A cópia local em
`2026/TCC/TCC - ML + LoRa + Segurança/` é só para leitura e diff. Toda
alteração é entregue como trecho pronto para colar no Prism.

Regras de escrita acordadas:

- sem travessão nos textos (usar vírgula, dois-pontos, parênteses ou ponto);
- "LoRa ponto a ponto" para a implementação; "LoRaWAN" só como referência,
  contexto, dataset ou comparação;
- tempo verbal: o que foi feito vai para o passado ou presente; futuro só no
  que de fato é trabalho futuro;
- cada decisão com o porquê técnico e, quando houver, o número medido.

## Diagnóstico do estado atual

| Onde | Linhas | O que há | Problema |
|---|---|---|---|
| `main.tex` título e resumo | 105, 398 a 414 | "Redes LoRaWAN", "TinyML" | Título promete LoRaWAN e TinyML; a implementação é LoRa P2P e o ML roda no PC |
| `Cap1` Objetivos | 42 a 52 | "sistema baseado no protocolo LoRaWAN", "camadas de comunicação (LoRaWAN)" | Objetivo geral descreve o que não foi implementado |
| `Cap2` §2.1.1 a 2.1.5 | 15 a 134 | Teoria do LoRaWAN (arquitetura, ativação, dados, gerenciamento) | Está boa como referência. Falta a **camada física LoRa** em si: modulação, SF/BW/CR, tempo no ar, sensibilidade, RSSI/SNR, faixa AU915 e regulação ANATEL |
| `Cap2` §2.1.6 e 2.1.7 | 137 a 166 | LoRaWAN × Wi-Fi; implicações para a arquitetura | Diz que o trecho embarcado usa LoRaWAN; fala em "atuadores" (não existem) |
| `Cap3` §3.1 | 11 a 47 | Procedimento de definição da arquitetura (RM-ODP, diagrama de sequência) | Bom. "Transmissão pela rede LoRaWAN" a corrigir. Falta o **método da bancada física**: hardware, parâmetros de rádio, protocolo de coleta, métricas |
| `Cap3` §3.4 | 492 a 522 | Atividades propostas para desenvolvimento e validação | Tudo no futuro ("será observada"). Já foi feito |
| `Cap4` §4.1 | 6 a 75 | Arquitetura especificada, RF1 a RF7, RNF1 a RNF8 | "Arquitetura LoRaWAN"; "API em infraestrutura de nuvem" (é local); "atuadores"; RNF3 cita LoRaWAN. Falta rastreabilidade: qual requisito foi atendido e onde |
| `Cap5` §5.1.1 | 4 a 15 | Implementação da infraestrutura | Tudo no futuro ("deverá"). Precisa virar o que existe |
| `Cap5` §5.1.4 | 68 a 77 | Integração progressiva | Futuro. Virar relato do que foi integrado, com datas |
| `Cap5` resultados | 81 em diante | Só resultados do Ascon | **Não existe seção de resultados da infraestrutura** |
| `Cap6` | 1 a 6 | "Considerações Preliminares" do semestre anterior | Sem conclusão nem trabalho futuro da infraestrutura |
| Figuras | `arch_figure1.png`, `arch-2-uml.png` | Arquitetura e sequência | Conferir se mostram LoRaWAN, network server ou nuvem |
| Bibliografia | `.bib` | Tem `semtech2015sx1276`, `lorawan104`, `lorawan103`, `espressif2026trm` | Faltam SX1262, Regional Parameters (AU915), ANATEL, Heltec, RadioLib |

Fora do meu escopo, mas para avisar o grupo: `Cap3` tem a subseção
"Procedimentos de Treinamento e Avaliação" duas vezes (linhas 369 e 466);
`Cap2` linha 242 afirma que o AES-GCM tem o bloco em hardware e o GHASH em
software, o que vale para o ESP32 clássico e precisa ser conferido para o
ESP32-S3; o nome do algoritmo alterna entre Ascon-AEAD128 e Ascon-128a.

## Decisões que travam partes do plano

Precisam de resposta antes da parte indicada. Enquanto não houver, o texto é
escrito com a hipótese marcada.

| Decisão | De quem | Trava | Hipótese de trabalho |
|---|---|---|---|
| Título e palavras-chave: manter "Redes LoRaWAN" ou "Enlaces LoRa com LoRaWAN como referência" | grupo + orientador | Parte 1 | Propor a segunda; o grupo decide |
| Backend local (SQLite no notebook) ou nuvem (Railway) | João | Parte 4 (RNF, texto da arquitetura) e Parte 5 | Local como implementado e validado; nuvem como extensão em trabalho futuro. Se o Railway entrar antes da Parte 5, vira resultado |
| Sensores reais (Marco 4) entram no texto final ou ficam como limitação | João | Parte 5 | Ficam como limitação declarada: dados de aplicação sintéticos, metadados de recepção reais |
| Ascon-128a ou Ascon-AEAD128 | colega de cripto | Parte 4 (só o nome) | Usar o nome que o colega confirmar |

## Partes, na ordem de execução

Cada parte produz trechos prontos para o Prism e é revisada antes da seguinte.

### Parte 1. Enquadramento: título, resumo, objetivos

Arquivos: `main.tex` (título, resumo, palavras-chave), `Cap1-Intro.tex`
(objetivos, justificativa, organização).

Entrega: proposta de título; resumo reescrito no presente, dizendo o que foi
construído; objetivo geral e específicos com "LoRa ponto a ponto, tendo o
LoRaWAN 1.0.4 como referência"; um objetivo específico da infraestrutura com
critério verificável (enlace validado, dataset coletado, backend persistindo).

É a menor parte e destrava o vocabulário de todas as outras. Como é texto
compartilhado, entrego a proposta e o grupo aprova.

### Parte 2. Fundamentos: a camada física LoRa (Cap2 §2.1)

Novo: subseção **"A camada física LoRa"**, entre a 2.1.1 e a 2.1.2, cobrindo:

- modulação chirp spread spectrum e os três parâmetros (SF, BW, CR) e o que
  cada um troca: alcance, taxa, tempo no ar, consumo;
- tempo no ar, com a fórmula do datasheet e a **tabela calculada** (10, 26,
  42, 51 e 255 bytes, SF7 a SF12), validada contra o valor calculado pelo
  rádio na placa (61,7 ms) e o medido (69 ms);
- limites de payload: 255 bytes físico, 51 bytes na referência DR0 do AU915;
- RSSI e SNR como metadados de recepção, e a saturação do estimador de SNR;
- faixa de 915 a 928 MHz, plano AU915 e a autorização da ANATEL para radiação
  restrita;
- o que a camada física **não** oferece: nenhuma segurança além do CRC.

Correções na 2.1.6 e 2.1.7: "LoRa ponto a ponto" no trecho embarcado;
remover "atuadores"; acrescentar o parágrafo que explica **por que P2P**:
o LoRaWAN obriga AES-128 na camada MAC, e o enlace P2P é o que abre o espaço
de projeto para a escolha do AEAD. Ressaltar que a estrutura do quadro
reproduz o PHYPayload do 1.0.4.

Insumos prontos: `docs/decisoes/001`, `002`, `003`, `011`, `012`;
`docs/tempo-no-ar.md` (decisão de tamanho, fórmula, cálculo passo a passo e tabela).

### Parte 3. Método: a bancada física e o protocolo de coleta (Cap3)

Correções na §3.1: "LoRa ponto a ponto" na modelagem; conferir a figura
`arch-2-uml.png`.

Nova subseção em §3.1 ou §3.4: **"Bancada experimental e protocolo de
coleta"**:

- hardware: duas Heltec WiFi LoRa 32 V3 (ESP32-S3FN8 + SX1262), papéis fixos
  por MAC, por que não há reserva e o que isso implica;
- parâmetros de rádio e a justificativa de cada um: 916,8 MHz (canal 8 da
  sub-banda 2), SF7/BW125/CR4-5, potência de 5 dBm em bancada (saturação do
  receptor e contaminação do RSSI como variável do modelo);
- protocolo de coleta: nó em powerbank, sem monitor serial (o CP2102 reseta a
  placa ao abrir a porta), período de 5 s com agendamento absoluto, sessão
  identificada, gateway como registro de verdade;
- métricas e como são calculadas: PER por buraco de `fcnt`, cadência só entre
  quadros consecutivos, distinção entre salto por reinício e perda de RF,
  RSSI e SNR;
- método de medição de energia (resumo do `docs/metodologia-energia.md`:
  atribuição por diferença, repetição em vez de captura de burst, medição no
  JST e não no USB), marcado como protocolo definido e ainda não executado.

Reescrever §3.4 (492 a 522) no passado: o que foi integrado, em que ordem,
com os marcos 1 a 7 e as datas (23/08 baseline, 24/09 integração completa).

Insumos: `docs/decisoes/006`, `007`, `009`, `010`, `docs/metodologia-energia.md`,
`docs/runbook-integracao.md`, `CLAUDE.md` (armadilhas da placa).

### Parte 4. Especificação: arquitetura e requisitos (Cap4 §4.1)

- Texto da arquitetura: "LoRa ponto a ponto"; "API autenticada em
  infraestrutura **local**" (ver decisão sobre nuvem); remover "atuadores";
  dizer explicitamente que gateway, network server e application server do
  modelo LoRaWAN estão colapsados numa placa, e por quê.
- RNF3: "rede de campo baseada em LoRa ponto a ponto".
- Novos requisitos que a implementação já atende e o texto não pede:
  registro serial como fallback independente da rede; identificador de sessão
  por reinício; marcação da origem (`live`, `backfill`) para separar perda de
  RF de perda de backend; heartbeat de vida. Numerar na sequência (RF8, RNF9…).
- **Tabela de rastreabilidade**: requisito, onde é atendido (módulo do
  firmware ou do backend), como foi verificado (teste, medição, coleta).
- Conferir e possivelmente refazer `arch_figure1.png`.

Insumos: `docs/decisoes/008` e adendos, `README.md` (seção Arquitetura).

### Parte 5. Desenvolvimento e resultados da infraestrutura (Cap5)

Reescrever §5.1.1 como relato do que existe:

- estrutura do firmware: contrato compartilhado (`lora_contract`), nó, gateway
  em dois núcleos (rádio no núcleo 1, Wi-Fi/HTTP no núcleo 0, fila entre
  eles), backlog e backfill;
- quadro de 26 bytes e o papel da infraestrutura nele (cabeçalho, contador
  persistido, tamanho no ar), deixando o algoritmo para a seção do colega;
- backend: API, esquema dos 12 campos mais metadados de ingestão,
  idempotência, dashboard;
- ferramentas: ETL e conferência cruzada serial × banco.

Reescrever §5.1.4 no passado, com a ordem real de integração.

Nova seção **"Resultados da infraestrutura"**, antes ou depois dos resultados
do Ascon:

- coleta de referência de 23/08: 989 quadros, 82 min, PER 0, cadência
  5000,00 ± 1,00 ms, RSSI −24,7 dBm, SNR saturado (faixa 2,25 dB);
- integração de 24/09: 857 quadros, 71,5 min, enlace autenticado, perda de RF
  0, cadência 4999,98 ± 1,56 ms, 100% entregues ao backend como `live`;
- o achado do salto por reinício (126 → 160) e por que ele não é perda, com a
  regra que passou a separar os dois casos;
- o degrau de RSSI por manipulação da placa como exemplo de mudança de regime
  que um detector precisa distinguir de anomalia;
- tempo no ar calculado × medido; custo da criptografia no tempo no ar (+50%
  em SF7, quase todo pela tag);
- limitações: SNR inútil em bancada, PER zero é o caso trivial, dados de
  aplicação sintéticos, janela anti-replay em RAM no gateway, uma chave para
  a rede.

Figuras novas: foto da bancada, layout do quadro, gráficos do notebook de
baseline (cadência, RSSI), captura do dashboard.

Insumos: `data/baseline.csv`, `data/integracao-2026-09-24.csv`,
`analise/baseline.ipynb`, `analise/integracao-2026-09-24-metricas.txt`,
`docs/dossie-tcc.md`.

### Parte 6. Considerações finais da infraestrutura (Cap6)

- Trocar "Considerações Preliminares" por conclusões: o que a bancada
  demonstrou e o que não demonstrou.
- Trabalho futuro da infraestrutura, com o porquê de cada item: sensores
  reais; deep sleep e autonomia (com o cuidado do `fcnt` sobrevivendo ao
  sleep); teste de alcance com SF12 e 21 dBm; persistência da janela
  anti-replay no gateway; chave por dispositivo; backend em nuvem com TLS;
  medição de energia executada.

### Parte 7. Figuras e bibliografia

- Refazer as figuras de arquitetura sem network server e sem nuvem, ou com a
  legenda dizendo o que está colapsado.
- Entradas novas no `.bib`: datasheet do SX1262 (Semtech), LoRaWAN Regional
  Parameters (AU915), ato da ANATEL sobre radiação restrita, documentação da
  Heltec V3, RadioLib. Conferir a numeração da seção 4.1.1.7 no datasheet
  citado.

## Ordem sugerida e por quê

1 → 2 → 3 → 4 → 5 → 6 → 7. A Parte 1 fixa o vocabulário; a 2 dá a base
teórica que a 3 e a 5 citam; a 4 depende da decisão sobre nuvem; a 5 é a
maior e usa tudo o que veio antes; a 7 fecha o que as outras pediram.

Se o tempo apertar, a ordem de prioridade para a banca é: **5, 2, 1, 4, 3,
6, 7**. Resultados e fundamentos da camada física são o que hoje não existe.

## Registro de progresso

| Parte | Estado | Data | Observação |
|---|---|---|---|
| 1 | trechos entregues (`docs/revisao-tcc/parte1-cap1-intro.md`); falta título/resumo em `main.tex` | 2026-09-27 | aguardando aprovação do grupo |
| 2 | trechos entregues (`docs/revisao-tcc/parte2-cap2-conceitos.md`) | 2026-09-27 | tabela numérica de tempo no ar fica para o Cap. 3; 2 entradas bib a confirmar |
| 3 | trechos entregues (`docs/revisao-tcc/parte3-cap3-metodo.md`) | 2026-09-27 | subseção da bancada DESCARTADA; parâmetros e métricas vão curtos para o Cap. 5 |
| 4 | trechos entregues (`docs/revisao-tcc/parte4-cap4-especificacao.md`) | 2026-09-27 | hipótese: backend local; RF12 alinhar com cripto |
| 5 | ESBOÇO entregue (`docs/revisao-tcc/parte5-cap5-desenvolvimento.md`), 2 figuras geradas em `analise/figuras/` | 2026-09-27 | aguardando revisão do usuário |
| 6 | pendente | | |
| 7 | pendente | | |

## Correções pendentes no texto (achadas em 01/10)

- **Parte 5, parágrafo «Tempo no ar» da Discussão, e `docs/tempo-no-ar.md`:**
  os ~7 ms entre o tempo no ar calculado e o medido não são cifragem. O nó só
  cronometra o `radio.transmit()`, depois da cifragem, e a diferença é a mesma
  com o quadro sem cifra (48 − 41,2 ms) e com o cifrado (69 − 61,7 ms). A maior
  parte é a espera padrão de 5 ms do RadioLib para o TCXO estabilizar, porque o
  rádio volta ao standby RC depois de cada transmissão.
- **Parte 5, parágrafo da cadência:** o desvio maior de 24/09 (1,56 contra
  1,00 ms) vem em parte da gravação do contador na NVS a cada 32 quadros, e não
  da cifragem. Ver `docs/plano-railway.md`, pré-requisito 2.

## A ajustar quando o Ascon for ao ar (ADR-013)

O texto das Partes 2, 4 e 5 descreve o quadro v2 com AES-GCM. Com a biblioteca
do Felipe no ar (quadro v3), mudam:

- **Parte 5, limitações:** "uma chave para a rede" e "janela anti-replay em
  memória volátil" deixam de valer no caminho Ascon (chave por nó gerada na
  placa; último contador aceito na NVS do gateway). Passam a valer só para a
  linha de base AES.
- **Parte 5, implementação:** o contador e a chave são da biblioteca; o nó
  cifra o quadro seguinte logo após cada transmissão; há um passo de
  provisionamento. A cronologia ganha a data da primeira coleta com Ascon.
- **Parte 2, 2.1.7:** o cabeçalho em claro passa a ser versão e identificador;
  o contador viaja no pacote da biblioteca e é autenticado por ser o nonce.
- **Parte 4:** RF12 e a tabela de rastreabilidade (anti-replay persistido;
  suíte `test_ascon_link`).
- Não escrever nada disso como feito antes da coleta: até lá o Ascon só compila.
