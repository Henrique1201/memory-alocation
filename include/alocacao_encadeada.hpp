#ifndef ALOCACAO_ENCADEADA_HPP
#define ALOCACAO_ENCADEADA_HPP

#include "alocacao.hpp"

// ===========================================================================
// ALOCACAO ENCADEADA.
//
// Cada bloco de dados guarda, no seu conteudo, o endereco (tam_ponteiro bytes)
// do proximo bloco da cadeia. O ultimo bloco da cadeia aponta para o fim.
//
//   - a alocacao e feita bloco a bloco, sempre o bloco livre de menor indice;
//   - a leitura do bloco logico k exige percorrer a cadeia: k + 1 leituras de
//     disco (o bloco k e o bloco k+1 ... ate o bloco 0);
//   - o conteudo dos blocos e simulado por uma estrutura em RAM que guarda o
//     'proximo' de cada bloco (o ponteiro vive dentro do bloco no disco real,
//     aqui ele apenas e reprezentdo para permitir a simulacao).
// ===========================================================================
class AlocacaoEncadeada : public MecanismoBase {
public:
    AlocacaoEncadeada(int num_blocos, int tam_bloco, int tam_ponteiro);

    std::string nome_metodo() const override { return "Encadeada"; }

    bool criar(const std::string& nome, long long tam_bytes) override;
    bool remover(const std::string& nome) override;
    bool ler(const std::string& nome, long long offset,
             int& bloco_fisico, int& leituras, bool aleatorio = true) override;

    MetricasComuns metricas() const override;
    void imprimir_estat() const override;

    long long memoria_ram_bytes() const override;

private:
    int tam_ponteiro_;

    // 'proximo_[bloco]' = proximo bloco da cadeia (ou -1 no fim da cadeia).
    std::unordered_map<int, int> proximo_;
};

#endif
