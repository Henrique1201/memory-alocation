#ifndef TIPOS_HPP
#define TIPOS_HPP

#include <cstdint>
#include <string>
#include <vector>

// ===========================================================================
// Constantes de unidades de armazenamento.
//
// O simulador adota o sistema binario de unidades:
//     1 KB = 1024 bytes
//     1 MB = 1024 KB
//     1 GB = 1024 MB
//     1 TB = 1024 GB
// ===========================================================================
constexpr long long KB = 1024LL;
constexpr long long MB = 1024LL * KB;
constexpr long long GB = 1024LL * MB;
constexpr long long TB = 1024LL * GB;

// ===========================================================================
// Metodos de alocacao suportados pelo simulador.
// ===========================================================================
enum class MetodoAlocacao {
    CONTIGUA,   // alocacao contigua (first / best / worst fit)
    ENCADEADA,  // alocacao encadeada (cada bloco aponta para o proximo)
    FAT,        // tabela de alocacao de arquivos (FAT) em RAM
    INODE,      // i-node com ponteiros diretos, indireto simples e duplo
    TODOS       // todos os metodos, cada um com o seu proprio disco independente
};

// ===========================================================================
// Situacao de um bloco do disco.
//
//   LIVRE          -> bit 0 no mapa de bits, '.' no mapa
//   DADOS          -> bit 1, letra MAIUSCULA do nome do arquivo no mapa
//   INDIRETO       -> bit 1, letra minuscula do nome do arquivo no mapa
//   INDIRETO_DUPLO -> bit 1, letra minuscula do nome do arquivo no mapa
//   METADADOS      -> bit 1 (bloco reservado a metadados do sistema de arquivos)
// ===========================================================================
enum class TipoBloco {
    LIVRE,
    DADOS,
    INDIRETO,
    INDIRETO_DUPLO,
    METADADOS
};

// Politica de escolha de buraco usada pela alocacao contigua.
enum class PoliticaContigua {
    FIRST_FIT,
    BEST_FIT,
    WORST_FIT
};

// Distribuicao dos tamanhos na carga automatica de arquivos.
enum class DistribuicaoCarga {
    UNIFORME,  // tamanho sorteado uniformemente em [tam_min, tam_max]
    PEQUENOS   // tamanho concentrado na parte baixa da faixa
};

// Comandos aceitos pelo simulador (arquivo de setup ou linha de comando).
enum class TipoComando {
    CRIAR,
    REMOVER,
    LER,
    MAPA,
    ESTAT
};

// ---------------------------------------------------------------------------
// Conversoes para texto (implementadas em src/tipos.cpp).
// ---------------------------------------------------------------------------
std::string to_string(MetodoAlocacao metodo);
std::string to_string(TipoBloco tipo);
std::string to_string(PoliticaContigua politica);
std::string to_string(DistribuicaoCarga distribuicao);
std::string to_string(TipoComando comando);

// ===========================================================================
// Metricas expostas pelo comando 'estat'.
//
// Sao as metricas exigidas pela especificacao:
//   - ocupacao do disco
//   - falhas de criacao (falta de espaco e fragmentacao externa)
//   - numero de buracos e tamanho do maior
//   - fragmentacao interna no ultimo bloco
//   - espaco em disco gasto com metadados/indiretos e com ponteiros
//   - memoria gasta em RAM (estruturas do metodo e diretorio de arquivos)
//   - espalhamento dos arquivos (numero de trechos contiguos)
//   - indice de eficiencia util (bytes uteis / bytes alocados no disco)
//   - blocos movidos pela compactacao
//   - leituras por acesso aleatorio
// ===========================================================================
struct MetricasComuns {
    int total_blocos = 0;            // N
    int blocos_ocupados = 0;         // blocos com bit 1 no mapa de bits
    double taxa_ocupacao = 0.0;      // blocos_ocupados / total_blocos

    int qtd_arquivos = 0;            // arquivos ativos no diretorio

    int falhas_criacao = 0;          // total de 'criar' que falharam
    int falhas_falta_espaco = 0;     // falhas por falta de blocos livres
    int falhas_fragmentacao_externa = 0;  // falhas por fragmentacao externa (contigua)

    int qtd_buracos = 0;             // sequencias contiguas de blocos livres
    int maior_buraco = 0;            // maior sequencia contigua de blocos livres

    long long fragmentacao_interna_bytes = 0;      // soma dos bytes wasted no ultimo bloco
    double fragmentacao_interna_media = 0.0;       // media por arquivo
    long long fragmentacao_interna_maxima = 0;     // pior caso por arquivo

    long long bytes_indiretos = 0;   // espaco em disco com blocos indiretos
    long long bytes_metadados = 0;   // espaco em disco com blocos de metadados
    int blocos_indiretos = 0;
    int blocos_metadados = 0;
    long long bytes_ponteiros = 0;        // espaco em disco com ponteiros (encadeada)
    long long bytes_uteis = 0;            // soma dos tamanhos dos arquivos ativos
    long long bytes_alocados = 0;         // bytes ocupados no disco (blocos_ocupados * B)
    double eficiencia_util = 0.0;         // bytes_uteis / bytes_alocados

    long long memoria_ram_bytes = 0; // memoria do simulador ocupada por estruturas em RAM
    long long memoria_diretorio_bytes = 0;  // RAM do diretorio de arquivos

    double espalhamento_medio = 0.0; // media dos espalhamentos por arquivo
    int espalhamento_maximo = 0;     // maior espalhamento por arquivo

    long long leituras_totais = 0;    // leituras de disco accumuladas
    long long acessos_aleatorios = 0; // quantos acessos aleatorios foram executados
    long long leituras_aleatorias = 0;
    double leituras_acesso_aleatorio = 0.0; // media de leituras por acesso aleatorio
    long long blocos_movidos_compactacao = 0;  // blocos movidos pela compactacao
};

#endif
