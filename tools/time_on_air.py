"""Tempo no ar de um pacote LoRa, pela formula do datasheet Semtech.

Referencia: SX1276/77/78/79 Datasheet, Rev. 5 (ago/2016), secao 4.1.1.7
"Time on air", p. 31. A formula e a mesma no SX1262 para SF7 a SF12; o valor
para o nosso quadro (26 B, SF7) confere com o que o RadioLib calcula na placa
(61,7 ms) e com o tempo medido do transmit() (69 ms, que inclui processamento).

    Ts        = 2^SF / BW
    Tpreamble = (n_preamble + 4,25) * Ts
    n_payload = 8 + max( ceil( (8*PL - 4*SF + 28 + 16*CRC - 20*IH) / (4*(SF - 2*DE)) ) * (CR + 4), 0 )
    Tpayload  = n_payload * Ts
    Tpacket   = Tpreamble + Tpayload

Parametros padrao = os do enlace (firmware/libs/lora_contract/src/protocol.h):
BW 125 kHz, CR 4/5, preambulo 8, cabecalho explicito, CRC ligado. O
LowDataRateOptimize (DE) e obrigatorio quando Ts > 16 ms, ou seja, SF11 e SF12
em BW 125 kHz; o script liga automaticamente.

Uso:
    py tools/time_on_air.py                 # tabela: 10/26/42/51/255 B x SF7..12
    py tools/time_on_air.py --pl 26 --sf 7  # um caso, passo a passo
"""

from __future__ import annotations

import argparse
import math

BW_HZ = 125_000
CR = 1          # 1 = 4/5 ... 4 = 4/8
N_PREAMBLE = 8
CRC = 1         # CRC do payload ligado
IH = 0          # cabecalho explicito


def ldro(sf: int, bw_hz: int = BW_HZ) -> int:
    """DE = 1 quando o simbolo passa de 16 ms (datasheet, p. 31)."""
    return 1 if (2 ** sf) / bw_hz > 0.016 else 0


def time_on_air(pl: int, sf: int, *, bw_hz: int = BW_HZ, cr: int = CR,
                n_preamble: int = N_PREAMBLE, crc: int = CRC, ih: int = IH,
                de: int | None = None) -> dict:
    if de is None:
        de = ldro(sf, bw_hz)
    ts = (2 ** sf) / bw_hz
    t_pre = (n_preamble + 4.25) * ts
    num = 8 * pl - 4 * sf + 28 + 16 * crc - 20 * ih
    den = 4 * (sf - 2 * de)
    n_payload = 8 + max(math.ceil(num / den) * (cr + 4), 0)
    t_payload = n_payload * ts
    return {"pl": pl, "sf": sf, "de": de, "ts_ms": ts * 1e3, "t_pre_ms": t_pre * 1e3,
            "num": num, "den": den, "n_payload": n_payload,
            "t_payload_ms": t_payload * 1e3, "t_packet_ms": (t_pre + t_payload) * 1e3}


def explain(r: dict) -> None:
    print(f"PL = {r['pl']} bytes, SF{r['sf']}, BW {BW_HZ/1e3:.0f} kHz, CR 4/{CR+4}, "
          f"preambulo {N_PREAMBLE}, CRC {CRC}, IH {IH}, DE {r['de']}")
    print(f"  Ts        = 2^{r['sf']} / {BW_HZ}            = {r['ts_ms']:.3f} ms")
    print(f"  Tpreamble = ({N_PREAMBLE} + 4,25) * Ts             = {r['t_pre_ms']:.3f} ms")
    print(f"  numerador = 8*{r['pl']} - 4*{r['sf']} + 28 + 16*{CRC} - 20*{IH} = {r['num']}")
    print(f"  denominad.= 4*({r['sf']} - 2*{r['de']})               = {r['den']}")
    print(f"  n_payload = 8 + ceil({r['num']}/{r['den']}) * ({CR}+4)   = {r['n_payload']} simbolos")
    print(f"  Tpayload  = {r['n_payload']} * Ts                  = {r['t_payload_ms']:.3f} ms")
    print(f"  Tpacket   = Tpreamble + Tpayload       = {r['t_packet_ms']:.3f} ms")


def table(pls=(10, 26, 42, 51, 255), sfs=range(7, 13)) -> None:
    labels = {10: "v1 claro", 26: "v2 ATUAL", 42: "v2+nonce", 51: "teto DR0", 255: "max fisico"}
    print("SF  " + "".join(f"{f'{pl} B':>13}" for pl in pls))
    print("    " + "".join(f"{labels.get(pl, ''):>13}" for pl in pls))
    for sf in sfs:
        row = "".join(f"{time_on_air(pl, sf)['t_packet_ms']:>10.1f} ms" for pl in pls)
        print(f"{sf:<4}{row}   DE={ldro(sf)}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pl", type=int, help="bytes de payload (1 a 255)")
    ap.add_argument("--sf", type=int, help="spreading factor (7 a 12)")
    a = ap.parse_args()
    if a.pl is not None and a.sf is not None:
        explain(time_on_air(a.pl, a.sf))
    else:
        table()
