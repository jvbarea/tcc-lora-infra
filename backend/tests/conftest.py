"""Isola os testes do banco de coleta.

`app.main` cria a aplicacao ao ser importado (e o que o `uvicorn app.main:app`
usa), e criar a aplicacao abre o banco apontado por LORA_DB, ou `lora.db` na
pasta atual. Rodar os testes de dentro de `backend/` abriria, entao, o banco
REAL da coleta e aplicaria a migracao nele. Este arquivo roda antes de qualquer
teste importar `app.main` e aponta LORA_DB para um arquivo temporario.
"""

import os
import tempfile

os.environ["LORA_DB"] = os.path.join(tempfile.mkdtemp(prefix="lora_test_"), "import.db")
