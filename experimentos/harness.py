#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Harness de experimentos para o simulador de alocacao de arquivos em disco.

Responsabilidades:
  * montar o binario './simulador' (make) quando necessario;
  * gerar arquivos de setup, executar o simulador e guardar a saida bruta;
  * interpretar a saida em registros estruturados (por mecanismo e amostra);
  * executar a matriz de experimentos e os experimentos roteirizados;
  * gravar dados.csv e dados.json (schema compativel com include/metricas.py).

Uso:
    python3 experimentos/harness.py                  # executa tudo
    python3 experimentos/harness.py --self-test      # so o teste do parser
    python3 experimentos/harness.py --experimentos base,P3_bloco
"""

import argparse
import csv
import json
import os
import random
import re
import statistics
import subprocess
import sys
import time
from collections import OrderedDict, defaultdict
from concurrent.futures import ThreadPoolExecutor, as_completed

# ---------------------------------------------------------------------------
# Caminhos e constantes
# ---------------------------------------------------------------------------

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIR_EXP = os.path.join(RAIZ, "experimentos")
DIR_RES = os.path.join(DIR_EXP, "resultados")
DIR_RAW = os.path.join(DIR_RES, "raw")
SIMULADOR = os.path.join(RAIZ, "simulador")

MECANISMOS = ["Contigua", "Encadeada", "FAT", "I-node"]

# Ordem fixa das colunas de metricas no CSV e no JSON.
METRICAS = [
    "ocupacao", "blocos_ocupados", "total_blocos", "arquivos",
    "falhas_total", "falhas_espaco", "falhas_frag", "falhas_outras",
    "buracos", "maior_buraco", "frag_interna", "frag_interna_media",
    "bytes_uteis", "bytes_alocados", "eficiencia", "ponteiros",
    "bytes_indiretos", "bytes_ponteiros", "bytes_metadados", "memoria",
    "memoria_diretorio", "espalh_medio", "espalh_max", "leituras",
    "leituras_total", "movidos", "criados", "livres_mapa",
]

# Metricas que devem sair como inteiros (o resto e float).
METRICAS_INT = {
    "blocos_ocupados", "total_blocos", "arquivos", "falhas_total",
    "falhas_espaco", "falhas_frag", "falhas_outras", "buracos",
    "maior_buraco", "frag_interna", "bytes_uteis", "bytes_alocados",
    "ponteiros", "bytes_indiretos", "bytes_ponteiros", "bytes_metadados",
    "memoria", "memoria_diretorio", "espalh_max", "leituras_total",
    "movidos", "criados", "livres_mapa",
}

PARAMS_ORDEM = [
    "metodo", "blocos", "tam_bloco", "tam_ponteiro", "politica",
    "compactacao", "diretos", "arquivos", "tam_min", "tam_max",
    "distribuicao", "prob_remocao", "semente",
]

COLUNAS_BASE = ["experimento", "cenario", "param", "config_id",
                "semente", "mecanismo", "amostra"]

# ---------------------------------------------------------------------------
# Parser da saida do simulador
# ---------------------------------------------------------------------------

_RE_SECAO = re.compile(
    r"^---\s+(Comandos manuais|Carga automatica)\s+\(([^,)]*)(?:,\s*([^)]*))?\)\s*---\s*$")
_RE_ESTAT = re.compile(r"^===\s*Estatisticas\s+\(([^)]+)\)\s*===\s*$")
_RE_MAPA = re.compile(r"^Mapa\s+\([^)]*\):\s*(\S+)\s*$")


def _achar_int(texto, padrao, grupo=1):
    m = re.search(padrao, texto, re.MULTILINE)
    return int(m.group(grupo)) if m else None


def _achar_float(texto, padrao, grupo=1):
    m = re.search(padrao, texto, re.MULTILINE)
    return float(m.group(grupo)) if m else None


def parse_amostra(linhas, criados, livres_mapa=None):
    """Interpreta as linhas de UM bloco '=== Estatisticas ==='.

    Retorna um dicionario com as metricas encontradas. Metricas ausentes
    simplesmente nao aparecem, exceto as que tem default 0 semantico.
    'livres_mapa' (se conhecido) e o numero de blocos livres lido do mapa.
    """
    t = "\n".join(linhas)
    m = {}

    def poe(chave, valor):
        if valor is not None:
            m[chave] = valor

    # Ocupacao: X/Y blocos (Z%)
    mo = re.search(r"Ocupacao do disco:\s*(\d+)\s*/\s*(\d+)\s*blocos\s*\(([\d.]+)%\)", t)
    if mo:
        m["blocos_ocupados"] = int(mo.group(1))
        m["total_blocos"] = int(mo.group(2))
        m["ocupacao"] = float(mo.group(3))

    poe("arquivos", _achar_int(t, r"Arquivos ativos:\s*(\d+)"))
    poe("falhas_total", _achar_int(t, r"Falhas de criacao:\s*(\d+)"))
    poe("falhas_espaco", _achar_int(t, r"Falhas por falta de espaco:\s*(\d+)"))
    poe("falhas_frag", _achar_int(t, r"Falhas por fragmentacao externa:\s*(\d+)"))

    mb = re.search(r"Buracos livres:\s*(\d+)\s*\(maior buraco:\s*(\d+)\s*blocos\)", t)
    if mb:
        m["buracos"] = int(mb.group(1))
        m["maior_buraco"] = int(mb.group(2))

    mf = re.search(
        r"Fragmentacao interna:\s*(\d+)\s*bytes\s*\(media\s*([\d.]+)\s*por arquivo\)", t)
    if mf:
        m["frag_interna"] = int(mf.group(1))
        m["frag_interna_media"] = float(mf.group(2))

    me = re.search(
        r"Eficiencia util:\s*(\d+)\s*bytes uteis\s*/\s*(\d+)\s*bytes alocados\s*\(([\d.]+)%\)", t)
    if me:
        m["bytes_uteis"] = int(me.group(1))
        m["bytes_alocados"] = int(me.group(2))
        m["eficiencia"] = float(me.group(3))

    mp = re.search(
        r"Espaco em disco para localizar blocos:\s*(\d+)\s*bytes\s*"
        r"\((\d+)\s*de blocos indiretos,\s*(\d+)\s*de ponteiros,\s*"
        r"(\d+)\s*de metadados\)", t)
    if mp:
        m["ponteiros"] = int(mp.group(1))
        m["bytes_indiretos"] = int(mp.group(2))
        m["bytes_ponteiros"] = int(mp.group(3))
        m["bytes_metadados"] = int(mp.group(4))

    poe("memoria", _achar_int(t, r"Memoria em RAM:\s*(\d+)\s*bytes"))
    poe("memoria_diretorio",
        _achar_int(t, r"Memoria de diretorio em RAM:\s*(\d+)\s*bytes"))

    mes = re.search(
        r"Espalhamento dos arquivos:\s*media\s*([\d.]+)\s*trecho\(s\) por arquivo,\s*maximo\s*(\d+)", t)
    if mes:
        m["espalh_medio"] = float(mes.group(1))
        m["espalh_max"] = int(mes.group(2))

    poe("movidos", _achar_int(t, r"Blocos movidos na compactacao:\s*(\d+)"))

    ml = re.search(
        r"Leituras por acesso aleatorio:\s*media\s*([\d.]+)\s*"
        r"\((\d+)\s*acesso\(s\),\s*(\d+)\s*leitura\(s\)\)", t)
    if ml:
        m["leituras"] = float(ml.group(1))

    poe("leituras_total", _achar_int(t, r"Leituras de disco \(total\):\s*(\d+)"))

    # Falhas derivadas (default 0 quando semanticamente correto).
    if "falhas_total" not in m and any(
            k in m for k in ("falhas_espaco", "falhas_frag")):
        m["falhas_total"] = m.get("falhas_espaco", 0) + m.get("falhas_frag", 0)
    if "falhas_total" in m:
        m["falhas_outras"] = (m["falhas_total"]
                              - m.get("falhas_espaco", 0)
                              - m.get("falhas_frag", 0))

    m["criados"] = int(criados)
    if livres_mapa is not None:
        m["livres_mapa"] = int(livres_mapa)
    return m


def parse_saida(texto):
    """Divide a saida do simulador em secoes por mecanismo.

    Retorna uma lista de dicionarios:
        {"fase": "manual"|"automatica", "mecanismo": str,
         "amostras": [dict, ...], "linhas": [str, ...]}
    Cada 'estat' vira uma amostra, na ordem em que aparece.
    """
    secoes = []
    secao = None
    amostra_linhas = None
    criados = 0
    amostra_criados = 0
    mapa_livres = None
    amostra_mapa = None

    def finalizar_amostra():
        nonlocal amostra_linhas
        if secao is not None and amostra_linhas is not None:
            secao["amostras"].append(
                parse_amostra(amostra_linhas, amostra_criados, amostra_mapa))
            amostra_linhas = None

    for linha in texto.splitlines():
        msec = _RE_SECAO.match(linha.strip())
        if msec:
            finalizar_amostra()
            if secao is not None:
                secoes.append(secao)
            fase = "manual" if msec.group(1) == "Comandos manuais" else "automatica"
            secao = {
                "fase": fase,
                "mecanismo": msec.group(2).strip(),
                "amostras": [],
                "linhas": [],
            }
            criados = 0
            mapa_livres = None
            amostra_mapa = None
            continue

        if secao is None:
            continue

        # O mapa e impresso em uma linha: '.' e bloco livre. Guardamos a
        # contagem para conferir a invariante ocupados + livres == total.
        mmapa = _RE_MAPA.match(linha.strip())
        if mmapa:
            mapa_livres = mmapa.group(1).count(".")

        mest = _RE_ESTAT.match(linha.strip())
        if mest:
            finalizar_amostra()
            amostra_linhas = []
            amostra_criados = criados
            amostra_mapa = mapa_livres
            secao["linhas"].append(linha)
            continue

        if "criado: " in linha:
            criados += 1
        secao["linhas"].append(linha)
        if amostra_linhas is not None:
            amostra_linhas.append(linha)

    finalizar_amostra()
    if secao is not None:
        secoes.append(secao)
    return secoes


# ---------------------------------------------------------------------------
# Configuracao base e geracao de setups
# ---------------------------------------------------------------------------

def config_base():
    return {
        "metodo": "todos",
        "blocos": 512,
        "tam_bloco": 512,
        "tam_ponteiro": 4,
        "politica": "first",
        "compactacao": "nao",
        "diretos": 4,
        "arquivos": 1000,
        "tam_min": 1024,
        "tam_max": 131072,
        "distribuicao": "uniforme",
        "prob_remocao": 0.3,
        "semente": 1,
    }


def _fmt_valor(v):
    if isinstance(v, float):
        return f"{v:g}"
    return str(v)


def gerar_setup(spec):
    cfg = spec["config"]
    linhas = [f"{k}={_fmt_valor(cfg[k])}" for k in PARAMS_ORDEM]
    linhas.append("---")
    linhas.extend(spec.get("comandos", []))
    return "\n".join(linhas) + "\n"


def _spec(experimento, cenario, param, config_id, seed, config, comandos=None,
          fase="automatica", meta=None):
    cfg = dict(config)
    cfg["semente"] = seed  # a semente sempre acompanha a execucao
    return {
        "experimento": experimento,
        "cenario": cenario,
        "param": param,
        "config_id": config_id,
        "seed": seed,
        "config": cfg,
        "comandos": comandos or [],
        "fase": fase,
        "meta": meta or {},
    }


# ---------------------------------------------------------------------------
# Geradores dos experimentos roteirizados
# ---------------------------------------------------------------------------

def gerar_evolucao(seed):
    """Sequencia manual do experimento E_evolucao (31 amostras)."""
    rng = random.Random(seed)
    cmds = []
    vivos = []
    for i in range(120):
        nome = f"A{i:03d}"
        cmds.append(f"criar {nome} {rng.randint(1024, 4096)}")
        vivos.append(nome)
    for k in range(30):
        vitima = vivos.pop(rng.randrange(len(vivos)))
        cmds.append(f"remover {vitima}")
        nome = f"B{k:03d}"
        cmds.append(f"criar {nome} {rng.randint(1024, 4096)}")
        vivos.append(nome)
        cmds.append("estat")
    cmds.append("estat")
    return cmds


def _primeiro_buraco(ocupado, nb):
    """Indice do primeiro buraco (first-fit) com 'nb' blocos, ou -1.

    Modelo exato da alocacao contigua sem compactacao: percorre os blocos do
    menor indice para o maior e devolve o inicio da primeira sequencia livre
    suficientemente grande.
    """
    n = len(ocupado)
    i = 0
    while i < n:
        if ocupado[i]:
            i += 1
            continue
        j = i
        while j < n and not ocupado[j]:
            j += 1
        if j - i >= nb:
            return i
        i = j
    return -1


def gerar_evolucao2(g, seed):
    """Sequencia manual do experimento E_evolucao2 (31 amostras).

    Preenche ate 'g' da capacidade, depois faz 30 pares remove+cria. O modelo
    first-fit local garante que 'remover' atinge um arquivo realmente vivo.
    """
    rng = random.Random(seed)
    n = 256
    ocupado = [False] * n
    vivos = {}  # nome -> lista de blocos ocupados

    def criar(nome, tamanho):
        nb = (tamanho + 511) // 512
        inicio = _primeiro_buraco(ocupado, nb)
        if inicio < 0:
            return False
        faixa = list(range(inicio, inicio + nb))
        for b in faixa:
            ocupado[b] = True
        vivos[nome] = faixa
        return True

    cmds = []
    total = 0
    i = 0
    alvo = g * n
    while total < alvo:
        tamanho = rng.randint(1024, 4096)
        nome = f"A{i:03d}"
        cmds.append(f"criar {nome} {tamanho}")
        total += (tamanho + 511) // 512
        criar(nome, tamanho)
        i += 1

    for k in range(30):
        if vivos:
            vitima = rng.choice(list(vivos))
            for b in vivos.pop(vitima):
                ocupado[b] = False
            cmds.append(f"remover {vitima}")
        nome = f"B{k:03d}"
        tamanho = rng.randint(1024, 4096)
        cmds.append(f"criar {nome} {tamanho}")
        criar(nome, tamanho)
        cmds.append("estat")
    cmds.append("estat")
    return cmds


def gerar_limiar(t, seed):
    """Sequencia manual do experimento E_limiar.

    Enche o disco (256 blocos) com arquivos pequenos que cabem, remove
    arquivos vivos em ordem aleatoria ate a ocupacao estimada cair para t%, e
    entao tenta criar 'Z' pedindo TODO o espaco livre restante
    (livre * 512 bytes). Emite 'estat' imediatamente antes e depois de 'Z',
    de modo que as duas amostras isolam exatamente essa criacao.

    A fase de enchimento usa um modelo first-fit local identico ao do
    simulador (alocacao contigua, politica first). Cada arquivo e escolhido
    para caber no espaco ainda livre, portanto TODA criacao inicial vence e
    todo 'remover' atinge um arquivo realmente vivo; o disco fica cheio sem
    buracos preexistentes.
    """
    rng = random.Random(seed)
    n = 256
    ocupado = [False] * n
    vivos = {}  # nome -> lista de blocos ocupados
    cmds = []

    def criar(nome, nb):
        inicio = _primeiro_buraco(ocupado, nb)
        if inicio < 0:
            return False
        faixa = list(range(inicio, inicio + nb))
        for b in faixa:
            ocupado[b] = True
        vivos[nome] = faixa
        return True

    # Enchimento: arquivos de 2 a 16 blocos ate restar menos que o minimo;
    # o ultimo arquivo completa exatamente o que sobrou. Assim nao ha falha
    # nem buraco residual.
    usado = 0
    i = 0
    while True:
        restante = n - usado
        if restante == 0:
            break
        if restante < 2:
            nb = restante
        else:
            nb = rng.randint(2, min(16, restante))
        nome = f"C{i:03d}"
        cmds.append(f"criar {nome} {nb * 512}")
        criar(nome, nb)
        usado += nb
        i += 1

    alvo = t / 100.0 * n
    soma = sum(len(faixa) for faixa in vivos.values())
    ordem = list(vivos.keys())
    rng.shuffle(ordem)
    for nome in ordem:
        if soma <= alvo:
            break
        faixa = vivos.pop(nome)
        for b in faixa:
            ocupado[b] = False
        soma -= len(faixa)
        # Emite o comando real: sem isto o disco do simulador nunca liberava
        # os blocos e a ocupacao final ficava presa em ~100%.
        cmds.append(f"remover {nome}")

    livre = n - soma
    cmds.append("estat")
    cmds.append(f"criar Z {livre * 512}")
    cmds.append("estat")
    meta = {"livre_estimado": livre, "t": t, "soma_estimada": soma}
    return cmds, meta


def resultado_limiar(amostras):
    """Classifica a criacao final de 'Z' comparando as duas amostras.

    frag   -> falhas_frag aumentou (espaco total suficiente, nao contiguo);
    espaco -> falhas_espaco aumentou (espaco total insuficiente);
    ok     -> nenhuma das duas aumentou (a alocacao coube).
    """
    if len(amostras) < 2:
        return "desconhecido"
    antes, depois = amostras[0], amostras[1]
    if depois.get("falhas_frag", 0) > antes.get("falhas_frag", 0):
        return "frag"
    if depois.get("falhas_espaco", 0) > antes.get("falhas_espaco", 0):
        return "espaco"
    return "ok"


# ---------------------------------------------------------------------------
# Matriz de experimentos
# ---------------------------------------------------------------------------

def construir_specs():
    specs = []
    base = config_base()

    # --- base: tabela comparativa final (40 sementes) ------------------
    for s in range(1, 41):
        specs.append(_spec("base", "base", "base", "base", s, dict(base)))

    # --- A_tam_bloco: capacidade total constante (256 KB) --------------
    for tb in (512, 2048, 4096):
        cfg = dict(base)
        cfg["tam_bloco"] = tb
        cfg["blocos"] = 262144 // tb
        for s in range(1, 21):
            specs.append(_spec("A_tam_bloco", "A_tam_bloco", f"tam_bloco={tb}",
                               f"A_tam_bloco_{tb}", s, dict(cfg)))

    # --- B_perfil: distribuicao de tamanhos ---------------------------
    for dist in ("uniforme", "pequenos"):
        cfg = dict(base)
        cfg["distribuicao"] = dist
        for s in range(1, 21):
            specs.append(_spec("B_perfil", "B_perfil", f"distribuicao={dist}",
                               f"B_perfil_{dist}", s, dict(cfg)))

    # --- C_remocao: probabilidade de remocao --------------------------
    for pr in (0.1, 0.3, 0.5):
        cfg = dict(base)
        cfg["prob_remocao"] = pr
        for s in range(1, 21):
            specs.append(_spec("C_remocao", "C_remocao", f"prob_remocao={pr:.1f}",
                               f"C_remocao_{pr:.1f}", s, dict(cfg)))

    # --- P1_contigua: base para o limiar de fragmentacao externa ------
    cfg = dict(base)
    cfg["metodo"] = "contigua"
    for s in range(1, 21):
        specs.append(_spec("P1_contigua", "P1_contigua", "contigua",
                           "P1_contigua", s, dict(cfg)))

    # --- P1_politicas: politica x compactacao -------------------------
    for pol in ("first", "best", "worst"):
        for comp in ("nao", "sim"):
            cfg = dict(base)
            cfg["metodo"] = "contigua"
            cfg["politica"] = pol
            cfg["compactacao"] = comp
            for s in range(1, 21):
                specs.append(_spec(
                    "P1_politicas", "P1_politicas",
                    f"politica={pol}|compactacao={comp}",
                    f"P1_politicas_{pol}_{comp}", s, dict(cfg)))

    # --- P2_pequenos: arquivos que cabem nos D ponteiros diretos ------
    cfg = dict(base)
    cfg["tam_min"] = 512
    cfg["tam_max"] = 2048
    cfg["distribuicao"] = "pequenos"
    for s in range(1, 21):
        specs.append(_spec("P2_pequenos", "P2_pequenos", "pequenos",
                           "P2_pequenos", s, dict(cfg)))

    # --- P3_bloco: fragmentacao interna vs tamanho de bloco -----------
    for tb in (512, 1024, 2048, 4096, 8192):
        cfg = dict(base)
        cfg["tam_bloco"] = tb
        cfg["blocos"] = 262144 // tb
        cfg["tam_min"] = 512
        cfg["tam_max"] = 2048
        cfg["distribuicao"] = "pequenos"
        for s in range(1, 21):
            specs.append(_spec("P3_bloco", "P3_bloco", f"tam_bloco={tb}",
                               f"P3_bloco_{tb}", s, dict(cfg)))

    # --- P4_leituras: leituras vs probabilidade de remocao ------------
    for pr in (0.0, 0.1, 0.2, 0.3, 0.4, 0.5):
        cfg = dict(base)
        cfg["prob_remocao"] = pr
        for s in range(1, 21):
            specs.append(_spec("P4_leituras", "P4_leituras",
                               f"prob_remocao={pr:.1f}",
                               f"P4_leituras_{pr:.1f}", s, dict(cfg)))

    # --- D_capacidade: capacidade do disco a carga constante ----------
    for nb in (128, 256, 512, 1024, 2048):
        cfg = dict(base)
        cfg["blocos"] = nb
        cfg["tam_bloco"] = 512
        for s in range(1, 21):
            specs.append(_spec("D_capacidade", "D_capacidade", f"blocos={nb}",
                               f"D_capacidade_{nb}", s, dict(cfg)))

    # --- P5_ponteiros: tamanho do ponteiro na lista encadeada ---------
    for p in (2, 4, 8, 16):
        cfg = dict(base)
        cfg["tam_ponteiro"] = p
        cfg["tam_bloco"] = 512
        for s in range(1, 21):
            specs.append(_spec("P5_ponteiros", "P5_ponteiros", f"p={p}",
                               f"P5_ponteiros_p{p}", s, dict(cfg)))

    # --- P6_diretos: numero de ponteiros diretos do i-node ------------
    for d in (1, 2, 4, 8, 16, 32):
        cfg = dict(base)
        cfg["diretos"] = d
        cfg["tam_bloco"] = 512
        cfg["tam_ponteiro"] = 4
        for s in range(1, 21):
            specs.append(_spec("P6_diretos", "P6_diretos", f"diretos={d}",
                               f"P6_diretos_{d}", s, dict(cfg)))

    # --- E_evolucao: serie temporal de fragmentacao externa -----------
    cfg = dict(base)
    cfg.update({"metodo": "contigua", "blocos": 256, "tam_bloco": 512,
                "politica": "first", "compactacao": "nao", "arquivos": 0})
    for s in range(1, 11):
        specs.append(_spec("E_evolucao", "E_evolucao", "evolucao",
                           "E_evolucao", s, dict(cfg), gerar_evolucao(s),
                           fase="manual"))

    # --- E_evolucao2: ocupacao na primeira falha por frag. externa ----
    for g in (0.40, 0.50, 0.60, 0.70, 0.80, 0.90):
        for s in range(1, 31):
            specs.append(_spec(
                "E_evolucao2", "E_evolucao2", f"g={g:.2f}",
                f"E_evolucao2_g{int(round(g * 100)):03d}", s, dict(cfg),
                gerar_evolucao2(g, s), fase="manual", meta={"g": g}))

    # --- E_limiar: limiar de fragmentacao externa ---------------------
    for t in (40, 60, 75, 85, 90, 92, 94, 95, 96, 98, 99):
        for s in range(1, 31):
            cmds, meta = gerar_limiar(t, s)
            specs.append(_spec("E_limiar", "E_limiar", f"t={t}",
                               f"E_limiar_t{t:02d}", s, dict(cfg), cmds,
                               fase="manual", meta=meta))

    return specs


# ---------------------------------------------------------------------------
# Execucao e montagem dos registros
# ---------------------------------------------------------------------------

def _executar_uma(spec, forcar):
    cid = spec["config_id"]
    base_nome = f"{cid}_s{spec['seed']:02d}"
    caminho_setup = os.path.join(DIR_RAW, base_nome + ".setup")
    caminho_raw = os.path.join(DIR_RAW, base_nome + ".txt")

    setup = gerar_setup(spec)
    with open(caminho_setup, "w", encoding="utf-8") as f:
        f.write(setup)

    reutilizado = False
    if (not forcar and os.path.exists(caminho_raw)
            and os.path.getsize(caminho_raw) > 0):
        with open(caminho_raw, "r", encoding="utf-8", errors="replace") as f:
            saida = f.read()
        reutilizado = True
    else:
        try:
            proc = subprocess.run(
                [SIMULADOR, caminho_setup], cwd=RAIZ,
                capture_output=True, text=True, encoding="utf-8",
                errors="replace", timeout=300)
        except (OSError, subprocess.SubprocessError) as e:
            return {"spec": spec, "erro": f"falha ao executar: {e}", "rows": []}
        if proc.returncode != 0:
            return {"spec": spec,
                    "erro": f"codigo de saida {proc.returncode}: "
                            f"{(proc.stderr or '').strip()[:200]}",
                    "rows": []}
        saida = proc.stdout
        with open(caminho_raw, "w", encoding="utf-8") as f:
            f.write(saida)

    secoes = parse_saida(saida)
    rows = _montar_rows(spec, secoes)
    if not rows:
        return {"spec": spec, "erro": "nenhum registro extraido da saida",
                "rows": [], "reutilizado": reutilizado}
    return {"spec": spec, "erro": None, "rows": rows,
            "reutilizado": reutilizado}


def _montar_rows(spec, secoes):
    rows = []
    for secao in secoes:
        if secao["fase"] != spec["fase"]:
            continue
        if not secao["amostras"]:
            continue
        resultado = ""
        livre_estimado = ""
        if spec["experimento"] == "E_limiar":
            resultado = resultado_limiar(secao["amostras"])
            livre_estimado = spec.get("meta", {}).get("livre_estimado", "")
        for idx, amostra in enumerate(secao["amostras"]):
            row = {
                "experimento": spec["experimento"],
                "cenario": spec["cenario"],
                "param": spec["param"],
                "config_id": spec["config_id"],
                "semente": spec["seed"],
                "mecanismo": secao["mecanismo"],
                "amostra": idx,
            }
            for k in METRICAS:
                if k in amostra:
                    row[k] = amostra[k]
            row["resultado"] = resultado
            row["livre_estimado"] = livre_estimado
            rows.append(row)
    return rows


def garantir_binario():
    if os.path.exists(SIMULADOR) and os.access(SIMULADOR, os.X_OK):
        return True
    print("[harness] binario ausente; executando 'make'...")
    proc = subprocess.run(["make"], cwd=RAIZ)
    return proc.returncode == 0 and os.path.exists(SIMULADOR)


# ---------------------------------------------------------------------------
# Escrita dos resultados
# ---------------------------------------------------------------------------

def _valor_csv(v):
    if isinstance(v, bool):
        return int(v)
    if isinstance(v, float):
        return repr(v)
    return v


def escrever_csv(rows, caminho):
    colunas = COLUNAS_BASE + METRICAS + ["resultado", "livre_estimado"]
    with open(caminho, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=colunas, extrasaction="ignore")
        w.writeheader()
        for r in rows:
            w.writerow({k: _valor_csv(r.get(k, "")) for k in colunas})


def escrever_json(rows, caminho):
    saida = []
    for r in rows:
        d = OrderedDict()
        d["execucao"] = f"{r['config_id']}_s{r['semente']:02d}"
        d["fase"] = r["cenario"]
        d["experimento"] = r["experimento"]
        d["cenario"] = r["cenario"]
        d["param"] = r["param"]
        d["config_id"] = r["config_id"]
        d["semente"] = r["semente"]
        d["mecanismo"] = r["mecanismo"]
        d["amostra"] = r["amostra"]
        for k in METRICAS:
            if k in r and r[k] != "":
                d[k] = r[k]
        if r.get("resultado"):
            d["resultado"] = r["resultado"]
        if r.get("livre_estimado") not in ("", None):
            d["livre_estimado"] = r["livre_estimado"]
        saida.append(d)
    with open(caminho, "w", encoding="utf-8") as f:
        json.dump(saida, f, ensure_ascii=False, indent=1)


# ---------------------------------------------------------------------------
# Sumario no console
# ---------------------------------------------------------------------------

def resumo_base(rows):
    base = [r for r in rows if r["cenario"] == "base"]
    print("\n" + "=" * 78)
    print("Resumo do experimento 'base' (media +/- desvio por mecanismo)")
    print("=" * 78)
    for mec in MECANISMOS:
        rs = [r for r in base if r["mecanismo"] == mec]
        if not rs:
            continue
        print(f"\n[{mec}]  n={len(rs)}")
        for k in METRICAS:
            vals = [float(r[k]) for r in rs if k in r and r[k] != ""]
            if not vals:
                continue
            media = statistics.mean(vals)
            desvio = statistics.stdev(vals) if len(vals) > 1 else 0.0
            if k in METRICAS_INT:
                print(f"  {k:<20} {media:12.2f} +/- {desvio:.2f}")
            else:
                print(f"  {k:<20} {media:12.4f} +/- {desvio:.4f}")


def _num(v):
    if v in ("", None):
        return None
    try:
        return float(v)
    except (TypeError, ValueError):
        return None


def _amostras_finais(rows, experimento):
    """Uma linha por (param, semente): a de maior 'amostra'."""
    finais = {}
    for r in rows:
        if r["experimento"] != experimento:
            continue
        chave = (r["param"], int(r["semente"]))
        anterior = finais.get(chave)
        if anterior is None or int(r["amostra"]) > int(anterior["amostra"]):
            finais[chave] = r
    return finais


def escrever_limiar_evolucao(rows):
    """Grava resultados/limiar_evolucao.csv (uma linha por g, semente)."""
    evo = [r for r in rows if r["experimento"] == "E_evolucao2"]
    if not evo:
        return
    grupos = defaultdict(dict)
    for r in evo:
        grupos[(r["param"], int(r["semente"]))][int(r["amostra"])] = r

    linhas = []
    for (param, seed), por_amostra in grupos.items():
        amostras = sorted(por_amostra)
        g = float(param.split("=")[1])
        final = por_amostra[amostras[-1]]
        passo = None
        ocup_frag = ""
        for a in amostras:
            if float(por_amostra[a].get("falhas_frag", 0) or 0) > 0:
                passo = a
                ocup_frag = por_amostra[a].get("ocupacao", "")
                break
        linhas.append([
            f"{g:.2f}", seed, ocup_frag,
            "" if passo is None else passo,
            final.get("ocupacao", ""),
            final.get("falhas_frag", ""),
            0 if passo is None else 1,
        ])
    linhas.sort(key=lambda x: (x[0], x[1]))

    caminho = os.path.join(DIR_RES, "limiar_evolucao.csv")
    with open(caminho, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["g", "semente", "ocupacao_no_primeiro_frag",
                    "passo_primeiro_frag", "ocupacao_final",
                    "falhas_frag_total", "tem_frag"])
        w.writerows(linhas)
    print(f"[harness] limiar_evolucao.csv -> {caminho}")


def escrever_limiar(rows):
    """Grava resultados/limiar.csv (uma linha por t, semente)."""
    finais = _amostras_finais(rows, "E_limiar")
    if not finais:
        return
    linhas = []
    for (param, seed), r in finais.items():
        t = int(param.split("=")[1])
        linhas.append([t, seed, r.get("ocupacao", ""), r.get("maior_buraco", ""),
                       r.get("buracos", ""), r.get("livre_estimado", ""),
                       r.get("resultado", "")])
    linhas.sort(key=lambda x: (x[0], x[1]))
    caminho = os.path.join(DIR_RES, "limiar.csv")
    with open(caminho, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["t", "semente", "ocupacao_final", "maior_buraco",
                    "buracos", "livre_estimado", "resultado"])
        w.writerows(linhas)
    print(f"[harness] limiar.csv -> {caminho}")


def resumo_limiar(rows):
    """Distribuicao de resultados por alvo de ocupacao (E_limiar)."""
    finais = _amostras_finais(rows, "E_limiar")
    if not finais:
        return
    por_t = defaultdict(lambda: {"frag": 0, "espaco": 0, "ok": 0, "desconhecido": 0})
    for (param, _seed), r in finais.items():
        t = int(param.split("=")[1])
        res = (r.get("resultado") or "desconhecido").strip()
        por_t[t][res if res in por_t[t] else "desconhecido"] += 1

    print("\n" + "=" * 78)
    print("E_limiar: resultado da criacao final por ocupacao alvo")
    print("=" * 78)
    print(f"{'t (%)':>6} {'N':>4} {'frag':>8} {'espaco':>8} {'ok':>8} {'P(frag)':>9}")
    fracoes = []
    for t in sorted(por_t):
        c = por_t[t]
        n = sum(c.values())
        pf = c["frag"] / n if n else 0.0
        fracoes.append(pf)
        print(f"{t:>6} {n:>4} {c['frag']:>8} {c['espaco']:>8} {c['ok']:>8} {pf:>9.2f}")
    if fracoes and max(fracoes) == 0.0:
        print("[harness] AVISO: P(frag)=0 em todos os alvos (fig_limiar sera uma reta em 0).")
    elif fracoes and min(fracoes) == 1.0:
        print("[harness] AVISO: P(frag)=1 em todos os alvos; como 'Z' pede TODO o "
              "espaco livre, o evento medido e 'espaco livre contiguo', raro em "
              "qualquer ocupacao. fig_limiar sera uma reta em 1.")


def resumo_evolucao2(rows):
    """Ocupacao na primeira falha por frag. externa, por nivel de enchimento."""
    grupos = defaultdict(dict)
    for r in rows:
        if r["experimento"] != "E_evolucao2":
            continue
        g = float(r["param"].split("=")[1])
        grupos[(g, int(r["semente"]))][int(r["amostra"])] = r
    if not grupos:
        return

    por_g = defaultdict(lambda: {"onsets": [], "sem": 0, "finais": []})
    for (g, _seed), por_amostra in grupos.items():
        amostras = sorted(por_amostra)
        achou = None
        for a in amostras:
            if float(por_amostra[a].get("falhas_frag", 0) or 0) > 0:
                achou = float(por_amostra[a]["ocupacao"])
                break
        por_g[g]["finais"].append(float(por_amostra[amostras[-1]]["ocupacao"]))
        if achou is None:
            por_g[g]["sem"] += 1
        else:
            por_g[g]["onsets"].append(achou)

    onsets_todos = [v for d in por_g.values() for v in d["onsets"]]
    print("\n" + "=" * 78)
    print("E_evolucao2: ocupacao na primeira falha por fragmentacao externa")
    print("=" * 78)
    print(f"{'g':>5} {'N':>4} {'com_frag':>9} {'sem_frag':>9} "
          f"{'mediana':>9} {'min':>7} {'max':>7} {'ocup_final':>11}")
    for g in sorted(por_g):
        d = por_g[g]
        ons = sorted(d["onsets"])
        med = statistics.median(ons) if ons else float("nan")
        mn = min(ons) if ons else float("nan")
        mx = max(ons) if ons else float("nan")
        mf = statistics.mean(d["finais"]) if d["finais"] else float("nan")
        print(f"{g:>5.2f} {len(d['onsets']) + d['sem']:>4} {len(ons):>9} "
              f"{d['sem']:>9} {med:>9.2f} {mn:>7.2f} {mx:>7.2f} {mf:>11.2f}")
    if onsets_todos:
        print(f"\n[harness] onset global: mediana {statistics.median(onsets_todos):.2f}% "
              f"(min {min(onsets_todos):.2f}%, max {max(onsets_todos):.2f}%; "
              f"n={len(onsets_todos)} execucoes com frag)")
    else:
        print("\n[harness] AVISO: nenhuma falha por fragmentacao externa observada.")


def verificar_invariantes(rows):
    """Confere as invariantes de consistencia sobre TODAS as linhas."""
    manuais = {"E_evolucao", "E_evolucao2", "E_limiar"}
    viol = {"criados+falhas=1000": 0, "frag/arquivos=media": 0,
            "uteis/alocados=eficiencia": 0, "falhas_total=soma": 0,
            "ocupados+livres_mapa=total": 0, "espalh_max>=espalh_medio": 0}
    for r in rows:
        arq = _num(r.get("arquivos"))
        fi = _num(r.get("frag_interna"))
        fm = _num(r.get("frag_interna_media"))
        bu = _num(r.get("bytes_uteis"))
        ba = _num(r.get("bytes_alocados"))
        ef = _num(r.get("eficiencia"))
        ft = _num(r.get("falhas_total"))
        fe = _num(r.get("falhas_espaco"))
        ff = _num(r.get("falhas_frag"))
        fo = _num(r.get("falhas_outras"))
        bo = _num(r.get("blocos_ocupados"))
        tb = _num(r.get("total_blocos"))
        lm = _num(r.get("livres_mapa"))
        em = _num(r.get("espalh_medio"))
        ex = _num(r.get("espalh_max"))
        cr = _num(r.get("criados"))

        if r["experimento"] not in manuais and cr is not None and ft is not None:
            if abs(cr + ft - 1000.0) > 1e-9:
                viol["criados+falhas=1000"] += 1
        if arq and arq > 0 and fi is not None and fm is not None:
            if abs(fi / arq - fm) > 0.02:
                viol["frag/arquivos=media"] += 1
        if ba and ba > 0 and bu is not None and ef is not None:
            if abs(100.0 * bu / ba - ef) > 0.02:
                viol["uteis/alocados=eficiencia"] += 1
        if ft is not None and fe is not None and ff is not None and fo is not None:
            if abs(ft - (fe + ff + fo)) > 1e-9:
                viol["falhas_total=soma"] += 1
        if bo is not None and tb is not None and lm is not None:
            if abs(bo - (tb - lm)) > 1e-9:
                viol["ocupados+livres_mapa=total"] += 1
        if em is not None and ex is not None and ex < em - 1e-9:
            viol["espalh_max>=espalh_medio"] += 1

    print("\n" + "=" * 78)
    print("Invariantes de consistencia (numero de violacoes)")
    print("=" * 78)
    for k, v in viol.items():
        print(f"  {k:<28} {v}")
    return viol




GOLDEN = """--- Comandos manuais (Contigua) ---
Arquivo 'A' criado: 3 bloco(s) de dados nos blocos 0, 1, 2.
Leitura 'A' (offset 100): bloco fisico 0, 1 leitura(s) de disco.
=== Estatisticas (Contigua) ===
Ocupacao do disco: 3/16 blocos (18.75%)
Arquivos ativos: 1
Falhas de criacao: 0
Falhas por falta de espaco: 0
Falhas por fragmentacao externa: 0
Buracos livres: 1 (maior buraco: 13 blocos)
Fragmentacao interna: 36 bytes (media 36.00 por arquivo)
Eficiencia util: 1500 bytes uteis / 1536 bytes alocados (97.66%)
Espaco em disco para localizar blocos: 0 bytes (0 de blocos indiretos, 0 de ponteiros, 0 de metadados)
Memoria em RAM: 0 bytes (contiguas)
Memoria de diretorio em RAM: 32 bytes
Espalhamento dos arquivos: media 1.00 trecho(s) por arquivo, maximo 1
Blocos movidos na compactacao: 0
Leituras por acesso aleatorio: media 1.00 (1 acesso(s), 1 leitura(s))
Leituras de disco (total): 1
Arquivo 'B' criado: 6 bloco(s) de dados nos blocos 3, 4, 5, 6, 7, 8.
=== Estatisticas (Contigua) ===
Ocupacao do disco: 9/16 blocos (56.25%)
Arquivos ativos: 2
Falhas de criacao: 0
Falhas por falta de espaco: 0
Falhas por fragmentacao externa: 0
Buracos livres: 1 (maior buraco: 7 blocos)
Fragmentacao interna: 108 bytes (media 54.00 por arquivo)
Eficiencia util: 4500 bytes uteis / 4608 bytes alocados (97.66%)
Espaco em disco para localizar blocos: 0 bytes (0 de blocos indiretos, 0 de ponteiros, 0 de metadados)
Memoria em RAM: 0 bytes (contiguas)
Memoria de diretorio em RAM: 64 bytes
Espalhamento dos arquivos: media 1.00 trecho(s) por arquivo, maximo 1
Blocos movidos na compactacao: 0
Leituras por acesso aleatorio: media 1.00 (1 acesso(s), 1 leitura(s))
Leituras de disco (total): 1

--- Comandos manuais (Encadeada) ---
Arquivo 'A' criado: 3 bloco(s) de dados nos blocos 0, 1, 2.
Leitura 'A' (offset 100): bloco fisico 0, 1 leitura(s) de disco.
=== Estatisticas (Encadeada) ===
Ocupacao do disco: 3/16 blocos (18.75%)
Arquivos ativos: 1
Falhas de criacao: 0
Falhas por falta de espaco: 0
Falhas por fragmentacao externa: 0
Buracos livres: 1 (maior buraco: 13 blocos)
Fragmentacao interna: 24 bytes (media 24.00 por arquivo)
Eficiencia util: 1500 bytes uteis / 1536 bytes alocados (97.66%)
Espaco em disco para localizar blocos: 12 bytes (0 de blocos indiretos, 12 de ponteiros, 0 de metadados)
Memoria em RAM: 0 bytes (encadeada)
Memoria de diretorio em RAM: 32 bytes
Espalhamento dos arquivos: media 1.00 trecho(s) por arquivo, maximo 1
Blocos movidos na compactacao: 0
Leituras por acesso aleatorio: media 1.00 (1 acesso(s), 1 leitura(s))
Leituras de disco (total): 1

--- Carga automatica (Contigua, 3 arquivos) ---
Arquivo 'F0' criado: 3 bloco(s) de dados nos blocos 0, 1, 2.
Leitura 'F0' (offset 981): bloco fisico 1, 1 leitura(s) de disco.
Arquivo 'F1' criado: 8 bloco(s) de dados nos blocos 3, 4, 5, 6, 7, 8, 9, 10.
Leitura 'F1' (offset 1836): bloco fisico 6, 1 leitura(s) de disco.
Falha ao criar 'F2': falta de espaco (precisa de 6, ha 5 livres).
Leitura 'F0' (offset 630): bloco fisico 1, 1 leitura(s) de disco.
Mapa (Contigua): FFFFFFFFFFF.....
=== Estatisticas (Contigua) ===
Ocupacao do disco: 11/16 blocos (68.75%)
Arquivos ativos: 2
Falhas de criacao: 1
Falhas por falta de espaco: 1
Falhas por fragmentacao externa: 0
Buracos livres: 1 (maior buraco: 5 blocos)
Fragmentacao interna: 344 bytes (media 172.00 por arquivo)
Eficiencia util: 5288 bytes uteis / 5632 bytes alocados (93.89%)
Espaco em disco para localizar blocos: 0 bytes (0 de blocos indiretos, 0 de ponteiros, 0 de metadados)
Memoria em RAM: 0 bytes (contiguas)
Memoria de diretorio em RAM: 64 bytes
Espalhamento dos arquivos: media 1.00 trecho(s) por arquivo, maximo 1
Blocos movidos na compactacao: 0
Leituras por acesso aleatorio: media 1.00 (3 acesso(s), 3 leitura(s))
Leituras de disco (total): 3
"""


def self_test():
    falhas = []

    def checa(nome, obtido, esperado):
        if obtido != esperado:
            falhas.append(f"{nome}: obtido={obtido!r} esperado={esperado!r}")

    secoes = parse_saida(GOLDEN)
    checa("num_secoes", len(secoes), 3)
    if len(secoes) == 3:
        s0, s1, s2 = secoes
        checa("s0_fase", s0["fase"], "manual")
        checa("s0_mec", s0["mecanismo"], "Contigua")
        checa("s0_n_amostras", len(s0["amostras"]), 2)
        if len(s0["amostras"]) == 2:
            a = s0["amostras"][0]
            checa("a0_ocupacao", a.get("ocupacao"), 18.75)
            checa("a0_blocos", (a.get("blocos_ocupados"), a.get("total_blocos")), (3, 16))
            checa("a0_arquivos", a.get("arquivos"), 1)
            checa("a0_falhas_total", a.get("falhas_total"), 0)
            checa("a0_falhas_outras", a.get("falhas_outras"), 0)
            checa("a0_buracos", a.get("buracos"), 1)
            checa("a0_maior_buraco", a.get("maior_buraco"), 13)
            checa("a0_frag_interna", a.get("frag_interna"), 36)
            checa("a0_frag_media", a.get("frag_interna_media"), 36.0)
            checa("a0_bytes_uteis", a.get("bytes_uteis"), 1500)
            checa("a0_bytes_alocados", a.get("bytes_alocados"), 1536)
            checa("a0_eficiencia", a.get("eficiencia"), 97.66)
            checa("a0_ponteiros", a.get("ponteiros"), 0)
            checa("a0_memoria", a.get("memoria"), 0)
            checa("a0_mem_dir", a.get("memoria_diretorio"), 32)
            checa("a0_espalh_medio", a.get("espalh_medio"), 1.0)
            checa("a0_espalh_max", a.get("espalh_max"), 1)
            checa("a0_leituras", a.get("leituras"), 1.0)
            checa("a0_leituras_total", a.get("leituras_total"), 1)
            checa("a0_movidos", a.get("movidos"), 0)
            checa("a0_criados", a.get("criados"), 1)
            b = s0["amostras"][1]
            checa("a1_ocupacao", b.get("ocupacao"), 56.25)
            checa("a1_criados", b.get("criados"), 2)
            checa("a1_frag_interna", b.get("frag_interna"), 108)
            checa("a1_mem_dir", b.get("memoria_diretorio"), 64)

        checa("s1_mec", s1["mecanismo"], "Encadeada")
        e = s1["amostras"][0]
        checa("e_ponteiros", e.get("ponteiros"), 12)
        checa("e_bytes_ponteiros", e.get("bytes_ponteiros"), 12)
        checa("e_frag_interna", e.get("frag_interna"), 24)

        checa("s2_fase", s2["fase"], "automatica")
        checa("s2_mec", s2["mecanismo"], "Contigua")
        checa("s2_n_amostras", len(s2["amostras"]), 1)
        c = s2["amostras"][0]
        checa("c_ocupacao", c.get("ocupacao"), 68.75)
        checa("c_arquivos", c.get("arquivos"), 2)
        checa("c_falhas_total", c.get("falhas_total"), 1)
        checa("c_falhas_espaco", c.get("falhas_espaco"), 1)
        checa("c_falhas_frag", c.get("falhas_frag"), 0)
        checa("c_falhas_outras", c.get("falhas_outras"), 0)
        checa("c_frag_interna", c.get("frag_interna"), 344)
        checa("c_frag_media", c.get("frag_interna_media"), 172.0)
        checa("c_bytes_uteis", c.get("bytes_uteis"), 5288)
        checa("c_bytes_alocados", c.get("bytes_alocados"), 5632)
        checa("c_eficiencia", c.get("eficiencia"), 93.89)
        checa("c_leituras_total", c.get("leituras_total"), 3)
        checa("c_criados", c.get("criados"), 2)
        checa("c_livres_mapa", c.get("livres_mapa"), 5)

    # Tolerancia: linha ausente nao vira zero (exceto default semantico).
    mini = "=== Estatisticas (FAT) ===\nOcupacao do disco: 1/8 blocos (12.50%)\n"
    sec = parse_saida("--- Comandos manuais (FAT) ---\n" + mini)
    am = sec[0]["amostras"][0]
    checa("mini_sem_leituras", "leituras" in am, False)
    checa("mini_sem_memoria", "memoria" in am, False)
    checa("mini_ocupacao", am.get("ocupacao"), 12.5)

    if falhas:
        print("[self-test] FALHOU:")
        for f in falhas:
            print("  - " + f)
        return False
    print("[self-test] OK: parser validado contra saida real (golden sample).")
    return True


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(
        description="Harness de experimentos do simulador de alocacao de arquivos")
    ap.add_argument("--self-test", action="store_true",
                    help="executa apenas o teste do parser")
    ap.add_argument("--experimentos", default="",
                    help="lista separada por virgula (ex.: base,P3_bloco)")
    ap.add_argument("--force", action="store_true",
                    help="reexecuta mesmo se a saida bruta ja existir")
    ap.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1),
                    help="numero de execucoes paralelas (padrao: 8)")
    args = ap.parse_args()

    if args.self_test:
        return 0 if self_test() else 1

    if not garantir_binario():
        print("[harness] erro: nao foi possivel obter o binario './simulador'.",
              file=sys.stderr)
        return 1

    os.makedirs(DIR_RAW, exist_ok=True)

    specs = construir_specs()
    if args.experimentos:
        pedidos = {x.strip() for x in args.experimentos.split(",") if x.strip()}
        disponiveis = {s["experimento"] for s in specs}
        desconhecidos = pedidos - disponiveis
        if desconhecidos:
            print(f"[harness] aviso: experimentos desconhecidos: "
                  f"{', '.join(sorted(desconhecidos))}", file=sys.stderr)
        specs = [s for s in specs if s["experimento"] in pedidos]
        if not specs:
            print("[harness] nenhum experimento selecionado.", file=sys.stderr)
            return 1

    print(f"[harness] {len(specs)} execucoes planejadas "
          f"({args.jobs} em paralelo)...")
    inicio = time.time()
    resultados = []
    invocacoes = 0
    reutilizados = 0

    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        futuros = {pool.submit(_executar_uma, s, args.force): s for s in specs}
        feitos = 0
        for fut in as_completed(futuros):
            res = fut.result()
            resultados.append(res)
            if res.get("reutilizado"):
                reutilizados += 1
            else:
                invocacoes += 1
            feitos += 1
            if feitos % 25 == 0 or feitos == len(specs):
                print(f"[harness] {feitos}/{len(specs)} concluidas...")

    duracao = time.time() - inicio

    # Preserva a ordem planejada para a saida ficar reproduzivel.
    ordem = {id(s): i for i, s in enumerate(specs)}
    resultados.sort(key=lambda r: ordem[id(r["spec"])])

    rows = []
    erros = []
    for res in resultados:
        if res["erro"]:
            s = res["spec"]
            erros.append(f"{s['experimento']}/{s['config_id']} s{s['seed']}: "
                         f"{res['erro']}")
        rows.extend(res["rows"])

    escrever_csv(rows, os.path.join(DIR_RES, "dados.csv"))
    escrever_json(rows, os.path.join(DIR_RES, "dados.json"))
    escrever_limiar_evolucao(rows)
    escrever_limiar(rows)

    print(f"\n[harness] execucoes: {len(specs)}  |  invocacoes do simulador: "
          f"{invocacoes}  |  reutilizadas: {reutilizados}")
    print(f"[harness] registros: {len(rows)}  |  tempo: {duracao:.1f} s")
    print(f"[harness] dados.csv  -> {os.path.join(DIR_RES, 'dados.csv')}")
    print(f"[harness] dados.json -> {os.path.join(DIR_RES, 'dados.json')}")

    resumo_base(rows)
    resumo_limiar(rows)
    resumo_evolucao2(rows)
    verificar_invariantes(rows)

    if erros:
        print(f"\n[harness] {len(erros)} execucao(oes) com falha:")
        for e in erros:
            print("  - " + e)
        return 1
    print("\n[harness] todas as execucoes concluidas sem falhas.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
