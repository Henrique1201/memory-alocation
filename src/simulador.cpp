#include "../include/simulador.hpp"

#include <cstdint>
#include <iostream>
#include <random>
#include <string>

// ===========================================================================
// Implementacao do simulador.
//
// O simulador conhece a configuracao lida do arquivo de setup e a executa em
// duas fases: comandos manuais e carga automatica.
// ===========================================================================

// ---------------------------------------------------------------------------
// Construtor: cria o(s) mecanismo(s) de alocacao.
//
// 'metodo=todos' cria uma instancia de cada metodo, cada uma com o seu
// proprio disco independente.
// ---------------------------------------------------------------------------
Simulador::Simulador(const Configuracao& config) : config_(config) {
    if (config.metodo == MetodoAlocacao::TODOS) {
        const MetodoAlocacao metodos[] = {MetodoAlocacao::CONTIGUA, MetodoAlocacao::ENCADEADA,
                                          MetodoAlocacao::FAT, MetodoAlocacao::INODE};
        for (MetodoAlocacao metodo : metodos) {
            Configuracao individual = config_;
            individual.metodo = metodo;
            mecanismos_.push_back(criar_mecanismo(individual));
        }
        return;
    }

    mecanismos_.push_back(criar_mecanismo(config_));
}

// ---------------------------------------------------------------------------
// Execucao dos comandos manuais.
//
// Os comandos speak por si: 'mapa' e 'estat' sao comandos explicitos e o
// simulador nao repete o estado final do disco, para nao duplicar a saida.
// ---------------------------------------------------------------------------
void Simulador::executar_comandos(const std::vector<Comando>& comandos) {
    for (auto& mecanismo : mecanismos_) {
        std::cout << "--- Comandos manuais (" << mecanismo->nome_metodo() << ") ---\n";
        executar_comandos_em(*mecanismo, comandos);
        std::cout << "\n";
    }
}

void Simulador::executar_comandos_em(IMecanismo& mecanismo,
                                     const std::vector<Comando>& comandos) const {
    for (const Comando& comando : comandos) {
        switch (comando.tipo) {
            case TipoComando::CRIAR:
                mecanismo.criar(comando.nome, comando.valor);
                break;

            case TipoComando::REMOVER:
                mecanismo.remover(comando.nome);
                break;

            case TipoComando::LER: {
                int bloco_fisico = -1;
                int leituras = 0;
                mecanismo.ler(comando.nome, comando.valor, bloco_fisico, leituras, true);
                break;
            }

            case TipoComando::MAPA:
                // O mapa e impresso em UMA UNICA LINHA com 1 caractere por bloco.
                std::cout << mecanismo.linha_mapa() << "\n";
                break;

            case TipoComando::ESTAT:
                mecanismo.imprimir_estat();
                break;
        }
    }
}

// ---------------------------------------------------------------------------
// Carga automatica.
//
// Roda sobre um disco NOVO (vazio) e com o mesmo conjunto de parametros. O
// PRNG e semeado com 'semente', garantindo execucao reproduzivel.
// ---------------------------------------------------------------------------
void Simulador::executar_carga_automatica() {
    if (config_.arquivos <= 0) return;

    for (std::size_t i = 0; i < mecanismos_.size(); i++) {
        std::cout << "--- Carga automatica (" << mecanismos_[i]->nome_metodo()
                  << ", " << config_.arquivos << " arquivos) ---\n";

        // Disco vazio: uma nova instancia do mesmo metodo.
        Configuracao individual = config_;
        individual.metodo = (config_.metodo == MetodoAlocacao::TODOS)
                                ? metodo_do_indice(i)
                                : config_.metodo;
        std::unique_ptr<IMecanismo> mecanismo = criar_mecanismo(individual);

        // Semente misturada em 32 bits: para sementes < 2^32 o comportamento e
        // identico ao anterior; sementes de 64 bits nao sao mais truncadas.
        const std::uint32_t semente =
            static_cast<std::uint32_t>(config_.semente) ^
            static_cast<std::uint32_t>(config_.semente >> 32);
        std::mt19937 rng(semente);
        carga_automatica(*mecanismo, rng);

        // O mecanismo do disco vazio substitui o da fase manual.
        mecanismos_[i] = std::move(mecanismo);

        // Imprime apenas o metodo recem-carregado (mapa + estatisticas).
        std::cout << "Mapa (" << mecanismos_[i]->nome_metodo() << "): "
                  << mecanismos_[i]->linha_mapa() << "\n";
        mecanismos_[i]->imprimir_estat();
        std::cout << "\n";
    }
}

// Metodo correspondente a posicao na lista de mecanismos do modo 'todos'.
MetodoAlocacao Simulador::metodo_do_indice(std::size_t indice) const {
    const MetodoAlocacao metodos[] = {MetodoAlocacao::CONTIGUA, MetodoAlocacao::ENCADEADA,
                                      MetodoAlocacao::FAT, MetodoAlocacao::INODE};
    return metodos[indice];
}

// ---------------------------------------------------------------------------
// Execucao da carga: cria arquivos, faz leituras aleatorias e remove arquivos
// com probabilidade 'prob_remocao'.
// ---------------------------------------------------------------------------
void Simulador::carga_automatica(IMecanismo& mecanismo, std::mt19937& rng) {
    std::uniform_real_distribution<double> unidade(0.0, 1.0);

    for (int i = 0; i < config_.arquivos; i++) {
        const long long tam = sortear_tamanho(rng);
        const std::string nome = "F" + std::to_string(i);

        // 1. Criacao do arquivo (pode falhar por falta de espaco).
        mecanismo.criar(nome, tam);

        // 2. Leitura aleatoria em um dos arquivos existentes.
        std::vector<std::string> ativos = mecanismo.listar_arquivos();
        if (!ativos.empty()) {
            std::uniform_int_distribution<std::size_t> escolhe(0, ativos.size() - 1);
            const std::string& alvo = ativos[escolhe(rng)];
            const long long tamanho = mecanismo.tamanho_de(alvo);
            if (tamanho > 0) {
                std::uniform_int_distribution<long long> offset(0, tamanho - 1);
                int bloco_fisico = -1;
                int leituras = 0;
                mecanismo.ler(alvo, offset(rng), bloco_fisico, leituras, true);
            }
        }

        // 3. Remocao com probabilidade 'prob_remocao'.
        if (unidade(rng) < config_.prob_remocao) {
            std::vector<std::string> ativos = mecanismo.listar_arquivos();
            if (!ativos.empty()) {
                std::uniform_int_distribution<std::size_t> escolhe(0, ativos.size() - 1);
                mecanismo.remover(ativos[escolhe(rng)]);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Sorteio do tamanho do arquivo.
//
//   uniforme -> sorteio uniforme em [tam_min, tam_max]
//   pequenos -> 75% dos casos no primeiro quarto da faixa (arquivos pequenos),
//               nos demais casos sorteio uniforme.
// ---------------------------------------------------------------------------
long long Simulador::sortear_tamanho(std::mt19937& rng) const {
    if (config_.distribuicao == DistribuicaoCarga::PEQUENOS) {
        const long long faixa = config_.tam_max - config_.tam_min;
        std::uniform_real_distribution<double> unidade(0.0, 1.0);
        if (unidade(rng) < 0.75) {
            std::uniform_int_distribution<long long> d(config_.tam_min,
                                                      config_.tam_min + faixa / 4);
            return d(rng);
        }
    }
    std::uniform_int_distribution<long long> d(config_.tam_min, config_.tam_max);
    return d(rng);
}

// ---------------------------------------------------------------------------
// Mapa e estatisticas.
// ---------------------------------------------------------------------------
void Simulador::imprimir_mapa() const {
    for (const auto& mecanismo : mecanismos_) {
        std::cout << "Mapa (" << mecanismo->nome_metodo() << "): "
                  << mecanismo->linha_mapa() << "\n";
    }
}

void Simulador::imprimir_estat() const {
    for (const auto& mecanismo : mecanismos_) {
        mecanismo->imprimir_estat();
    }
}
