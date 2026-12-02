#ifndef ALOCACAO_INODE_HPP
#define ALOCACAO_INODE_HPP

#include "alocacao.hpp"

// ===========================================================================
// ALOCACAO POR I-NODES.
//
// ESTRUTURA DO I-NODE (mantida em RAM, fora dos blocos simulados):
//     - tamanho do arquivo
//     - D enderecos diretos
//     - 1 ponteiro indireto simples
//     - 1 ponteiro indireto duplo
//     => tamanho do i-node = 4 * (D + 3) bytes
//
// Os i-nodes NAO ocupam blocos do disco simulado; apenas os blocos INDIRETOS
// ocupam blocos do disco.
//
// CAPACIDADE DE ENDERECAMENTO:
//     E = floor(B / p)             enderecos por bloco indireto
//     maximo de blocos de dados = D + E + (E * E)
//
// ORDEM DE ALOCACAO (1 bloco por vez, sempre o livre de menor indice):
//     1. blocos de dados diretos (indice logico 0 .. D-1);
//     2. na regiao do indireto simples, o bloco indireto e alocado
//        IMEDIATAMENTE ANTES do primeiro bloco de dados que precisa dele;
//     3. na regiao do indireto duplo: primeiro o bloco indireto duplo, depois
//        o bloco indireto simples correspondente e so entao o bloco de dados.
//
// NUMERO DE LEITURAS PARA LER O BLOCO LOGICO k:
//     k <  D          -> 1 leitura  (endereco direto no i-node, que esta na RAM)
//     D <= k < D + E  -> 2 leituras (indireto simples + bloco de dados)
//     k >= D + E      -> 3 leituras (indireto duplo + indireto simples + dados)
// ===========================================================================
class AlocacaoInode : public MecanismoBase {
public:
    AlocacaoInode(int num_blocos, int tam_bloco, int tam_ponteiro, int diretos);

    std::string nome_metodo() const override { return "I-node"; }

    bool criar(const std::string& nome, long long tam_bytes) override;
    bool remover(const std::string& nome) override;
    bool ler(const std::string& nome, long long offset,
             int& bloco_fisico, int& leituras, bool aleatorio = true) override;

    MetricasComuns metricas() const override;
    void imprimir_estat() const override;

    long long memoria_ram_bytes() const override;

    // -----------------------------------------------------------------------
    // Parametros derivados.
    // -----------------------------------------------------------------------
    int diretos() const { return diretos_; }
    long long enderecos_por_bloco() const { return enderecos_por_bloco_; }   // E = floor(B / p)
    long long capacidade_maxima_blocos() const { return capacidade_maxima_; } // D + E + E*E
    long long memoria_inode_bytes() const { return 4LL * (diretos_ + 3); }

private:
    // Conteudo logico de um i-node.
    struct INode {
        std::string nome;
        long long tamanho = 0;
        std::vector<int> blocos_dados;           // indice logico -> bloco fisico
        int indireto_simples = -1;               // bloco do ponteiro indireto simples
        std::vector<int> indiretos_secundarios;  // blocos dos indiretos simples do duplo
        int indireto_duplo = -1;                 // bloco do ponteiro indireto duplo
    };

    int diretos_;
    long long enderecos_por_bloco_;   // E = floor(B / p)
    long long capacidade_maxima_;      // D + E + E*E
    int tam_ponteiro_;

    std::unordered_map<int, INode> inodes_;  // id do arquivo -> i-node

    // -----------------------------------------------------------------------
    // Auxiliares.
    // -----------------------------------------------------------------------

    // Quantidade de blocos de dados necessarios para um arquivo de 'tam_bytes'.
    static long long blocos_de_dados(long long tam_bytes, int tam_bloco);

    // Quantidade exata de blocos indiretos necessarios para enderecar
    // 'qtd_dados' blocos de dados.
    int blocos_indiretos_necessarios(long long qtd_dados) const;
};
#endif
