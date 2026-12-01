#ifndef SETUP_HPP
#define SETUP_HPP

#include "tipos.hpp"

#include <string>
#include <vector>

// ===========================================================================
// CONFIGURACAO lida do arquivo de setup.
// ===========================================================================
struct Configuracao {
    MetodoAlocacao metodo = MetodoAlocacao::CONTIGUA;

    int blocos = 16;        // N: numero de blocos do disco
    int tam_bloco = 512;    // B: tamanho do bloco em bytes
    int tam_ponteiro = 4;   // p: tamanho do ponteiro em bytes

    PoliticaContigua politica = PoliticaContigua::FIRST_FIT;  // usada na contigua
    bool compactacao = false;                                  // usada na contigua

    int diretos = 4;        // D: enderecos diretos do i-node

    // Carga automatica de arquivos (0 = sem carga automatica).
    int arquivos = 0;
    long long tam_min = 1024;
    long long tam_max = 131072;
    DistribuicaoCarga distribuicao = DistribuicaoCarga::UNIFORME;
    double prob_remocao = 0.0;   // probabilidade de remocao a cada iteracao
    unsigned long long semente = 0;  // semente do PRNG
};

// ===========================================================================
// Comando lido do arquivo de setup (secao apos '---').
// ===========================================================================
struct Comando {
    TipoComando tipo = TipoComando::MAPA;
    std::string nome;        // argumento do nome do arquivo (criar/remover/ler)
    long long valor = 0;     // tamanho (criar) ou offset (ler)
};

// ===========================================================================
// PARSE DO ARQUIVO DE SETUP.
//
// Regras de leitura:
//   - arquivo ASCII simples;
//   - aceita quebras de linha Linux (\n) e Windows (\r\n);
//   - ignora linhas em branco e linhas de comentario iniciadas por '#';
//   - ignora espacos em branco ao redor do sinal '=';
//   - os parametros vem antes do separador '---' e os comandos depois.
//
// Ordem de execucao (definida pelo simulador, ver src/simulador.cpp):
//   1. comandos manuais (secao apos '---');
//   2. carga automatica (se 'arquivos' > 0), partindo sempre de um disco VAZIO,
//      sem os arquivos criados pelos comandos manuais.
// ===========================================================================
class Setup {
public:
    // Carrega o arquivo de setup. Retorna false e preenche 'erro' (com o
    // numero da linha) quando o arquivo nao existe ou contem erro de sintaxe.
    bool carregar(const std::string& caminho, std::string& erro);

    const Configuracao& configuracao() const { return config_; }
    const std::vector<Comando>& comandos() const { return comandos_; }

    // -----------------------------------------------------------------------
    // Conversoes de texto -> enum (usadas pelo parser; expostas para teste).
    // -----------------------------------------------------------------------
    static bool metodo_de(const std::string& texto, MetodoAlocacao& saida);
    static bool politica_de(const std::string& texto, PoliticaContigua& saida);
    static bool distribuicao_de(const std::string& texto, DistribuicaoCarga& saida);
    static bool comando_de(const std::string& texto, TipoComando& saida);

private:
    Configuracao config_;
    std::vector<Comando> comandos_;
};

#endif
