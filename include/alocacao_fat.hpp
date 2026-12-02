#ifndef ALOCACAO_FAT_HPP
#define ALOCACAO_FAT_HPP

#include "alocacao.hpp"

// ===========================================================================
// ALOCACAO COM TABELA FAT (File Allocation Table).
//
// A FAT guarda, para cada bloco do disco, o endereco do proximo bloco da cadeia
// (ou o marcador de fim de cadeia / bloco livre). A tabela vive em RAM, assim
// como o diretorio de arquivos; nenhum bloco do disco simulado e reservado
// para ela (o mapa do disco mostra apenas blocos de dados).
//
// A tabela tem EXATAMENTE N entradas (uma por bloco do disco) e ocupa N * p
// bytes de RAM, onde p e o tamanho do ponteiro.
//
//   - a alocacao e feita bloco a bloco, sempre o bloco livre de menor indice;
//   - a leitura do bloco logico k exige percorrer a cadeia: k + 1 leituras de
//     disco;
//   - o custo de memoria em RAM e a metrica especifica deste metodo.
//
// Marcadores da FAT:
//     LIVRE (-1)  bloco livre
//     FIM   (-2)  ultimo bloco de uma cadeia
// ===========================================================================
class AlocacaoFat : public MecanismoBase {
public:
    AlocacaoFat(int num_blocos, int tam_bloco, int tam_ponteiro);

    std::string nome_metodo() const override { return "FAT"; }

    bool criar(const std::string& nome, long long tam_bytes) override;
    bool remover(const std::string& nome) override;
    bool ler(const std::string& nome, long long offset,
             int& bloco_fisico, int& leituras, bool aleatorio = true) override;

    MetricasComuns metricas() const override;
    void imprimir_estat() const override;

    long long memoria_ram_bytes() const override;

    static constexpr int LIVRE = -1;
    static constexpr int FIM = -2;

private:
    // fat_[i] = proximo bloco da cadeia de i (ou LIVRE / FIM).
    std::vector<int> fat_;
};

#endif
