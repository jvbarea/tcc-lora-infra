# Parte 4 · Cap4-Especificacao.tex · trechos para colar no Prism

Escopo: seção 4.1 «Especificação da arquitetura do sistema» e suas duas
subseções de requisitos. As seções 4.2 (detecção) e 4.3 (criptografia) são
dos outros membros.

**Convenção de localização:** subseção, número do parágrafo (só parágrafos de
texto) e primeiras palavras do original entre « ».

**Hipótese de trabalho:** o backend é local, na mesma rede do gateway, como
foi implementado e validado. Se a decisão pela nuvem (Railway, com TLS) for
tomada antes da defesa, o parágrafo 3 e o RNF3 mudam; está marcado.

Sem citações novas nesta parte. Sem travessão.

---

## A. Seção 4.1, texto de abertura

**Parágrafo 1**, começa com «A arquitetura especificada neste trabalho
define». Manter.

**Parágrafo 2**, começa com «A solução foi organizada em quatro blocos
principais». Substituir o parágrafo inteiro:

```latex
A solução foi organizada em quatro blocos principais: nó sensor, \textit{gateway}, \textit{backend} com API e persistência. No trecho de campo, o nó coleta os dados do ambiente e transmite quadros curtos por um enlace LoRa ponto a ponto, atendendo aos requisitos de operação em dispositivos com restrição energética. O \textit{gateway} concentra em um único dispositivo os papéis que o modelo LoRaWAN distribui entre \textit{gateway}, \textit{network server} e \textit{application server}: recebe os quadros, verifica a autenticidade e a ordem, registra os metadados de recepção e encaminha as mensagens ao \textit{backend}, em conformidade com os requisitos RF3, RF6 e RF12.
```

**Parágrafo 3**, começa com «A partir do gateway, a comunicação passa a
utilizar Wi-Fi». Substituir o parágrafo inteiro:

```latex
A partir do \textit{gateway}, a comunicação passa a utilizar Wi-Fi e requisições HTTP, integrando a rede embarcada a uma API autenticada e a um mecanismo centralizado de persistência, implantados em infraestrutura local, na mesma rede do \textit{gateway}. Essa escolha mantém a coleta independente de conectividade externa e dispensa a negociação de certificados no dispositivo embarcado; a migração para infraestrutura em nuvem, com transporte cifrado, é tratada como extensão e discutida no Capítulo~\ref{cap:consideracoes}. A camada de aplicação permanece disponível de forma contínua para o recebimento dos dados encaminhados pelo \textit{gateway}, e o próprio \textit{gateway} mantém os quadros em memória quando a API está indisponível.
```

> Se a decisão for nuvem: trocar «implantados em infraestrutura local, na mesma
> rede do gateway» por «implantados em infraestrutura de nuvem, com transporte
> cifrado por TLS» e remover a frase «a migração para infraestrutura em nuvem
> [...] Capítulo».

**Parágrafo 4**, começa com «Além dos dados de aplicação, como temperatura e
luminosidade». Substituir o parágrafo inteiro:

```latex
Além dos dados de aplicação, como temperatura e luminosidade, a arquitetura prevê a persistência de metadados relevantes para o acompanhamento da comunicação, incluindo informações de origem, sequência, recepção e qualidade do enlace. Essa escolha atende aos requisitos RF5 e RF7 e contribui para a rastreabilidade da operação, conforme estabelecido em RNF6. Cada registro carrega ainda o identificador da sessão em que foi recebido e a indicação de ter sido entregue em tempo real ou reenviado após uma falha de conectividade (RF9 e RF10), de modo que uma queda da rede entre \textit{gateway} e \textit{backend} nunca se confunda com perda no enlace de rádio. A mesma base persistida prepara a infraestrutura para a incorporação de mecanismos de criptografia leve e de análise por aprendizado de máquina, em conformidade com RNF7 e RNF8.
```

**Parágrafo 5**, começa com «A Figura~\ref{fig:arquitetura-especificada}
apresenta». Manter.

**Figura** `arch_figure1.png`: conferir se mostra "LoRaWAN", "network server"
ou nuvem. Se sim, entra na Parte 7.

## B. Subseção «Requisitos funcionais da infraestrutura proposta»

**Parágrafo 1**, começa com «Os requisitos funcionais da infraestrutura
proposta descrevem». Manter.

**Lista `enumerate`.** RF1 a RF7 mantidos. Acrescentar, depois de RF7:

```latex
    \item[RF8.] O gateway deve registrar cada quadro recebido em sua interface serial, em formato legível por máquina, independentemente do estado da conexão com o backend, de modo que a coleta nunca dependa da rede.

    \item[RF9.] O sistema deve identificar sessões de operação, de modo que quadros recebidos após um reinício do nó ou do gateway não sejam confundidos com a continuação da sequência anterior.

    \item[RF10.] Cada quadro persistido deve indicar sua origem: entregue em tempo real, reenviado a partir do armazenamento temporário do gateway ou relido de um registro serial.

    \item[RF11.] O gateway deve emitir periodicamente um sinal de vida com contadores de quadros recebidos, rejeitados e encaminhados, para distinguir ausência de tráfego de falha do próprio gateway.

    \item[RF12.] O gateway deve descartar, sem encaminhar, quadros com tamanho diferente do esperado, com falha de verificação de integridade, com falha de autenticação ou com contador não crescente, contabilizando cada caso separadamente.
```

> RF12 faz fronteira com os requisitos de segurança da seção 4.3 (frente de
> criptografia). Aqui ele descreve o comportamento do gateway; lá, a
> primitiva. Alinhar a redação com o colega antes de colar.

## C. Subseção «Requisitos não funcionais da infraestrutura proposta»

**Parágrafo 1**, começa com «Os requisitos não funcionais da infraestrutura
proposta descrevem». Manter.

**RNF3.** Substituir:

```latex
    \item[RNF3.] A arquitetura deve manter separação clara entre a rede de campo, baseada em LoRa ponto a ponto, e a infraestrutura de aplicação, baseada em Wi-Fi e HTTP, de modo que a recepção de rádio nunca aguarde a rede.
```

**RNF1 a RNF8 restantes** mantidos. Acrescentar, depois de RNF8:

```latex
    \item[RNF9.] O quadro transmitido não deve exceder 51 bytes, limite do plano regional AU915 na taxa de dados mais lenta, de modo que possa ser transmitido em qualquer fator de espalhamento.

    \item[RNF10.] Os metadados de recepção registrados devem ter os mesmos campos e a mesma semântica das variáveis candidatas dos modelos de detecção, permitindo comparar a coleta própria com o conjunto de dados de referência sem transformação adicional.

    \item[RNF11.] O envio ao backend não deve bloquear a recepção de rádio: um quadro que chegue durante uma requisição HTTP em andamento deve ser recebido e registrado normalmente.
```

## D. Subseção NOVA «Rastreabilidade dos requisitos»

**Onde:** depois da lista de RNF, antes do título
`\section{Requisitos do Sistema de Detecção de Anomalias}`.

```latex
\subsection{Rastreabilidade dos requisitos da infraestrutura}
\label{subsec:rastreabilidade_infra}

A Tabela~\ref{tab:rastreabilidade_infra} relaciona cada requisito ao componente que o atende e à forma como foi verificado. Os detalhes de implementação estão no Capítulo~\ref{cap:desenvolvimento}. Das quatro suítes de teste do firmware, a de inicialização foi executada nas duas placas; as demais compilam e sua execução no hardware está pendente, o que a tabela indica. Três requisitos estão atendidos apenas em parte e são declarados como tal: o RF1, porque os dados de aplicação ainda são sintéticos; o RF6, cuja lógica foi testada mas cujo reenvio não foi exercitado em uma queda real de rede; e o RNF1, porque o nó ainda não entra em modo de baixo consumo entre transmissões.

\begin{table}[htb]
\centering
\caption{Rastreabilidade dos requisitos da infraestrutura}
\label{tab:rastreabilidade_infra}
\small
\begin{tabular}{lp{5,8cm}p{6,2cm}}
\hline
\textbf{Req.} & \textbf{Onde é atendido} & \textbf{Como foi verificado} \\
\hline
RF1  & Firmware do nó; 4 bytes de dados no quadro & Coletas de 23/08 e 24/09; dados sintéticos (parcial) \\
RF2  & Cabeçalho do quadro: identificador e contador & Coletas; suíte de teste do quadro (execução na placa pendente) \\
RF3  & Gateway: recepção no núcleo 1, envio HTTP no núcleo 0 & 857 quadros entregues em 24/09 \\
RF4  & Token no cabeçalho HTTP, comparação em tempo constante & Testes automatizados do backend \\
RF5  & Banco SQLite com os 12 campos e metadados de ingestão & Testes; conferência serial contra banco \\
RF6  & Fila e armazenamento temporário de 512 registros no gateway & Suíte de teste escrita, execução na placa pendente; não exercitado em campo (parcial) \\
RF7  & API de consulta e exportação em CSV & Ferramenta de análise; notebooks \\
RF8  & Registro serial sob exclusão mútua, anterior ao envio & Coleta de 23/08 sem backend \\
RF9  & Identificador de sessão: sorteio na inicialização mais contador de sessão & Sessão única identificada em 24/09; suíte de teste (execução pendente) \\
RF10 & Campo de origem por idade do registro na entrega & 857 quadros marcados como tempo real \\
RF11 & Sinal de vida a cada 30 s na serial e na API & Registro serial; envio à API pendente de gravação \\
RF12 & Verificação de tamanho, CRC, janela anti-replay e tag & Suíte de teste: quadro forjado não avança a janela (execução na placa pendente); 857 quadros autenticados em 24/09 \\
RNF1 & Potência de 5 dBm; nó sem modo de repouso & Parcial: repouso entre transmissões pendente \\
RNF2 & Recepção por interrupção; transmissão periódica & Coletas \\
RNF3 & Dois núcleos com fila de espera zero & 0 perdas em 857 quadros com backend ativo \\
RNF4 & Contrato único compartilhado pelos dois firmwares & Compilação; testes \\
RNF5 & Armazenamento temporário e espera exponencial de 1 a 30 s & Suíte de teste escrita; não exercitado em campo \\
RNF6 & 12 campos mais identificadores de gateway, sessão e instante UTC & Conferência serial contra banco \\
RNF7 & Adaptador de cifra com seleção em tempo de compilação & AES-GCM no ar; Ascon pendente \\
RNF8 & Mesmos campos das variáveis candidatas dos modelos & Análise das coletas \\
RNF9 & Quadro de 26 bytes; verificação em tempo de compilação & Compilação \\
RNF10 & Formatação byte a byte do registro & Conferência serial contra banco; suíte de teste (execução pendente) \\
RNF11 & Fila entre núcleos com espera zero & 0 perdas com backend ativo \\
\hline
\end{tabular}
\legend{Fonte: elaborado pelos autores (2026).}
\end{table}
```

## Rótulos e referências usados

| Nome | Tipo | Onde nasce |
|---|---|---|
| `subsec:rastreabilidade_infra`, `tab:rastreabilidade_infra` | novos | bloco D |
| `cap:desenvolvimento`, `cap:consideracoes` | existentes | Cap5, Cap6 |

## Por que cada mudança

- **Parágrafo 2:** "arquitetura LoRaWAN" e "atuadores" eram as afirmações
  erradas; a frase dos papéis colapsados é o que liga a especificação ao
  modelo de referência do Cap. 2.
- **Parágrafo 3:** "infraestrutura de nuvem" não é o que existe. A versão nova
  diz o que existe e por quê, e deixa a nuvem como extensão declarada.
- **RF8 a RF12 e RNF9 a RNF11:** a implementação já atende a tudo isso, e o
  texto não pedia. Sem requisito, o comportamento aparece no Cap. 5 sem
  justificativa. RF8 e RF10 são os que sustentam a distinção entre perda de
  rede e perda de rádio, central para o dataset.
- **Tabela de rastreabilidade:** responde à pergunta "o que foi cumprido" sem
  que a banca precise cruzar capítulos, e declara os três parciais em vez de
  escondê-los.
