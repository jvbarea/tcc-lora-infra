# Plano: monografia e defesa (08/11 a 18/12/2026)

Como retomar com qualquer modelo: abrir a sessão em `tcc-lora-infra`, ler
este arquivo e `docs/diagnostico-monografia-2026-11-08.md`, e executar as
tarefas pelo identificador (T1.1, T1.2...). Cada tarefa diz entradas, saída e
critério de pronto. O João faz tudo que toca hardware, Prism e git push.

## 0. Objetivo e prazos

- **15/12**: feira, banca de empresas. Precisa de demonstração ao vivo e de
  um uso real claro.
- **16 a 18/12**: banca de professores.
- Objetivos do João: dominar tudo que foi implementado; atualizar as partes de
  infraestrutura da monografia; definir a motivação e o uso real do trabalho
  (inclusive a ideia de Ascon no lugar do AES no LoRaWAN).

## 1. Regras de trabalho (valem para qualquer modelo)

- Só a parte do João: infraestrutura e camada física (Cap. 1 Organização, 2.1,
  3.1 e método da infra, 4.1, 5.1.1, 5.1.4, 5.2, parágrafos de infra do 6).
  Nos textos do Felipe e do Celso, só sinalizar, nunca editar. O Felipe pediu:
  "Não quero a opinião do claude sobre criptografia."
- Melhorar, não substituir. Introdução diz o quê e por quê, não como. Cap. 3
  enxuto (nada de subseção longa de bancada).
- Entrega de texto: arquivo `.md` em `docs/revisao-tcc/`, localizando cada
  trecho por **subseção, número do parágrafo e primeiras palavras** (nunca
  linha), seguido do texto novo pronto para colar no Prism.
- Sem travessão nos textos do TCC.
- Toda `\cite`, `\ref` e figura tem de existir. Entrada `.bib` verificada vai
  junto com o trecho. Figura nova é copiada para `monografia/figuras/`.
- Nunca usar custo como justificativa do ponto a ponto. "LoRa ponto a ponto"
  para a implementação; LoRaWAN é modelo de referência.
- Segredos (`wifi_secrets.h`, `node_keys.h`, chaves) nunca no git nem em
  documento. O repositório é público.
- Uploads, testes na placa e monitor serial são do João; o modelo só compila.
- Pergunta do João não altera arquivo: responder e oferecer a mudança no fim.
- Código em inglês, comentários em português.

## 2. Fase 0: hardware e repositório (até 12/11)

**T0.1 Estado das placas (crítico).** **Estado em 16/11/2026: enlace Ascon
retomado nas placas novas; falta só diagnosticar as antigas.** Papéis: N1
(`8C32698FEE68`) é o gateway e N2 (`1C1EC48FEE68`) é o nó, provisionada em
16/11 (o `node_keys.h` passou a ter a chave da N2; a da B está em backup fora
do repositório). Bring-up 17/17 nas duas e `test_ascon_link` 14/14 na N2.
Coleta de retomada (`data/retomada-2026-11-16.csv`): 140 quadros em 11,6 min,
perda 0, cadência 4999,99 ms (desvio 0,23), RSSI médio -17,1 dBm, `replay 0,
auth 0, crc 0`, entregues igual a rx, sessão persistida no backend. O nó ficou
no USB do notebook, não em powerbank. **Pendente:** A e B não estavam à mão
em 16/11; o estado delas depois do incidente de 22/10 segue desconhecido
(passo 1 do roteiro). O teste de alcance está liberado; a terceira placa do
T0.4 sai de A ou B, se alguma estiver viva. Texto original da tarefa: roteiro
completo para executar em chat próprio: `docs/t01-placas-novas.md` (16/11).
Placas novas chegaram em 16/11. Cada Heltec sozinha no USB, sem fonte:
`py -m platformio device list` (A tem `SER=0001`, B tem `SER=` vazio);
monitor a 115200; multímetro entre 3V3 e GND. Pronto quando as duas
respondem e o enlace volta no dashboard. **Duas placas novas já foram
compradas e chegam na semana de 09/11** (atualização de 08/11). Ao chegarem:
anotar o MAC de cada uma no `CLAUDE.md` (tabela de placas), rodar o
`board_test`, e definir papéis: gateway, nó, e uma terceira como transmissor
de demonstração (ver T4.3). O gateway não tem chave, basta gravar
`gateway_ascon` com `node_keys.h` e `wifi_secrets.h`; um nó novo precisa de
`firmware/provision` e de um bloco novo em `node_keys.h`.

**T0.4 Firmware do nó intruso (novo, para a feira).** Com a terceira placa:
um firmware que retransmite quadros v3 capturados do ar (replay) e quadros
com tag forjada, para o gateway recusar ao vivo e os contadores de replay e
tag subirem no dashboard. Reaproveitar `main_ascon.cpp` do nó em modo de
escuta e reenvio; não precisa de chave. Só depois de T0.1 e de o enlace
normal estar de pé.

**T0.2 Repositório.** Feito em 18/11/2026: `main` avançado até o branch
`ascon-e-medidas-de-tempo` e enviado ao GitHub (13 commits, com o
`SETUP.md` para os colegas). Texto original da tarefa: `git checkout main && git merge --ff-only
ascon-e-medidas-de-tempo`; commitar `firmware/radio_burst/`,
`docs/apresentacao/`, `data/ascon-2026-10-12.csv`,
`analise/ascon-2026-10-12-metricas.txt`; `git push` só depois do ok do Felipe
sobre a cópia da biblioteca dele (versão com instrumentação de tempo, que não
está no GitHub dele) e sobre os trechos de texto em `docs/revisao-tcc/`.

**T0.3 Rotina com o Prism.** Antes de cada rodada: baixar o projeto atual do
Prism para `../implementacao-tcc/monografia/`. Nunca editar a cópia; entregar
trechos.

## 3. Fase 1: textos do João (até 29/11)

Ordem por valor. Desde 08/11 a monografia está em Git
(`C:\dev\monografia-tcc`, github.com/jvbarea/monografia-tcc, Action compila o
PDF a cada push): cada tarefa vira um branch e um pull request com a edição
direta nos `.tex`, não mais um arquivo de texto para colar no Prism.
O mapa de cada alteração (subseção, parágrafo, primeiras palavras, ação e
ordem dos lotes) está em `docs/mapa-alteracoes-prism.md` (08/11); as
tarefas abaixo correspondem aos lotes: T1.1 = lote 1, T1.2 = lote 2,
T1.3 = lote 3, T1.4 = lote 5, T1.5 = lote 4, T1.6 = lote 6, T1.7 = lote 7.

**T1.1 Cap. 5, 5.2 Resultados da infraestrutura (maior valor).**
Entradas: seção 6 do diagnóstico; `data/*.csv`; `analise/*-metricas.txt`;
`tools/analyze_log.py`. Saída: `parte6-cap5-resultados-nov.md` com:
tabela de coletas com as colunas 23/08, 24/09 e 12 a 13/10 (a de 08/10 pode
ficar só no texto, por ser curta); parágrafos novos "Tempos por quadro"
(cifragem no nó 187 µs, decifragem 215 µs, validação 3,7 ms, entrega 159 ms)
e "Queda do Wi-Fi" (enlace seguiu, 3.575 recuperados do serial); correção dos
parágrafos "Tempo no ar" (TCXO, não cifragem) e "Cadência" (NVS a cada 32;
0,80 ms no Ascon; degrau residual de 2 ms como hipótese); Limitações
reescritas (anti-replay volátil e chave única só no caminho AES). Figura nova:
intervalo e RSSI ao longo das 8 h de 12 a 13/10, gerada com matplotlib a
partir do CSV, no mesmo estilo de `analise/figuras/cadencia_coletas.png`,
copiada para `figuras/`. Pronto quando todos os números baterem com a seção 6
do diagnóstico e o João colar no Prism.

**T1.2 Cap. 5, 5.1.1 e 5.1.4.** Reescrever 5.1.1 com os dois caminhos
(v2 AES como linha de base, v3 Ascon padrão), provisionamento, cifragem depois
do TX, medidas de tempo enviadas pelo gateway, 27 testes, `test_ascon_link`
14 de 14 em 07/10. Em 5.1.4: trocar "marcos definidos no Capítulo 3" pela
referência certa (depende de T1.4); tabela de marcos: 7 concluído em 08/10,
6 "firmware pronto; medição interrompida por incidente de bancada em 22/10",
4 pendente; acrescentar a coleta de 12 a 13/10 à cronologia.

**T1.3 Cap. 4, 4.1.3 tabela de rastreabilidade.** Atualizar as linhas RF1,
RF3, RF6, RF8, RF11, RF12, RNF1, RNF7 conforme a seção 4 do diagnóstico, e o
parágrafo que antecede a tabela (dois requisitos parciais, não três).

**T1.4 Cap. 3, método da infraestrutura (decisão do João).** Opção A,
recomendada: subseção curta (no máximo uma página) "Bancada e protocolo de
coleta do enlace" dentro de 3.1, com materiais, parâmetros (mover a tabela
`tab:parametros_enlace` do Cap. 5 para cá), protocolo de coleta (nó sem
monitor, gateway como único ponto de observação, conferência serial contra
banco), definição das quatro métricas e a tabela de marcos. Opção B: deixar
tudo no Cap. 5 e só corrigir as referências do Cap. 1 (Organização) e do
Cap. 5 (5.1.4). Pronto quando o João escolher e o trecho for entregue.

**T1.5 Pequenos ajustes do João.** Cap. 1, Justificativa: "modelos de,
modelos de". Cap. 1, Organização, parágrafo "O Capítulo 3": alinhar com T1.4.
Cap. 2, 2.1.8, parágrafo "O LoRaWAN permanece como modelo de referência":
cabeçalho em claro com versão e identificador, contador no pacote da
biblioteca e autenticado por ser o nonce.

**T1.6 Cap. 6, parágrafos da infraestrutura.** Depois de T1.1: o que a
infraestrutura entregou (enlace, gateway, backend, dashboard, 6.007 quadros
sem perda, custo medido da camada de segurança), limitações (sensores
sintéticos, sem repouso, energia do nó, coleta só normal) e perspectivas
(sensores reais, repouso e energia, teste de alcance com SF12, registro na
flash do gateway, API hospedada, coleta com eventos provocados). Propor ao
grupo renomear para "Considerações Finais".

**T1.7 Entradas de bibliografia.** `heltec_wifi_lora_32_v3` (página do
fabricante da WiFi LoRa 32 V3) e `semtech_sx1262` (datasheet SX1261/2 da
Semtech). Verificar URL, título e versão antes de escrever; entregar junto com
T1.2.

**T1.8 Energia do rádio (condicional a T0.1 e à bancada).** Medido em
26/11/2026 na N1, com o `radio_burst` de sete casos (dois com cifra na janela
medida). Registro, números e limites em `docs/medicao-energia-2026-11-26.md`;
contas em `analise/energia_rajadas.py`. Falta levar para o texto (subseção em
§5.2) e, se houver bancada de novo, repetir com três capturas e CSV. Texto
original da tarefa: Se medir:
`firmware/radio_burst` (5 casos, GPIO 4, mesmos pulsos do sketch do Felipe)
e `firmware/energy_burst -e heltec_v3`; contas e montagem na página da
bancada e em `docs/metodologia-energia.md`; resultados entram em T1.1 e o
método como complemento de 3.3.4 ou subseção própria. Se não medir até
29/11: declarar como limitação e trabalho futuro, sem inventar número.

## 4. Fase 2: itens para o grupo (João leva à reunião; até 22/11)

Nenhum destes é editado pelo João nos textos dos outros.

1. Numeração dos requisitos com prefixo por frente (RF-INF, RF-SEG, RF-DET) e
   matriz de rastreabilidade única.
2. Manual de estilo de uma página: mesma ordem das frentes em todo capítulo
   (sugestão: enlace, segurança, detecção, que é a ordem do dado); presente
   para conceitos, passado para o feito, futuro só em trabalhos futuros; voz
   impessoal; estrangeirismo em itálico com equivalente na primeira ocorrência;
   uma regra de maiúsculas nos títulos; sem travessão; `\ref` em vez de número
   de seção escrito.
3. Glossário de termos: quadro ou pacote; nó ou dispositivo; LoRa ponto a
   ponto ou LoRaWAN; conjunto de dados; aprendizado de máquina; contador de
   quadros; tag ou código de autenticação.
4. Seção "Interfaces entre as frentes" (tabela da seção 5 do diagnóstico), no
   Cap. 3 ou no Cap. 4.
5. Cap. 6: título "Considerações Finais"; separar ou não um capítulo de
   Resultados; incluir trabalhos relacionados; título e resumo do trabalho
   (LoRaWAN, TinyML).
6. Para o Celso: "Seção 7.3" (duas ocorrências), números de seção à mão,
   subseções 3.2.3 e 3.2.4 com o mesmo título, linha solta no fim do Cap. 2,
   título de 3.2, detecção toda no futuro.
7. Para o Felipe: 5.3.5 diz que a biblioteca não rodou nas placas (as coletas
   de 08/10 e 12 a 13/10 são essa execução, com 0 falhas de autenticação);
   "87 ms para 43 bytes" em 5.3.3 e na rastreabilidade RNF8 contra os 26 B e
   61,7 ms do enlace; `dworkin2007gcm` sem entrada no `.bib`; teto de 29 B e
   não 31; `ASCON_SECURE_MAX_PAYLOAD`; acessor para os tempos; diferença entre
   24 µs em rajada e 187 µs em operação.

## 5. Fase 3: motivação e uso real (até 22/11)

**T3.1 Enquadramento e cenário da feira.** Escolher entre os três
enquadramentos da seção 8 do diagnóstico (recomendado: AEAD na aplicação
sobre LoRaWAN, integridade fim a fim) e um domínio concreto (medição de água
ou energia, agronegócio, cadeia do frio, telemetria industrial). Saída:
`docs/argumento-defesa.md`, uma página: problema, lacuna do LoRaWAN 1.0.x, o
que o grupo construiu, números, limites, uso real.

**T3.2 Literatura verificada.** Busca na web por artigos sobre Ascon em
LoRaWAN e sobre integridade fim a fim no LoRaWAN 1.0.x. Cada referência só
entra com DOI ou URL conferidos. Saída: lista com entradas `.bib` prontas e
uma frase sobre o que cada uma diz.

**T3.3 Texto.** Com T3.1 aprovado pelo grupo: parágrafos do João em Cap. 1
(Motivação, Justificativa) e Cap. 6 (perspectiva "Ascon como primitivo do
LoRaWAN", com as nuances de CTR mais CMAC, MIC de 4 B e truncamento). Título
e resumo são do grupo.

## 6. Fase 4: bancas (até 13/12)

**T4.1 Estudo.** Ler `docs/dossie-tcc.md`, `docs/resumo-4-meses-infra.md`,
os 13 ADRs e `docs/tempo-no-ar.md`. Saída: `docs/banca-perguntas.md` com as
perguntas prováveis e as respostas curtas com número e fonte (por que ponto a
ponto; por que 5 dBm; por que 26 B; por que SF7; o que o Ascon acrescenta
sobre o AES do LoRaWAN; o que o detector veria; o que não foi medido; o que
aconteceu com a energia; por que LoRaWAN no título).

**T4.2 Slides.** Partir de `docs/apresentacao/estado-atual-2026-10.html`
(três slides de implementação no padrão do Felipe) e produzir a versão final:
arquitetura, enlace e números, custo da segurança no enlace, uso real,
limitações, próximos passos.

**T4.3 Demonstração da feira.** Lista: gateway, nó e nó intruso (T0.4)
funcionando, mais uma reserva; antenas IPEX nas duas; nó na tomada (não powerbank); roteador
próprio de 2,4 GHz (o hotspot caiu em 13/10); notebook com backend
(`uvicorn`), regra de firewall `lora-backend` ativa, `wifi_secrets.h` com o
IP certo e gateway regravado; dashboard em tela cheia com "sessão" marcada;
contingência: `py tools/replay_csv.py data/ascon-2026-10-12.csv
--session-prefix demo`. Testar a montagem completa uma semana antes.

**T4.4 Ensaio cronometrado** da apresentação com o grupo.

## 7. Calendário

| Semana | Entregas |
|---|---|
| até 12/11 | T0.1, T0.2, T0.3; T1.1 |
| até 19/11 | T1.2, T1.3, T1.4, T1.5, T1.7; levar Fase 2 ao grupo; T3.1 |
| até 26/11 | T3.2, T3.3; T1.6; T1.8 se houver bancada |
| até 03/12 | texto do João fechado no Prism; T4.1; slides v1 |
| até 10/12 | demo montada e testada; T4.3 |
| 11 a 14/12 | T4.4 ensaios |
| 15/12 | feira |
| 16 a 18/12 | banca |

## 8. Decisões em aberto (do João)

1. T1.4: opção A (subseção curta no Cap. 3) ou B (tudo no Cap. 5).
2. Coleta de 08/10 na tabela ou só no texto.
3. Cenário da feira (domínio).
4. Medir energia do rádio ainda em novembro ou declarar como futuro.
5. Push do repositório público com a cópia da biblioteca do Felipe.
