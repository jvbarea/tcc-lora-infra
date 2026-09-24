#pragma once
// Escrita na serial protegida por mutex.
//
// A linha JSON (dado) sai do loop principal no nucleo 1; diagnosticos saem da
// tarefa de uplink no nucleo 0 e dos callbacks de evento do Wi-Fi. Sem
// serializacao, um "# wifi caiu" poderia cortar uma linha de dado ao meio — e
// o ETL perderia o quadro sem aviso. Toda escrita passa por aqui.
#include <Arduino.h>

void serial_log_begin(unsigned long baud);
void serial_log_line(const char *line);      // uma linha completa (sem '\n')
void serial_log_diag(const char *fmt, ...);  // prefixa "# " — nunca comeca com '{'
