# Parte 3 · Cap3-Metodo.tex · trechos para colar no Prism

Escopo: seções 3.1 e 3.3 e uma subseção nova em 3.2. As subseções de ML
(3.2.1 a 3.2.4) e de criptografia (3.2.5 e toda a 3.4) ficam como estão.

**Convenção de localização:** subseção, número do parágrafo dentro dela (só
parágrafos de texto) e primeiras palavras do original entre « ».

**Ordem de colagem:** E, depois B e C. Sem citações novas nesta parte: as
entradas do bloco F (Heltec, SX1262) passam a ser usadas na Parte 5.

Sem travessão.

---

## A. Abertura do capítulo · sem alteração

Os dois parágrafos antes de 3.1 («Este capítulo apresenta o método» e
«Inicialmente, é apresentada a arquitetura») continuam válidos.

## B. Subseção 3.1.1 «Critérios adotados na decomposição arquitetural»

**Parágrafo 1**, começa com «A modularização da arquitetura foi orientada por
três critérios». Trocar «preservar as vantagens do uso de LoRaWAN no nível
embarcado» por:

```latex
preservar as vantagens do uso de LoRa no nível embarcado
```

## C. Subseção 3.1.2 «Modelagem das interações e do fluxo de dados»

**Parágrafo 1**, começa com «Para explicitar a dinâmica de funcionamento da
proposta». Trocar «a transmissão pela rede LoRaWAN» por:

```latex
a transmissão pelo enlace LoRa ponto a ponto
```

**Figura** `arch-2-uml.png` (rótulo `infra_arch_1`): conferir se algum
participante do diagrama se chama "LoRaWAN", "network server" ou "nuvem". Se
sim, a figura entra na Parte 7.

## D. DESCARTADO em 27/09

A subseção «Bancada experimental do enlace LoRa» não entra: era longa demais
para o Cap. 3. O essencial (tabela de parâmetros com justificativa e a
definição das métricas) vai para o Cap. 5, em versão curta, na Parte 5.

## E. Seção 3.3 «Atividades propostas para desenvolvimento e validação»

Reescrita como método (o que se faz e como se verifica), sem datas nem
estado: isso é Cap. 5. Mesmos títulos com o "propostas" removido.

**Título da seção.** Substituir por:

```latex
\section{Atividades de desenvolvimento e validação da infraestrutura}
```

**Parágrafo 1 da seção**, começa com «As atividades propostas nesta etapa do
trabalho foram organizadas». Substituir:

```latex
As atividades de desenvolvimento da infraestrutura foram organizadas em marcos com critério de aceite verificável, partindo da comunicação básica e avançando para a persistência e para a camada de segurança do enlace. Cada marco só é iniciado depois que o anterior foi validado nas duas placas, de modo a isolar a origem de cada falha. A Tabela~\ref{tab:marcos} apresenta os marcos e seus critérios de aceite; a cronologia e o estado de cada um são relatados no Capítulo~\ref{cap:desenvolvimento}.
```

**Subseção «Integração progressiva da infraestrutura», parágrafo 1**, começa
com «A primeira frente de atividade considera a integração». Substituir os
dois parágrafos da subseção por:

```latex
A integração segue a ordem das camadas físicas. Os três primeiros marcos estabelecem a cadeia de ferramentas, a inicialização do transceptor e o enlace ponta a ponta, com o \textit{gateway} registrando os metadados de recepção de cada quadro. Só então o \textit{gateway} ganha conexão Wi-Fi, sincronização de relógio e envio ao \textit{backend}, e o quadro em claro é substituído pelo quadro autenticado da Subseção~\ref{subsec:implicacoes_arquitetura}. Os marcos de sensores reais e de medição de energia são independentes dos demais: os metadados de recepção, que são as variáveis dos modelos, não dependem deles, e por isso puderam ser postergados sem bloquear as outras frentes.

\begin{table}[htb]
\centering
\caption{Marcos da infraestrutura e critérios de aceite}
\label{tab:marcos}
\small
\begin{tabular}{clp{8,4cm}}
\hline
\textbf{Marco} & \textbf{Objetivo} & \textbf{Critério de aceite} \\
\hline
1 & Cadeia de ferramentas & Gravação e execução nas duas placas \\
2 & Rádio & Transceptor inicializa com os parâmetros do enlace \\
3 & Enlace ponta a ponta & \textit{Gateway} registra RSSI e SNR de cada quadro \\
4 & Sensores reais & Temperatura e iluminância deixam de ser sintéticas \\
5 & Wi-Fi, HTTP e API & \textit{Backend} recebe e persiste os quadros \\
6 & Energia & Tabela de consumo por estado e energia por transmissão \\
7 & Segurança do enlace & Quadro autenticado com anti-replay no ar \\
\hline
\end{tabular}
\legend{Fonte: elaborado pelos autores (2026).}
\end{table}
```

**Subseção «Atividades propostas de validação».** Título:

```latex
\subsection{Atividades de validação}
```

Substituir os dois parágrafos («As atividades de validação previstas» e «Em
etapas posteriores») por:

```latex
Cada marco foi validado em três níveis. No primeiro, suítes de teste executadas na própria placa verificam a lógica pura sem depender do rádio: codificação e decodificação do quadro, rejeição de quadros forjados sem avanço da janela anti-replay, formatação byte a byte do registro JSON, classificação de sessões e persistência do contador. No segundo, o \textit{backend} tem testes automatizados que cobrem autenticação, rejeição de campos desconhecidos, idempotência do reenvio e a separação entre reinício e perda. No terceiro, coletas de pelo menos uma hora com as duas placas, com o nó alimentado por bateria e sem conexão serial, produzem as métricas do enlace definidas no Capítulo~\ref{cap:desenvolvimento}; o registro serial e o banco de dados são conferidos quadro a quadro ao fim de cada coleta.

A incorporação do Ascon à camada de cifra não exige nova validação da infraestrutura: o algoritmo entra por uma opção de compilação em um adaptador único, e as mesmas suítes e o mesmo protocolo de coleta se aplicam. A base persistida pelas coletas é o insumo da frente de aprendizado de máquina.
```

**Subseção «Relação com o cronograma do projeto».** Substituir os dois
parágrafos («A organização dessas atividades em etapas» e «Essa organização
permite») por:

```latex
A ordem dos marcos segue a dependência entre camadas, e não o calendário: o enlace precisa existir antes do \textit{backend}, e o \textit{backend} antes da camada de segurança, para que cada falha tenha uma única causa possível. O cronograma efetivamente realizado é apresentado no Capítulo~\ref{cap:desenvolvimento}.
```

---

## F. Bibliografia · verificadas em 27/09/2026, usadas na Parte 5 (Cap. 5)

```bibtex
@misc{heltec_wifi_lora_32_v3,
    Author = {{Heltec Automation}},
    Title = {{WiFi} {LoRa} 32 ({V3}): {ESP32-S3} + {SX1262} {LoRa} Node},
    Year = {2026},
    Howpublished = {Página do produto e documentação},
    Note = {Microcontrolador ESP32-S3FN8, transceptor SX1262, variantes de 433, 470 a 510, 863 a 870 e 902 a 928 MHz. Esquematico HTIT-WB32LA V3.2 e manual em https://wiki.heltec.org/docs/devices/open-source-hardware/esp32-series/lora-32/wifi-lora-32-v3/},
    Url = {https://heltec.org/project/wifi-lora-32-v3/},
    Urlaccessdate = {27 set. 2026}
}

@manual{semtech_sx1262,
    Author = {{Semtech Corporation}},
    Organization = {Semtech Corporation},
    Title = {{SX1261/SX1262} Datasheet},
    Edition = {Rev. de 7 abr. 2025},
    Year = {2025},
    Note = {Transceptor LoRa de 150 a 960 MHz, potencia de saida de ate +22 dBm, sensibilidade de ate -148 dBm. Documento disponivel na aba Documents da pagina do produto},
    Url = {https://www.semtech.com/products/wireless-rf/lora-connect/sx1262},
    Urlaccessdate = {27 set. 2026}
}
```

## Rótulos e referências usados

| Nome | Tipo | Onde nasce |
|---|---|---|
| `tab:marcos` | novo | bloco E |
| `subsec:camada_fisica_lora`, `subsec:implicacoes_arquitetura` | Parte 2 | Cap2 |
| `subsec:validacao-ascon` | existente | seção 3.4 |
| `cap:desenvolvimento` | existente | Cap5 |

## Por que cada mudança

- **3.3 como método:** marcos com critério de aceite e níveis de validação.
  Datas, estado e cronologia real vão para o Cap. 5, para não repetir.
