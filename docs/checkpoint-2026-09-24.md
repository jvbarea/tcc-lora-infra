# Checkpoint — 24/09/2026, fim da sessão de integração

Estado exato para quem continuar (outra sessão, outro modelo). Leia junto com
`CLAUDE.md`, `docs/dossie-tcc.md` e `docs/runbook-integracao.md`.

## O que foi validado hoje, no ar

- **Marcos 5 e 7 fechados.** Nó (placa B, `4815D409AF70`) transmitindo o quadro
  v2 de 26 B com AES-128-GCM → gateway (placa A, `B446D609AF70`) autenticando,
  conferindo replay e postando via Wi-Fi (hotspot do celular, 2,4 GHz) na API no
  notebook → SQLite.
- **~1 h de coleta contínua**: sessão `b173D0019-s1`, fcnt 116 → 902, **754+
  quadros**, todos `source: live`, cadência **4999,99 ± 1,49 ms**, RSSI médio
  −37,2 dBm (−34…−42), SNR 11,75…13,75 (saturado). **Perda de RF: zero.**
- O `lost: 33` do `/sessions` era **salto por reinício do nó** (126 → 160 em
  14,7 s; 160 é múltiplo de 32), não perda. Registrado no `CLAUDE.md`.
- Achados de rede: o Windows classifica o hotspot como rede Pública (regra de
  firewall precisa de `-Profile Any`); `Access is denied` = terminal sem admin;
  o `cmd` não tem `Start-Process`; o IP do notebook no hotspot era
  `10.84.74.61` (muda por sessão — `Get-NetIPAddress`).
- **Relógio do notebook ~0,5 s atrasado** em relação ao NTP do gateway
  (`ingested_at` sai *antes* de `rx_ts_utc`). Não usar essa diferença como
  latência sem `w32tm /resync`.
- Dados em `backend/lora.db` (gitignored), no log `logs/device-monitor-260924-104129.log`
  e em **`data/integracao-2026-09-24.csv`** (857 quadros, conferido contra a API:
  mesmos fcnt, 0 campos divergentes). Métricas e correções em
  `analise/integracao-2026-09-24-metricas.txt`. A coleta final foi até fcnt 1005
  (71,5 min); o **degrau de RSSI ~11:01–11:15 foi a placa sendo manipulada**.

## Papéis das placas (voltaram ao inventário original)

| Placa | MAC | Papel | Observação |
|---|---|---|---|
| A | `B446D609AF70` | **gateway** | |
| B | `4815D409AF70` | **nó** | tem o `fcnt` persistido na NVS (teto ≥ 928). **O nó tem de continuar sendo esta placa** — trocar de placa com o mesmo `dev_id` e chave reusa nonce. |

Porta COM: mudou ao longo do dia; conferir com `py -m platformio device list`
(A tem `SER=0001`).

## Dashboard (aprovado e implementado)

Conceito aprovado pelo usuário: https://claude.ai/code/artifact/e430d58d-cf94-43e8-98ed-e06f064118b4
(tela única de desktop, tema claro, identidade Plex + verde `#0F7B5F`).
Arquivos de trabalho do desenho: `%TEMP%\claude\...\scratchpad\dash-concept\`
(Main.dc.html, canvas.json) — descartáveis; o conceito publicado basta.

### Backend (primeira parte)

- `backend/app/gaps.py` (**novo**): `classify_gaps()` separa **salto por
  reinício** (fcnt novo múltiplo de 32 **e** intervalo < 75 % do esperado para
  perda) de **perda de RF**. Mede a cadência só entre quadros consecutivos.
- `backend/app/db.py`: `sessions()` ganhou `skipped_reset`, `lost_rf`,
  `period_ms` (mantém `lost` por compatibilidade); novos `stats()`,
  `latest_session()`, `list_frames(since_ms, newest_first)`; tabela
  **`heartbeats`** + `insert_heartbeat()` / `latest_heartbeat()`.
- `backend/app/schemas.py`: descrições nos campos (Swagger) + **`HeartbeatIn`**.
- `backend/app/main.py`: tags e descrições no OpenAPI; **`GET /stats`**
  (sessão mais recente por padrão, `window_minutes` opcional, `per_rf_pct`,
  `last_age_s`); **`POST /heartbeat`** (token) e **`GET /heartbeat`**;
  **`GET /`** serve `app/static/index.html`.

### Concluído depois do checkpoint (mesmo dia, 24/09)

1. **Dashboard** `backend/app/static/index.html` — servido em `/`. HTML + JS puro,
   sem CDN (Google Fonts com fallback), SVG gerado em JS, polling de 5 s com carga
   incremental (`since_ms`), janela 15 min / 1 h / sessão, seletor de sessão,
   crosshair sincronizado nos três gráficos, marcas de reinício (âmbar) e perda de
   RF (vermelho), painéis Segurança/Uplink a partir do `/heartbeat`.
2. **Testes**: backend 18/18 (novos: `/`, `/stats`, `/heartbeat`, separação
   reinício × perda com o caso real 126→160, `since_ms`/`newest_first`).
3. **`tools/analyze_log.py`** importa `backend/app/gaps.py` — uma regra só. Coleta
   de 24/09: perda de RF 0, cadência 4999,98 ± 1,56; baseline de 23/08 inalterado.
4. **Heartbeat HTTP no gateway**: contador `rejected_crc` novo; `uplink_note_link()`
   no tick de 30 s; `POST /heartbeat` na tarefa de uplink (URL derivada de
   `BACKEND_URL`; não depende de NTP; sem retry). Compila — **não gravado**.
5. Documentação: ADR-008, `CLAUDE.md`, `README.md`.

**Pendente disso:** gravar o gateway novo e ver o painel Segurança preencher;
commit destes arquivos.

## Outras pendências abertas (anteriores a hoje)

- Ascon: colega ainda não entregou a biblioteca; `firmware/libs/ASCON/README.md`
  tem layout e API esperada; `-D HAVE_ASCON` comentado nos três `platformio.ini`.
- Medição de energia (Marco 6): firmware e protocolo prontos, nunca medido.
- Suítes `test_frame`, `test_gateway`, `test_fcnt_store` **nunca rodaram na
  placa** (só compilam).
- Latência: decisão de método em aberto — discutido que AES × Ascon difere em
  µs (só computação; mesmo tempo no ar), então osciloscópio + carimbos de µs
  no firmware; round-trip exige downlink. Usuário quer os três braços
  (sem cripto / AES / Ascon) e o round-trip. Nada implementado.
- Teste de alcance (~4 km em SP): só plausível com SF12 + 21 dBm + antena alta;
  exige variante de `protocol.h` separada da bancada (o teste
  `test_tx_power_is_bench_safe` falha de propósito acima de 5 dBm).
- `GET /time` para tirar a dependência de NTP: proposto, não implementado.
- Firewall: regra `lora-backend` (TCP 8000, `Any`) existe e está **desligada**;
  religar para a próxima sessão com o gateway:
  `netsh advfirewall firewall set rule name="lora-backend" new enable=yes` (admin).

## Como retomar

```powershell
cd backend; .venv\Scripts\python -m pytest -q          # 18 passam
.venv\Scripts\python -m uvicorn app.main:app --port 8000
# http://localhost:8000/      -> dashboard
# http://localhost:8000/docs  -> Swagger com /stats e /heartbeat
# http://localhost:8000/stats -> agregados da ultima sessao (lora.db tem os dados de hoje)
```

Próximo com placas: gravar o gateway novo (heartbeat HTTP) e ver o painel
Segurança do dashboard preencher. Sem placas: latência (decisão de método) ou
a variante de alcance do `protocol.h`.
