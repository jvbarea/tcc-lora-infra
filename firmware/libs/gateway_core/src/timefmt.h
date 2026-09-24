#pragma once
//
// Epoch em milissegundos -> ISO-8601 em UTC: "2026-09-23T14:05:07.123+00:00".
//
// Sempre UTC com offset explicito. O backend guarda a string como veio, e o
// notebook a le sem ambiguidade de fuso. Puro; testado em tests/test_gateway.

#include <Arduino.h>
#include <stdio.h>
#include <time.h>

inline bool timefmt_iso8601_utc(int64_t epoch_ms, char *out, size_t n) {
    if (epoch_ms < 0 || out == NULL || n == 0) return false;

    const time_t secs = (time_t)(epoch_ms / 1000);
    const int    ms   = (int)(epoch_ms % 1000);

    struct tm tmv;
    if (gmtime_r(&secs, &tmv) == NULL) return false;

    const int w = snprintf(out, n, "%04d-%02d-%02dT%02d:%02d:%02d.%03d+00:00",
                           tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                           tmv.tm_hour, tmv.tm_min, tmv.tm_sec, ms);
    return w > 0 && (size_t)w < n;
}
