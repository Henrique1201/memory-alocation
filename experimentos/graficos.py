#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Gera o conjunto de figuras para publicacao (PDF vetorial + PNG 200 dpi).

Le experimentos/resultados/dados.csv e escreve em
experimentos/resultados/graficos/. Cada figura so e produzida se houver dados
reais para ela; caso contrario e ignorada com um aviso.

Convencoes:
  * serif 9 pt, grid alpha 0.3, sem titulos (a legenda do artigo carrega);
  * cores fixas por mecanismo em TODAS as figuras:
        Contigua = C0 (azul), Encadeada = C1 (laranja),
        FAT      = C2 (verde), I-node    = C3 (vermelho);
  * larguras de impressao: coluna simples ~8.5 cm, largura total ~17.5 cm.
"""

import csv
import os
import re
import statistics
import sys
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
from matplotlib.patches import Rectangle
import matplotlib.pyplot as plt
import numpy as np

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIR_RES = os.path.join(RAIZ, "experimentos", "resultados")
DIR_GRAF = os.path.join(DIR_RES, "graficos")
CSV = os.path.join(DIR_RES, "dados.csv")

ORDEM_MEC = ["Contigua", "Encadeada", "FAT", "I-node"]
CORES = {"Contigua": "C0", "Encadeada": "C1", "FAT": "C2", "I-node": "C3"}
MARCADORES = {"Contigua": "o", "Encadeada": "s", "FAT": "^", "I-node": "D"}
# Larguras fisicas em polegadas (1 cm = 0,3937 in).
LARG_SIMPLES = 8.5 / 2.54       # ~3.35 in
LARG_TOTAL = 17.5 / 2.54        # ~6.89 in

NUMERICAS = {
    "ocupacao", "blocos_ocupados", "total_blocos", "arquivos", "falhas_total",
    "falhas_espaco", "falhas_frag", "falhas_outras", "buracos", "maior_buraco",
    "frag_interna", "frag_interna_media", "bytes_uteis", "bytes_alocados",
    "eficiencia", "ponteiros", "bytes_indiretos", "bytes_ponteiros",
    "bytes_metadados", "memoria", "memoria_diretorio", "espalh_medio",
    "espalh_max", "leituras", "leituras_total", "movidos", "criados",
    "livres_mapa",
}

ESCRITOS = []
IGNORADOS = []


# ---------------------------------------------------------------------------
# Estilo e leitura
# ---------------------------------------------------------------------------

def estilo():
    plt.rcParams.update({
        "font.family": "serif",
        "font.serif": ["Nimbus Roman", "Times New Roman", "DejaVu Serif"],
        "mathtext.fontset": "stix",
        "font.size": 9,
        "axes.labelsize": 9,
        "axes.titlesize": 9,
        "legend.fontsize": 8,
        "xtick.labelsize": 8,
        "ytick.labelsize": 8,
        "axes.grid": True,
        "grid.alpha": 0.3,
        "grid.linewidth": 0.5,
        "lines.linewidth": 1.2,
        "lines.markersize": 3.5,
        "figure.dpi": 200,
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


def _param(valor, chave):
    m = re.search(rf"{chave}=([\d.]+)", valor or "")
    return float(m.group(1)) if m else None


def salvar(fig, nome):
    os.makedirs(DIR_GRAF, exist_ok=True)
    pdf = os.path.join(DIR_GRAF, nome + ".pdf")
    png = os.path.join(DIR_GRAF, nome + ".png")
    fig.savefig(pdf, bbox_inches="tight")
    fig.savefig(png, dpi=200, bbox_inches="tight")
    plt.close(fig)
    ESCRITOS.append((nome, pdf, png))


def ignorar(nome, motivo):
    IGNORADOS.append(nome)
    print(f"[graficos] aviso: figura '{nome}' ignorada: {motivo}")


def rotulo_painel(ax, txt):
    ax.text(0.015, 0.985, txt, transform=ax.transAxes, va="top", ha="left",
            fontsize=9, fontweight="bold")


def legenda_mecanismos(fig, mecs, ncol=None, y=-0.02):
    handles = [Rectangle((0, 0), 1, 1, color=CORES[m]) for m in mecs]
    ncol = ncol or len(mecs)
    fig.legend(handles, mecs, loc="lower center", bbox_to_anchor=(0.5, y),
               ncol=ncol, frameon=False, handlelength=1.2,
               columnspacing=1.2, handletextpad=0.5)


# ---------------------------------------------------------------------------
# 1. fig_principal - comparativo geral (base)
# ---------------------------------------------------------------------------

def fig_principal(rows):
    nome = "fig_principal"
    base = [r for r in rows if r["cenario"] == "base"]
    if not base:
        ignorar(nome, "sem dados no experimento 'base'")
        return

    paineis = [
        ("ocupacao", "Ocupação do disco (%)", 1.0),
        ("eficiencia", "Eficiência útil (%)", 1.0),
        ("frag_interna", "Fragmentação interna (KB)", 1024.0),
        ("ponteiros", "Overhead de localização (KB)", 1024.0),
    ]
    fig, axes = plt.subplots(2, 2, figsize=(LARG_TOTAL, 5.0))
    for ax, (metric, ylabel, fator), letra in zip(
            axes.ravel(), paineis, "abcd"):
        vals, errs = [], []
        for mec in ORDEM_MEC:
            m, d = md([r[metric] for r in base if r["mecanismo"] == mec])
            vals.append((m or 0.0) / fator)
            errs.append((d or 0.0) / fator)
        xs = np.arange(len(ORDEM_MEC))
        ax.bar(xs, vals, yerr=errs, capsize=2.5,
               color=[CORES[m] for m in ORDEM_MEC], edgecolor="black",
               linewidth=0.4,
               error_kw={"elinewidth": 0.8, "capthick": 0.8})
        ax.set_xticks(xs)
        ax.set_xticklabels(ORDEM_MEC)
        ax.set_ylabel(ylabel)
        ax.set_ylim(bottom=0)
        ax.margins(x=0.08)
        rotulo_painel(ax, f"({letra})")
    fig.tight_layout()
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 2. fig_espalhamento - media e maximo de trechos por arquivo (base)
# ---------------------------------------------------------------------------

def fig_espalhamento(rows):
    nome = "fig_espalhamento"
    base = [r for r in rows if r["cenario"] == "base"]
    if not base:
        ignorar(nome, "sem dados no experimento 'base'")
        return
    fig, ax = plt.subplots(figsize=(LARG_SIMPLES, 2.7))
    grupos = [("espalh_medio", "Média"), ("espalh_max", "Máximo")]
    largura = 0.18
    xs = np.arange(len(grupos))
    for j, mec in enumerate(ORDEM_MEC):
        vals, errs = [], []
        for metric, _ in grupos:
            m, d = md([r[metric] for r in base if r["mecanismo"] == mec])
            vals.append(m or 0.0)
            errs.append(d or 0.0)
        desloc = (j - (len(ORDEM_MEC) - 1) / 2.0) * largura
        ax.bar(xs + desloc, vals, largura, yerr=errs, capsize=2,
               color=CORES[mec], edgecolor="black", linewidth=0.4,
               error_kw={"elinewidth": 0.7, "capthick": 0.7})
    ax.set_xticks(xs)
    ax.set_xticklabels([g[1] for g in grupos])
    ax.set_ylabel("Trechos contíguos por arquivo")
    ax.set_ylim(bottom=0)
    legenda_mecanismos(fig, ORDEM_MEC, ncol=2, y=-0.22)
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 3. fig_leituras - leituras vs probabilidade de remocao (P4_leituras)
# ---------------------------------------------------------------------------

def fig_leituras(rows):
    nome = "fig_leituras"
    rs = [r for r in rows if r["cenario"] == "P4_leituras"]
    if not rs:
        ignorar(nome, "sem dados em 'P4_leituras'")
        return
    fig, ax = plt.subplots(figsize=(LARG_SIMPLES, 2.9))
    houve = False
    for mec in ORDEM_MEC:
        por_p = defaultdict(list)
        for r in rs:
            if r["mecanismo"] != mec:
                continue
            p = _param(r["param"], "prob_remocao")
            if p is not None and r["leituras"] is not None:
                por_p[p].append(r["leituras"])
        if not por_p:
            continue
        xs = sorted(por_p)
        ms, ds = zip(*[md(por_p[x]) for x in xs])
        ax.errorbar(xs, ms, yerr=ds, marker=MARCADORES[mec],
                    color=CORES[mec], label=mec, capsize=2.5,
                    elinewidth=0.8)
        houve = True
    if not houve:
        plt.close(fig)
        ignorar(nome, "sem valores de leituras")
        return
    ax.set_yscale("log")
    ax.set_xlabel("Probabilidade de remoção")
    ax.set_ylabel("Leituras por acesso aleatório\n(escala log)")
    ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.20), ncol=2,
              frameon=False)
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 4. fig_frag_vs_bloco - fragmentacao interna vs tamanho de bloco (P3_bloco)
# ---------------------------------------------------------------------------

def fig_frag_vs_bloco(rows):
    nome = "fig_frag_vs_bloco"
    rs = [r for r in rows if r["cenario"] == "P3_bloco"]
    if not rs:
        ignorar(nome, "sem dados em 'P3_bloco'")
        return
    fig, ax = plt.subplots(figsize=(LARG_SIMPLES, 2.9))
    houve = False
    ticks = set()
    for mec in ORDEM_MEC:
        por_tb = defaultdict(list)
        for r in rs:
            if r["mecanismo"] != mec:
                continue
            tb = _param(r["param"], "tam_bloco")
            if tb is None or r["frag_interna"] is None:
                continue
            ticks.add(int(tb))
            por_tb[int(tb)].append(r["frag_interna"] / 1024.0)
        if not por_tb:
            continue
        xs = sorted(por_tb)
        ms, ds = zip(*[md(por_tb[x]) for x in xs])
        ax.errorbar(xs, ms, yerr=ds, marker=MARCADORES[mec],
                    color=CORES[mec], label=mec, capsize=2.5,
                    elinewidth=0.8)
        houve = True
    if not houve:
        plt.close(fig)
        ignorar(nome, "sem valores de fragmentacao interna")
        return
    ax.set_xscale("log", base=2)
    ax.set_xticks(sorted(ticks))
    ax.set_xticklabels([str(t) for t in sorted(ticks)])
    ax.set_xlabel("Tamanho do bloco (bytes)")
    ax.set_ylabel("Fragmentação interna (KB)")
    ax.legend(loc="upper left", frameon=False)
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 5. fig_overhead_pequenos - overhead com arquivos pequenos (P2_pequenos)
# ---------------------------------------------------------------------------

def fig_overhead_pequenos(rows):
    nome = "fig_overhead_pequenos"
    rs = [r for r in rows if r["cenario"] == "P2_pequenos"]
    if not rs:
        ignorar(nome, "sem dados em 'P2_pequenos'")
        return
    fig, ax = plt.subplots(figsize=(LARG_SIMPLES, 2.7))
    grupos = [("ponteiros", "Ponteiros"), ("bytes_indiretos", "Blocos indiretos")]
    largura = 0.18
    xs = np.arange(len(grupos))
    for j, mec in enumerate(ORDEM_MEC):
        vals, errs = [], []
        for metric, _ in grupos:
            m, d = md([r[metric] for r in rs if r["mecanismo"] == mec])
            vals.append((m or 0.0) / 1024.0)
            errs.append((d or 0.0) / 1024.0)
        desloc = (j - (len(ORDEM_MEC) - 1) / 2.0) * largura
        ax.bar(xs + desloc, vals, largura, yerr=errs, capsize=2,
               color=CORES[mec], edgecolor="black", linewidth=0.4,
               error_kw={"elinewidth": 0.7, "capthick": 0.7})
    ax.set_xticks(xs)
    ax.set_xticklabels([g[1] for g in grupos])
    ax.set_ylabel("Espaço em disco para\nlocalizar blocos (KB)")
    ax.set_ylim(bottom=0)
    ax.text(0.98, 0.95, "blocos indiretos = 0 em todos",
            transform=ax.transAxes, ha="right", va="top", fontsize=7.5,
            color="0.35")
    legenda_mecanismos(fig, ORDEM_MEC, ncol=2, y=-0.22)
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 6. fig_evolucao - E_evolucao2 (onset e evolucao das falhas)
# ---------------------------------------------------------------------------

def fig_evolucao(rows):
    nome = "fig_evolucao"
    rs = [r for r in rows if r["cenario"] == "E_evolucao2"]
    if not rs:
        ignorar(nome, "sem dados em 'E_evolucao2'")
        return

    grupos = defaultdict(dict)  # (g, semente) -> {amostra: row}
    for r in rs:
        g = _param(r["param"], "g")
        if g is None or r["semente"] is None or r["amostra"] is None:
            continue
        grupos[(g, r["semente"])][r["amostra"]] = r
    if not grupos:
        ignorar(nome, "sem amostras validas")
        return

    gs = sorted({k[0] for k in grupos})
    # (a) ocupacao na primeira falha por frag. externa.
    onset_por_g = defaultdict(list)
    series_frag = defaultdict(lambda: defaultdict(list))  # g -> passo -> [vals]
    for (g, _seed), por_amostra in grupos.items():
        amostras = sorted(por_amostra)
        for a in amostras:
            v = por_amostra[a].get("falhas_frag")
            if v is not None:
                series_frag[g][a].append(v)
        for a in amostras:
            v = por_amostra[a].get("falhas_frag") or 0.0
            if v > 0 and por_amostra[a].get("ocupacao") is not None:
                onset_por_g[g].append(por_amostra[a]["ocupacao"])
                break

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(LARG_TOTAL, 3.0))

    for g in gs:
        ons = onset_por_g.get(g, [])
        if ons:
            ax1.scatter([g] * len(ons), ons, s=9, color="C0", alpha=0.55,
                        linewidths=0)
    med_xs, med_ys = [], []
    for g in gs:
        ons = onset_por_g.get(g, [])
        if ons:
            med_xs.append(g)
            med_ys.append(statistics.median(ons))
    if med_xs:
        ax1.plot(med_xs, med_ys, color="black", marker="D", markersize=4,
                 linewidth=1.0, label="mediana")
    ax1.axhline(65.0, color="0.35", linestyle="--", linewidth=0.9)
    ax1.text(0.98, 66.0, "previsão (65 %)", transform=ax1.get_yaxis_transform(),
             ha="right", va="bottom", fontsize=7.5, color="0.3")
    ax1.set_xlabel("Nível de enchimento inicial g")
    ax1.set_ylabel("Ocupação na 1ª falha por\nfrag. externa (%)")
    ax1.set_xlim(min(gs) - 0.03, max(gs) + 0.03)
    ax1.set_ylim(bottom=55)
    ax1.legend(loc="lower right", frameon=False)
    rotulo_painel(ax1, "(a)")

    cmap = plt.get_cmap("viridis")
    linhas = []
    for i, g in enumerate(gs):
        passos = sorted(series_frag[g])
        med = [statistics.mean(series_frag[g][p]) for p in passos]
        cor = cmap(i / max(1, len(gs) - 1))
        ln, = ax2.plot(passos, med, color=cor, linewidth=1.1,
                       label=f"g={g:.1f}")
        linhas.append(ln)
    ax2.set_xlabel("Passo (remove + cria)")
    ax2.set_ylabel("Falhas por frag. externa\nacumuladas (média)")
    ax2.set_ylim(bottom=0)
    rotulo_painel(ax2, "(b)")
    fig.legend(linhas, [ln.get_label() for ln in linhas],
               loc="lower center", bbox_to_anchor=(0.5, -0.05), ncol=6,
               frameon=False, fontsize=7.5, handlelength=1.0,
               columnspacing=1.0)
    fig.tight_layout()
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 7. fig_limiar - P(frag) vs ocupacao alvo (E_limiar)
# ---------------------------------------------------------------------------

def fig_limiar(rows):
    nome = "fig_limiar"
    rs = [r for r in rows if r["cenario"] == "E_limiar"]
    if not rs:
        ignorar(nome, "sem dados em 'E_limiar'")
        return
    # Uma linha por (t, semente): amostra final.
    finais = {}
    for r in rs:
        t = _param(r["param"], "t")
        if t is None or r["semente"] is None:
            continue
        chave = (int(t), r["semente"])
        ant = finais.get(chave)
        if ant is None or (r["amostra"] or 0) > (ant["amostra"] or 0):
            finais[chave] = r
    if not finais:
        ignorar(nome, "sem amostras finais")
        return

    contagem = defaultdict(lambda: defaultdict(int))
    for (t, _seed), r in finais.items():
        res = (r.get("resultado") or "desconhecido").strip()
        contagem[t]["total"] += 1
        if res in ("frag", "ok", "espaco"):
            contagem[t][res] += 1
    ts = sorted(contagem)
    total = [contagem[t]["total"] for t in ts]
    frag = [contagem[t]["frag"] / n for t, n in zip(ts, total)]
    ok = [contagem[t]["ok"] / n for t, n in zip(ts, total)]
    esp = [contagem[t]["espaco"] / n for t, n in zip(ts, total)]

    fig, ax = plt.subplots(figsize=(LARG_TOTAL, 2.9))
    xs = np.arange(len(ts))
    ax.step(xs, frag, where="mid", color="C3", linewidth=1.3,
            label="fragmentação externa")
    ax.plot(xs, frag, "o", color="C3", markersize=4)
    ax.step(xs, ok, where="mid", color="C2", linewidth=1.3, label="ok")
    ax.plot(xs, ok, "s", color="C2", markersize=4)
    ax.step(xs, esp, where="mid", color="C1", linewidth=1.0,
            linestyle="--", label="falta de espaço")
    if max(esp) == 0:
        ax.text(0.0, 0.04, "falta de espaço = 0 em todos os alvos",
                fontsize=7.5, color="0.35", ha="left", va="bottom")
    ax.set_xlabel("Ocupação alvo (%)")
    ax.set_ylabel("Fração de sementes")
    ax.set_xticks(xs)
    ax.set_xticklabels([str(t) for t in ts])
    ax.set_xlim(-0.6, len(ts) - 0.4)
    ax.set_ylim(-0.03, 1.05)
    ax.legend(loc="upper center", bbox_to_anchor=(0.5, 1.16), ncol=3,
              frameon=False, columnspacing=1.4)
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 8. fig_politicas - politicas x compactacao (P1_politicas)
# ---------------------------------------------------------------------------

def fig_politicas(rows):
    nome = "fig_politicas"
    rs = [r for r in rows if r["cenario"] == "P1_politicas"]
    if not rs:
        ignorar(nome, "sem dados em 'P1_politicas'")
        return
    politicas = ["first", "best", "worst"]
    comps = [("nao", "Sem compactação", ""), ("sim", "Com compactação", "//")]

    def coletar(metric):
        tab = {}
        for r in rs:
            m = re.search(r"politica=(\w+)\|compactacao=(\w+)", r["param"] or "")
            if not m or r[metric] is None:
                continue
            tab.setdefault((m.group(1), m.group(2)), []).append(r[metric])
        return tab

    frag = coletar("falhas_frag")
    ocup = coletar("ocupacao")
    if not frag:
        ignorar(nome, "sem combinacoes politica/compactacao")
        return

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(LARG_TOTAL, 2.9))
    xs = np.arange(len(politicas))
    largura = 0.36
    for ax, tab, ylabel, letra in ((ax1, frag, "Falhas por frag. externa", "a"),
                                   (ax2, ocup, "Ocupação (%)", "b")):
        for j, (comp, rotulo, hatch) in enumerate(comps):
            vals, errs = [], []
            for p in politicas:
                m, d = md(tab.get((p, comp), []))
                vals.append(m if m is not None else 0.0)
                errs.append(d if d is not None else 0.0)
            desloc = (j - 0.5) * largura
            ax.bar(xs + desloc, vals, largura, yerr=errs, capsize=2,
                   color="C0", hatch=hatch, edgecolor="black",
                   linewidth=0.4, label=rotulo,
                   error_kw={"elinewidth": 0.8, "capthick": 0.8})
        ax.set_xticks(xs)
        ax.set_xticklabels(politicas)
        ax.set_xlabel("Política")
        ax.set_ylabel(ylabel)
        ax.set_ylim(bottom=0)
        rotulo_painel(ax, f"({letra})")
    handles, labels = ax1.get_legend_handles_labels()
    fig.legend(handles, labels, loc="lower center", bbox_to_anchor=(0.5, -0.05),
               ncol=2, frameon=False)
    fig.tight_layout()
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 9. fig_capacidade - ocupacao e leituras vs tamanho do disco (D_capacidade)
# ---------------------------------------------------------------------------

def fig_capacidade(rows):
    nome = "fig_capacidade"
    rs = [r for r in rows if r["cenario"] == "D_capacidade"]
    if not rs:
        ignorar(nome, "sem dados em 'D_capacidade'")
        return
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(LARG_TOTAL, 2.9))
    houve = False
    ticks = set()
    for mec in ORDEM_MEC:
        por_nb = defaultdict(list)
        for r in rs:
            if r["mecanismo"] != mec:
                continue
            nb = _param(r["param"], "blocos")
            if nb is not None:
                ticks.add(int(nb))
                por_nb[int(nb)].append(r)
        if not por_nb:
            continue
        xs = sorted(por_nb)
        for ax, metric in ((ax1, "ocupacao"), (ax2, "leituras")):
            ms, ds = [], []
            for x in xs:
                m, d = md([r[metric] for r in por_nb[x]])
                ms.append(m if m is not None else np.nan)
                ds.append(d or 0.0)
            ax.errorbar(xs, ms, yerr=ds, marker=MARCADORES[mec],
                        color=CORES[mec], label=mec, capsize=2.5,
                        elinewidth=0.8)
        houve = True
    if not houve:
        plt.close(fig)
        ignorar(nome, "sem dados por capacidade")
        return
    for ax, ylabel, letra in ((ax1, "Ocupação do disco (%)", "a"),
                              (ax2, "Leituras por acesso aleatório", "b")):
        ax.set_xscale("log", base=2)
        ax.set_xticks(sorted(ticks))
        ax.set_xticklabels([str(t) for t in sorted(ticks)])
        ax.set_xlabel("Capacidade do disco (blocos)")
        ax.set_ylabel(ylabel)
        ax.set_ylim(bottom=0)
        rotulo_painel(ax, f"({letra})")
    legenda_mecanismos(fig, ORDEM_MEC, ncol=4, y=-0.05)
    fig.tight_layout()
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 10. fig_ponteiros_p - tamanho do ponteiro (P5_ponteiros)
# ---------------------------------------------------------------------------

def fig_ponteiros_p(rows):
    nome = "fig_ponteiros_p"
    rs = [r for r in rows if r["cenario"] == "P5_ponteiros"]
    if not rs:
        ignorar(nome, "sem dados em 'P5_ponteiros'")
        return
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(LARG_TOTAL, 2.9))
    houve = False
    ticks = set()
    for mec in ORDEM_MEC:
        por_p = defaultdict(list)
        for r in rs:
            if r["mecanismo"] != mec:
                continue
            p = _param(r["param"], "p")
            if p is not None:
                ticks.add(int(p))
                por_p[int(p)].append(r)
        if not por_p:
            continue
        xs = sorted(por_p)
        for ax, metric in ((ax1, "ponteiros"), (ax2, "leituras")):
            ms, ds = [], []
            for x in xs:
                m, d = md([r[metric] for r in por_p[x]])
                ms.append(m if m is not None else np.nan)
                ds.append(d or 0.0)
            ax.errorbar(xs, ms, yerr=ds, marker=MARCADORES[mec],
                        color=CORES[mec], label=mec, capsize=2.5,
                        elinewidth=0.8)
        houve = True
    if not houve:
        plt.close(fig)
        ignorar(nome, "sem dados por tamanho de ponteiro")
        return
    ax1.set_ylabel("Overhead de localização (bytes)")
    ax2.set_ylabel("Leituras por acesso aleatório")
    for ax, letra in ((ax1, "a"), (ax2, "b")):
        ax.set_xscale("log", base=2)
        ax.set_xticks(sorted(ticks))
        ax.set_xticklabels([str(t) for t in sorted(ticks)])
        ax.set_xlabel("Tamanho do ponteiro p (bytes)")
        ax.set_ylim(bottom=0)
        rotulo_painel(ax, f"({letra})")
    legenda_mecanismos(fig, ORDEM_MEC, ncol=4, y=-0.05)
    fig.tight_layout()
    salvar(fig, nome)


# ---------------------------------------------------------------------------
# 11. fig_diretos - numero de ponteiros diretos do i-node (P6_diretos)
# ---------------------------------------------------------------------------

def fig_diretos(rows):
    nome = "fig_diretos"
    rs = [r for r in rows if r["cenario"] == "P6_diretos"]
    if not rs:
        ignorar(nome, "sem dados em 'P6_diretos'")
        return
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(LARG_TOTAL, 2.9))
    ticks = set()
    for r in rs:
        d = _param(r["param"], "diretos")
        if d is not None:
            ticks.add(int(d))

    # (a) overhead de blocos indiretos do i-node.
    por_d = defaultdict(list)
    for r in rs:
        if r["mecanismo"] != "I-node":
            continue
        d = _param(r["param"], "diretos")
        if d is not None and r["bytes_indiretos"] is not None:
            por_d[int(d)].append(r["bytes_indiretos"])
    if not por_d:
        plt.close(fig)
        ignorar(nome, "sem bytes indiretos do i-node")
        return
    xs = sorted(por_d)
    ms, ds = zip(*[md(por_d[x]) for x in xs])
    ax1.errorbar(xs, ms, yerr=ds, marker="D", color=CORES["I-node"],
                 label="I-node", capsize=2.5, elinewidth=0.8)
    ax1.set_ylabel("Overhead de blocos indiretos\n(bytes)")
    rotulo_painel(ax1, "(a)")

    # (b) leituras por acesso aleatorio para todos os mecanismos.
    for mec in ORDEM_MEC:
        por_dm = defaultdict(list)
        for r in rs:
            if r["mecanismo"] != mec:
                continue
            d = _param(r["param"], "diretos")
            if d is not None and r["leituras"] is not None:
                por_dm[int(d)].append(r["leituras"])
        if not por_dm:
            continue
        xs2 = sorted(por_dm)
        ms2, ds2 = zip(*[md(por_dm[x]) for x in xs2])
        ax2.errorbar(xs2, ms2, yerr=ds2, marker=MARCADORES[mec],
                     color=CORES[mec], label=mec, capsize=2.5,
                     elinewidth=0.8)
    ax2.set_ylabel("Leituras por acesso aleatório")
    rotulo_painel(ax2, "(b)")

    for ax in (ax1, ax2):
        ax.set_xscale("log", base=2)
        ax.set_xticks(sorted(ticks))
        ax.set_xticklabels([str(t) for t in sorted(ticks)])
        ax.set_xlabel("Ponteiros diretos do i-node (D)")
        ax.set_ylim(bottom=0)
    legenda_mecanismos(fig, ORDEM_MEC, ncol=4, y=-0.05)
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

    fig_principal(rows)
    fig_espalhamento(rows)
    fig_leituras(rows)
    fig_frag_vs_bloco(rows)
    fig_overhead_pequenos(rows)
    fig_evolucao(rows)
    fig_limiar(rows)
    fig_politicas(rows)
    fig_capacidade(rows)
    fig_ponteiros_p(rows)
    fig_diretos(rows)

    print("\n[graficos] figuras escritas:")
    for nome, pdf, png in ESCRITOS:
        print(f"  {nome:<24} PDF {os.path.getsize(pdf):>8} B   "
              f"PNG {os.path.getsize(png):>8} B")
    if IGNORADOS:
        print(f"[graficos] {len(IGNORADOS)} figura(s) ignorada(s) por falta de "
              f"dados: {', '.join(IGNORADOS)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
