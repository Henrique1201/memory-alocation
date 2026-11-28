#ifndef TIPOS_HPP
#define TIPOS_HPP

#include <string>

enum class PoliticaContigua {
    FIRST_FIT,
    BEST_FIT,
    WORST_FIT
};

struct EntradaContigua {
    std::string nome;
    int bloco_inicial;
    int num_blocos;
    int tam_bytes;
};

struct MetricasContigua {
    int blocos_ocupados = 0;
    int total_blocos = 0;
    double taxa_ocupacao = 0.0;
    int qtd_buracos = 0;
    int maior_buraco = 0;
    long long fragmentacao_interna_bytes = 0;
    int falhas_falta_espaco = 0;
    int falhas_fragmentacao_externa = 0;
    long long blocos_movidos_compactacao = 0;
    long long leituras_io = 0;
    double eficiencia_util = 0.0;
};

#endif