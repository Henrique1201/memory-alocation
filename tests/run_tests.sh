#!/usr/bin/env bash
# ===========================================================================
# Casos de teste do simulador de alocacao de arquivos em disco.
#
#   T1  caso obrigatorio dos i-nodes: a saida deve ser IDENTICA a esperada
#       (incluindo o mapa AAADDDDCCdDD....)
#   T2  robustez do parser: quebras de linha Windows (\r\n), comentarios e
#       espacos em branco ao redor do '=' nao podem alterar o resultado
#   T3  tratamento de erros: arquivo inexistente, chave desconhecida, valor
#       invalido, comando desconhecido e argumento faltando
#   T4  todos os metodos de alocacao executam sem falhar
#   T5  a carga automatica e reproduzivel (mesma semente -> mesma saida)
# ===========================================================================
set -u

cd "$(dirname "$0")/.." || exit 1
BIN="./simulador"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

falhas=0
ok()    { echo "  [ OK   ] $1"; }
falha() { echo "  [FALHA] $1"; falhas=$((falhas + 1)); }

if [ ! -x "$BIN" ]; then
    echo "ERRO: binario '$BIN' inexistente. Rode 'make' antes dos testes."
    exit 1
fi

# -----------------------------------------------------------------------------
echo "=== T1: caso obrigatorio dos i-nodes ==="
"$BIN" tests/setup_inode.txt > "$TMP/saida_inode.txt" 2>&1
if diff -u tests/esperado_inode.txt "$TMP/saida_inode.txt" > "$TMP/diff.txt" 2>&1; then
    ok "saida identica ao arquivo esperado"
else
    falha "saida diferente do esperado"
    cat "$TMP/diff.txt"
fi

if grep -qx "AAADDDDCCdDD\.\.\.\." "$TMP/saida_inode.txt"; then
    ok "mapa AAADDDDCCdDD...."
else
    falha "mapa AAADDDDCCdDD.... nao encontrado"
fi

if grep -q "Falha ao criar 'E': falta de espaco (precisa de 6, ha 4 livres)" "$TMP/saida_inode.txt"; then
    ok "criar E falhou por falta de espaco (6 necessarios, 4 livres)"
else
    falha "criar E nao falhou como esperado"
fi

if grep -q "Leitura 'D' (offset 2600): bloco fisico 11, 2 leitura(s) de disco" "$TMP/saida_inode.txt"; then
    ok "ler D 2600 -> bloco 11 com 2 leituras"
else
    falha "ler D 2600 nao retornou o bloco 11 com 2 leituras"
fi

if grep -q "Arquivo 'D' criado: 6 bloco(s) de dados nos blocos 3, 4, 5, 6, 10, 11; 1 bloco(s) indireto(s) nos blocos 9" "$TMP/saida_inode.txt"; then
    ok "criar D -> dados 3,4,5,6,10,11 e indireto simples 9"
else
    falha "criar D nao alocou os blocos esperados"
fi

# -----------------------------------------------------------------------------
echo "=== T2: robustez do parser de setup ==="
# Mesmo cenario, escrito com quebras de linha Windows (\r\n), comentarios
# adicionais e espacos em branco ao redor do '='.
sed 's/$/\r/' tests/setup_inode.txt > "$TMP/setup_crlf.txt"
"$BIN" "$TMP/setup_crlf.txt" > "$TMP/saida_crlf.txt" 2>&1
if diff -q tests/esperado_inode.txt "$TMP/saida_crlf.txt" > /dev/null 2>&1; then
    ok "quebras de linha \\r\\n produzem a mesma saida"
else
    falha "quebras de linha \\r\\n alteraram a saida"
    diff -u tests/esperado_inode.txt "$TMP/saida_crlf.txt" | head -20
fi

# -----------------------------------------------------------------------------
echo "=== T3: tratamento de erros ==="
"$BIN" "$TMP/inexistente.txt" > "$TMP/err.txt" 2>&1
if [ $? -ne 0 ] && grep -q "nao foi possivel abrir o arquivo de setup" "$TMP/err.txt"; then
    ok "arquivo de setup inexistente"
else
    falha "arquivo de setup inexistente nao foi reportado"
fi

printf 'metodo=inexistente\n' > "$TMP/setup_erro1.txt"
"$BIN" "$TMP/setup_erro1.txt" > "$TMP/err.txt" 2>&1
if [ $? -ne 0 ] && grep -q "chave desconhecida\|valor invalido" "$TMP/err.txt"; then
    ok "chave/valor desconhecido"
else
    falha "chave/valor desconhecido nao foi reportado"
    cat "$TMP/err.txt"
fi

printf 'metodo=inode\nblocos=abc\n' > "$TMP/setup_erro2.txt"
"$BIN" "$TMP/setup_erro2.txt" > "$TMP/err.txt" 2>&1
if [ $? -ne 0 ] && grep -q "valor invalido" "$TMP/err.txt"; then
    ok "valor numerico invalido"
else
    falha "valor numerico invalido nao foi reportado"
fi

printf 'metodo=inode\n---\nxyz 1\n' > "$TMP/setup_erro3.txt"
"$BIN" "$TMP/setup_erro3.txt" > "$TMP/err.txt" 2>&1
if [ $? -ne 0 ] && grep -q "comando invalido" "$TMP/err.txt"; then
    ok "comando desconhecido"
else
    falha "comando desconhecido nao foi reportado"
fi

printf 'metodo=inode\n---\ncriar A\n' > "$TMP/setup_erro4.txt"
"$BIN" "$TMP/setup_erro4.txt" > "$TMP/err.txt" 2>&1
if [ $? -ne 0 ] && grep -q "exige nome e tamanho" "$TMP/err.txt"; then
    ok "argumento faltando"
else
    falha "argumento faltando nao foi reportado"
fi

# -----------------------------------------------------------------------------
echo "=== T4: todos os metodos executam ==="
for metodo in contigua encadeada fat inode todos; do
    printf 'metodo=%s\nblocos=32\ntam_bloco=512\ntam_ponteiro=4\ndiretos=4\n---\ncriar A 1500\ncriar B 3000\nler B 2600\nmapa\nestat\n' \
        "$metodo" > "$TMP/setup_metodo.txt"
    if "$BIN" "$TMP/setup_metodo.txt" > "$TMP/saida_metodo.txt" 2>&1; then
        # O mapa do comando 'mapa' e uma linha com exatamente 1 caractere por bloco.
        if grep -Eq "^[A-Za-z.]{32}$" "$TMP/saida_metodo.txt"; then
            ok "metodo $metodo"
        else
            falha "metodo $metodo nao produziu mapa"
            cat "$TMP/saida_metodo.txt" | head -10
        fi
    else
        falha "metodo $metodo terminou com erro"
        cat "$TMP/saida_metodo.txt" | head -10
    fi
done

# -----------------------------------------------------------------------------
echo "=== T5: carga automatica reproduzivel ==="
cat > "$TMP/setup_carga.txt" <<'EOF'
metodo=inode
blocos=64
tam_bloco=512
tam_ponteiro=4
diretos=4
arquivos=20
tam_min=1024
tam_max=131072
distribuicao=pequenos
prob_remocao=0.4
semente=42
EOF
"$BIN" "$TMP/setup_carga.txt" > "$TMP/carga1.txt" 2>&1
"$BIN" "$TMP/setup_carga.txt" > "$TMP/carga2.txt" 2>&1
if diff -q "$TMP/carga1.txt" "$TMP/carga2.txt" > /dev/null 2>&1; then
    ok "duas execucoes com a mesma semente produzem a mesma saida"
else
    falha "a carga automatica nao e reproduzivel"
fi

if grep -q "Mapa (I-node)" "$TMP/carga1.txt"; then
    ok "carga automatica produz mapa"
else
    falha "carga automatica nao produziu mapa"
fi

# -----------------------------------------------------------------------------
echo
if [ "$falhas" -eq 0 ]; then
    echo "TODOS OS TESTES PASSARAM"
    exit 0
fi
echo "$falhas TESTE(S) FALHARAM"
exit 1
