"""Figuras de arquitetura da monografia, refeitas depois da revisão do
orientador de 01/12/2026:

- rmodp_pontos_de_vista.png: os cinco pontos de vista do RM-ODP e o que cada
  um vira neste trabalho (Cap. 3, §3.1).
- sequencia_fluxo_principal.png: diagrama de sequência com as interações
  numeradas, para o texto citar os números (Cap. 3, §3.1.2).
- arquitetura_especificada.png: blocos e o que trafega em cada ligação,
  inclusive as do módulo de detecção (Cap. 4, §4.1).

Uso: python fig_arquitetura_monografia.py [pasta de saída]
Saída padrão: C:/dev/monografia-tcc/barea/figuras
"""
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.patches import FancyArrowPatch, FancyBboxPatch  # noqa: E402

OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("C:/dev/monografia-tcc/barea/figuras")
CM = 1 / 2.54
DPI = 300
TINTA = "#1a1a1a"
TINTA2 = "#555b61"
BORDA = "#7d868f"
FUNDO = "#f1f4f6"
DESTAQUE = "#dfe7ee"
TRACO = (0, (4, 3))
NL = chr(10)          # quebra de linha dentro de um rótulo

plt.rcParams.update({"font.family": "Arial", "font.size": 9, "text.color": TINTA})


def linhas(*partes):
    return NL.join(partes)


def tela(larg_cm, alt_cm):
    """Eixo em centímetros, com a origem no canto inferior esquerdo."""
    fig = plt.figure(figsize=(larg_cm * CM, alt_cm * CM), dpi=DPI)
    ax = fig.add_axes([0, 0, 1, 1])
    ax.set_xlim(0, larg_cm)
    ax.set_ylim(0, alt_cm)
    ax.axis("off")
    return fig, ax


def caixa(ax, x, y, w, h, cor=FUNDO, borda=BORDA, raio=0.18, lw=0.9):
    ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle=f"round,pad=0,rounding_size={raio}",
                                facecolor=cor, edgecolor=borda, linewidth=lw))


def seta(ax, x1, y1, x2, y2, tracejada=False, lw=1.1, cor=TINTA):
    ax.add_patch(FancyArrowPatch((x1, y1), (x2, y2), arrowstyle="-|>", mutation_scale=9,
                                 linewidth=lw, color=cor, linestyle=TRACO if tracejada else "-",
                                 shrinkA=0, shrinkB=0))


def salvar(fig, nome):
    fig.savefig(OUT / nome, dpi=DPI, facecolor="white")
    plt.close(fig)
    print("ok", nome)


def rmodp():
    fig, ax = tela(16.0, 7.6)
    pontos = [
        ("Empresa", linhas("propósito, escopo", "e políticas"), linhas("objetivos e", "requisitos")),
        ("Informação", linhas("dados e seu", "significado"), linhas("quadro e doze", "campos do registro")),
        ("Computação", linhas("funções e", "interfaces"), linhas("blocos e sequência", "de interações")),
        ("Engenharia", linhas("mecanismos de", "distribuição"), linhas("enlace LoRa, fila", "e reenvio por HTTP")),
        ("Tecnologia", linhas("escolha das", "tecnologias"), linhas("placas, transceptor", "e bibliotecas")),
    ]
    w, vao = 2.9, 0.325
    for i, (nome, trata, aqui) in enumerate(pontos):
        x = 0.1 + i * (w + vao)
        caixa(ax, x, 4.9, w, 2.5, cor=DESTAQUE)
        ax.text(x + w / 2, 6.85, nome, ha="center", va="center", fontsize=10.5, fontweight="bold")
        ax.text(x + w / 2, 5.75, trata, ha="center", va="center", fontsize=8.6, color=TINTA2, linespacing=1.25)
        seta(ax, x + w / 2, 4.85, x + w / 2, 3.75, lw=0.9, cor=BORDA)
        caixa(ax, x, 2.15, w, 1.55, cor="white")
        ax.text(x + w / 2, 2.92, aqui, ha="center", va="center", fontsize=8.8, linespacing=1.25)
        seta(ax, x + w / 2, 2.1, x + w / 2, 1.3, lw=0.9, cor=BORDA)
    caixa(ax, 0.1, 0.25, 15.8, 1.0, cor=FUNDO)
    ax.text(8.0, 0.75, "Arquitetura do sistema", ha="center", va="center", fontsize=10.5, fontweight="bold")
    salvar(fig, "rmodp_pontos_de_vista.png")


def sequencia():
    fig, ax = tela(16.0, 10.4)
    atores = ["Nó sensor", "Gateway", "Backend (API)", "Persistência", linhas("Módulo de", "detecção")]
    xs = [1.5, 4.9, 8.3, 11.4, 14.4]
    topo, base = 9.5, 0.75
    fundo = dict(facecolor="white", edgecolor="none", pad=1.2)
    for x, nome in zip(xs, atores):
        for y in (topo, base - 0.35):
            caixa(ax, x - 1.25, y, 2.5, 0.75, cor=DESTAQUE)
            ax.text(x, y + 0.375, nome, ha="center", va="center", fontsize=9, fontweight="bold", linespacing=1.0)
        ax.plot([x, x], [base + 0.4, topo], color=BORDA, linewidth=0.9)

    def msg(n, i, j, y, texto, tracejada=False):
        seta(ax, xs[i], y, xs[j], y, tracejada)
        ax.text((xs[i] + xs[j]) / 2, y + 0.2, f"{n}. {texto}", ha="center", va="bottom", fontsize=8.7, bbox=fundo)

    def interna(n, i, y, texto):
        x = xs[i]
        ax.plot([x, x + 0.55, x + 0.55], [y + 0.32, y + 0.32, y], color=TINTA, linewidth=1.1)
        seta(ax, x + 0.55, y, x, y)
        ax.text(x + 0.72, y + 0.16, f"{n}. {texto}", ha="left", va="center", fontsize=8.7, linespacing=1.15,
                bbox=fundo)

    msg(1, 0, 1, 8.55, "Envia quadro por LoRa")
    interna(2, 1, 7.45, linhas("Registra o instante e", "os metadados"))
    interna(3, 1, 6.2, linhas("Autentica, decifra e", "confere o contador"))
    msg(4, 1, 2, 5.15, "Envia lote por HTTP")
    interna(5, 2, 4.05, linhas("Autentica o gateway", "e valida os campos"))
    msg(6, 2, 3, 3.0, "Persiste o registro")
    msg(7, 3, 4, 1.9, "Disponibiliza a base", tracejada=True)
    salvar(fig, "sequencia_fluxo_principal.png")


def arquitetura():
    fig, ax = tela(16.0, 9.2)

    def bloco(x, y, w, h, titulo, sub, cor=DESTAQUE):
        caixa(ax, x, y, w, h, cor=cor)
        ax.text(x + w / 2, y + h - 0.48, titulo, ha="center", va="center", fontsize=9.6, fontweight="bold")
        ax.text(x + w / 2, y + h / 2 - 0.3, sub, ha="center", va="center", fontsize=8.2, color=TINTA2, linespacing=1.2)

    def rotulo(x, y, forte, fraco, ha="center"):
        """Nome da ligação acima da seta e o que trafega abaixo dela."""
        ax.text(x, y + 0.14, forte, ha=ha, va="bottom", fontsize=8.3, fontweight="bold")
        ax.text(x, y - 0.2, fraco, ha=ha, va="top", fontsize=7.9, color=TINTA2, linespacing=1.2)

    # linha de cima: caminho do dado
    bloco(0.15, 6.3, 3.0, 1.9, "Nó sensor", linhas("ESP32-S3 e SX1262", "mede e transmite"))
    bloco(6.5, 6.3, 3.0, 1.9, "Gateway", linhas("ESP32-S3 e SX1262", "valida e registra"))
    bloco(12.85, 6.3, 3.0, 1.9, "Backend", linhas("API e banco de dados", "persiste e consulta"))
    seta(ax, 3.2, 7.25, 6.45, 7.25)
    rotulo(4.83, 7.25, "LoRa ponto a ponto", linhas("916,8 MHz, quadro de", "26 bytes cifrado e", "autenticado"))
    seta(ax, 9.55, 7.25, 12.8, 7.25)
    rotulo(11.18, 7.25, "Wi-Fi e HTTP", linhas("lotes em JSON,", "com token"))

    # linha de baixo: detecção
    bloco(6.3, 1.0, 3.4, 1.9, "Módulo de detecção", linhas("previsão do RSSI", "e limiar por canal"))
    bloco(0.15, 1.0, 3.0, 1.9, "Dataset público", linhas("tráfego de uma rede", "LoRaWAN real"), cor="white")
    seta(ax, 3.2, 1.95, 6.25, 1.95)
    rotulo(4.73, 1.95, "Arquivos do dataset", linhas("treino e avaliação", "do modelo"))
    # backend -> detecção (especificada)
    ax.plot([14.35, 14.35], [6.25, 1.95], color=TINTA, linewidth=1.1, linestyle=TRACO)
    seta(ax, 14.35, 1.95, 9.75, 1.95, tracejada=True)
    rotulo(12.05, 1.95, "Rotas de consulta da API", linhas("séries de RSSI, SNR,", "contador e intervalo"))
    # detecção -> gateway (especificada)
    seta(ax, 8.0, 2.95, 8.0, 6.25, tracejada=True)
    ax.text(8.25, 4.85, "Parâmetros do detector", ha="left", va="bottom", fontsize=8.3, fontweight="bold")
    ax.text(8.25, 4.75, linhas("coeficiente e limiar", "por canal"), ha="left", va="top", fontsize=7.9,
            color=TINTA2, linespacing=1.2)

    # legenda das linhas
    ax.plot([0.3, 1.3], [0.3, 0.3], color=TINTA, linewidth=1.1)
    ax.text(1.45, 0.3, "ligação implementada", va="center", fontsize=8.2, color=TINTA2)
    ax.plot([5.2, 6.2], [0.3, 0.3], color=TINTA, linewidth=1.1, linestyle=TRACO)
    ax.text(6.35, 0.3, "ligação especificada e não integrada neste trabalho", va="center", fontsize=8.2, color=TINTA2)
    salvar(fig, "arquitetura_especificada.png")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    rmodp()
    sequencia()
    arquitetura()
