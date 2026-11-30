#include "../include/alocacao_contigua.hpp"
#include <iostream>

int main() {
    std::cout << "--- TESTE 1: Contigua SEM compactacao (Secao 5 do PDF) ---\n";
    AlocacaoContigua sim1(16, 512, PoliticaContigua::FIRST_FIT, false);
    sim1.criar("A", 1500);
    sim1.criar("B", 2048);
    sim1.criar("C", 1000);
    sim1.remover("B");
    sim1.criar("D", 3000);
    sim1.criar("E", 2500);
    sim1.ler("D", 2600);
    std::cout << "Mapa esperado: AAA....CCDDDDDD.\n";
    std::cout << "Mapa obtido  : ";
    sim1.mapa();
    sim1.estat();

    std::cout << "\n--- TESTE 2: Contigua COM compactacao (Secao 5 do PDF) ---\n";
    AlocacaoContigua sim2(16, 512, PoliticaContigua::FIRST_FIT, true);
    sim2.criar("A", 1500);
    sim2.criar("B", 2048);
    sim2.criar("C", 1000);
    sim2.remover("B");
    sim2.criar("D", 3000);
    sim2.criar("E", 2500);
    sim2.ler("D", 2600);
    std::cout << "Mapa esperado: AAACCDDDDDDEEEEE\n";
    std::cout << "Mapa obtido  : ";
    sim2.mapa();
    sim2.estat();

    return 0;
}