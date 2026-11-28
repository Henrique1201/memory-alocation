#include "../include/alocacao_contigua.hpp"

int main() {
    AlocacaoContigua sim(16, 512, PoliticaContigua::FIRST_FIT, true);
    sim.criar("A", 1500);
    sim.criar("B", 2048);
    sim.criar("C", 1000);
    sim.remover("B");
    sim.criar("D", 3000);
    sim.criar("E", 2500); // Dispara compactação movendo 8 blocos
    sim.ler("D", 2600);   // Bloco 10, 1 leitura
    sim.mapa();           // Esperado: AAACCDDDDDDEEEEE
    return 0;
}