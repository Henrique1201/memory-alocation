#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Gera as tabelas LaTeX do artigo a partir de experimentos/resultados/dados.csv.

Saidas (em experimentos/resultados/):
  * tabela_comparativa.tex  - comparativo final dos quatro mecanismos (base);
  * tabela_previsoes.tex    - verificacao das previsoes do projeto.

Tambem grava copias legiveis em resultados/tabelas/*.csv.

Uso:
    python3 experimentos/tabelas.py
"""

import csv
import os
import re
import statistics
import sys
from collections import defaultdict

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIR_RES = os.path.join(RAIZ, "experimentos", "resultados")
DIR_TAB = os.path.join(DIR_RES, "tabelas")
CSV = os.path.join(DIR_RES, "dados.csv")

MECANISMOS = ["Contigua", "Encadeada", "FAT", "I-node"]
ROTULO_MEC = {"Contigua": "Contígua", "Encadeada": "Encadeada",
              "FAT": "FAT", "I-node": "I-node"}


# ---------------------------------------------------------------------------
# Leitura e utilidades
# ---------------------------------------------------------------------------

def carregar():
    rows = []
    with open(CSV, encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            for k, v in list(r.items()):
                if k in ("experimento", "cenario", "param", "config_id",
                         "mecanismo"):
                    continue
                try:
                    r[k] = float(v)
                except (TypeError, ValueError):
                    pass
            rows.append(r)
    return rows


def num(v):
    try:
        return float(v)
    except (TypeError, ValueError):
        return None


def md(rows, chave):
    vals = [num(r.get(chave)) for r in rows]
    vals = [v for v in vals if v is not None]
    if not vals:
        return None, None
    return statistics.mean(vals), (
        statistics.stdev(vals) if len(vals) > 1 else 0.0)


def pnum(v, dec):
    """Numero no padrao portugues (virgula decimal)."""
    return f"{v:.{dec}f}".replace(".", ",")


def pinta(v):
    """Inteiro com separador de milhar no padrao portugues."""
    return f"{v:,.0f}".replace(",", ".")


def tex_texto(texto):
    """Escapa os caracteres especiais de LaTeX em texto comum."""
    troca = {
        "\\": r"\textbackslash{}", "&": r"\&", "%": r"\%", "$": r"\$",
        "#": r"\#", "_": r"\_", "{": r"\{", "}": r"\}",
        "~": r"\textasciitilde{}", "^": r"\textasciicircum{}",
    }
    return "".join(str(troca.get(c, c)) for c in texto)


# ---------------------------------------------------------------------------
# Tabela comparativa (experimento base)
# ---------------------------------------------------------------------------

# (rotulo, chave, divisor, criterio, casas decimais)
LINHAS = [
    ("Ocupação do disco (\\%)", "ocupacao", 1.0, "max", 2),
    ("Falhas: falta de espaço", "falhas_espaco", 1.0, "min", 1),
    ("Falhas: fragmentação externa", "falhas_frag", 1.0, "min", 1),
    ("Falhas: total", "falhas_total", 1.0, "min", 1),
    ("Buracos livres (nº)", "buracos", 1.0, "min", 2),
    ("Maior buraco (blocos)", "maior_buraco", 1.0, "max", 2),
    ("Fragmentação interna (KB)", "frag_interna", 1024.0, "min", 2),
    ("Espaço p/ localizar blocos (KB)", "ponteiros", 1024.0, "min", 2),
    ("Memória gasta (KB)", "memoria", 1024.0, "min", 2),
    ("Espalhamento médio (trechos/arq.)", "espalh_medio", 1.0, "min", 2),
    ("Espalhamento máximo (trechos)", "espalh_max", 1.0, "min", 2),
    ("Leituras por acesso aleatório", "leituras", 1.0, "min", 2),
    ("Blocos movidos", "movidos", 1.0, "min", 1),
    ("Eficiência útil (\\%)", "eficiencia", 1.0, "max", 3),
]


def melhor_de(medias, criterio):
    """Devolve 'empate' ou o nome do unico vencedor."""
    validos = {m: v for m, v in medias.items() if v is not None}
    if not validos:
        return ""
    alvo = (max if criterio == "max" else min)(validos.values())
    venc = [m for m, v in validos.items() if abs(v - alvo) <= 1e-9]
    if len(venc) > 1:
        return "empate"
    return ROTULO_MEC[venc[0]]


def tabela_comparativa(rows):
    base = [r for r in rows if r["experimento"] == "base"]
    if not base:
        raise SystemExit("[tabelas] erro: experimento 'base' ausente.")

    corpo = []          # linhas LaTeX
    csv_linhas = [["Métrica"] + [ROTULO_MEC[m] for m in MECANISMOS] + ["Melhor"]]
    for rotulo, chave, div, criterio, dec in LINHAS:
        medias, desvios = {}, {}
        for m in MECANISMOS:
            media, desvio = md([r for r in base if r["mecanismo"] == m], chave)
            medias[m] = None if media is None else media / div
            desvios[m] = 0.0 if desvio is None else desvio / div

        celulas = []
        for m in MECANISMOS:
            if medias[m] is None:
                celulas.append("-")
            else:
                celulas.append(
                    f"{pnum(medias[m], dec)} $\\pm$ "
                    f"{pnum(desvios[m], dec)}")
        melhor = melhor_de(medias, criterio)
        corpo.append(" & ".join([rotulo] + celulas + [melhor]) + r" \\")
        csv_linhas.append(
            [rotulo.replace("\\%", "%")]
            + [c.replace("$\\pm$", "±") for c in celulas]
            + [melhor])

    tex = "\n".join([
        r"\begin{table}[htbp]",
        r"\centering",
        r"\small",
        r"\setlength{\tabcolsep}{4pt}",
        r"\caption{Comparação dos mecanismos de alocação no experimento "
        r"\emph{base} (média $\pm$ desvio-padrão em 40 sementes por "
        r"mecanismo). A coluna \emph{Melhor} indica o vencedor em cada "
        r"métrica; empates são assinalados explicitamente.}",
        r"\label{tab:comparativa}",
        r"\begin{tabular}{l c c c c l}",
        r"\toprule",
        "Métrica & " + " & ".join(ROTULO_MEC[m] for m in MECANISMOS)
        + r" & Melhor \\",
        r"\midrule",
        "\n".join(corpo),
        r"\bottomrule",
        r"\end{tabular}",
        r"\end{table}",
        "",
    ])
    return tex, csv_linhas


# ---------------------------------------------------------------------------
# Tabela de previsoes
# ---------------------------------------------------------------------------

def onset_evolucao2(rows):
    """Ocupacao na primeira falha por frag. externa (E_evolucao2)."""
    ev = [r for r in rows if r["experimento"] == "E_evolucao2"]
    grupos = defaultdict(dict)  # (g, semente) -> {amostra: row}
    for r in ev:
        m = re.search(r"g=([\d.]+)", r.get("param") or "")
        if not m:
            continue
        grupos[(float(m.group(1)), int(r["semente"]))][int(r["amostra"])] = r
    onsets, por_g = [], defaultdict(list)
    for (g, _seed), d in grupos.items():
        for a in sorted(d):
            v = num(d[a].get("falhas_frag"))
            if v is not None and v > 0:
                o = num(d[a].get("ocupacao"))
                if o is not None:
                    onsets.append(o)
                    por_g[g].append(o)
                break
    return onsets, por_g


def previsoes(rows):
    p2 = [r for r in rows if r["experimento"] == "P2_pequenos"]
    p3 = [r for r in rows if r["experimento"] == "P3_bloco"]
    p4 = [r for r in rows if r["experimento"] == "P4_leituras"]

    # --- Previsao 1: onset da fragmentacao externa --------------------
    onsets, por_g = onset_evolucao2(rows)
    onset = statistics.median(onsets) if onsets else None
    detalhe_g = "; ".join(
        f"g={pnum(g, 2)}: {pnum(statistics.median(v), 1)}\\%"
        for g, v in sorted(por_g.items()) if v)

    # Curva P(frag) da E_limiar (amostra final por semente).
    lim = [r for r in rows if r["experimento"] == "E_limiar"]
    finais, cont = {}, defaultdict(lambda: [0, 0])
    for r in lim:
        mt = re.search(r"t=(\d+)", r.get("param") or "")
        if not mt:
            continue
        chave = (int(mt.group(1)), int(r["semente"]))
        ant = finais.get(chave)
        if ant is None or int(r["amostra"]) > int(ant["amostra"]):
            finais[chave] = r
    for (t, _seed), r in finais.items():
        cont[t][1] += 1
        if (r.get("resultado") or "").strip() == "frag":
            cont[t][0] += 1
    curva = {t: c[0] / c[1] for t, c in cont.items() if c[1]}
    if curva:
        tmax_um = max([t for t, p in curva.items() if p == 1.0], default=None)
        tmin_zero = min([t for t, p in curva.items() if p == 0.0], default=None)
        extra = ""
        if tmax_um is not None:
            extra += f" P(frag)=1,00 até {tmax_um}\\%"
        if tmin_zero is not None:
            extra += f" e 0,00 em {tmin_zero}\\%."
    else:
        extra = ""

    conf1 = onset is not None and onset > 65.0
    if onset is None:
        resultado1 = "Nenhuma falha por frag. externa observada."
    else:
        resultado1 = (f"Início mediano em {pnum(onset, 1)}\\% de ocupação "
                      f"({detalhe_g}).{extra}")

    # --- Previsao 2: overhead i-node x encadeada ----------------------
    overhead = {}
    for m in MECANISMOS:
        vals = []
        for r in p2:
            if r["mecanismo"] != m:
                continue
            a, b = num(r.get("ponteiros")), num(r.get("bytes_indiretos"))
            if a is None and b is None:
                continue
            vals.append((a or 0.0) + (b or 0.0))
        overhead[m] = statistics.mean(vals) if vals else None
    enc = overhead.get("Encadeada")
    ino = overhead.get("I-node")
    conf2 = enc is not None and ino is not None and ino < enc
    if enc is None or ino is None:
        resultado2 = "Dados insuficientes."
    else:
        resultado2 = (f"Encadeada: {pinta(enc)} B; I-node: {pinta(ino)} B "
                      f"(contígua/FAT: {pinta(overhead.get('Contigua', 0))} B).")

    # --- Previsao 3: razao 4096 B / 512 B -----------------------------
    def frag_tb(tb):
        vals = [num(r.get("frag_interna")) for r in p3
                if re.search(rf"tam_bloco={tb}$", r.get("param") or "")]
        vals = [v for v in vals if v is not None]
        return statistics.mean(vals) if vals else None

    f512, f4096 = frag_tb(512), frag_tb(4096)
    razao = (f4096 / f512) if (f512 and f4096 is not None) else None
    conf3 = razao is not None and abs(razao - 2.0) <= 0.5
    if razao is None or f512 is None or f4096 is None:
        resultado3 = "Dados insuficientes."
    else:
        resultado3 = (f"{pnum(razao, 2)}$\\times$ "
                      f"(4096 B: {pnum(f4096 / 1024, 1)} KB; "
                      f"512 B: {pnum(f512 / 1024, 1)} KB).")

    # --- Previsao 4: leituras da encadeada com alta remocao -----------
    leit = [num(r.get("leituras")) for r in p4
            if r["mecanismo"] == "Encadeada"
            and re.search(r"prob_remocao=0\.5$", r.get("param") or "")]
    leit = [v for v in leit if v is not None]
    media_leit = statistics.mean(leit) if leit else None
    conf4 = media_leit is not None and media_leit > 15.0
    resultado4 = (f"{pnum(media_leit, 2)} leituras por acesso."
                  if media_leit is not None else "Dados insuficientes.")

    definicoes = [
        ("Falhas por fragmentação externa surgem acima de 65\\,\\% de "
         "ocupação sem compactação.",
         "Ocupação na 1ª falha por frag. externa (E\\_evolucao2, mediana "
         "das sementes) e curva P(frag) da E\\_limiar.",
         resultado1, conf1),
        ("I-nodes gastam menos disco que a encadeada usando apenas "
         "ponteiros diretos.",
         "Overhead de localização (ponteiros + blocos indiretos) com "
         "arquivos pequenos (P2\\_pequenos).",
         resultado2, conf2),
        ("Blocos de 4 KB dobram a fragmentação interna em cargas de "
         "arquivos pequenos.",
         "Razão da fragmentação interna média entre bloco de 4096\\,B e "
         "512\\,B (P3\\_bloco); esperado $\\approx 2$.",
         resultado3, conf3),
        ("Lista encadeada supera 15 leituras médias por busca sob alta "
         "taxa de remoção.",
         "Leituras médias por acesso aleatório da encadeada em "
         "prob\\_remocao $= 0{,}5$ (P4\\_leituras).",
         resultado4, conf4),
    ]

    corpo = []
    csv_linhas = [["Previsão", "O que foi medido", "Resultado medido",
                   "Confirma?"]]
    for prev, medido, resultado, conf in definicoes:
        resposta = "Sim" if conf else "Não"
        corpo.append(f"{prev} & {medido} & {resultado} & {resposta} \\\\")
        csv_linhas.append([
            prev.replace("\\,", " ").replace("\\%", "%")
                .replace("\\_", "_").replace("$\\approx 2$", "≈2")
                .replace("$=0{,}5$", "= 0,5").replace("$ = 0{,}5$", "= 0,5"),
            medido.replace("\\,", " ").replace("\\%", "%")
                  .replace("\\_", "_"),
            resultado.replace("$\\times$", "×").replace("\\%", "%"),
            resposta,
        ])

    tex = "\n".join([
        r"\begin{table}[htbp]",
        r"\centering",
        r"\small",
        r"\setlength{\tabcolsep}{4pt}",
        r"\caption{Verificação das previsões do projeto. As colunas "
        r"\emph{O que foi medido} e \emph{Resultado medido} são calculadas "
        r"a partir dos dados dos experimentos.}",
        r"\label{tab:previsoes}",
        r"\begin{tabular}{p{4.0cm} p{4.2cm} p{4.6cm} c}",
        r"\toprule",
        r"Previsão & O que foi medido & Resultado medido & Confirma? \\",
        r"\midrule",
        "\n".join(corpo),
        r"\bottomrule",
        r"\end{tabular}",
        r"\end{table}",
        "",
    ])
    return tex, csv_linhas


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def gravar_csv(caminho, linhas):
    with open(caminho, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerows(linhas)


def main():
    if not os.path.exists(CSV):
        print(f"[tabelas] erro: {CSV} nao encontrado; rode o harness.py antes.",
              file=sys.stderr)
        return 1
    rows = carregar()
    print(f"[tabelas] {len(rows)} registros lidos de {CSV}")

    os.makedirs(DIR_TAB, exist_ok=True)

    tex_comp, csv_comp = tabela_comparativa(rows)
    tex_prev, csv_prev = previsoes(rows)

    caminho_comp = os.path.join(DIR_RES, "tabela_comparativa.tex")
    caminho_prev = os.path.join(DIR_RES, "tabela_previsoes.tex")
    with open(caminho_comp, "w", encoding="utf-8") as f:
        f.write(tex_comp)
    with open(caminho_prev, "w", encoding="utf-8") as f:
        f.write(tex_prev)

    gravar_csv(os.path.join(DIR_TAB, "comparativa.csv"), csv_comp)
    gravar_csv(os.path.join(DIR_TAB, "previsoes.csv"), csv_prev)

    print(f"[tabelas] {caminho_comp}")
    print(f"[tabelas] {caminho_prev}")
    print(f"[tabelas] CSVs -> {DIR_TAB}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
