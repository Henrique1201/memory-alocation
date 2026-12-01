#ifndef SIMULADOR_HPP
#define SIMULADOR_HPP

#include "alocacao.hpp"
#include "setup.hpp"

#include <memory>
#include <random>
#include <vector>

// ===========================================================================
// SIMULADOR.
//
// Orcestra a execucao do trabalho descrito pelo arquivo de setup:
//
//   1. FASE MANUAL: os comandos da secao apos '---' sao executados sobre o
//      disco de cada metodo configurado.
//
//   2. CARGA AUTOMATICA (quando 'arquivos' > 0): a mesma carga de trabalho e
//      executada partindo SEMPRE de um disco VAZIO, sem os arquivos criados
//      pelos comandos manuais. A carga e gerada por um PRNG semeado com
//      'semente', de modo que a execucao e reproduzivel.
//
// Quando 'metodo=todos', cada metodo (contigua, encadeada, FAT e i-node) roda
// com o seu PROPRIO disco independente.
// ===========================================================================
class Simulador {
public:
    explicit Simulador(const Configuracao& config);

    // Fase 1: comandos manuais.
    void executar_comandos(const std::vector<Comando>& comandos);

    // Fase 2: carga automatica (somente se config.arquivos > 0).
    void executar_carga_automatica();

    void imprimir_mapa() const;
    void imprimir_estat() const;

    const Configuracao& configuracao() const { return config_; }
    const std::vector<std::unique_ptr<IMecanismo>>& mecanismos() const { return mecanismos_; }

private:
    // Executa a lista de comandos sobre um mecanismo.
    void executar_comandos_em(IMecanismo& mecanismo,
                              const std::vector<Comando>& comandos) const;

    // Sorteia o tamanho de um arquivo da carga automatica.
    long long sortear_tamanho(std::mt19937& rng) const;

    // Metodo correspondente a posicao do mecanismo (usado no modo 'todos').
    MetodoAlocacao metodo_do_indice(std::size_t indice) const;

    // Executa a carga automatica sobre um mecanismo (disco vazio).
    void carga_automatica(IMecanismo& mecanismo, std::mt19937& rng);

    Configuracao config_;
    std::vector<std::unique_ptr<IMecanismo>> mecanismos_;
};

#endif
