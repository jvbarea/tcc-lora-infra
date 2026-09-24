#pragma once
//
// Persistência do fcnt do nó através de reinícios.
//
// A invariante do nonce (frame.h) exige que (chave, dev_id, fcnt) NUNCA se
// repita. Um nó que reinicia e volta a fcnt=0 sob a mesma chave reusa nonce —
// catastrófico em GCM, quebra de confidencialidade no Ascon. E, sob a janela
// anti-replay do gateway (replay.h), teria todos os quadros rejeitados.
//
// Técnica (a mesma que dispositivos LoRaWAN usam para o FCnt): gravar na NVS
// um TETO, e no boot recomeçar exatamente dele. Invariante mantida:
//
//     teto gravado na NVS  >  todo fcnt já entregue por next()
//
// Gravar a cada quadro seriam ~17 mil escritas/dia na NVS. Em vez disso, o teto
// avança em blocos de FCNT_STORE_INTERVAL: a NVS só é escrita quando o contador
// alcança o teto (~540 escritas/dia a 5 s). Custo: após um reinício o contador
// salta até FCNT_STORE_INTERVAL posições — o gateway vê isso como buraco de
// fcnt (perda), NUNCA como replay nem como reuso de nonce. Documentar no ETL.
//
// Semântica importante: o fcnt é consumido por next() ANTES da transmissão. Se
// o TX falhar, o fcnt ainda assim está gasto — o nonce já foi usado na
// cifragem. Reusá-lo "porque não foi ao ar" seria reuso de nonce.

#include <Arduino.h>
#include <Preferences.h>

static constexpr uint32_t FCNT_STORE_INTERVAL = 32;

class FcntStore {
public:
    // Abre a NVS e devolve o primeiro fcnt seguro. No primeiro boot, 0.
    uint32_t begin(const char *ns = "lora", const char *key = "fcnt") {
        key_ = key;
        prefs_.begin(ns, false);
        const uint32_t stored = prefs_.isKey(key_) ? prefs_.getUInt(key_, 0) : 0;
        next_    = stored;
        ceiling_ = stored + FCNT_STORE_INTERVAL;
        prefs_.putUInt(key_, ceiling_);   // um reinício imediato também recomeça acima
        return next_;
    }

    // Entrega o próximo fcnt e o consome. Grava a NVS só ao cruzar o teto.
    uint32_t next() {
        if (next_ >= ceiling_) {
            ceiling_ += FCNT_STORE_INTERVAL;
            prefs_.putUInt(key_, ceiling_);
        }
        return next_++;
    }

    uint32_t peek() const { return next_; }
    uint32_t ceiling() const { return ceiling_; }

    // Só para testes e reprovisionamento: apaga o contador. NUNCA em operação
    // com a mesma chave — é exatamente o reuso de nonce que se quer evitar.
    void reset_for_tests() {
        prefs_.remove(key_);
        next_ = 0;
        ceiling_ = 0;
    }

    void end() { prefs_.end(); }

private:
    Preferences prefs_;
    const char *key_ = "fcnt";
    uint32_t next_ = 0;
    uint32_t ceiling_ = 0;
};
