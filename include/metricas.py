import argparse
import csv
import json
import os
import statistics
import sys
from collections import OrderedDict, defaultdict

# (chave, rótulo, tipo, melhor)  melhor: 'min' | 'max' | None
METRICAS = [
    ("arquivos", "Arquivos existentes", "int", None),
    ("ocupacao", "Ocupação do disco", "pct", None),
    ("eficiencia", "Eficiência útil (dados/alocado)", "pct", "max"),
    ("criados", "Criações com sucesso", "int", None),
    ("falhas_espaco", "Falhas: falta de espaço", "int", None),
    ("falhas_frag", "Falhas: fragmentação externa", "int", "min"),
    ("falhas_outras", "Falhas: outras", "int", None),
    ("falhas_total", "Falhas: total", "int", "min"),
    ("buracos", "Buracos livres (nº)", "int", None),
    ("maior_buraco", "Maior buraco (blocos)", "int", None),
    ("frag_interna", "Fragmentação interna", "bytes", "min"),
    ("ponteiros", "Disco gasto c/ ponteiros/indiretos", "bytes", "min"),
    ("memoria", "Memória gasta (FAT / i-nodes)", "bytes", "min"),
    ("espalh_medio", "Espalhamento médio (trechos/arq)", "f2", "min"),
    ("espalh_max", "Espalhamento máximo (trechos)", "int", None),
    ("leituras", "Leituras por acesso aleatório", "f2", "min"),
    ("movidos", "Blocos movidos (compactação)", "int", "min"),
]
CHAVES = [m[0] for m in METRICAS]
ROTULO = {m[0]: m[1] for m in METRICAS}
TIPO = {m[0]: m[2] for m in METRICAS}
MELHOR = {m[0]: m[3] for m in METRICAS}
NOMES_FASE = {"manual": "Sequência manual", "automatica": "Carga automática", "geral": "Resultados"}


# ----------------------------------------------------------------------------
# Leitura
# ----------------------------------------------------------------------------

def _num(v):
    try:
        return float(v)
    except (TypeError, ValueError):
        return None


def _limpar(d):
    """Mantém só as métricas numéricas conhecidas."""
    out = {}
    for k, v in d.items():
        k2 = str(k).strip().lower()
        if k2 in CHAVES and _num(v) is not None:
            out[k2] = _num(v)
    if "falhas_total" not in out and any(k in out for k in ("falhas_espaco", "falhas_frag", "falhas_outras")):
        out["falhas_total"] = sum(out.get(k, 0) for k in ("falhas_espaco", "falhas_frag", "falhas_outras"))
    return out


def ler_json(caminho, execucao):
    with open(caminho, encoding="utf-8-sig") as f:
        dados = json.load(f)
    regs = []
    if isinstance(dados, list):
        for r in dados:
            regs.append((r.get("execucao", execucao), r.get("fase", "geral"), str(r["mecanismo"]), _limpar(r)))
    elif isinstance(dados, dict):
        if any(k in dados for k in ("manual", "automatica")):
            for fase in ("manual", "automatica"):
                for mec, m in dados.get(fase, {}).items():
                    regs.append((execucao, fase, mec, _limpar(m)))
        elif "mecanismos" in dados:
            for mec, m in dados["mecanismos"].items():
                regs.append((dados.get("execucao", execucao), dados.get("fase", "geral"), mec, _limpar(m)))
        else:
            for mec, m in dados.items():
                if isinstance(m, dict):
                    regs.append((execucao, "geral", mec, _limpar(m)))
    return regs


def ler_csv(caminho, execucao):
    with open(caminho, encoding="utf-8-sig", newline="") as f:
        amostra = f.read(2048)
        f.seek(0)
        delim = ";" if amostra.count(";") > amostra.count(",") else ","
        regs = []
        for row in csv.DictReader(f, delimiter=delim):
            row = {str(k).strip().lower(): v for k, v in row.items() if k}
            mec = row.get("mecanismo") or row.get("metodo")
            if not mec:
                continue
            regs.append((row.get("execucao") or execucao, row.get("fase") or "geral", mec.strip(),
                         _limpar({k: str(v).replace(",", ".") for k, v in row.items()})))
    return regs


def carregar(caminhos):
    regs = []
    for c in caminhos:
        nome = os.path.splitext(os.path.basename(c))[0]
        try:
            if c.lower().endswith(".json"):
                regs += ler_json(c, nome)
            elif c.lower().endswith(".csv"):
                regs += ler_csv(c, nome)
            else:
                print(f"[aviso] formato não suportado (use .json ou .csv): {c}")
        except (OSError, ValueError, KeyError) as e:
            print(f"[aviso] não foi possível ler {c}: {e}")
    return [r for r in regs if r[3]]


# ----------------------------------------------------------------------------
# Agregação e ranking
# ----------------------------------------------------------------------------

def agregar(regs):
    """-> {fase: {mecanismo: {metrica: (media, desvio, n)}}}"""
    brutos = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    for _, fase, mec, m in regs:
        for k, v in m.items():
            brutos[fase][mec][k].append(v)
    res = OrderedDict()
    for fase in sorted(brutos, key=lambda f: ["manual", "automatica", "geral"].index(f) if f in NOMES_FASE else 9):
        res[fase] = OrderedDict()
        for mec, ms in brutos[fase].items():
            res[fase][mec] = {k: (statistics.mean(v), statistics.stdev(v) if len(v) > 1 else 0.0, len(v))
                              for k, v in ms.items()}
    return res


def ranking(mecs):
    """Posição média (1 = melhor) nas métricas com critério de 'melhor'."""
    nomes = list(mecs)
    pos = {n: [] for n in nomes}
    for k in CHAVES:
        crit = MELHOR[k]
        if not crit or not all(k in mecs[n] for n in nomes):
            continue
        vals = {n: mecs[n][k][0] for n in nomes}
        if max(vals.values()) - min(vals.values()) < 1e-9:      # todos iguais: não diferencia
            continue
        ordem = sorted(nomes, key=lambda n: vals[n], reverse=(crit == "max"))
        for n in nomes:
            iguais = [i + 1 for i, o in enumerate(ordem) if abs(vals[o] - vals[n]) < 1e-9]
            pos[n].append(sum(iguais) / len(iguais))              # empate: posição média
    return sorted(((n, statistics.mean(p) if p else float("nan"), len(p)) for n, p in pos.items()),
                  key=lambda x: (x[1] != x[1], x[1]))


# ----------------------------------------------------------------------------
# Saída em texto
# ----------------------------------------------------------------------------

def humano(x):
    if abs(x) >= 1024 * 1024:
        return f"{x / 1048576:.2f} MB"
    if abs(x) >= 1024:
        return f"{x / 1024:.1f} KB"
    return f"{x:.0f} B"


def fmt(v, tipo):
    return {"int": f"{v:.0f}" if abs(v - round(v)) < 1e-9 else f"{v:.1f}", "pct": f"{v:.1f}%",
            "bytes": humano(v), "f2": f"{v:.2f}"}[tipo]


def celula(stat, tipo):
    m, d, n = stat
    s = fmt(m, tipo)
    return f"{s} ±{fmt(d, tipo)}" if n > 1 and d > 0 else s


def linhas_tabela(mecs):
    nomes = list(mecs)
    linhas = []
    for k in CHAVES:
        if not any(k in mecs[n] for n in nomes):
            continue
        cels = [celula(mecs[n][k], TIPO[k]) if k in mecs[n] else "-" for n in nomes]
        melhor = ""
        crit = MELHOR[k]
        if crit and all(k in mecs[n] for n in nomes) and len(nomes) > 1:
            vals = [mecs[n][k][0] for n in nomes]
            alvo = min(vals) if crit == "min" else max(vals)
            venc = [n for n, v in zip(nomes, vals) if abs(v - alvo) < 1e-9]
            melhor = "empate" if len(venc) == len(nomes) else ("vários" if len(venc) > 2 else ", ".join(venc))
        linhas.append((ROTULO[k], cels, melhor))
    return nomes, linhas


def imprimir(fase, mecs, nruns):
    nomes, linhas = linhas_tabela(mecs)
    w0 = max(len(l[0]) for l in linhas) + 2
    wc = max([14] + [len(c) + 2 for _, cels, _ in linhas for c in cels] + [len(n) + 2 for n in nomes])
    tit = f"{NOMES_FASE.get(fase, fase.upper())} - {nruns} execução(ões) por mecanismo (média ±desvio)"
    print("\n" + "=" * len(tit))
    print(tit)
    print("=" * len(tit))
    print(f"{'Métrica':<{w0}}" + "".join(f"{n:>{wc}}" for n in nomes) + "   Melhor")
    print("-" * (w0 + wc * len(nomes) + 9))
    for rot, cels, mel in linhas:
        print(f"{rot:<{w0}}" + "".join(f"{c:>{wc}}" for c in cels) + f"   {mel}")
    rk = ranking(mecs)
    if len(rk) > 1 and rk[0][2] > 0:
        print("\nRanking geral (posição média nas métricas de desempenho; 1 = melhor):")
        for i, (n, p, q) in enumerate(rk, 1):
            print(f"  {i}º  {n:<18} {p:.2f}   ({q} métricas comparadas)")


def exportar_csv(res, caminho):
    with open(caminho, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["fase", "mecanismo", "metrica", "media", "desvio", "n"])
        for fase, mecs in res.items():
            for mec, ms in mecs.items():
                for k in CHAVES:
                    if k in ms:
                        w.writerow([fase, mec, k, f"{ms[k][0]:.6g}", f"{ms[k][1]:.6g}", ms[k][2]])
    print(f"[arquivo] {caminho}")


def exportar_md(res, caminho):
    with open(caminho, "w", encoding="utf-8") as f:
        f.write("# Resultados da simulação\n")
        for fase, mecs in res.items():
            nomes, linhas = linhas_tabela(mecs)
            f.write(f"\n## {NOMES_FASE.get(fase, fase)}\n\n")
            f.write("| Métrica | " + " | ".join(nomes) + " | Melhor |\n")
            f.write("|---|" + "---|" * (len(nomes) + 1) + "\n")
            for rot, cels, mel in linhas:
                f.write(f"| {rot} | " + " | ".join(cels) + f" | {mel} |\n")
            rk = ranking(mecs)
            if len(rk) > 1 and rk[0][2] > 0:
                f.write("\n**Ranking geral:** " + " > ".join(f"{n} ({p:.2f})" for n, p, _ in rk) + "\n")
    print(f"[arquivo] {caminho}")


# ----------------------------------------------------------------------------
# Gráficos
# ----------------------------------------------------------------------------

def graficos(res, pasta):
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        print("[aviso] matplotlib não instalado (pip install matplotlib); gráficos ignorados.")
        return
    painel = [("ocupacao", "Ocupação final (%)", 1), ("eficiencia", "Eficiência útil (%)", 1),
              ("frag_interna", "Fragmentação interna (KB)", 1024), ("ponteiros", "Disco c/ ponteiros (KB)", 1024),
              ("memoria", "Memória gasta (KB)", 1024), ("espalh_medio", "Espalhamento médio (trechos)", 1),
              ("leituras", "Leituras por acesso aleatório", 1), ("movidos", "Blocos movidos", 1)]
    for fase, mecs in res.items():
        nomes = list(mecs)
        cores = [f"C{i}" for i in range(len(nomes))]
        # 1) painel de barras com barras de erro
        fig, axs = plt.subplots(2, 4, figsize=(19, 9))
        axs = axs.ravel()
        b = [0.0] * len(nomes)
        for k, rot in (("falhas_espaco", "falta de espaço"), ("falhas_frag", "frag. externa"),
                       ("falhas_outras", "outras")):
            v = [mecs[n].get(k, (0, 0, 0))[0] for n in nomes]
            if any(v):
                axs[0].bar(nomes, v, bottom=b, label=rot)
                b = [x + y for x, y in zip(b, v)]
        axs[0].set_title("Falhas de criação")
        axs[0].legend(fontsize=8)
        for ax, (k, t, div) in zip(axs[1:], painel):
            ok = [n for n in nomes if k in mecs[n]]
            if not ok:
                ax.axis("off")
                continue
            m = [mecs[n][k][0] / div for n in ok]
            d = [mecs[n][k][1] / div for n in ok]
            barras = ax.bar(ok, m, yerr=d if any(d) else None, capsize=3, color=[cores[nomes.index(n)] for n in ok])
            ax.set_title(t)
            for r, v in zip(barras, m):
                ax.text(r.get_x() + r.get_width() / 2, r.get_height(), f"{v:.1f}", ha="center", va="bottom", fontsize=8)
        for ax in axs:
            ax.tick_params(axis="x", rotation=25, labelsize=8)
            ax.grid(axis="y", alpha=.3)
        fig.suptitle(f"{NOMES_FASE.get(fase, fase)} - comparação entre mecanismos")
        fig.tight_layout()
        c1 = os.path.join(pasta, f"analise_{fase}_barras.png")
        fig.savefig(c1, dpi=130)
        plt.close(fig)
        print(f"[gráfico] {c1}")

        # 2) mapa de calor: 0 = melhor, 1 = pior em cada métrica
        ks = [k for k in CHAVES if MELHOR[k] and all(k in mecs[n] for n in nomes)
              and max(mecs[n][k][0] for n in nomes) - min(mecs[n][k][0] for n in nomes) > 1e-9]
        if len(nomes) > 1 and ks:
            mat = []
            for k in ks:
                vs = [mecs[n][k][0] for n in nomes]
                lo, hi = min(vs), max(vs)
                esc = [(v - lo) / (hi - lo) for v in vs]
                mat.append(esc if MELHOR[k] == "min" else [1 - e for e in esc])
            fig, ax = plt.subplots(figsize=(1.6 * len(nomes) + 5, 0.5 * len(ks) + 2.5))
            im = ax.imshow(mat, cmap="RdYlGn_r", vmin=0, vmax=1, aspect="auto")
            ax.set_xticks(range(len(nomes)))
            ax.set_xticklabels(nomes, rotation=20, fontsize=9)
            ax.set_yticks(range(len(ks)))
            ax.set_yticklabels([ROTULO[k] for k in ks], fontsize=9)
            for i, k in enumerate(ks):
                for j, n in enumerate(nomes):
                    ax.text(j, i, fmt(mecs[n][k][0], TIPO[k]), ha="center", va="center", fontsize=8)
            fig.colorbar(im, label="0 = melhor  ...  1 = pior (por métrica)")
            ax.set_title(f"{NOMES_FASE.get(fase, fase)} - mapa de desempenho")
            fig.tight_layout()
            c2 = os.path.join(pasta, f"analise_{fase}_mapa_calor.png")
            fig.savefig(c2, dpi=130)
            plt.close(fig)
            print(f"[gráfico] {c2}")


# ----------------------------------------------------------------------------

def main():
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except Exception:
        pass
    ap = argparse.ArgumentParser(description="Analisa resultados do simulador de alocação de arquivos")
    ap.add_argument("arquivos", nargs="+", help="arquivos .json / .csv com resultados (vários = várias execuções)")
    ap.add_argument("--saida", default="analise", help="pasta de saída (padrão: analise)")
    ap.add_argument("--sem-graficos", action="store_true")
    a = ap.parse_args()

    regs = carregar(a.arquivos)
    if not regs:
        sys.exit("Nenhum resultado válido encontrado nos arquivos informados.")
    res = agregar(regs)
    os.makedirs(a.saida, exist_ok=True)
    for fase, mecs in res.items():
        n = max(s[2] for ms in mecs.values() for s in ms.values())
        imprimir(fase, mecs, n)
    print()
    exportar_csv(res, os.path.join(a.saida, "resultados.csv"))
    exportar_md(res, os.path.join(a.saida, "resultados.md"))
    if not a.sem_graficos:
        graficos(res, a.saida)


if __name__ == "__main__":
    main()