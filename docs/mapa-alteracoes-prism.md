# Mapa de alterações da parte de infraestrutura

Base: cópia do Prism de 08/11/2026, hoje o primeiro commit de
`C:\dev\monografia-tcc` (github.com/jvbarea/monografia-tcc). Em 08/11 o
repositório foi dividido em uma pasta por autor (`barea/`, `felipe/`,
`tadaki/`, esqueletos em `capitulos/`); os nomes de arquivo abaixo são os
novos. A monografia é editada direto nos `.tex`, um branch e um pull request por lote;
a Action compila o PDF a cada push. A localização por parágrafo abaixo
continua servindo para achar o trecho no arquivo. Compilação de 08/11: 107
páginas, duas citações indefinidas (as do lote 7), nenhuma referência
quebrada.

Convenções:

- Localização por subseção, número do parágrafo e primeiras palavras.
  Parágrafos são blocos separados por linha em branco; tabelas, figuras,
  listas e linhas de comentário `%` não contam.
- Ação: **substituir** (o parágrafo inteiro sai e entra o novo),
  **inserir depois de** (parágrafo novo), **remover**, **ajustar** (troca
  de uma frase ou valor, indicada no texto entregue).
- Cada lote é entregue em um arquivo `docs/texto/lote-N.md` com os
  parágrafos prontos, sem travessão, e com as entradas de bibliografia e
  figuras de que depende. Nada é citado sem existir.
- Só a parte de infraestrutura (João). Itens de outros autores aparecem
  apenas na seção "Sinalizar aos colegas".

Fatos e números: `diagnostico-monografia-2026-11-08.md`, seções 4 e 6.

## Ordem dos lotes

| Lote | Conteúdo | Por que nesta ordem | Depende de |
|---|---|---|---|
| 1 | Cap. 5, §5.2 Resultados | Onde estão os números que sustentam a defesa; tudo o mais referencia isto | figura nova, tabela ampliada |
| 2 | Cap. 5, §5.1.1 e §5.1.4 | Descrição do que foi construído; deve bater com o lote 1 | lote 1 |
| 3 | Cap. 4, §4.1.3 Rastreabilidade | Evidências vêm do lote 1 | lote 1 |
| 4 | Cap. 2, §2.1.8 e Cap. 1 (§1.3, §1.4) | Alinhar o argumento P2P e o quadro v3; correções pequenas | decisão D1 |
| 5 | Cap. 3, subseção nova de método da infraestrutura | Decisão D2; resolve a promessa do Cap. 1 e a referência do §5.1.4 | decisão D2 |
| 6 | Cap. 6 | Conclusões e trabalho futuro da infraestrutura | lotes 1 a 5 |
| 7 | Bibliografia | Duas entradas faltantes | nenhum |

## Decisões a tomar antes dos lotes 4 e 5

**D1. Alinhar §2.1.8 com o argumento da lacuna de integridade.**
O parágrafo 4 de §2.1.8 ("A opção pelo enlace ponto a ponto") diz que, em
uma rede LoRaWAN, "a inserção de outra primitiva criptográfica seria
redundante". O Cap. 4 (§4.3, do Felipe) e o Cap. 6 (último parágrafo de
§6.1) já afirmam o contrário: a integridade do LoRaWAN termina no servidor
de rede, e a camada de aplicação é onde a lacuna se fecha. Os dois textos
hoje se contradizem. Recomendação: reescrever o parágrafo 4 para dizer que o
P2P é o banco de ensaio (sem gateway multicanal nem servidor de rede) e que a
cifra autenticada na aplicação é exatamente o que a própria especificação
recomenda para integridade fim a fim. Confirmar com o Felipe antes, porque o
argumento é compartilhado.

**D2. Método da infraestrutura no Cap. 3.**
Hoje não existe. O Cap. 1 (§1.4, parágrafo 3) promete "materiais e o
protocolo de coleta adotados na avaliação do enlace LoRa" no Cap. 3, e o
§5.1.4 diz "marcos definidos no Capítulo 3". Opções:

- **A (recomendada):** subseção curta `3.1.3 Bancada, protocolo de coleta
  e métricas` dentro de §3.1, com três parágrafos: bancada e protocolo
  (nó em bateria sem monitor, gateway como único ponto de observação,
  conferência serial contra banco); definição das quatro métricas (texto
  que hoje é o parágrafo 3 de §5.2.1, movido para cá); lista dos sete
  marcos com critério de aceite. A tabela de parâmetros fica no Cap. 5.
  Meia página.
- **B:** não criar nada; ajustar o Cap. 1 para não prometer e o §5.1.4 para
  apontar à Tabela de marcos.

## Lote 1. Cap. 5, §5.2 Resultados da infraestrutura de comunicação

Arquivos: `barea/cap5-resultados-infra.tex` (§5.2); `barea/cap5-implementacao-infra.tex` (§5.1.1); `barea/cap5-integracao.tex` (§5.1.4).

### §5.2.1 Configuração da bancada e métricas

| # | Parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 1.1 | 1 | "As duas placas permaneceram estáticas" | ajustar | "na segunda coleta, também no backend" vira "a partir da segunda coleta". Acrescentar que as duas últimas coletas usaram o quadro v3 (Ascon) e que o gateway passou a enviar também os tempos de decifragem e de validação. |
| 1.2 | 2 (tabela `tab:parametros_enlace`) | | manter | Nada muda. |
| 1.3 | 3 | "A qualidade do enlace é descrita por quatro métricas" | manter ou mover | Se D2 = A, este parágrafo vai para o Cap. 3 e aqui fica uma frase de remissão. Se D2 = B, fica. |

### §5.2.2 Coletas realizadas

| # | Parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 1.4 | 1 | "Foram realizadas duas coletas de pelo menos uma hora" | substituir | Quatro coletas: 23/08 (v1, 10 B em claro), 24/09 (v2, AES-GCM, backend), 08/10 (v3, primeira Ascon no ar, 461 quadros), 12 a 13/10 (v3, noturna, 6.007 quadros, 500 min). |
| 1.5 | tabela `tab:coletas` | | substituir | Duas colunas novas (08/10 e 12 a 13/10). Linhas novas: "Falhas de autenticação", "Rejeitados por replay", "Decifragem no gateway (média)", "Entregues ao backend" com "2.432 ao vivo + 3.575 recuperados do registro serial" para 13/10. A tabela fica larga; alternativa é uma segunda tabela só para as coletas v3. |
| 1.6 | figura `fig:cadencia_coletas` | | substituir ou acrescentar | Opção simples: nova figura `fig:coleta_noturna` com intervalo entre quadros e RSSI ao longo das 8,3 h de 12 a 13/10, com a marca da queda do Wi-Fi às 03h08. Gerar a partir de `data/ascon-2026-10-12.csv`. A figura atual fica. |
| 1.7 | 2 | "A Figura~\ref{fig:cadencia_coletas} mostra o intervalo" | substituir | Causa correta do desvio de 1,56 ms em 24/09: gravação do contador na NVS a cada 32 quadros (13 intervalos de 5.004 ms em fcnt múltiplo de 32, 12 de 4.996 ms no seguinte). No caminho Ascon o nó cifra o quadro seguinte depois da transmissão e o desvio caiu para 0,80 ms, 2.347 de 6.006 intervalos em exatos 5.000 ms. Sai a frase "atribuí-lo a uma delas exigiria medição dedicada". |
| 1.8 | figura `fig:rssi_integracao` | | manter | Nada muda. |

### §5.2.3 Discussão

| # | Parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 1.9 | 1 | "**Reinício do nó e perda de rádio.**" | manter | Acrescentar uma frase: em 12 a 13/10 nenhum reinício e nenhuma perda em 6.007 quadros. |
| 1.10 | 2 | "**Mudança de regime no RSSI.**" | manter | Nada muda. |
| 1.11 | 3 | "**SNR saturado.**" | ajustar | Acrescentar que na coleta noturna a faixa foi 2,5 dB (11,75 a 14,25 dB) em 8 h, confirmando a saturação. |
| 1.12 | 4 | "**Tempo no ar.**" | substituir | Os ~7 ms entre 61,7 e 69 ms não são cifragem: a diferença é a mesma com o quadro de 10 B sem cifra (48 contra 41,2 ms) e vem da espera de 5 ms do RadioLib para o TCXO, pois o rádio volta ao standby RC após cada transmissão. Manter o cálculo do acréscimo da tag (41,2 para 61,7 ms) e do nonce derivado (87,3 ms evitados). |
| 1.13 | novo, inserir depois de 4 | "**Custo de processamento da camada de segurança.**" | inserir | Decifragem no gateway 215,0 µs média (51.600 ciclos; 207,6 a 319,0 µs); validação inteira com anti-replay e NVS 3,72 ms (3,09 a 25,2); cifragem no nó 187,4 µs (44.980 ciclos; n = 5.983), fora do caminho cronometrado. Comparar com 61,7 ms de tempo no ar: a cifra é 0,3% do tempo de um quadro. Comentar a diferença para os 24 µs da rajada do Felipe (código frio a cada 5 s; chips diferentes), sem afirmar causa. |
| 1.14 | novo, inserir depois de 1.13 | "**Queda da rede e recuperação.**" | inserir | 13/10 às 03h08 o hotspot caiu; o gateway manteve os 512 quadros mais recentes e descartou do reenvio os mais antigos; 2.432 quadros entregues ao vivo, 3.575 recuperados do registro serial pela ferramenta de reprocessamento, emenda exata de 5,000 s. Evidência de RF6, RF8 e RF10. Lição: 512 registros cobrem 43 min a 5 s; uma queda de 4 h exige o registro serial. |
| 1.15 | 5 | "**Limitações.**" | substituir | Retirar "janela anti-replay em memória volátil" e "todos os nós compartilhariam uma mesma chave" (valem só para o caminho AES; no v3 a chave é por nó e o contador aceito fica na NVS do gateway). Manter: dados sintéticos, nó sem repouso, SNR saturado, só tráfego normal (não treina detector), energia do nó não medida, teste de alcance não executado. Acrescentar: hipótese não confirmada do degrau de 2 ms em parte dos múltiplos de 32. |

Feito em 08/11 (PR #2 de `monografia-tcc`): figura
`barea/figuras/coleta_noturna.png` (script `tcc-lora-infra/analise/fig_coleta_noturna.py`),
tabela de quatro coletas, parágrafos 1.1, 1.4, 1.7, 1.9, 1.11 a 1.15. O item
1.3 (mover as métricas para o Cap. 3) espera a decisão D2. Achados novos
registrados no texto: alternância 4.999/5.001 ms sem Wi-Fi é marcação de
tempo do gateway (igual a 23/08); decifragem em dois patamares (217 e
210 µs) ligados à atividade do segundo núcleo, causa não isolada; o degrau
de 2 ms concentra-se em múltiplos de 32 (40 de 84), hipótese mantida.

## Lote 2. Cap. 5, §5.1.1 e §5.1.4

### §5.1.1 Implementação da infraestrutura

| # | Parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 2.1 | 1 | "A infraestrutura foi implementada em três componentes" | manter | Depende do lote 7 (as duas citações). |
| 2.2 | 2 | "Os parâmetros de rádio, o formato do quadro e a chave de rede" | ajustar | "e a chave de rede" só vale para o caminho AES. Dizer: parâmetros de rádio e formato do quadro no cabeçalho compartilhado; a chave depende do caminho (abaixo). |
| 2.3 | novo, inserir depois de 2 | "Dois caminhos de segurança coexistem no firmware" | inserir | v2 (26 B, AES-128-GCM, cabeçalho de 6 B em claro, chave única, linha de base, selecionado por opção de compilação) e v3 (26 B, biblioteca AsconSecure, padrão desde 08/10: cabeçalho de 2 B em claro e autenticado com versão e identificador; pacote da biblioteca com contador de 4 B, 4 B cifrados e tag de 16 B). Chave por nó gerada na placa no provisionamento e guardada na NVS; o gateway guarda a de cada nó fora do repositório. O contador da biblioteca é o FCnt do registro. |
| 2.4 | 3 | "O nó transmite um quadro a cada cinco segundos" | ajustar | A persistência em blocos de 32 descreve o caminho AES. No caminho Ascon o contador é o da biblioteca, com reserva própria, e o nó cifra o quadro seguinte logo após a transmissão, fora do instante de envio. |
| 2.5 | 4 | "O gateway divide o trabalho entre os dois núcleos" | ajustar | "verifica a janela anti-replay pelo contador em claro" vira "verifica o contador contra o maior aceito, persistido na NVS". Acrescentar que o gateway captura o tempo de decifragem e de validação de cada quadro e os envia no objeto HTTP, nunca na linha serial de 12 campos. |
| 2.6 | 5 | "O backend é uma API em FastAPI" | ajustar | "dezoito testes" vira "27 testes". Acrescentar colunas de tempo (ciclos e microssegundos da decifragem, tempo de validação, tempo de entrega), preenchidas no reenvio sem sobrescrever, e os três gráficos de tempo no painel. |
| 2.7 | 6 | "Quatro suítes de teste acompanham o firmware" | substituir | Cinco suítes: as quatro atuais mais `test_ascon_link` (14 de 14 na placa B em 07/10). Atualizar o estado das outras (confirmar quais rodaram no hardware antes de escrever). |

### §5.1.4 Integração progressiva da solução

| # | Parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 2.8 | 1 | "A integração seguiu os marcos definidos no Capítulo" | substituir | Referência: Cap. 3 se D2 = A, Tabela `tab:marcos_cronologia` se D2 = B. Acrescentar: marco 7 concluído com Ascon no ar em 08/10 e confirmado na coleta de 12 a 13/10. Retirar "a frente de criptografia substitui o algoritmo por uma opção de compilação" como futuro: já aconteceu. |
| 2.9 | tabela `tab:marcos_cronologia` | | ajustar | Linha 7: "24 set. 2026 (AES), 8 out. 2026 (Ascon)", estado "concluído". Linha 6: "firmware pronto, não medido" ou data, se a medição com `radio_burst` acontecer. |
| 2.10 | 2 | "Três dificuldades de integração merecem registro" | ajustar | Acrescentar a quarta: queda do hotspot em 13/10 (remeter ao §5.2.3). Verificar se a terceira (relógio do servidor meio segundo atrás) ainda vale: o tempo de entrega medido em 12 a 13/10 (mínimo 32 ms) indica que o servidor estava sincronizado; se sim, reescrever como resolvida. |

## Lote 3. Cap. 4, §4.1.3 Rastreabilidade

Arquivo: `barea/cap4-requisitos-infra.tex`.

| # | Parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 3.1 | 1 | "A Tabela~\ref{tab:rastreabilidade_infra} relaciona cada requisito" | ajustar | Dois requisitos parciais, não três: RF1 (dados sintéticos) e RNF1 (sem repouso). RF6 foi exercitado em queda real em 13/10. |
| 3.2 | tabela `tab:rastreabilidade_infra` | | ajustar linhas | RF1: coletas de 23/08 a 13/10. RF3: 6.007 quadros em 12 a 13/10. RF6: queda real de 13/10; 512 mantidos; recuperação por RF8 (deixa de ser parcial). RF8: 3.575 quadros recuperados em 13/10. RF9: sessões distintas nas quatro coletas. RF10: 2.432 ao vivo, 3.575 relidos em 13/10. RF11: no ar desde 08/10; 669 no banco. RF12: v3 com anti-replay persistido; `test_ascon_link`. RNF3 e RNF11: 0 perdas em 6.007 quadros com backend ativo. RNF7: "Ascon no ar desde 08/10" no lugar de "pendente". |

## Lote 4. Cap. 2, §2.1.8 e Cap. 1

### Cap. 2, §2.1.8 Implicações para a arquitetura proposta (`barea/cap2-lora-lorawan.tex`)

| # | Parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 4.1 | 4 | "A opção pelo enlace ponto a ponto, em lugar de uma rede LoRaWAN completa" | substituir (D1) | P2P como banco de ensaio: sem gateway multicanal nem servidor de rede, a camada MAC do LoRaWAN fica fora do escopo. A cifra autenticada na aplicação não é redundante: a integridade do LoRaWAN termina no servidor de rede, e a especificação recomenda proteção na aplicação. Manter a frase sobre controlar as duas pontas para rotular normal e anomalia. |
| 4.2 | 5 | "O LoRaWAN permanece como modelo de referência" | ajustar | Cabeçalho em claro do quadro v3: versão e identificador, autenticados; contador dentro do pacote da biblioteca. "As diferenças ... são discutidas no Capítulo 3" aponta para onde não há discussão: trocar por §5.2.3 ou remover a frase. |

### Cap. 1 (`capitulos/Cap1-Intro.tex`, arquivo do grupo)

| # | Subseção e parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 4.3 | §1.3, parágrafo único | "A relevância deste trabalho evidencia-se" | ajustar | "modelos de, modelos de" vira "modelos de". |
| 4.4 | §1.4, parágrafo 3 | "O Capítulo~\ref{cap:metodo} descreve o método" | ajustar | Se D2 = A, manter a frase "Descrevem-se ainda os materiais e o protocolo de coleta". Se D2 = B, retirá-la. |
| 4.5 | §1.4, parágrafo 5 | "O Capítulo~\ref{cap:desenvolvimento} é dedicado" | manter | Já menciona "resultados de operação do enlace". |

Nada a mudar em §1.2 Objetivos: o objetivo geral já diz "LoRa ponto a ponto,
tendo o LoRaWAN como modelo de referência".

## Lote 5. Cap. 3, subseção nova (se D2 = A)

Arquivo: `barea/cap3-arquitetura.tex`. Inserir no fim do arquivo, depois do
último parágrafo de §3.1.2 ("Essa representação também ajuda a evidenciar").

| # | Ação | Conteúdo |
|---|---|---|
| 5.1 | nova subseção `\subsection{Bancada, protocolo de coleta e métricas}` com `\label{subsec:metodo_infra}` | Parágrafo 1: bancada (duas placas, ambiente interno, nó em bateria sem monitor serial porque abrir a porta reinicia a placa, gateway como único ponto de observação, registro serial e banco conferidos quadro a quadro). Parágrafo 2: as quatro métricas (texto do atual §5.2.1 parágrafo 3). Parágrafo 3: os sete marcos com critério de aceite, em lista curta. |
| 5.2 | §3.3.4, parágrafo 1 "A avaliação restringe-se ao custo energético" | condicional | Texto do Felipe. Só muda se a medição do rádio com `radio_burst` for feita; aí entra uma frase dizendo que o consumo do rádio foi medido à parte, com remissão. Caso contrário, nada. |

## Lote 6. Cap. 6 (`capitulos/Cap6-Consideracoes.tex`, arquivo do grupo)

| # | Parágrafo | Começa com | Ação | O que muda |
|---|---|---|---|---|
| 6.1 | título | "Considerações Preliminares" | grupo | "Considerações Finais". Decisão do grupo, não só sua. |
| 6.2 | 1 | "Até a presente etapa de desenvolvimento do trabalho" | substituir (grupo) | Hoje diz que o esforço foi "fundamentação teórica"; o capítulo seguinte já tem resultados dos três. Propor redação conjunta. |
| 6.3 | novo, inserir depois de 2 ("Durante a fase de especificação") | "Na camada de infraestrutura" | inserir | O que o enlace entregou: nó, gateway e backend em operação contínua; quatro coletas; 6.007 quadros em 8,3 h sem perda, cadência 4.999,99 ± 0,80 ms; metadados com os mesmos campos das variáveis dos modelos; dois caminhos de segurança no mesmo quadro de 26 B; recuperação completa de uma queda de rede pelo registro serial. O que ficou limitado: dados sintéticos, nó sem repouso, só tráfego normal, bancada sem variação de SNR. |
| 6.4 | §6.1, novo, inserir depois do parágrafo "Por fim, a arquitetura proposta poderia ser estendida" e antes de "Na camada de segurança, três frentes" | "Na camada de infraestrutura, quatro frentes" | inserir | Sensores reais e modo de repouso (marco 4 e RNF1); teste de alcance com SF maiores para tirar o SNR da saturação e observar o ADR; nó intruso para gerar tráfego anômalo real para a frente de detecção (com as duas placas novas); medição de energia do rádio com o firmware pronto; Ascon em hardware (FPGA) como extensão natural, ligado ao primeiro item do Felipe sobre rede LoRaWAN completa. |

## Lote 7. Bibliografia (`barea/refs.bib`)

| # | Chave | Citada em | Ação |
|---|---|---|---|
| 7.1 | `heltec_wifi_lora_32_v3` | Cap. 5, §5.1.1, parágrafo 1 | criar entrada `@misc` com fabricante, título da página do produto, URL e data de acesso, conferida no dia da entrega |
| 7.2 | `semtech_sx1262` | Cap. 5, §5.1.1, parágrafo 1 | criar entrada `@misc` do datasheet SX1261/2, com revisão e URL conferidas |

## Sinalizar aos colegas (não editar)

| Para | Onde | O quê |
|---|---|---|
| Felipe | Cap. 5, §5.3.5, último parágrafo | "A execução da biblioteca nas placas ainda não foi realizada": as coletas de 08/10 e 12 a 13/10 são essa execução (6.468 quadros, 0 falhas de autenticação). |
| Felipe | Cap. 4, §4.3 linha RNF8; Cap. 5, §5.3.3; Cap. 6, parágrafo 4 | "87 ms para 43 bytes" e "cerca de 87 ms de tempo no ar na configuração adotada": o enlace real é 26 B em 61,7 ms. 87,3 ms é o valor com nonce transmitido, que não é a configuração adotada. |
| Felipe | Cap. 6, parágrafo 4 | "um contador de 4 bytes em claro": no quadro v3 o contador vai dentro do pacote da biblioteca, não no cabeçalho em claro do enlace. Confirmar com ele qual descrição vale. |
| Felipe | Cap. 6, §6.1 último parágrafo | "pode ser medido em tempo no ar e energia de transmissão em vez de calculado": o tempo no ar já foi medido (69 ms); só a energia falta. |
| Felipe | slides e `ASCON_SECURE_MAX_PAYLOAD` | teto de 29 B de aplicação (51 menos 2 menos 20), não 31. |
| Celso | Cap. 2, §2.3.3; Cap. 4, §4.2 | "Seção 7.3" não existe. Seções numeradas à mão em 2.3.1, 3.2.2, 3.2.3.2. |
| Celso | Cap. 2, fim do arquivo | linha solta "entrar no mestrado de engenharia mecânica". |
| Celso | Cap. 3, §3.2.3 e §3.2.4 | dois títulos "Procedimentos de Treinamento e Avaliação". |
| Grupo | Cap. 3, §3.2 | título "Especificação de Requisitos e Revisão Bibliográfica" não corresponde ao conteúdo. |
| Grupo | Cap. 5, §5.1 | título "Atividades Previstas" com duas frentes no passado. |
| Grupo | Cap. 4 | RF1 existe nas três frentes; prefixos por frente. |

## Estado

| Lote | Texto entregue | Colado no Prism | Conferido no PDF |
|---|---|---|---|
| 1 | ✅ 08/11 | ✅ no `main` (PR #2, 17/11) | ⬜ |
| 2 | ✅ 12/11 | ✅ no `main` (PR #2, 17/11) | ⬜ |
| 3 | ✅ 17/11 | ✅ no `main` (PR #2, 17/11) | ⬜ |
| 4 | 🟡 18/11: só 4.2 e 4.3; 4.1 espera D1 | 🟡 no `main` (`12362a0`, 18/11): 4.2 e 4.3 | ⬜ |
| 5 | ✅ 18/11 | ✅ no `main` (`f7648b1`, 18/11) | ✅ 18/11 |
| 6 | ✅ 18/11: 6.3 e 6.4; 6.1 e 6.2 são do grupo | ✅ no `main` (`09da4e2`, 18/11) | ✅ 18/11 |
| 7 | ✅ 12/11 | ✅ no `main` (PR #2, 17/11) | ⬜ |

A coluna "Colado no Prism" hoje significa "no `main` de
`C:\dev\monografia-tcc`": a monografia saiu do Prism em 08/11.

Decisões: D1 ⬜ (falar com o Felipe), D2 ✅ opção A (18/11).

Desvios do mapa na escrita de 18/11:

- Lote 5: o parágrafo das quatro métricas saiu de §5.2.1 e foi para §3.1.3;
  §5.2.1 passou a se chamar "Configuração do enlace" e aponta para lá.
- Lote 6: os parágrafos ficaram em `barea/cap6-conclusoes-infra.tex` e
  `barea/cap6-perspectivas-infra.tex`, com dois `\input` no esqueleto do
  Cap. 6. São cinco frentes, não quatro: entrou a migração do backend para
  nuvem com transporte cifrado, que o Cap. 4 (§4.1) promete discutir no
  Cap. 6. O teste de alcance não fala em ADR, que o enlace P2P não tem.
- Lote 4.2: a frase final passou a apontar para §5.1.1
  (`subsec:implementacao_infra`), onde estão o quadro e a ordem de validação.
