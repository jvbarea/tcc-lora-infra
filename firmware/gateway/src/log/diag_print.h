#pragma once
// Print que manda cada linha para serial_log_diag ("# " e mutex).
//
// Para bibliotecas que escrevem num Print qualquer, como a AsconSecure via
// asconSecureLogTo(). Sem isto, as linhas delas sairiam sem o '#' e fora do
// mutex, quebrando a convenção do log ('{' = dado, '#' = resto).
//
// Dois recursos para quem quer MEDIR uma chamada da biblioteca:
//   hold()/release() : enquanto retida, a linha completa fica guardada e só vai
//                      para a serial no release(). Assim o tempo da serial não
//                      entra no cronômetro de quem chamou.
//   on_line(hook)    : cada linha completa passa pelo hook antes de ser
//                      impressa (no release(), se estiver retida). É por onde
//                      se lê um número que a biblioteca só publica no log.
//
// Uma instância por núcleo: o buffer de linha não é protegido.
#include <Arduino.h>
#include <string.h>

#include "serial_log.h"

class DiagPrint : public Print {
public:
    typedef void (*line_hook_t)(const char *line);

    void on_line(line_hook_t hook) { hook_ = hook; }

    void hold() { held_ = true; }

    void release() {
        held_ = false;
        if (pending_len_ > 0) {
            deliver(pending_);
            pending_len_ = 0;
        }
    }

    size_t write(uint8_t c) override {
        if (c == '\r') return 1;
        if (c == '\n') {
            end_line();
            return 1;
        }
        if (len_ < sizeof(buf_) - 1) buf_[len_++] = (char)c;  // excesso é truncado
        return 1;
    }

    size_t write(const uint8_t *data, size_t n) override {
        for (size_t i = 0; i < n; i++) write(data[i]);
        return n;
    }

private:
    void end_line() {
        buf_[len_] = '\0';
        if (len_ > 0) {
            if (held_) {
                // Só há lugar para uma linha retida: se já houver outra, ela
                // sai agora (perde-se o adiamento, não a linha).
                if (pending_len_ > 0) deliver(pending_);
                memcpy(pending_, buf_, len_ + 1);
                pending_len_ = len_;
            } else {
                deliver(buf_);
            }
        }
        len_ = 0;
    }

    void deliver(const char *line) {
        if (hook_ != NULL) hook_(line);
        serial_log_diag("%s", line);
    }

    char        buf_[200];
    size_t      len_ = 0;
    char        pending_[200];
    size_t      pending_len_ = 0;
    bool        held_ = false;
    line_hook_t hook_ = NULL;
};
