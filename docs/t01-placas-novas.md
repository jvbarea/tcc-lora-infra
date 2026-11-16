# T0.1: placas novas, diagnóstico das antigas e enlace de volta

Roteiro para executar em um chat novo. Tudo o que o chat precisa saber está
aqui e nos arquivos citados; não depende da conversa anterior.

## Prompt para colar no chat novo

```
Leia tcc-lora-infra/docs/t01-placas-novas.md e me conduza por ele, passo a
passo, um de cada vez. Regras: os uploads, os testes na placa e o monitor
serial são meus; você compila, me dá o comando exato e interpreta o que eu
colar. Nunca imprima nem peça o conteúdo de node_keys.h, wifi_secrets.h ou
qualquer chave. Ao final, atualize a tabela de placas do CLAUDE.md dos dois
repositórios e o estado da tarefa T0.1 em docs/plano-monografia-defesa.md,
e me entregue um resumo com MAC, SER, papel e resultado de cada placa.
```

## Contexto (o que o chat novo precisa saber)

- Projeto: enlace LoRa P2P (916,8 MHz, SF7, 5 dBm em bancada) entre um nó e
  um gateway, ambos Heltec WiFi LoRa 32 V3; gateway envia ao backend FastAPI
  por Wi-Fi. Caminho de segurança padrão: Ascon-128a (biblioteca
  AsconSecure), envs `node_ascon` e `gateway_ascon`, selecionados quando se
  compila sem `-e`. Detalhes em `CLAUDE.md` e `docs/runbook-integracao.md`.
- Até 22/10 havia duas placas: A (`SER=0001`, MAC `B446D609AF70`, gateway) e
  B (`SER=` vazio, MAC `4815D409AF70`, nó, provisionada com chave Ascon na
  NVS). Em 22/10, num ensaio de energia com fonte de bancada e resistor
  shunt, a fonte foi a 1 A e a placa conectada parou de responder (3V3 em 0 V
  no USB, sem enumerar porta). O relato é contraditório: a placa que não
  respondia estava na porta da A, mas o João diz que só a B foi à bancada.
  **Estado real das duas: desconhecido. Descobrir é o primeiro passo.**
- Duas placas novas, idênticas, chegaram em 16/11. Nunca foram ligadas.
- O gateway não tem chave: basta gravar `gateway_ascon` com `node_keys.h` e
  `wifi_secrets.h` presentes. Um nó novo precisa de `firmware/provision`
  (gera chave na placa, imprime bloco) e de um bloco novo em `node_keys.h`.
  O nó B antigo, se vivo, já tem chave na NVS e o `node_keys.h` atual
  corresponde a ela.
- Ambiente: Windows, PowerShell, `py -m platformio` (não `pio`). Repositório:
  `C:\Users\joaob\OneDrive\Documentos\2026\TCC\tcc-lora-infra`, branch
  `ascon-e-medidas-de-tempo`.

## Regras de segurança física

- **Antena IPEX conectada antes de energizar**, sempre. Sem antena o PA do
  SX1262 degrada.
- Só USB nesta tarefa. Nada de fonte de bancada, nada de shunt.
- `pio run -t erase` apaga a chave do nó. Não usar. Gravar firmware por cima
  não apaga.
- Abrir o monitor serial reinicia a placa. Durante coleta, não monitorar o nó.

## Passo 1. Inventário: quem é quem

Uma placa por vez no USB, as outras desconectadas.

```powershell
py -m platformio device list
```

Anotar para cada placa: COM, campo `SER` do CP2102 (A tem `0001`, B tem
vazio; as novas podem ter qualquer coisa, inclusive vazio), e se enumerou.
Etiquetar fisicamente: `A`, `B`, `N1`, `N2`.

MAC de fábrica (sem gravar nada):

```powershell
py -m platformio pkg exec -p tool-esptoolpy -- esptool.py --port COMx read_mac
```

O esptool mostra os bytes na ordem inversa da que o firmware imprime
(`70:af:09:d6:46:b4` é a placa `B446D609AF70`). Anotar os dois formatos. O
firmware do nó imprime `efuse MAC: ...` no boot e o do gateway usa o MAC como
`gateway_id`; os dois confirmam a leitura do esptool mais adiante.
Se `read_mac` falhar com "Failed to connect", entrar em modo download: segurar
PRG, tocar RST, soltar PRG, repetir o comando.

**Diagnóstico das antigas.** Placa que não enumera nenhuma COM e não acende
LED nenhum: medir 3V3 contra GND com multímetro, USB conectado. 0 V é
regulador ou proteção de entrada queimados; a placa está perdida para o
projeto (não vale consertar com a banca em quatro semanas). Placa que enumera
mas não responde ao `read_mac` mesmo em modo download: tentar outro cabo e
outra porta USB antes de concluir.

Resultado deste passo: tabela com quatro linhas (A, B, N1, N2): COM, SER,
MAC, viva ou não.

## Passo 2. Bring-up das placas novas

Em cada placa nova, a suíte de bring-up (17 testes: chip, flash, MAC gravado,
pinos, TCXO, parâmetros de rádio). Ela **sobrescreve o firmware**, o que não
importa numa placa nova.

```powershell
py -m platformio test -d firmware/gateway --upload-port COMx -f test_board
```

Passa se: `17 Tests 0 Failures 0 Ignored`. Se o
executor ficar parado em `Testing...` (aconteceu em 07/10), Ctrl+C e abrir
`py -m platformio device monitor -p COMx -b 115200`: o firmware de teste já
está na placa e o resultado sai em uns 10 s.

Se a placa B antiga estiver viva, **não** rodar o `test_board` nela: ele
sobrescreve o firmware do nó. A chave na NVS sobrevive, mas não há motivo.

## Passo 3. Decidir os papéis

Recomendação, a confirmar com o que o passo 1 mostrar:

| Papel | Placa | Por quê |
|---|---|---|
| Gateway | N1 (nova) | Não tem chave, é só gravar; precisa de Wi-Fi estável e vai ficar ligada horas |
| Nó | B antiga, se viva | Já provisionada; evita gerar chave nova e trocar o `node_keys.h`. Se morta: N2, com provisionamento |
| Nó intruso da feira (T0.4) e teste de alcance | N2, ou a sobra | Não precisa de chave |
| Reserva | A antiga, se viva | |

Se a A antiga estiver viva, ela pode continuar como gateway e N1 vira reserva;
a tabela acima é para o caso mais provável (A morta).

## Passo 4. Gateway

1. Conferir que existem `firmware/gateway/src/net/wifi_secrets.h` e
   `firmware/gateway/src/node_keys.h` (não abrir nem imprimir; só `Test-Path`).
   O `BACKEND_URL` do `wifi_secrets.h` tem de apontar para o IP atual do
   notebook (`ipconfig`, adaptador do Wi-Fi). Se mudou, editar só essa linha.
2. Gravar e abrir o monitor:
   ```powershell
   py -m platformio run -d firmware/gateway -t upload --upload-port COMx
   py -m platformio device monitor -p COMx -b 115200
   ```
   Passa se: linha `# uplink iniciado gateway_id=<MAC>` (o MAC confirma qual
   placa é), `aead: ascon128a (AsconSecure)`, `no 1 registrado`, nenhum
   `AVISO: node_keys.h ausente`, e depois `wifi conectado` e `ntp
   sincronizado`.

## Passo 5. Nó

**Se for a B antiga (viva):** só gravar o firmware por cima; a chave está na
NVS.
```powershell
py -m platformio run -d firmware/node -t upload --upload-port COMy
```

**Se for uma placa nova:** três etapas, na ordem dos exemplos da biblioteca.
1. Teste da biblioteca numa placa só, sem rádio:
   ```powershell
   py -m platformio test -d firmware/node -f test_ascon_link --upload-port COMy
   ```
   Passa se: 14 testes PASSED (mesma observação sobre `Testing...` travado).
2. Provisionar (uma vez):
   ```powershell
   py -m platformio run -d firmware/provision -t upload --upload-port COMy
   py -m platformio device monitor -p COMy -b 115200
   ```
   A serial imprime o bloco entre marcas `--- 8< ---`. **Copiar o bloco
   direto para `firmware/gateway/src/node_keys.h`** (substituindo o bloco
   anterior, sem a linha `#define NODE_KEYS_EXAMPLE 1`). Não colar no chat.
   Abrir o monitor de novo reimprime a mesma chave: esperado.
3. Regravar o gateway (passo 4, item 2) para ele carregar a chave nova, e
   gravar o nó:
   ```powershell
   py -m platformio run -d firmware/node -t upload --upload-port COMy
   ```

Nó piscando duas vezes longas = sem chave na NVS (não provisionado).

## Passo 6. Enlace e backend

1. Backend, na pasta `backend/`:
   ```powershell
   .venv\Scripts\python -m uvicorn app.main:app --host 0.0.0.0 --port 8000
   ```
   Regra de firewall da porta 8000 já existe (`lora-backend`); se o
   `/health` não abrir do celular no mesmo Wi-Fi, ver seção 2 do runbook.
2. Gateway no monitor com gravação: `-f log2file`. Nó na bateria (powerbank),
   sem USB do computador.
3. Passa se: uma linha `{...}` a cada 5 s, `# vivo` com `replay 0, auth 0,
   crc 0`, `entregues` igual a `rx`, `ascon128a` no painel do dashboard
   (`http://localhost:8000/`).
4. Deixar 10 minutos. Depois:
   ```powershell
   py tools/analyze_log.py logs/<arquivo>.log --csv data/retomada-2026-11-xx.csv
   ```
   Esperado: perda 0, cadência 4999,99 ± 1 ms, RSSI estável.

## Passo 7. Registrar

- Tabela de placas do `CLAUDE.md` deste repositório e do
  `implementacao-tcc/CLAUDE.md`: MAC, SER, papel, estado, de cada uma das
  quatro. Marcar as mortas como tal, com a data.
- `docs/plano-monografia-defesa.md`: T0.1 concluída, com data e papéis.
- Se o nó mudou de placa: o `dev_id` continua 1 (o gateway confere no build).
  Anotar no `CLAUDE.md` que o `node_keys.h` foi trocado e quando.
- Avisar no chat da monografia: a frase do Cap. 5 sobre "duas placas" pode
  precisar virar "quatro, duas delas após o incidente de 22/10".

## Sintoma e causa

| Sintoma | Causa provável | Ação |
|---|---|---|
| Upload dá timeout | placa fora do modo download | segurar PRG, tocar RST, soltar PRG |
| Erro de acesso à COM | monitor aberto segurando a porta | fechar o monitor |
| `quadro versao N descartado` | nó e gateway em caminhos diferentes | gravar os dois sem `-e` |
| `REJEITADO ... tag invalida` em todo quadro | `node_keys.h` não corresponde à chave do nó | provisionar de novo ou recolocar o bloco certo |
| `wifi off` para sempre | rede em 5 GHz ou SSID errado | 2,4 GHz; conferir `wifi_secrets.h` |
| `wifi ok`, `falhas` sobe, `entregues` 0 | IP do backend errado ou firewall | `ipconfig`, `/health` pelo celular |
| OLED apagado | normal: o firmware atual não usa o OLED | nada |

## Critério de aceite da tarefa

Enlace Ascon no ar com nó e gateway definidos, 10 minutos sem perda, dados no
dashboard, tabela de placas atualizada nos dois `CLAUDE.md`, e o destino das
placas antigas registrado. Só depois disso: T0.4 (nó intruso) e teste de
alcance.
