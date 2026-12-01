#include "../include/alocacao_fat.hpp"

#include <iostream>
#include <string>
#include <vector>

// ===========================================================================
// ALOCACAO COM FAT (File Allocation Table) - implementacao.
//
// A FAT vive em RAM (fat_) e tem uma entrada por bloco do disco mais 2
// entradas reservadas. Nenhum bloco do disco simulado e reservado para ela:
// o mapa mostra apenas blocos de dados.
//
// Marcadores:
//   LIVRE (-1) -> bloco livre
//   FIM   (-2) -> ultimo bloco de uma cadeia
//
// Toda alocacao usa Disco::alocar() (menor bloco livre). A checagem de espaco
// e feita ANTES de alocar para manter a criacao atomica.
// ===========================================================================

AlocacaoFat::AlocacaoFat(int num_blocos, int tam_bloco)
    : MecanismoBase(num_blocos, tam_bloco),
      fat_(static_cast<std::size_t>(num_blocos) + 2, LIVRE) {}

// ---------------------------------------------------------------------------
// Criacao: qtd = ceil(tamanho / B) (0 quando tamanho <= 0). Os blocos sao
// alocados um a um e a FAT e preenchida com a cadeia.
// ---------------------------------------------------------------------------
bool AlocacaoFat::criar(const std::string& nome, long long tam_bytes) {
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
            // Falha inesperada: desfaz a alocacao e a FAT ja preenchida.
            for (int b : blocos) {
                disco_.liberar(b);
                fat_[static_cast<std::size_t>(b)] = LIVRE;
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

    // Preenche a FAT: bloco k -> bloco k+1; o ultimo recebe FIM.
    for (int k = 0; k < qtd; ++k) {
        const int bloco = blocos[static_cast<std::size_t>(k)];
        fat_[static_cast<std::size_t>(bloco)] =
            (k + 1 < qtd) ? blocos[static_cast<std::size_t>(k + 1)] : FIM;
    }

    arquivos_[id].tamanho = tam_bytes;
    arquivos_[id].blocos_dados = blocos;
    arquivos_[id].blocos_indiretos.clear();

    imprimir_criado(nome, arquivos_[id]);
    return true;
}

// ---------------------------------------------------------------------------
// Remocao: libera os blocos, marca cada entrada da FAT como LIVRE e apaga o
// registro do diretorio.
// ---------------------------------------------------------------------------
bool AlocacaoFat::remover(const std::string& nome) {
    const int id = id_de(nome);
    if (id < 0) {
        imprimir_remocao_falha(nome);
        return false;
    }

    std::vector<int> blocos = arquivos_[id].blocos_dados;
    for (int b : blocos) {
        disco_.liberar(b);
        fat_[static_cast<std::size_t>(b)] = LIVRE;
    }
    remover_registro(id);

    imprimir_removido(nome, blocos);
    return true;
}

// ---------------------------------------------------------------------------
// Leitura do bloco logico k = offset / B percorrendo a FAT k vezes.
// Cada passo da cadeia custa uma leitura de disco: total k + 1.
// ---------------------------------------------------------------------------
bool AlocacaoFat::ler(const std::string& nome, long long offset,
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
        const int proximo = fat_[static_cast<std::size_t>(atual)];
        if (proximo == FIM || proximo == LIVRE || proximo < 0) {
            imprimir_leitura_falha(nome, "cadeia inconsistente");
            return false;
        }
        atual = proximo;
    }

    bloco_fisico = atual;
    leituras = static_cast<int>(k + 1);

    registrar_leitura(leituras, aleatorio);
    imprimir_leitura(nome, offset, bloco_fisico, leituras);
    return true;
}

// ---------------------------------------------------------------------------
// Metricas: comuns + RAM da FAT (4 bytes por entrada, incluindo as 2
// reservadas) e do diretorio (~32 bytes por arquivo).
// ---------------------------------------------------------------------------
MetricasComuns AlocacaoFat::metricas() const {
    MetricasComuns m = metricas_comuns();
    m.memoria_ram_bytes = memoria_ram_bytes();
    return m;
}

long long AlocacaoFat::memoria_ram_bytes() const {
    const long long bytes_fat =
        (static_cast<long long>(disco_.num_blocos()) + 2LL) * 4LL;
    const long long bytes_diretorio =
        static_cast<long long>(arquivos_.size()) * 32LL;
    return bytes_fat + bytes_diretorio;
}

// ---------------------------------------------------------------------------
// Relatorio 'estat'.
// ---------------------------------------------------------------------------
void AlocacaoFat::imprimir_estat() const {
    std::cout << "=== Estatisticas (FAT) ===\n";
    imprimir_metricas_comuns("FAT");
}
