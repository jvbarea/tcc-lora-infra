#include "serial_log.h"
#include <stdarg.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t s_mutex = NULL;

void serial_log_begin(unsigned long baud) {
    Serial.begin(baud);
    s_mutex = xSemaphoreCreateMutex();
}

static void locked_println(const char *s) {
    // Antes de begin() nao ha mutex; imprimir sem ele e melhor que perder.
    if (s_mutex == NULL) { Serial.println(s); return; }
    // Espera indefinida: a linha de dado e preciosa e a escrita e rapida.
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    Serial.println(s);
    xSemaphoreGive(s_mutex);
}

void serial_log_line(const char *line) { locked_println(line); }

void serial_log_diag(const char *fmt, ...) {
    char buf[256];
    buf[0] = '#'; buf[1] = ' ';
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + 2, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    locked_println(buf);
}
