# Runbook — sessão de integração: nó + gateway + servidor + Ascon

Passo a passo para o teste conjunto com a frente de criptografia. Cada passo
tem um **critério de passagem**; não avance sem ele. A ordem isola variáveis:
servidor sozinho → gateway sozinho → enlace → criptografia alternativa.

---

## 0. Na véspera (em casa)

- [ ] **Commit e push.** A biblioteca do Felipe já está em `firmware/libs/ASCON`
      e `firmware/libs/AsconSecure` (cópias sem modificação, ver `ORIGEM.md`).
- [x] **Rodar as suítes na placa do gateway** (quadro v2, persistência do `fcnt` e
      lógica do gateway). Feito em 17/11/2026 na N1: `test_frame` 14/14,
      `test_gateway` 16/16 (dois valores esperados do próprio teste corrigidos
      nessa data), `test_fcnt_store` 4/4. Para repetir:
      ```powershell
      py -m platformio test -d firmware/gateway --upload-port COM6
      ```
      Esperado: `test_board`, `test_fcnt_store`, `test_frame`, `test_gateway`
      todas PASSED. Depois **regrave o gateway** (a suíte sobrescreve o firmware).
- [ ] **Preparar a rede de amanhã** (seção 1) e escrever `wifi_secrets.h`.
- [ ] **Liberar a porta 8000** no firewall do Windows. Exige administrador — do
      terminal comum dá `Access is denied`. Este comando se auto-eleva (abre o UAC):
      ```powershell
      Start-Process powershell -Verb RunAs -ArgumentList '-NoProfile','-Command','New-NetFirewallRule -DisplayName "lora-backend" -Direction Inbound -Protocol TCP -LocalPort 8000 -Action Allow -Profile Any; pause'
      ```
      `-Profile Any` porque o Windows classifica o hotspot do celular como rede
      **Pública**; uma regra só para redes privadas não vale ali. Conferir:
      `Get-NetFirewallRule -DisplayName "lora-backend"` → `Enabled True`, `Profile Any`.
- [ ] **Gravar os dois firmwares do caminho AES** (`-e node` e `-e gateway`; sem
      `-e` o PlatformIO grava o Ascon) e conferir em casa:
      - nó (B, COM11): serial mostra `quadro: v2, 26 bytes no ar, aead aes128gcm`
        e `fcnt: recomeca em ...`;
      - gateway (A, COM6): `aead: aes128gcm`, `radio OK`, `escutando`, e linhas
        `{...}` a cada 5 s quando o nó estiver ligado.
- [ ] **Levar:** as duas placas **com antena**, dois cabos de dados, powerbank
      para o nó, carregador do notebook.

## 1. Rede — use o hotspot do celular

Wi-Fi de universidade costuma ter **portal cativo** (o ESP32 não consegue passar
por ele) e **isolamento entre clientes** (notebook e gateway não se enxergam).
Hotspot do celular resolve os dois. Duas condições:

- **2,4 GHz.** O ESP32-S3 não fala 5 GHz. Celulares novos abrem o hotspot em
  5 GHz por padrão — force 2,4 GHz nas opções do hotspot. Sintoma de errar:
  `wifi off` para sempre no heartbeat.
- **Dados móveis ligados.** O gateway precisa de NTP (internet) para carimbar
  `rx_ts_utc`; sem NTP o uplink segura tudo no backlog e não posta. A serial
  continua registrando — o dado não se perde — mas o servidor fica vazio.

Notebook e gateway no mesmo hotspot. IP do notebook: `ipconfig` → adaptador
Wi-Fi → IPv4. **Esse IP pode mudar a cada sessão do hotspot** — confira antes
de gravar o gateway.

`firmware/gateway/src/net/wifi_secrets.h`:

```c
#define WIFI_SSID      "<nome do hotspot>"
#define WIFI_PASS      "<senha>"
#define BACKEND_URL    "http://<ip-do-notebook>:8000/frames"
#define BACKEND_TOKEN  "dev-token"
```

## 2. Servidor (no notebook)

```powershell
cd backend
$env:LORA_API_TOKEN = "dev-token"
.venv\Scripts\python -m uvicorn app.main:app --host 0.0.0.0 --port 8000
```

**Passa se:** `http://localhost:8000/health` responde `{"status":"ok",...}` no
notebook **e** `http://<ip-do-notebook>:8000/health` responde **no navegador do
celular** (no mesmo hotspot). O teste do celular prova firewall e isolamento
sem tocar em placa nenhuma — se falhar aqui, não adianta ligar o gateway.

## 3. Gateway sozinho (placa A, USB no notebook)

```powershell
py -m platformio run -d firmware/gateway -e gateway -t upload --upload-port COM6
py -m platformio device monitor -p COM6 -b 115200 -f log2file
```

(`-e gateway` é o caminho AES, a referência desta etapa. O Ascon vem na seção 5.)

**Passa se**, em até ~30 s: `wifi conectado ip=...`, `ntp sincronizado`, e o
heartbeat com `wifi ok ntp ok`. (`-f log2file` já deixa a sessão inteira gravada.)

## 4. Enlace (liga o nó)

Nó na placa B, **no powerbank** — não no notebook. Abrir o monitor do nó reseta
a placa; com o `fcnt` persistido isso não corrompe mais o dataset (o contador
salta até 32 posições, que o gateway lê como buraco), mas não há motivo para
provocar.

**Passa se:**
- a serial do gateway mostra uma linha `{...}` a cada ~5 s;
- o heartbeat mostra `entregues` subindo e `replay 0, auth 0`;
- `http://localhost:8000/sessions` mostra a sessão com `frames` subindo e
  `lost 0`.

Deixe rodar **10 minutos** antes de mexer em qualquer coisa: é a coleta de
referência do enlace autenticado com AES-GCM, para comparar com o Ascon depois.

## 5. Ascon (biblioteca AsconSecure, ADR-013)

O caminho Ascon tem envs próprios e é o padrão: sem `-e`, o PlatformIO grava
`node_ascon` e `gateway_ascon`. Nó e gateway precisam estar no mesmo caminho. A
ordem abaixo é a dos exemplos da biblioteca: Provisionamento, Receptor, Emissor.

1. **Teste numa placa só, sem rádio** (placa B). Primeira execução da biblioteca
   no hardware:
   ```powershell
   py -m platformio test -d firmware/node -f test_ascon_link --upload-port COM11
   ```
   **Passa se:** 14 testes PASSED. Se a placa ainda não tem chave, o teste gera
   uma; o passo 2 só a reimprime.
   Se o executor ficar em `Testing...` sem mostrar nada (aconteceu em 07/10),
   cancele com Ctrl+C e abra `py -m platformio device monitor -p COM11 -b 115200`:
   o firmware de teste já está na placa e o resultado aparece em ~10 s,
   terminando em `14 Tests 0 Failures 0 Ignored`.
2. **Provisionar o nó** (placa B), uma vez:
   ```powershell
   py -m platformio run -d firmware/provision -t upload --upload-port COM11
   py -m platformio device monitor -p COM11 -b 115200
   ```
   **Passa se:** a serial imprime o bloco entre as marcas `--- 8< ---`
   (`#define NO_SENSOR 1`, `chaveNo`, `prefixoNo`). Abrir o monitor reinicia a
   placa e reimprime a MESMA chave: é o esperado. A chave aparece na serial: só
   em bancada, e não cole o bloco em chat nem em commit.
3. **Colar o bloco no gateway.** Copie `firmware/gateway/src/node_keys.h.example`
   para `node_keys.h`, apague a linha `#define NODE_KEYS_EXAMPLE 1` e troque o
   bloco de exemplo pelo impresso. O arquivo fica fora do git.
4. **Gravar o gateway** (placa A) e abrir o monitor:
   ```powershell
   py -m platformio run -d firmware/gateway -t upload --upload-port COM6
   py -m platformio device monitor -p COM6 -b 115200 -f log2file
   ```
   **Passa se:** `aead: ascon128a (AsconSecure)`, `no 1 registrado`, e nenhuma
   linha `AVISO: node_keys.h ausente`.
5. **Gravar o nó** (placa B) e passá-lo para a bateria:
   ```powershell
   py -m platformio run -d firmware/node -t upload --upload-port COM11
   ```
   **Passa se:** linhas `{...}` a cada 5 s no gateway, `replay 0, auth 0` no
   `# vivo`, uma linha `# asconSecure: decifra 4 B: ... ciclos` por quadro, e
   `ascon128a` no painel Segurança do dashboard.
6. Mais **10 minutos** de coleta: é o par de comparação com a coleta AES do
   passo 4. Confira depois que não há intervalos de 4996 ou 5004 ms nos quadros
   com `fcnt` múltiplo de 32 (era o atraso da gravação na flash).
7. **Teste da tag** (opcional, 2 minutos): renomeie `node_keys.h`, regrave o
   gateway (ele compila com as chaves de exemplo) e veja todo quadro sair como
   `REJEITADO ... tag invalida`, com `auth` subindo no `# vivo`. Volte o arquivo
   e regrave.

## 6. Ao final

- Feche os monitores (`Ctrl+C`) antes de desplugar — descarrega o `.log`.
- `py tools/analyze_log.py logs/<arquivo>.log --csv data/integracao-<data>.csv`
- Compare `/sessions` com a saída do ETL: têm que bater (quadros e perdidos).
- Se o gateway da coleta ainda não enviava as medidas de tempo (gravado antes
  de 08/10), elas estão só no log. Com a coleta parada, leve-as para o banco:
  `py tools/replay_csv.py data/<nome>.csv --session-prefix <boot, ex.: b89D9C53D>`.
  O esperado é `inseridos 0` e `completados` igual ao número de quadros.
- Guarde o `.csv` e o `lora.db` do backend.

## Sintoma → causa

| Sintoma | Causa provável | O que fazer |
|---|---|---|
| `wifi off` para sempre | hotspot em 5 GHz, ou SSID/senha errados | forçar 2,4 GHz; conferir `wifi_secrets.h` |
| `wifi ok ntp --` por mais de 1 min | hotspot sem internet | ligar dados móveis; a serial já está gravando |
| `wifi ok ntp ok`, `falhas` sobe, `entregues` 0 | firewall, IP errado, ou isolamento | teste do `/health` pelo celular; `ipconfig` |
| `quadro de 10 bytes descartado` | nó com firmware antigo (v1) | regravar o nó |
| `quadro versao N descartado` | nó e gateway em caminhos diferentes (AES × Ascon) | gravar os dois no mesmo caminho: ambos sem `-e` (Ascon) ou `-e node` e `-e gateway` (AES) |
| `REJEITADO ... tag invalida` em todo quadro (Ascon) | `node_keys.h` com o bloco errado, de exemplo, ou de antes de um novo provisionamento | regravar `firmware/provision` no nó (só reimprime) e colar o bloco de novo |
| `AVISO: node_keys.h ausente` no boot do gateway | o arquivo não existe; o build usou o `.example` | seção 5, passo 3 |
| nó pisca 2 vezes longas, nada no ar | nó sem chave: não provisionado, ou a flash foi apagada | seção 5, passo 2 |
| `AUTENTICACAO falhou` em todo quadro (AES) | chaves diferentes entre nó e gateway | os dois compilam de `protocol.h`: regravar os dois |
| `REPLAY rejeitado` em todo quadro (AES) | NVS do nó apagada enquanto o gateway lembrava o `fcnt` | reiniciar o gateway (janela em RAM); nunca apagar a NVS do nó em operação |
| nó diz `tx OK`, gateway não mostra `{` | antena, ou parâmetros de rádio divergentes | conferir antena; os dois compilam de `protocol.h` |
| linhas `{` saem, `/sessions` vazio | uplink parado (ver as três primeiras linhas) | o dado está na serial; `replay_csv.py` depois |
