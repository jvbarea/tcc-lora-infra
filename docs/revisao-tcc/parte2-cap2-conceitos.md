# Parte 2 · Cap2-Conceitos.tex · trechos para colar no Prism

Escopo: seção 2.1. Uma subseção nova e correções em três subseções
existentes. As subseções 2.1.2 a 2.1.5 (arquitetura, ativação, transferência,
gerenciamento do LoRaWAN) ficam como estão.

**Convenção de localização:** cada alteração indica a subseção, o número do
parágrafo dentro dela (contando só parágrafos de texto, sem figuras e tabelas)
e as primeiras palavras do parágrafo original entre « ». Não há números de
linha.

**Ordem de colagem:** F (bibliografia) e E (siglas) primeiro; depois D, que
cria o rótulo `subsec:implicacoes_arquitetura`; depois B e A, que o
referenciam; C por último. Compilar duas vezes.

Sem travessão.

---

## A. Subseção 2.1.1 «LoRa e LoRaWAN: fundamentos e evolução do protocolo»

**Parágrafo 4**, começa com «A evolução do LoRaWAN também é um aspecto
importante». Termina com «provêm de redes nas versões 1.0.3 e 1.0.4.».
Acrescentar ao fim do parágrafo:

```latex
Essa família é adotada como modelo de referência: a implementação deste trabalho utiliza a camada física LoRa em um enlace ponto a ponto, e reproduz da especificação LoRaWAN 1.0.4 \cite{lorawan104} a estrutura de quadro e a semântica do contador de quadros, conforme discutido na Subseção~\ref{subsec:implicacoes_arquitetura}.
```

## B. Subseção NOVA «A camada física LoRa»

**Onde:** depois do último parágrafo da 2.1.1 (parágrafo 6, começa com «Assim,
compreender a distinção entre LoRa e LoRaWAN») e antes do título
`\subsection{Arquitetura da Rede}`.

```latex
\subsection{A camada física LoRa}
\label{subsec:camada_fisica_lora}

O LoRa é uma técnica de modulação proprietária da Semtech, baseada em espalhamento espectral por \textit{chirp} (\textit{Chirp Spread Spectrum}, CSS). Cada símbolo é um \textit{chirp}, um sinal cuja frequência varre linearmente toda a largura de banda do canal, e a informação é codificada no instante em que essa varredura se inicia. Como a energia do símbolo é distribuída por toda a banda durante um intervalo relativamente longo, o receptor consegue correlacionar o sinal recebido com o padrão esperado mesmo quando a potência do sinal está abaixo do piso de ruído. É essa propriedade que permite sensibilidades da ordem de $-130$~dBm e enlaces de quilômetros com potências de transmissão de poucas dezenas de miliwatts \cite{semtech2015sx1276}.

Três parâmetros definem o comportamento de um enlace LoRa. O fator de espalhamento (\textit{Spreading Factor}, SF), de 7 a 12, determina quantos \textit{chirps} compõem um símbolo ($2^{\mathrm{SF}}$): cada incremento de SF dobra a duração do símbolo, aumenta a sensibilidade do receptor em cerca de 2,5~dB e reduz a taxa de dados pela metade. A largura de banda (BW), tipicamente 125, 250 ou 500~kHz, define a velocidade da varredura: bandas mais largas transmitem mais rápido e são menos sensíveis. A taxa de codificação (\textit{Coding Rate}, CR), de 4/5 a 4/8, acrescenta redundância de correção de erros ao custo de mais bits transmitidos. A Tabela~\ref{tab:parametros_lora} resume o efeito de cada parâmetro. A combinação de SF e BW define a taxa de dados (\textit{data rate}), e o LoRaWAN numera essas combinações em índices DR0 a DR6, em que DR0 corresponde à combinação mais lenta e de maior alcance.

\begin{table}[htb]
\centering
\caption{Efeito dos parâmetros da modulação LoRa}
\label{tab:parametros_lora}
\begin{tabular}{llll}
\hline
\textbf{Parâmetro} & \textbf{Ao aumentar} & \textbf{Ganha} & \textbf{Perde} \\
\hline
SF (7 a 12)   & dobra o tempo de símbolo & sensibilidade, alcance & taxa de dados, energia por quadro \\
BW (125 a 500 kHz) & acelera a varredura & taxa de dados & sensibilidade \\
CR (4/5 a 4/8) & acrescenta redundância & robustez a erros & taxa útil \\
\hline
\end{tabular}
\legend{Fonte: elaborado a partir de \cite{semtech2015sx1276}.}
\end{table}

A consequência direta desses parâmetros é o tempo no ar (\textit{time on air}) de cada pacote, isto é, o intervalo durante o qual o transmissor ocupa o canal. O datasheet do transceptor \cite{semtech2015sx1276} fornece a fórmula: o tempo de símbolo é $T_s = 2^{\mathrm{SF}}/\mathrm{BW}$; o preâmbulo dura $T_{\mathrm{pre}} = (n_{\mathrm{pre}} + 4{,}25)\,T_s$, em que $n_{\mathrm{pre}}$ é o número de símbolos de preâmbulo programado; e o número de símbolos do payload é dado pela Equação~\ref{eq:npayload},

\begin{equation}
\label{eq:npayload}
n_{\mathrm{payload}} = 8 + \max\!\left( \left\lceil \frac{8\,\mathrm{PL} - 4\,\mathrm{SF} + 28 + 16\,\mathrm{CRC} - 20\,\mathrm{IH}}{4\,(\mathrm{SF} - 2\,\mathrm{DE})} \right\rceil (\mathrm{CR} + 4),\; 0 \right),
\end{equation}

\noindent em que PL é o número de bytes do payload, CRC vale 1 quando o código de verificação está habilitado, IH vale 1 quando o cabeçalho físico é omitido e DE vale 1 quando a otimização para baixas taxas (\textit{LowDataRateOptimize}) está ativa, o que o fabricante exige sempre que o tempo de símbolo ultrapassa 16~ms. O tempo no ar do pacote é $T_{\mathrm{pacote}} = T_{\mathrm{pre}} + n_{\mathrm{payload}}\,T_s$. Como $T_s$ dobra a cada incremento de SF, um mesmo pacote leva aproximadamente 25 vezes mais tempo no ar em SF12 do que em SF7. O tempo no ar determina a energia gasta por transmissão, a ocupação do canal e o tempo de exposição do quadro a interferência, e por isso é a grandeza que orienta a escolha dos parâmetros neste trabalho, apresentada no Capítulo~\ref{cap:desenvolvimento}.

O tamanho do payload é limitado em dois níveis. O campo de comprimento do pacote LoRa tem 8~bits, o que impõe o máximo físico de 255~bytes. Acima dele, os parâmetros regionais do LoRaWAN \cite{lorawan_rp002} limitam o payload de aplicação por taxa de dados, para conter o tempo no ar nas taxas mais lentas: no plano AU915, adotado no Brasil, o limite em DR0 é de 51~bytes. Um quadro que respeite esse limite pode ser transmitido em qualquer SF, inclusive nos de maior alcance.

Dois indicadores medidos pelo receptor a cada pacote descrevem a qualidade do enlace. O RSSI (\textit{Received Signal Strength Indicator}), em dBm, é a potência do sinal recebido, incluindo o ruído; valores mais próximos de zero indicam sinal mais forte. O SNR (\textit{Signal-to-Noise Ratio}), em dB, é a razão entre a potência do sinal e a do ruído; o LoRa opera com SNR negativo, até cerca de $-20$~dB em SF12, o que é justamente o que o espalhamento espectral torna possível. Em enlaces curtos e com sinal forte, o estimador de SNR do transceptor satura em torno de $+10$ a $+13$~dB e o valor deixa de variar, de modo que o SNR só se torna informativo à medida que o enlace se aproxima do seu limite de alcance. Esses dois indicadores, junto com o contador de quadros e o intervalo entre chegadas, são metadados de recepção: são produzidos pelo receptor e não dependem do conteúdo transmitido, o que os torna observáveis mesmo quando o payload é cifrado.

O LoRa opera em faixas de uso livre abaixo de 1~GHz, que variam por região. No Brasil, a ANATEL autoriza equipamentos de radiação restrita com modulação digital nas faixas de 902 a 907,5~MHz e de 915 a 928~MHz, sem necessidade de licença \cite{anatel_radiacao_restrita}. A essa segunda faixa corresponde o plano regional AU915 do LoRaWAN \cite{lorawan_rp002}, que define 64 canais de \textit{uplink} de 125~kHz, de 915,2 a 927,8~MHz com espaçamento de 200~kHz, mais oito canais de 500~kHz.

Por fim, é preciso registrar o que a camada física não oferece. O LoRa define apenas a modulação e a estrutura do pacote: preâmbulo, cabeçalho físico opcional, payload e um código de verificação (CRC) de 16~bits. Não há endereçamento, controle de acesso ao meio nem qualquer mecanismo de segurança. O CRC detecta erros de transmissão, mas pode ser recalculado por qualquer parte, e portanto não protege contra modificação, forja ou repetição de quadros. No LoRaWAN, essas funções são acrescentadas pela camada MAC, que define endereços, contadores e a proteção criptográfica do quadro com AES-128 no modo CTR para confidencialidade e AES-CMAC para o código de integridade \cite{lorawan104}. Em um enlace que utilize apenas a camada física LoRa, tudo o que está acima dela precisa ser fornecido pela aplicação. Essa constatação fundamenta a arquitetura adotada neste trabalho, discutida na Subseção~\ref{subsec:implicacoes_arquitetura}.
```

## C. Subseção 2.1.6 «LoRaWAN versus Wi-Fi no contexto do projeto»

**Título.** Substituir por:

```latex
\subsection{LoRa versus Wi-Fi no contexto do projeto}
```

**Parágrafo 1**, começa com «Embora LoRaWAN e Wi-Fi sejam tecnologias».
Trocar só o início: «Embora LoRaWAN e Wi-Fi sejam» → «Embora LoRa e Wi-Fi
sejam».

**Parágrafo 2**, começa com «O LoRaWAN foi pensado para aplicações de longo
alcance». Substituir o parágrafo inteiro:

```latex
O LoRa foi projetado para aplicações de longo alcance e baixo consumo, sendo adequado a dispositivos embarcados que operam com recursos limitados e transmitem pequenas quantidades de dados de forma periódica ou eventual. Essas características o tornam compatível com o cenário deste projeto, no qual o nó sensor precisa operar de forma eficiente, com comunicação sem fio e possibilidade de instalação afastada do ponto central da rede.
```

**Parágrafo 3**, começa com «O Wi-Fi, por outro lado». Manter.

**Parágrafo 4**, começa com «No contexto deste trabalho, a solução adotada
combina». Substituir o parágrafo inteiro:

```latex
No contexto deste trabalho, a solução adotada combina as duas tecnologias de forma complementar. O trecho entre o nó sensor e o \textit{gateway} utiliza LoRa em enlace ponto a ponto, preservando as vantagens de alcance e baixo consumo no nível embarcado. Já o trecho entre o \textit{gateway} e o servidor utiliza Wi-Fi, aproveitando sua integração mais simples com a infraestrutura de rede e com os serviços responsáveis por receber, armazenar e processar os dados coletados.
```

**Parágrafo 5**, começa com «Essa divisão permite separar dois problemas».
Trocar «a escolha conjunta de LoRaWAN e Wi-Fi» → «a escolha conjunta de LoRa
e Wi-Fi».

**Parágrafo 6**, começa com «Dessa forma, o uso de LoRaWAN no trecho
embarcado». Trocar «o uso de LoRaWAN no trecho embarcado» → «o uso de LoRa no
trecho embarcado».

## D. Subseção 2.1.7 «Implicações para a arquitetura proposta»

**Título.** Acrescentar o rótulo na linha seguinte ao título:

```latex
\subsection{Implicações para a arquitetura proposta}
\label{subsec:implicacoes_arquitetura}
```

**Parágrafo 1**, começa com «Os conceitos apresentados nas subseções
anteriores permitem situar». Substituir o parágrafo inteiro:

```latex
Os conceitos apresentados nas subseções anteriores permitem situar a arquitetura adotada neste trabalho. No projeto proposto, o nó sensor opera como dispositivo final, responsável pela coleta de dados do ambiente e pela transmissão dessas informações pela rede sem fio. Essa comunicação ocorre por um enlace LoRa ponto a ponto entre o nó e o \textit{gateway}, explorando as características de longo alcance e baixo consumo da camada física.
```

**Parágrafo 2**, começa com «O gateway exerce o papel de ponto de transição».
Manter.

**Parágrafo 3**, começa com «Essa divisão é importante porque separa». Manter.
**Inserir dois parágrafos novos logo depois dele:**

```latex
A opção pelo enlace ponto a ponto, em lugar de uma rede LoRaWAN completa, é uma decisão de projeto, e não apenas uma consequência do hardware disponível. Uma rede LoRaWAN exige \textit{gateway} multicanal e \textit{network server}, e sua camada MAC determina o uso de AES-128 para proteger todo quadro. Nesse contexto, a inserção de outra primitiva criptográfica seria redundante, e a comparação entre algoritmos perderia sentido. O enlace ponto a ponto, ao contrário, deixa a camada acima da física inteiramente sob controle da aplicação, o que abre o espaço de projeto no qual a escolha do algoritmo de criptografia autenticada pode ser feita e avaliada. Além disso, controlar as duas pontas do enlace permite conhecer o instante e o conteúdo de cada transmissão, condição necessária para rotular o que é operação normal e o que é anomalia.

O LoRaWAN permanece como modelo de referência. Os papéis de \textit{gateway}, \textit{network server} e \textit{application server}, separados na arquitetura da Figura~\ref{lorawan_architeture}, são aqui concentrados em um único dispositivo, o \textit{gateway}, que recebe, valida e encaminha os quadros. A estrutura do quadro transmitido reproduz a do PHYPayload da especificação 1.0.4: um cabeçalho em claro com identificador do dispositivo e contador de quadros, protegido por autenticação, seguido do payload cifrado e de um código de autenticação. O esquema de provisionamento equivale à ativação por personalização (ABP), com chave e identificador gravados no dispositivo e sem procedimento de ingresso. As diferenças em relação à especificação, e suas consequências, são discutidas no Capítulo~\ref{cap:desenvolvimento}.
```

**Parágrafo 4**, começa com «Entretanto, o uso do LoRaWAN por si só não
elimina». Substituir o parágrafo inteiro:

```latex
Como discutido na Subseção~\ref{subsec:camada_fisica_lora}, a camada física LoRa não oferece nenhum mecanismo de segurança, e em um enlace ponto a ponto não existe a camada MAC do LoRaWAN que os forneceria. A proteção do quadro contra leitura, modificação, forja e repetição precisa, portanto, ser fornecida pela própria aplicação. Ao mesmo tempo, a presença de dados trafegando entre o dispositivo embarcado, o \textit{gateway} e a infraestrutura de \textit{backend} exige que a proteção seja pensada para cada trecho, e não apenas para o enlace de rádio.
```

**Parágrafos 5 e 6**, começam com «Além disso, a própria dinâmica operacional»
e «Dessa forma, a arquitetura proposta neste trabalho não se limita». Manter.

---

## E. Lista de siglas · `main.tex`, bloco `\begin{siglas}`, ordem alfabética

```latex
  \item[ANATEL] Agência Nacional de Telecomunicações
  \item[BW] Bandwidth
  \item[CMAC] Cipher-based Message Authentication Code
  \item[CR] Coding Rate
  \item[CRC] Cyclic Redundancy Check
  \item[CSS] Chirp Spread Spectrum
  \item[CTR] Counter Mode
  \item[DR] Data Rate
  \item[MIC] Message Integrity Code
  \item[SF] Spreading Factor
```

## F. Bibliografia · `abntex2-modelo-references.bib`, verificadas em 27/09/2026

A entrada `semtech2015sx1276` já existe e é reutilizada. As duas abaixo são
novas.

```bibtex
@manual{lorawan_rp002,
    Author = {{LoRa Alliance}},
    Organization = {LoRa Alliance},
    Address = {Fremont, CA},
    Title = {{RP002-1.0.3} {LoRaWAN} Regional Parameters},
    Year = {2021},
    Note = {94 p. Secao 2.8.2, p. 47: plano de canais AU915-928 (64 canais de uplink de 125 kHz de 915,2 a 927,8 MHz, espacamento de 200 kHz; oito canais de 500 kHz). Secao 2.8.6, p. 50: payload maximo de aplicacao por data rate, N = 51 bytes em DR0},
    Url = {https://lora-alliance.org/wp-content/uploads/2021/05/RP002-1.0.3-FINAL-1.pdf},
    Urlaccessdate = {27 set. 2026}
}

@misc{anatel_radiacao_restrita,
    Author = {{Agência Nacional de Telecomunicações}},
    Title = {Ato n.\textsuperscript{o} 14.448, de 4 de dezembro de 2017. Requisitos técnicos e procedimentos para avaliação da conformidade de equipamentos de radiocomunicação de radiação restrita},
    Year = {2017},
    Address = {Brasília},
    Note = {Item 4.1.4, Tabela I: faixas de 902 a 907,5 MHz e de 915 a 928 MHz. Em vigor, com alteracoes pelos Atos 4.776/2020, 2.506/2020, 1.306/2021, 423/2022 e 14.158/2025},
    Url = {https://informacoes.anatel.gov.br/legislacao/atos-de-certificacao-de-produtos/2017/1139-ato-14448},
    Urlaccessdate = {27 set. 2026}
}
```

---

## Rótulos e referências usados

| Nome | Tipo | Onde nasce |
|---|---|---|
| `subsec:camada_fisica_lora` | novo | bloco B |
| `tab:parametros_lora`, `eq:npayload` | novos | bloco B |
| `subsec:implicacoes_arquitetura` | novo | bloco D |
| `lorawan_architeture` | existente | figura da 2.1.2 |
| `cap:desenvolvimento` | existente | Cap5 |
| `lorawan104`, `semtech2015sx1276` | existentes no `.bib` | |
| `lorawan_rp002`, `anatel_radiacao_restrita` | novos | bloco F |

## Por que cada mudança

- **Subseção nova:** única parte do texto que explica o que o rádio faz. Cada
  parágrafo é usado depois: SF/BW/CR fundamentam os parâmetros do Cap. 3;
  tempo no ar fundamenta energia e tamanho do quadro; limites de payload, o
  teto de 51; RSSI e SNR são as variáveis do modelo e a saturação explica um
  resultado do Cap. 5; a faixa e a ANATEL fundamentam os 916,8 MHz; o último
  parágrafo é a premissa da camada de segurança.
- **Tabela numérica de tempo no ar** (26 bytes, SF7 a SF12) fica para o Cap. 3,
  porque depende dos parâmetros escolhidos.
- **2.1.6 e 2.1.7:** "LoRaWAN" no trecho embarcado era a afirmação errada mais
  repetida; "atuadores" saiu porque não existem.
- **Parágrafos novos da 2.1.7:** o argumento do P2P (ADR-001, ADR-011), no
  lugar em que o texto já prometia relacionar o LoRaWAN à arquitetura. O
  antigo parágrafo 4 pressupunha o LoRaWAN em uso.
