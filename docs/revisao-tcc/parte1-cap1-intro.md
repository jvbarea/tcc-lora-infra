# Parte 1 · Cap1-Intro.tex · trechos para colar no Prism

Versão enxuta, combinada em 27/09/2026: a introdução diz **o que** e **por
quê**; o **como** fica nos capítulos 2 a 5.

**Convenção de localização:** seção, número do parágrafo dentro dela (só
parágrafos de texto) e as primeiras palavras do original entre « ». Sem
números de linha. Sem travessão.

O que NÃO muda: os três parágrafos de abertura do capítulo, os parágrafos 1 a
6 da Motivação, os itens de ML e de Ascon dos objetivos.

## 1. Seção «Motivação» · inserir após o parágrafo 6

O parágrafo 6 começa com «O padrão Ascon, por sua vez, foi selecionado». É o
último da seção. Inserir depois dele:

```latex
A avaliação dessas duas frentes exige dados de rede obtidos em condições controladas. Conjuntos de dados públicos registram a operação de redes reais, mas não permitem controlar as duas pontas do enlace nem reproduzir uma condição específica de operação. Por isso, o trabalho constrói também uma bancada própria de comunicação LoRa, sobre a qual a camada criptográfica e os modelos de detecção são avaliados.
```

## 2. Seção «Objetivos» · parágrafo 1

Começa com «O objetivo geral deste trabalho é implementar e avaliar». Trocar o
trecho «um sistema de comunicação baseado no protocolo LoRaWAN» por:

```latex
um sistema de comunicação LoRa ponto a ponto, tendo o LoRaWAN como modelo de referência,
```

## 3. Seção «Objetivos» · lista `itemize`

Inserir um item novo **antes** do atual primeiro item («Treinar e testar
modelos»):

```latex
    \item Construir e validar uma infraestrutura de comunicação LoRa ponto a ponto, composta por nó sensor, \textit{gateway} e \textit{backend}, que registre os metadados de recepção de cada quadro.
```

No item que começa com «Desenvolver o protótipo do sistema», trocar «as
camadas de comunicação (LoRaWAN), de detecção e criptografia» por:

```latex
as camadas de comunicação, de criptografia e de detecção
```

## 4. Seção «Justificativa» · parágrafo 1

Começa com «A relevância deste trabalho evidencia-se». Trocar «como o
protocolo de comunicação LoRaWAN, modelos de» por:

```latex
como a comunicação LoRa de longo alcance e baixo consumo, tendo o LoRaWAN como referência, modelos de
```

## 5. Seção «Organização do Trabalho»

**Parágrafo 2**, começa com «O Capítulo \ref{cap:conceitos} apresenta». Trocar
«são abordados o funcionamento do protocolo LoRaWAN e o paradigma» por:

```latex
são abordados a camada física LoRa, o funcionamento do protocolo LoRaWAN, adotado como modelo de referência, e o paradigma
```

**Parágrafo 3** (Cap. 3): sem alteração. Decidido em 27/09 que a bancada não
ganha subseção no Cap. 3.

**Parágrafo 5**, começa com «O Capítulo \ref{cap:desenvolvimento} é dedicado».
Trocar «a arquitetura montada, os testes realizados e a discussão dos
resultados obtidos.» por:

```latex
a arquitetura montada, a infraestrutura de comunicação implementada, os testes realizados e a discussão dos resultados obtidos, incluindo os resultados de operação do enlace.
```

## Divisão Cap. 3 × Cap. 5 para a infraestrutura (combinada)

| Cap. 3, Método | Cap. 5, Desenvolvimento |
|---|---|
| Hardware e por quê | Firmware do nó e do gateway |
| Parâmetros de rádio e justificativas | Quadro, contrato, backend, dashboard |
| Protocolo de coleta | Ordem real de integração, com datas |
| Como cada métrica é calculada | Os números medidos |
| Método de medição de energia | Medição executada, quando houver |

## Pendências

- `main.tex`: título, resumo e palavras-chave: decisão do grupo com o
  orientador.
- Nenhuma citação nova nesta parte.
