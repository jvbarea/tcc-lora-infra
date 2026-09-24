# Runbook — sessão de integração: nó + gateway + servidor + Ascon

Passo a passo para o teste conjunto com a frente de criptografia. Cada passo
tem um **critério de passagem**; não avance sem ele. A ordem isola variáveis:
servidor sozinho → gateway sozinho → enlace → criptografia alternativa.

---

## 0. Na véspera (em casa)

- [ ] **Commit e push.** O colega precisa clonar `tcc-lora-infra` para colocar a
      biblioteca do Ascon em `firmware/libs/ASCON/`. Mande a ele o
      `firmware/libs/ASCON/README.md` hoje — tem o layout e a API esperada.
- [ ] **Rodar as suítes na placa A** (valida quadro v2, persistência do `fcnt` e
      a lógica do gateway no hardware real — nunca rodaram na placa ainda):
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
- [ ] **Gravar os dois firmwares atuais** e conferir em casa:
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
py -m platformio run -d firmware/gateway -t upload --upload-port COM6
py -m platformio device monitor -p COM6 -b 115200 -f log2file
```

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

## 5. Ascon (com o colega)

1. Biblioteca em `firmware/libs/ASCON/src/ASCON.h` + fontes.
2. **Só no gateway primeiro**, descomente `-D HAVE_ASCON` em
   `firmware/gateway/platformio.ini` e rode a suíte do quadro:
   ```powershell
   py -m platformio test -d firmware/gateway -f test_frame --upload-port COM6
   ```
   **Passa se:** `backend AEAD: ascon128a` e 14/14. Se não compilar por nome ou
   ordem de parâmetro diferente, o único lugar a adaptar é o bloco
   `#if defined(HAVE_ASCON)` de `lora_contract/src/aead.h` — duas funções.
3. Regrave o gateway com `HAVE_ASCON` e ligue o nó **ainda com AES**.
   **Esperado:** `AUTENTICACAO falhou` em todo quadro. Isso é o teste de que a
   tag é verificada — backends diferentes não se entendem. Registre.
4. Descomente `-D HAVE_ASCON` no nó, regrave, religue.
   **Passa se:** banners dos dois dizem `ascon128a`, linhas `{...}` voltam a
   sair, `auth 0` no heartbeat, `/sessions` com sessão nova subindo.
5. Mais **10 minutos** de coleta: é o par de comparação com o passo 4.

## 6. Ao final

- Feche os monitores (`Ctrl+C`) antes de desplugar — descarrega o `.log`.
- `py tools/analyze_log.py logs/<arquivo>.log --csv data/integracao-<data>.csv`
- Compare `/sessions` com a saída do ETL: têm que bater (quadros e perdidos).
- Guarde o `.csv` e o `lora.db` do backend.

## Sintoma → causa

| Sintoma | Causa provável | O que fazer |
|---|---|---|
| `wifi off` para sempre | hotspot em 5 GHz, ou SSID/senha errados | forçar 2,4 GHz; conferir `wifi_secrets.h` |
| `wifi ok ntp --` por mais de 1 min | hotspot sem internet | ligar dados móveis; a serial já está gravando |
| `wifi ok ntp ok`, `falhas` sobe, `entregues` 0 | firewall, IP errado, ou isolamento | teste do `/health` pelo celular; `ipconfig` |
| `quadro de 10 bytes descartado` | nó com firmware antigo (v1) | regravar o nó |
| `AUTENTICACAO falhou` em todo quadro | backends AEAD ou chaves diferentes entre nó e gateway | ligar `HAVE_ASCON` nos dois, ou em nenhum |
| `REPLAY rejeitado` em todo quadro | NVS do nó apagada enquanto o gateway lembrava o `fcnt` | reiniciar o gateway (janela em RAM); nunca apagar a NVS do nó em operação |
| nó diz `tx OK`, gateway não mostra `{` | antena, ou parâmetros de rádio divergentes | conferir antena; os dois compilam de `protocol.h` |
| linhas `{` saem, `/sessions` vazio | uplink parado (ver as três primeiras linhas) | o dado está na serial; `replay_csv.py` depois |
