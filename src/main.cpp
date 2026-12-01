#include "../include/setup.hpp"
#include "../include/simulador.hpp"

#include <iostream>
#include <string>

// ===========================================================================
// Ponto de entrada do simulador.
//
// O caminho do arquivo de setup e recebido por linha de comando:
//
//     ./simulador setup.txt
//
// Nada precisa ser recompilado para trocar de cenario: todo o parametro do
// simulador (metodo de alocacao, numero de blocos, tamanho do bloco, carga
// automatica, comandos) vem do arquivo de setup.
// ===========================================================================
int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Uso: " << argv[0] << " <arquivo-de-setup>\n";
        std::cerr << "Exemplo: " << argv[0] << " setup.txt\n";
        return 1;
    }

    Setup setup;
    std::string erro;
    if (!setup.carregar(argv[1], erro)) {
        std::cerr << "Erro no arquivo de setup: " << erro << "\n";
        return 1;
    }

    Simulador simulador(setup.configuracao());

    // Fase 1: comandos manuais (secao do arquivo de setup apos '---').
    simulador.executar_comandos(setup.comandos());

    // Fase 2: carga automatica (somente se 'arquivos' > 0), sempre a partir de
    // um disco vazio.
    simulador.executar_carga_automatica();

    return 0;
}
