#ifndef DISCO_HPP
#define DISCO_HPP

#include "tipos.hpp"

#include <cstdint>
#include <string>
#include <vector>

// ===========================================================================
// NUCLEO DO DISCO E GERENCIAMENTO DE ESPACO LIVRE.
//
// O disco e um array linear de N blocos ('blocos'), cada um com B bytes
// ('tam_bloco'). O nucleo tambem conhece o tamanho p ('tam_ponteiro', padrao
// 4 bytes) dos ponteiros de localizacao de blocos usados pelos mecanismos
// baseados em ponteiros.
//
// Mapa de bits:
//     livre[i] == 0  -> bloco livre
//     livre[i] == 1  -> bloco ocupado (dados, indireto ou metadados)
//
// Alem do bit de ocupacao, cada bloco mantem metadados de controle:
//     - tipo do bloco (DADOS / INDIRETO / INDIRETO_DUPLO / METADADOS)
//     - id do arquivo dono do bloco
//
// REGRA OBRIGATORIA DE ALOCACAO:
//     Sempre que for preciso alocar 1 bloco, a busca e feita por varredura
//     linear e o bloco escolhido e sempre o LIVRE DE MENOR INDICE.
// ===========================================================================
class Disco {
public:
    Disco(int num_blocos, int tam_bloco, int tam_ponteiro = 4);

    int num_blocos() const noexcept { return num_blocos_; }
    int tam_bloco() const noexcept { return tam_bloco_; }
    int tam_ponteiro() const noexcept { return tam_ponteiro_; }
    long long capacidade_bytes() const;

    // -----------------------------------------------------------------------
    // Alocacao e liberacao de blocos.
    // -----------------------------------------------------------------------

    // Aloca o bloco livre de menor indice (varredura linear).
    // Retorna true e escreve o indice alocado; false se nao houver bloco livre.
    bool alocar(int& indice);

    // Aloca um bloco especifico (usado pela alocacao contigua, em que o indice
    // do bloco ja foi determinado pela busca do buraco). Retorna false se o
    // bloco ja estiver ocupado ou se o indice for invalido.
    bool alocar_em(int indice);

    // Libera o bloco: zera o bit de ocupacao e limpa os metadados de controle.
    void liberar(int indice);

    bool eh_livre(int indice) const;
    bool eh_ocupado(int indice) const;

    int contar_livres() const;
    int contar_ocupados() const;

    // -----------------------------------------------------------------------
    // Metadados de controle do bloco.
    // -----------------------------------------------------------------------
    void definir_tipo(int indice, TipoBloco tipo);
    void definir_dono(int indice, int id_arquivo);
    TipoBloco tipo_de(int indice) const;
    int dono_de(int indice) const;

    // -----------------------------------------------------------------------
    // Metricas de espaco livre.
    // -----------------------------------------------------------------------

    // Numero de sequencias contiguas de blocos livres ("buracos").
    int quantidade_buracos() const;

    // Maior sequencia contigua de blocos livres, em blocos.
    int maior_buraco() const;

    // Espaco em disco ocupado por blocos indiretos (simples + duplo).
    long long bytes_indiretos() const;
    int blocos_indiretos() const;

    // Espaco em disco ocupado por blocos de metadados.
    long long bytes_metadados() const;
    int blocos_metadados() const;

    // Espaco total ocupado (dados + indiretos + metadados), em bytes.
    long long bytes_ocupados() const;

    // -----------------------------------------------------------------------
    // Mapa do disco: uma unica linha com 1 caractere por bloco.
    //
    //   - letra MAIUSCULA do nome do arquivo  -> bloco de dados
    //   - letra minuscula do nome do arquivo  -> bloco indireto (i-node)
    //   - '.'                                  -> bloco livre
    //
    // 'nome_por_id' indexa os ids de arquivo pela letra inicial do nome.
    // -----------------------------------------------------------------------
    std::string linha_mapa(const std::vector<std::string>& nome_por_id) const;

private:
    int num_blocos_;
    int tam_bloco_;
    int tam_ponteiro_;

    std::vector<uint8_t> mapa_bits_;  // 0 = livre, 1 = ocupado
    std::vector<TipoBloco> tipo_;
    std::vector<int> dono_;            // id do arquivo dono (-1 = sem dono)
};

#endif
