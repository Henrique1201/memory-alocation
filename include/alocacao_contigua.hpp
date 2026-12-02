#ifndef ALOCACAO_CONTIGUA_HPP
#define ALOCACAO_CONTIGUA_HPP

#include "alocacao.hpp"

// ===========================================================================
// ALOCACAO CONTIGUA.
//
// Um arquivo ocupa uma sequencia CONTIGUA de blocos do disco.
//
//   - a escolha da sequencia usa a politica configurada: first, best ou worst
//     fit (busca por um buraco (sequencia contigua de blocos livres) que caiba
//     o arquivo);
//   - quando o espaco total e suficiente mas nenhum buraco comporta o arquivo,
//     ha fragmentacao externa; se a compactacao estiver habilitada, os
//     arquivos sao movidos para o inicio do disco e a busca e refeita;
//   - a leitura de um byte e feita com 1 leitura de disco (o bloco de inicio
//     e o proprio bloco de dados).
//
// Metricas especificas: falhas por fragmentacao externa e blocos movidos pela
// compactacao.
// ===========================================================================
class AlocacaoContigua : public MecanismoBase {
public:
    AlocacaoContigua(int num_blocos, int tam_bloco, PoliticaContigua politica,
                     bool compactacao = false);

    std::string nome_metodo() const override { return "Contigua"; }

    bool criar(const std::string& nome, long long tam_bytes) override;
    bool remover(const std::string& nome) override;
    bool ler(const std::string& nome, long long offset,
             int& bloco_fisico, int& leituras, bool aleatorio = true) override;

    MetricasComuns metricas() const override;
    void imprimir_estat() const override;

    // Move os arquivos para o inicio do disco, preservando a ordem de criacao.
    void compactar();

    int falhas_fragmentacao_externa() const { return falhas_fragmentacao_externa_; }
    long long blocos_movidos() const { return blocos_movidos_; }
    long long blocos_movidos_compactacao() const override { return blocos_movidos_; }

private:
    PoliticaContigua politica_;
    bool compactacao_;

    long long blocos_movidos_ = 0;

    // Procura um buraco que caiba 'qtd' blocos, de acordo com a politica.
    // Retorna o indice inicial do buraco ou -1 quando nao existe.
    int buscar_buraco(int qtd) const;
};

#endif
