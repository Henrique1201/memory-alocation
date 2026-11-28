#ifndef ALOCACAO_CONTIGUA_HPP
#define ALOCACAO_CONTIGUA_HPP

#include "tipos.hpp"
#include <string>
#include <unordered_map>
#include <vector>

class AlocacaoContigua {
private:
    int num_blocos;
    int tam_bloco;
    PoliticaContigua politica;
    bool usar_compactacao;

    std::vector<int> livre;
    std::unordered_map<std::string, EntradaContigua> diretorio;
    std::vector<std::string> disco;

    int falhas_falta_espaco = 0;
    int falhas_fragmentacao_externa = 0;
    long long blocos_movidos = 0;
    long long leituras_io = 0;

    int contar_blocos_livres() const;
    int calcular_maior_buraco() const;
    int buscar_buraco(int blocos_necessarios) const;

public:
    AlocacaoContigua(int num_blocos, int tam_bloco, PoliticaContigua politica, bool usar_compactacao = false);

    bool criar(const std::string& nome, int tam_bytes, bool silencioso = false);
    bool remover(const std::string& nome, bool silencioso = false);
    int ler(const std::string& nome, int offset_bytes, bool silencioso = false);
    void compactar(bool silencioso = false);

    void mapa() const;
    void estat() const;

    MetricasContigua obter_metricas() const;
    std::vector<std::string> listar_arquivos_ativos() const;
    void resetar();
};

#endif