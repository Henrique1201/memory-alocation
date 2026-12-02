#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Gera os graficos vetoriais (PDF) e PNG (150 dpi) dos experimentos.

Le experimentos/resultados/dados.csv e escreve em
experimentos/resultados/graficos/. Cada figura e produzida apenas se houver
dados reais para ela; caso contrario e ignorada com um aviso.
"""

import csv
import os
import re
import statistics
import sys
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIR_RES = os.path.join(RAIZ, "experimentos", "resultados")
DIR_GRAF = os.path.join(DIR_RES, "graficos")
CSV = os.path.join(DIR_RES, "dados.csv")

ORDEM_MEC = ["Contigua", "Encadeada", "FAT", "I-node"]
CORES = {"Contigua": "C0", "Encadeada": "C1", "FAT": "C2", "I-node": "C3"}
MARCADORES = {"Contigua": "o", "Encadeada": "s", "FAT": "^", "I-node": "D"}

# Metricas que devem ser lidas como numero.
NUMERICAS = {
    "ocupacao", "blocos_ocupados", "total_blocos", "arquivos", "falhas_total",
    "falhas_espaco", "falhas_frag", "falhas_outras", "buracos", "maior_buraco",
    "frag_interna", "frag_interna_media", "bytes_uteis", "bytes_alocados",
    "eficiencia", "ponteiros", "bytes_indiretos", "bytes_ponteiros",
    "bytes_metadados", "memoria", "memoria_diretorio", "espalh_medio",
    "espalh_max", "leituras", "leituras_total", "movidos", "criados",
}

ESCRITOS = []
IGNORADOS = []


def estilo():
    plt.rcParams.update({
        "font.family": "serif",
        "font.serif": ["Times New Roman", "Times", "Nimbus Roman",
                       "DejaVu Serif"],
        "mathtext.fontset": "stix",
        "font.size": 8,
        "axes.labelsize": 8,
        "axes.titlesize": 8,
        "xtick.labelsize": 8,
        "ytick.labelsize": 8,
        "legend.fontsize": 8,
        "axes.grid": True,
        "grid.alpha": 0.3,
        "grid.linewidth": 0.5,
        "lines.linewidth": 1.2,
        "lines.markersize": 3.5,
        "figure.dpi": 150,
        "savefig.bbox": "tight",
        "pdf.fonttype": 42,
        "ps.fonttype": 42,
    })


def carregar():
    rows = []
    with open(CSV, encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            for k in NUMERICAS:
                v = r.get(k, "")
                if v not in ("", None):
                    try:
                        r[k] = float(v)
                    except ValueError:
                        r[k] = None
                else:
                    r[k] = None
            for k in ("semente", "amostra"):
                try:
                    r[k] = int(r[k])
                except (TypeError, ValueError):
                    r[k] = None
            rows.append(r)
    return rows


def md(vals):
    vals = [v for v in vals if v is not None]
    if not vals:
        return None, None
    m = statistics.mean(vals)
    d = statistics.stdev(vals) if len(vals) > 1 else 0.0
    return m, d


def por_mec(rows, cenario, metrica):
    res = []
    for mec in ORDEM_MEC:
        vals = [r[metrica] for r in rows
                if r["cenario"] == cenario and r["mecanismo"] == mec]
        m, d = md(vals)
        if m is not None:
            res.append((mec, m, d, len(vals)))
    return res


def salvar(fig, nome):
    os.makedirs(DIR_GRAF, exist_ok=True)
    pdf = os.path.join(DIR_GRAF, nome + ".pdf")
    png = os.path.join(DIR_GRAF, nome + ".png")
    fig.savefig(pdf)
    fig.savefig(png, dpi=150)
    plt.close(fig)
    ESCRITOS.append((nome, pdf, png))


def ignorar(nome, motivo):
    IGNORADOS.append(nome)
    print(f"[graficos] aviso: figura '{nome}' ignorada: {motivo}")


def rotulo_painel(ax, txt):
    ax.text(0.01, 0.99, txt, transform=ax.transAxes, va="top", ha="left",
            fontsize=8, fontweight="bold")


# ---------------------------------------------------------------------------
# Figuras de barras simples (base)
# ---------------------------------------------------------------------------

def fig_barras(rows, metrica, ylabel, fator, nome, titulo_metrica):
    dados = por_mec(rows, "base", metrica)
    if not dados:
        ignorar(nome, "sem dados no experimento 'base'")
        return
    fig, ax = plt.subplots(figsize=(3.4, 2.8))
    xs = np.arange(len(dados))
    vals = [d[1] / fator for d in dados]
    errs = [d[2] / fator for d in dados]
    cores = [CORES[d[0]] for d in dados]
    ax.bar(xs, vals, yerr=errs, capsize=3, color=cores,
           edgecolor="black", linewidth=0.4,
           error_kw={"elinewidth": 0.8, "capthick": 0.8})
    ax.set_xticks(xs)
    ax.set_xticklabels([d[0] for d in dados])
    ax.set_ylabel(ylabel)
    ax.margins(x=0.08)
    if min(vals) >= 0:
        ax.set_ylim(bottom=0)
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# Figura 5: fragmentacao interna vs tamanho de bloco (P3_bloco)
# ---------------------------------------------------------------------------

def fig_frag_vs_bloco(rows):
    nome = "fig_frag_vs_bloco"
    rs = [r for r in rows if r["cenario"] == "P3_bloco"]
    if not rs:
        ignorar(nome, "sem dados em 'P3_bloco'")
        return
    fig, ax = plt.subplots(figsize=(3.5, 2.9))
    tem = False
    for mec in ORDEM_MEC:
        por_tb = defaultdict(list)
        for r in rs:
            if r["mecanismo"] != mec:
                continue
            m = re.search(r"tam_bloco=(\d+)", r["param"] or "")
            if not m or r["frag_interna"] is None:
                continue
            por_tb[int(m.group(1))].append(r["frag_interna"] / 1024.0)
        if not por_tb:
            continue
        xs = sorted(por_tb)
        ms, ds = zip(*[md(por_tb[x]) for x in xs])
        ax.errorbar(xs, ms, yerr=ds, marker=MARCADORES[mec], color=CORES[mec],
                    label=mec, capsize=2.5, elinewidth=0.8)
        tem = True
    if not tem:
        plt.close(fig)
        ignorar(nome, "sem valores de fragmentacao interna")
        return
    ax.set_xscale("log", base=2)
    ticks = set()
    for r in rs:
        m = re.search(r"tam_bloco=(\d+)", r["param"] or "")
        if m:
            ticks.add(int(m.group(1)))
    ticks = sorted(ticks)
    ax.set_xticks(ticks)
    ax.set_xticklabels([str(t) for t in ticks])
    ax.set_xlabel("Tamanho do bloco (bytes)")
    ax.set_ylabel("Fragmentação interna (KB)")
    ax.legend(loc="upper left", frameon=False)
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# Figura 6: leituras vs probabilidade de remocao (P4_leituras)
# ---------------------------------------------------------------------------

def fig_leituras(rows):
    nome = "fig_leituras_vs_remocao"
    rs = [r for r in rows if r["cenario"] == "P4_leituras"]
    if not rs:
        ignorar(nome, "sem dados em 'P4_leituras'")
        return
    fig, ax = plt.subplots(figsize=(3.5, 2.9))
    tem = False
    todos = []
    for mec in ORDEM_MEC:
        por_p = defaultdict(list)
        for r in rs:
            if r["mecanismo"] != mec:
                continue
            m = re.search(r"prob_remocao=([\d.]+)", r["param"] or "")
            if not m or r["leituras"] is None:
                continue
            por_p[float(m.group(1))].append(r["leituras"])
        if not por_p:
            continue
        xs = sorted(por_p)
        ms, ds = zip(*[md(por_p[x]) for x in xs])
        todos.extend(ms)
        ax.errorbar(xs, ms, yerr=ds, marker=MARCADORES[mec], color=CORES[mec],
                    label=mec, capsize=2.5, elinewidth=0.8)
        tem = True
    if not tem:
        plt.close(fig)
        ignorar(nome, "sem valores de leituras")
        return
    vals = [v for v in todos if v is not None and v > 0]
    if vals and max(vals) / min(vals) > 10:
        ax.set_yscale("log")
    ax.set_xlabel("Probabilidade de remoção")
    ax.set_ylabel("Leituras por acesso aleatório")
    ax.legend(loc="best", frameon=False)
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# Figura 7: limiar de fragmentacao externa (E_ocupacao)
# ---------------------------------------------------------------------------

def fig_frag_ext_ocupacao(rows):
    nome = "fig_frag_ext_ocupacao"
    rs = [r for r in rows if r["cenario"] == "E_ocupacao"]
    if not rs:
        ignorar(nome, "sem dados em 'E_ocupacao'")
        return
    contagem = defaultdict(lambda: [0, 0])  # t -> [frag, total]
    for r in rs:
        m = re.search(r"t=(\d+)", r["param"] or "")
        if not m:
            continue
        t = int(m.group(1))
        contagem[t][1] += 1
        if (r.get("resultado") or "").strip() == "frag":
            contagem[t][0] += 1
    if not contagem:
        ignorar(nome, "sem alvos de ocupacao validos")
        return
    xs = sorted(contagem)
    ys = [contagem[t][0] / contagem[t][1] if contagem[t][1] else 0.0
          for t in xs]
    fig, ax = plt.subplots(figsize=(3.5, 2.7))
    ax.step(xs, ys, where="mid", color="C0", linewidth=1.2)
    ax.plot(xs, ys, "o", color="C0", markersize=4)
    ax.set_xlabel("Ocupação alvo (%)")
    ax.set_ylabel("Fração de sementes\ncom falha por frag. externa")
    ax.set_ylim(-0.02, 1.02)
    ax.set_xticks(xs)
    if max(ys) == 0:
        ax.text(0.5, 0.5, "0 em todos os alvos", transform=ax.transAxes,
                ha="center", va="center", fontsize=8, color="0.35")
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# Figura 8: evolucao (E_evolucao)
# ---------------------------------------------------------------------------

def fig_evolucao(rows):
    nome = "fig_evolucao"
    rs = [r for r in rows if r["cenario"] == "E_evolucao"]
    if not rs:
        ignorar(nome, "sem dados em 'E_evolucao'")
        return
    por_semente = defaultdict(dict)
    for r in rs:
        if r["mecanismo"] != "Contigua":
            continue
        if r["semente"] is None or r["amostra"] is None:
            continue
        por_semente[r["semente"]][r["amostra"]] = r
    if not por_semente:
        ignorar(nome, "sem amostras validas")
        return
    amostras = sorted({a for d in por_semente.values() for a in d})

    def serie(chave):
        med, dev = [], []
        for a in amostras:
            vals = [d[a][chave] for d in por_semente.values()
                    if a in d and d[a][chave] is not None]
            m, s = md(vals)
            med.append(m if m is not None else np.nan)
            dev.append(s if s is not None else 0.0)
        return np.array(med, dtype=float), np.array(dev, dtype=float)

    frag_m, frag_d = serie("falhas_frag")
    ocup_m, ocup_d = serie("ocupacao")
    bur_m, bur_d = serie("maior_buraco")

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(3.5, 4.6),
                                   sharex=True,
                                   gridspec_kw={"height_ratios": [1.35, 1]})

    # Linhas individuais (frageis) + media com banda.
    for d in por_semente.values():
        xs = [a for a in amostras if a in d and d[a]["falhas_frag"] is not None]
        ys = [d[a]["falhas_frag"] for a in xs]
        ax1.plot(xs, ys, color="C0", alpha=0.22, linewidth=0.7)
    ax1.fill_between(amostras, frag_m - frag_d, frag_m + frag_d,
                     color="C0", alpha=0.20, linewidth=0)
    ax1.plot(amostras, frag_m, color="C0", marker="o", label="Falhas frag. (média)")
    ax1.set_ylabel("Falhas de frag. externa\nacumuladas")

    ax1b = ax1.twinx()
    ax1b.fill_between(amostras, ocup_m - ocup_d, ocup_m + ocup_d,
                      color="0.4", alpha=0.15, linewidth=0)
    ax1b.plot(amostras, ocup_m, color="0.25", linestyle="--",
              marker="s", markersize=2.5, label="Ocupação (média)")
    ax1b.set_ylabel("Ocupação (%)")
    ax1b.grid(False)

    ax2.fill_between(amostras, bur_m - bur_d, bur_m + bur_d,
                     color="C0", alpha=0.20, linewidth=0)
    ax2.plot(amostras, bur_m, color="C0", marker="o")
    ax2.set_ylabel("Maior buraco (blocos)")
    ax2.set_xlabel("Passo (remove + cria)")
    ax2.set_xticks(amostras[::5] if len(amostras) > 8 else amostras)

    rotulo_painel(ax1, "(a)")
    rotulo_painel(ax2, "(b)")
    fig.tight_layout()
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# Figura 9: politicas de alocacao contigua (P1_politicas)
# ---------------------------------------------------------------------------

def fig_politicas(rows):
    nome = "fig_politicas"
    rs = [r for r in rows if r["cenario"] == "P1_politicas"]
    if not rs:
        ignorar(nome, "sem dados em 'P1_politicas'")
        return
    politicas = ["first", "best", "worst"]
    comps = ["nao", "sim"]
    frag = defaultdict(list)
    ocup = defaultdict(list)
    for r in rs:
        m = re.search(r"politica=(\w+)\|compactacao=(\w+)", r["param"] or "")
        if not m:
            continue
        chave = (m.group(1), m.group(2))
        if r["falhas_frag"] is not None:
            frag[chave].append(r["falhas_frag"])
        if r["ocupacao"] is not None:
            ocup[chave].append(r["ocupacao"])
    chaves = [(p, c) for p in politicas for c in comps if (p, c) in frag]
    if not chaves:
        ignorar(nome, "sem combinacoes politica/compactacao")
        return

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(7.0, 2.8))
    xs = np.arange(len(politicas))
    largura = 0.36
    cores_comp = {"nao": "C0", "sim": "C3"}
    for j, comp in enumerate(comps):
        mf, df, mo, do = [], [], [], []
        for p in politicas:
            m, d = md(frag.get((p, comp), []))
            mf.append(m if m is not None else np.nan)
            df.append(d if d is not None else 0.0)
            m, d = md(ocup.get((p, comp), []))
            mo.append(m if m is not None else np.nan)
            do.append(d if d is not None else 0.0)
        desloc = (j - 0.5) * largura
        rot = "sem compactação" if comp == "nao" else "com compactação"
        ax1.bar(xs + desloc, mf, largura, yerr=df, capsize=2,
                color=cores_comp[comp], edgecolor="black", linewidth=0.4,
                error_kw={"elinewidth": 0.8, "capthick": 0.8}, label=rot)
        ax2.bar(xs + desloc, mo, largura, yerr=do, capsize=2,
                color=cores_comp[comp], edgecolor="black", linewidth=0.4,
                error_kw={"elinewidth": 0.8, "capthick": 0.8}, label=rot)

    for ax in (ax1, ax2):
        ax.set_xticks(xs)
        ax.set_xticklabels(politicas)
        ax.set_xlabel("Política")
        ax.set_ylim(bottom=0)
    ax1.set_ylabel("Falhas por frag. externa")
    ax2.set_ylabel("Ocupação (%)")
    rotulo_painel(ax1, "(a)")
    rotulo_painel(ax2, "(b)")
    ax1.legend(loc="upper left", frameon=False)
    fig.tight_layout()
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# Figura 10: ocupacao e overhead vs tamanho de bloco (A_tam_bloco)
# ---------------------------------------------------------------------------

def fig_tam_bloco(rows):
    nome = "fig_tam_bloco"
    rs = [r for r in rows if r["cenario"] == "A_tam_bloco"]
    if not rs:
        ignorar(nome, "sem dados em 'A_tam_bloco'")
        return
    tabela_ocup = defaultdict(list)
    tabela_ponteiro = defaultdict(list)
    for r in rs:
        m = re.search(r"tam_bloco=(\d+)", r["param"] or "")
        if not m:
            continue
        tb = int(m.group(1))
        if r["ocupacao"] is not None:
            tabela_ocup[(tb, r["mecanismo"])].append(r["ocupacao"])
        if r["ponteiros"] is not None:
            tabela_ponteiro[(tb, r["mecanismo"])].append(r["ponteiros"])
    if not tabela_ocup:
        ignorar(nome, "sem dados de ocupacao por tamanho de bloco")
        return
    tbs = sorted({k[0] for k in tabela_ocup})
    mecs = [m for m in ORDEM_MEC if any((tb, m) in tabela_ocup for tb in tbs)]
    if not mecs:
        ignorar(nome, "sem mecanismos")
        return

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(7.0, 2.8))
    xs = np.arange(len(tbs))
    largura = 0.8 / len(mecs)
    for j, mec in enumerate(mecs):
        desloc = (j - (len(mecs) - 1) / 2.0) * largura
        mo, do, mp, dp = [], [], [], []
        for tb in tbs:
            m, d = md(tabela_ocup.get((tb, mec), []))
            mo.append(m if m is not None else np.nan)
            do.append(d if d is not None else 0.0)
            m, d = md(tabela_ponteiro.get((tb, mec), []))
            mp.append((m / 1024.0) if m is not None else np.nan)
            dp.append((d / 1024.0) if d is not None else 0.0)
        ax1.bar(xs + desloc, mo, largura, yerr=do, capsize=2,
                color=CORES[mec], edgecolor="black", linewidth=0.4,
                error_kw={"elinewidth": 0.8, "capthick": 0.8}, label=mec)
        ax2.bar(xs + desloc, mp, largura, yerr=dp, capsize=2,
                color=CORES[mec], edgecolor="black", linewidth=0.4,
                error_kw={"elinewidth": 0.8, "capthick": 0.8}, label=mec)

    for ax in (ax1, ax2):
        ax.set_xticks(xs)
        ax.set_xticklabels([str(t) for t in tbs])
        ax.set_xlabel("Tamanho do bloco (bytes)")
        ax.set_ylim(bottom=0)
    ax1.set_ylabel("Ocupação (%)")
    ax2.set_ylabel("Overhead de localização (KB)")
    rotulo_painel(ax1, "(a)")
    rotulo_painel(ax2, "(b)")
    ax1.legend(loc="upper center", bbox_to_anchor=(1.05, 1.18), ncol=4,
               frameon=False)
    fig.tight_layout()
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def main():
    if not os.path.exists(CSV):
        print(f"[graficos] erro: {CSV} nao encontrado; rode o harness.py antes.",
              file=sys.stderr)
        return 1
    estilo()
    os.makedirs(DIR_GRAF, exist_ok=True)
    rows = carregar()
    print(f"[graficos] {len(rows)} registros lidos de {CSV}")

    # Figuras de barras do experimento base.
    fig_barras(rows, "ocupacao", "Ocupação do disco (%)", 1.0,
               "fig_ocupacao", "ocupacao")
    fig_barras(rows, "eficiencia", "Eficiência útil (%)", 1.0,
               "fig_eficiencia", "eficiencia")
    fig_barras(rows, "frag_interna", "Fragmentação interna (KB)", 1024.0,
               "fig_frag_interna", "frag_interna")

    # Overhead de localizacao com arquivos pequenos (P2_pequenos).
    dados = por_mec(rows, "P2_pequenos", "ponteiros")
    if not dados:
        ignorar("fig_overhead", "sem dados em 'P2_pequenos'")
    else:
        fig, ax = plt.subplots(figsize=(3.4, 2.8))
        xs = np.arange(len(dados))
        vals = [d[1] / 1024.0 for d in dados]
        errs = [d[2] / 1024.0 for d in dados]
        ax.bar(xs, vals, yerr=errs, capsize=3,
               color=[CORES[d[0]] for d in dados],
               edgecolor="black", linewidth=0.4,
               error_kw={"elinewidth": 0.8, "capthick": 0.8})
        ax.set_xticks(xs)
        ax.set_xticklabels([d[0] for d in dados])
        ax.set_ylabel("Overhead de localização (KB)")
        ax.set_ylim(bottom=0)
        salvar(fig, "fig_overhead")

    fig_frag_vs_bloco(rows)
    fig_leituras(rows)
    fig_frag_ext_ocupacao(rows)
    fig_evolucao(rows)
    fig_politicas(rows)
    fig_tam_bloco(rows)

    print("\n[graficos] figuras escritas:")
    for nome, pdf, png in ESCRITOS:
        print(f"  {nome:<24} PDF {os.path.getsize(pdf):>7} B   "
              f"PNG {os.path.getsize(png):>7} B")
    if IGNORADOS:
        print(f"[graficos] {len(IGNORADOS)} figura(s) ignorada(s) por falta de "
              f"dados: {', '.join(IGNORADOS)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
