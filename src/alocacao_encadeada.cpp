#include "../include/alocacao_encadeada.hpp"

#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

// ===========================================================================
// ALOCACAO ENCADEADA - implementacao.
//
// No disco real cada bloco de dados reserva 'tam_ponteiro' bytes para guardar
// o endereco do proximo bloco da cadeia; o ultimo bloco aponta para o fim
// (-1). Restam, portanto, B - p bytes uteis de dados por bloco. Nesta
// simulacao o conteudo dos blocos NAO e materializado: a ligacao e
// representada em RAM por proximo_[bloco] (o ponteiro "vive" dentro do bloco
// no disco real, aqui ele e apenas espelhado para permitir a simulacao).
//
// Toda alocacao usa Disco::alocar(), que devolve sempre o bloco livre de menor
// indice. A checagem de espaco e feita ANTES de qualquer alocacao para manter
// a criacao atomica.
// ===========================================================================

AlocacaoEncadeada::AlocacaoEncadeada(int num_blocos, int tam_bloco, int tam_ponteiro)
    : MecanismoBase(num_blocos, tam_bloco, tam_ponteiro),
      tam_ponteiro_(tam_ponteiro) {}

// Bytes uteis de dados por bloco: B - p. Se o ponteiro nao couber no bloco
// (p >= B), usa 1 para nunca dividir por zero nem gerar contagem negativa.
long long AlocacaoEncadeada::util_por_bloco() const {
    long long util = static_cast<long long>(disco_.tam_bloco()) -
                     static_cast<long long>(tam_ponteiro_);
    return util > 0 ? util : 1;
}

long long AlocacaoEncadeada::bytes_uteis_por_bloco() const {
    return util_por_bloco();
}

// ---------------------------------------------------------------------------
// Criacao: qtd = ceil(tamanho / (B - p)). Os blocos sao alocados um a um
// (menor indice livre) e ligados em cadeia. Tamanho <= 0 e rejeitado.
// ---------------------------------------------------------------------------
bool AlocacaoEncadeada::criar(const std::string& nome, long long tam_bytes) {
    if (existe(nome)) {
        falhas_criacao_++;
        imprimir_criacao_falha(nome, "arquivo ja existe");
        return false;
    }

    if (tam_bytes <= 0) {
        falhas_criacao_++;
        imprimir_criacao_falha(nome, "tamanho invalido");
        return false;
    }

    // Numero de blocos sem overflow: tam / util + 1 se houver resto.
    const long long util = util_por_bloco();
    const long long qtd = tam_bytes / util + (tam_bytes % util != 0 ? 1 : 0);

    // Atomico: verifica o espaco antes de reservar qualquer bloco.
    const int livres = disco_.contar_livres();
    if (static_cast<long long>(livres) < qtd) {
        falhas_criacao_++;
        falhas_falta_espaco_++;
        imprimir_criacao_falha(nome, "falta de espaco (precisa de " +
                                         std::to_string(qtd) + ", ha " +
                                         std::to_string(livres) + " livres)");
        return false;
    }

    const int id = registrar(nome);

    std::vector<int> blocos;
    blocos.reserve(static_cast<std::size_t>(qtd));
    for (long long k = 0; k < qtd; ++k) {
        int bloco = -1;
        if (!disco_.alocar(bloco)) {
            // Falha inesperada: desfaz a cadeia ja montada.
            for (int b : blocos) {
                disco_.liberar(b);
                proximo_.erase(b);
            }
            remover_registro(id);
            falhas_criacao_++;
            imprimir_criacao_falha(nome, "falha inesperada ao alocar bloco");
            return false;
        }
        disco_.definir_tipo(bloco, TipoBloco::DADOS);
        disco_.definir_dono(bloco, id);
        blocos.push_back(bloco);
    }

    // Liga a cadeia: bloco k -> bloco k+1; o ultimo aponta para -1 (fim).
    for (long long k = 0; k < qtd; ++k) {
        proximo_[blocos[static_cast<std::size_t>(k)]] =
            (k + 1 < qtd) ? blocos[static_cast<std::size_t>(k + 1)] : -1;
    }

    arquivos_[id].tamanho = tam_bytes;
    arquivos_[id].blocos_dados = blocos;
    arquivos_[id].blocos_indiretos.clear();

    imprimir_criado(nome, arquivos_[id]);
    return true;
}

// ---------------------------------------------------------------------------
// Remocao: libera os blocos da cadeia, apaga as ligacoes e o diretorio.
// ---------------------------------------------------------------------------
bool AlocacaoEncadeada::remover(const std::string& nome) {
    const int id = id_de(nome);
    if (id < 0) {
        imprimir_remocao_falha(nome);
        return false;
    }

    std::vector<int> blocos = arquivos_[id].blocos_dados;
    for (int b : blocos) {
        disco_.liberar(b);
        proximo_.erase(b);
    }
    remover_registro(id);

    imprimir_removido(nome, blocos);
    return true;
}

// ---------------------------------------------------------------------------
// Leitura do bloco logico k = offset / (B - p) percorrendo a cadeia k vezes.
// O bloco j contem os bytes [j*(B-p), (j+1)*(B-p)) do arquivo. Cada passo da
// cadeia custa uma leitura de disco, contando a do proprio bloco: total k + 1.
// ---------------------------------------------------------------------------
bool AlocacaoEncadeada::ler(const std::string& nome, long long offset,
                            int& bloco_fisico, int& leituras, bool aleatorio) {
    const int id = id_de(nome);
    if (id < 0) {
        imprimir_leitura_falha(nome, "arquivo inexistente");
        return false;
    }

    const InfoArquivo& arq = arquivos_[id];
    if (offset < 0 || offset >= arq.tamanho) {
        imprimir_leitura_falha(
            nome, "offset " + std::to_string(offset) + " fora do limite (0.." +
                      std::to_string(arq.tamanho - 1) + ")");
        return false;
    }

    const long long util = util_por_bloco();
    const long long k = offset / util;
    if (k < 0 || k >= static_cast<long long>(arq.blocos_dados.size())) {
        imprimir_leitura_falha(nome, "bloco logico invalido");
        return false;
    }

    // Primeira leitura: o proprio primeiro bloco da cadeia.
    int atual = arq.blocos_dados.front();
    for (long long passo = 0; passo < k; ++passo) {
        auto it = proximo_.find(atual);
        if (it == proximo_.end() || it->second < 0) {
            imprimir_leitura_falha(nome, "cadeia inconsistente");
            return false;
        }
        atual = it->second;
    }

    bloco_fisico = atual;
    leituras = static_cast<int>(k + 1);

    registrar_leitura(leituras, aleatorio);
    imprimir_leitura(nome, offset, bloco_fisico, leituras);
    return true;
}

// ---------------------------------------------------------------------------
// Metricas: comuns + RAM ocupada apenas pelo diretorio.
// ---------------------------------------------------------------------------
MetricasComuns AlocacaoEncadeada::metricas() const {
    MetricasComuns m = metricas_comuns();
    m.memoria_ram_bytes = memoria_ram_bytes();
    return m;
}

// ---------------------------------------------------------------------------
// RAM: os ponteiros de encadeamento vivem nos blocos do disco; a copia em RAM
// (proximo_) e apenas um artefato de simulacao. O diretorio de arquivos e
// reportado separadamente pela base (memoria_diretorio_bytes).
// ---------------------------------------------------------------------------
long long AlocacaoEncadeada::memoria_ram_bytes() const {
    return 0;
}

// ---------------------------------------------------------------------------
// Bytes de disco ocupados por ponteiros de localizacao de blocos: a alocacao
// encadeada guarda o endereco do proximo bloco DENTRO do proprio bloco de
// dados, portanto cada bloco de dados de arquivo ativo consome 'p' bytes.
// ---------------------------------------------------------------------------
long long AlocacaoEncadeada::bytes_ponteiros() const {
    long long total_blocos_dados = 0;
    for (const InfoArquivo& arq : arquivos_) {
        if (arq.ativo) {
            total_blocos_dados += static_cast<long long>(arq.blocos_dados.size());
        }
    }
    return total_blocos_dados * static_cast<long long>(tam_ponteiro_);
}

// ---------------------------------------------------------------------------
// Relatorio 'estat'.
// ---------------------------------------------------------------------------
void AlocacaoEncadeada::imprimir_estat() const {
    std::cout << "=== Estatisticas (Encadeada) ===\n";
    imprimir_metricas_comuns("encadeada");
}
