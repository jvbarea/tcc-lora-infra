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
- Dados ficaram em `backend/lora.db` (gitignored) e no log serial em `logs/`.
  **Ainda não foi extraído CSV** dessa coleta — fazer:
  `py tools/analyze_log.py logs/device-monitor-260924-*.log --csv data/integracao-2026-09-24.csv`
  (o ETL ainda conta o salto como perda — ver pendência 1).

## Papéis das placas (voltaram ao inventário original)

| Placa | MAC | Papel | Observação |
|---|---|---|---|
| A | `B446D609AF70` | **gateway** | |
| B | `4815D409AF70` | **nó** | tem o `fcnt` persistido na NVS (teto ≥ 928). **O nó tem de continuar sendo esta placa** — trocar de placa com o mesmo `dev_id` e chave reusa nonce. |

Porta COM: mudou ao longo do dia; conferir com `py -m platformio device list`
(A tem `SER=0001`).

## Trabalho em andamento: dashboard (aprovado, implementação parcial)

Conceito aprovado pelo usuário: https://claude.ai/code/artifact/e430d58d-cf94-43e8-98ed-e06f064118b4
(tela única de desktop, tema claro, identidade Plex + verde `#0F7B5F`).
Arquivos de trabalho do desenho: `%TEMP%\claude\...\scratchpad\dash-concept\`
(Main.dc.html, canvas.json) — descartáveis; o conceito publicado basta.

### Feito nesta sessão (backend) — 12/12 testes passando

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

### NÃO feito (na ordem de execução prevista)

1. **`backend/app/static/index.html`** — o dashboard em si. **Não existe**; a
   rota `/` devolve erro até existir. Implementar seguindo o conceito: HTML +
   JS puro, **sem CDN** (o laboratório pode não ter internet; Google Fonts com
   fallback), gráficos em SVG gerado em JS, polling a cada 5 s em
   `/stats`, `/frames?session_id=…&limit=10000`, `/sessions`, `/heartbeat`;
   seletor de sessão e janela (15 min / 1 h / sessão); marcas de reinício nas
   séries; painéis Segurança e Uplink alimentados pelo `/heartbeat`.
2. **Testes novos** em `backend/tests/test_api.py`: `/sessions` com
   `skipped_reset`/`lost_rf` (caso 126→160), `/stats`, `/heartbeat` POST/GET,
   `/` devolvendo HTML.
3. **`tools/analyze_log.py`**: aplicar a mesma regra de `gaps.py` (hoje conta
   salto como perda). Manter só biblioteca padrão.
4. **Firmware do gateway — heartbeat HTTP**: postar em `/heartbeat` a cada
   30 s os mesmos contadores da linha `# vivo`. Plano: `uplink.h` ganha
   `uplink_set_link_counters(rx, replay, auth, crc)`; `main.cpp` chama isso no
   tick do heartbeat (precisa de um contador `rejected_crc`, hoje só há diag);
   `uplink.cpp` deriva a URL trocando o sufixo `/frames` de `BACKEND_URL` por
   `/heartbeat` e posta `HeartbeatIn`. Compilar; gravar é do usuário.
5. **Documentação**: adendo no ADR-008 (dashboard local-first, `/stats`,
   `/heartbeat`), `CLAUDE.md` (estrutura `backend/app/static`, `gaps.py`;
   comandos), `README.md` (dashboard em `/`, Swagger em `/docs`).
6. **Commit** — nunca houve. Tudo (11 entradas) continua fora do git.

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
- Firewall: regra `lora-backend` (TCP 8000, `Any`) está **ativa**; desligar com
  `netsh advfirewall firewall set rule name="lora-backend" new enable=no` (admin).

## Como retomar

```powershell
cd backend; .venv\Scripts\python -m pytest -q          # 12 passam
.venv\Scripts\python -m uvicorn app.main:app --port 8000
# http://localhost:8000/docs  -> Swagger com /stats e /heartbeat
# http://localhost:8000/stats -> agregados da ultima sessao (lora.db tem os dados de hoje)
```

Depois: item 1 da lista acima (o `index.html`).
