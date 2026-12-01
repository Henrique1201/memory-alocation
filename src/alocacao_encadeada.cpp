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
// (-1). Nesta simulacao o conteudo dos blocos NAO e materializado: a ligacao
// e representada em RAM por proximo_[bloco] (o ponteiro "vive" dentro do bloco
// no disco real, aqui ele e apenas espelhado para permitir a simulacao).
//
// Toda alocacao usa Disco::alocar(), que devolve sempre o bloco livre de menor
// indice. A checagem de espaco e feita ANTES de qualquer alocacao para manter
// a criacao atomica.
// ===========================================================================

AlocacaoEncadeada::AlocacaoEncadeada(int num_blocos, int tam_bloco, int tam_ponteiro)
    : MecanismoBase(num_blocos, tam_bloco), tam_ponteiro_(tam_ponteiro) {}

// ---------------------------------------------------------------------------
// Criacao: qtd = ceil(tamanho / B) (0 quando tamanho <= 0). Os blocos sao
// alocados um a um (menor indice livre) e ligados em cadeia.
// ---------------------------------------------------------------------------
bool AlocacaoEncadeada::criar(const std::string& nome, long long tam_bytes) {
    if (existe(nome)) {
        falhas_criacao_++;
        imprimir_criacao_falha(nome, "arquivo ja existe");
        return false;
    }

    const int tam_bloco = disco_.tam_bloco();
    const long long qtd_long =
        (tam_bytes <= 0) ? 0 : (tam_bytes + tam_bloco - 1) / tam_bloco;
    const int qtd = static_cast<int>(qtd_long);

    // Atomico: verifica o espaco antes de reservar qualquer bloco.
    const int livres = disco_.contar_livres();
    if (livres < qtd) {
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
    for (int k = 0; k < qtd; ++k) {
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
    for (int k = 0; k < qtd; ++k) {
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
// Leitura do bloco logico k = offset / B percorrendo a cadeia k vezes.
// Cada passo da cadeia custa uma leitura de disco: total k + 1.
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

    const long long k = offset / disco_.tam_bloco();
    if (arq.blocos_dados.empty()) {
        imprimir_leitura_falha(nome, "cadeia vazia");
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
// RAM: os ponteiros de encadeamento vivem nos blocos do disco; na RAM fica
// apenas o diretorio (~32 bytes por entrada de arquivo).
// ---------------------------------------------------------------------------
long long AlocacaoEncadeada::memoria_ram_bytes() const {
    return static_cast<long long>(arquivos_.size()) * 32LL;
}

// ---------------------------------------------------------------------------
// Relatorio 'estat'.
// ---------------------------------------------------------------------------
void AlocacaoEncadeada::imprimir_estat() const {
    std::cout << "=== Estatisticas (Encadeada) ===\n";
    imprimir_metricas_comuns("encadeada");
}
