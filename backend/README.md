# backend — ingestão dos quadros

O gateway faz `POST /frames` (HTTP simples, token no header, rede local) e o
servidor persiste em SQLite. Ver `docs/decisoes/008-http-e-sqlite-no-backend.md`.

## Rodar (Windows, PowerShell)

```powershell
py -m venv backend\.venv
backend\.venv\Scripts\python -m pip install -e "backend[test]"   # ou: pip install fastapi "uvicorn[standard]" pydantic pytest httpx
cd backend
..\backend\.venv\Scripts\python -m pytest -q                     # testes
$env:LORA_API_TOKEN = "troque-me"
..\backend\.venv\Scripts\python -m uvicorn app.main:app --host 0.0.0.0 --port 8000
```

Banco: `LORA_DB` (padrão `lora.db` no diretório atual). Token: `LORA_API_TOKEN`
(padrão `dev-token` — só para desenvolvimento).

## Endpoints

| Método | Rota | Para quê |
|---|---|---|
| `GET` | `/health` | vivo + contagem de quadros |
| `POST` | `/frames` | um quadro ou uma lista; idempotente (reenvio é ignorado, não duplicado; só completa medida de tempo que faltava, contada em `filled`) |
| `GET` | `/frames?dev_id&session_id&gateway_id&limit&offset` | leitura para a frente de ML |
| `GET` | `/sessions` | resumo por sessão: quadros, faixa de `fcnt`, perdidos |

## Testar sem placa

```powershell
py tools\replay_csv.py data\baseline.csv --start 2026-08-23T17:03:13-03:00
```

Relê a coleta de referência e posta os 990 quadros. `GET /sessions` deve
mostrar 2 sessões (o `fcnt` volta de 308 para 0 no início do log) e 0 perdidos
na sessão longa — o mesmo resultado de `tools/analyze_log.py`.
