#include "../include/alocacao_contigua.hpp"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <iostream>

AlocacaoContigua::AlocacaoContigua(int num_blocos, int tam_bloco, PoliticaContigua politica, bool usar_compactacao)
    : num_blocos(num_blocos),
      tam_bloco(tam_bloco),
      politica(politica),
      usar_compactacao(usar_compactacao),
      livre(num_blocos, 0),
      disco(num_blocos, "") {}

int AlocacaoContigua::contar_blocos_livres() const {
    int total = 0;
    for (int bit : livre) {
        if (bit == 0) total++;
    }
    return total;
}

int AlocacaoContigua::calcular_maior_buraco() const {
    int maior = 0;
    int i = 0;
    while (i < num_blocos) {
        if (livre[i] == 0) {
            int tam = 0;
            while (i < num_blocos && livre[i] == 0) {
                tam++;
                i++;
            }
            if (tam > maior) maior = tam;
        } else {
            i++;
        }
    }
    return maior;
}

int AlocacaoContigua::buscar_buraco(int blocos_necessarios) const {
    int indice_escolhido = -1;
    int melhor_tamanho = (politica == PoliticaContigua::BEST_FIT) ? (num_blocos + 1) : -1;

    int i = 0;
    while (i < num_blocos) {
        if (livre[i] == 0) {
            int inicio = i;
            int tamanho = 0;
            while (i < num_blocos && livre[i] == 0) {
                tamanho++;
                i++;
            }

            if (tamanho >= blocos_necessarios) {
                if (politica == PoliticaContigua::FIRST_FIT) {
                    return inicio;
                } else if (politica == PoliticaContigua::BEST_FIT) {
                    if (tamanho < melhor_tamanho) {
                        melhor_tamanho = tamanho;
                        indice_escolhido = inicio;
                    }
                } else if (politica == PoliticaContigua::WORST_FIT) {
                    if (tamanho > melhor_tamanho) {
                        melhor_tamanho = tamanho;
                        indice_escolhido = inicio;
                    }
                }
            }
        } else {
            i++;
        }
    }
    return indice_escolhido;
}

bool AlocacaoContigua::criar(const std::string& nome, int tam_bytes, bool silencioso) {
    if (diretorio.find(nome) != diretorio.end()) {
        if (!silencioso) {
            std::cout << "Erro ao criar '" << nome << "': arquivo ja existe.\n";
        }
        return false;
    }

    if (tam_bytes <= 0) {
        if (!silencioso) {
            std::cout << "Erro ao criar '" << nome << "': tamanho invalido.\n";
        }
        return false;
    }

    int blocos_necessarios = (tam_bytes + tam_bloco - 1) / tam_bloco;
    int livres_totais = contar_blocos_livres();

    if (livres_totais < blocos_necessarios) {
        falhas_falta_espaco++;
        if (!silencioso) {
            std::cout << "Falha ao criar '" << nome << "': falta de espaco (precisa de "
                      << blocos_necessarios << ", ha " << livres_totais << " livres).\n";
        }
        return false;
    }

    int inicio = buscar_buraco(blocos_necessarios);

    if (inicio == -1) {
        if (usar_compactacao) {
            compactar(silencioso);
            inicio = buscar_buraco(blocos_necessarios);
        } else {
            falhas_fragmentacao_externa++;
            if (!silencioso) {
                std::cout << "Falha ao criar '" << nome << "': fragmentacao externa ("
                          << livres_totais << " livres, maior buraco com " << calcular_maior_buraco() << ").\n";
            }
            return false;
        }
    }

    if (inicio == -1) return false;

    for (int b = inicio; b < inicio + blocos_necessarios; b++) {
        livre[b] = 1;
        disco[b] = nome;
    }

    diretorio[nome] = {nome, inicio, blocos_necessarios, tam_bytes};

    if (!silencioso) {
        std::cout << "Arquivo '" << nome << "' criado nos blocos "
                  << inicio << "-" << (inicio + blocos_necessarios - 1) << ".\n";
    }
    return true;
}

bool AlocacaoContigua::remover(const std::string& nome, bool silencioso) {
    auto it = diretorio.find(nome);
    if (it == diretorio.end()) {
        if (!silencioso) {
            std::cout << "Erro ao remover '" << nome << "': arquivo inexistente.\n";
        }
        return false;
    }

    int ini = it->second.bloco_inicial;
    int fim = ini + it->second.num_blocos - 1;

    for (int b = ini; b <= fim; b++) {
        livre[b] = 0;
        disco[b].clear();
    }

    diretorio.erase(it);

    if (!silencioso) {
        std::cout << "Arquivo '" << nome << "' removido (blocos " << ini << "-" << fim << " liberados).\n";
    }
    return true;
}

int AlocacaoContigua::ler(const std::string& nome, int offset_bytes, bool silencioso) {
    auto it = diretorio.find(nome);
    if (it == diretorio.end()) {
        if (!silencioso) {
            std::cout << "Erro ao ler '" << nome << "': arquivo inexistente.\n";
        }
        return -1;
    }

    if (offset_bytes < 0 || offset_bytes >= it->second.tam_bytes) {
        if (!silencioso) {
            std::cout << "Erro ao ler '" << nome << "': offset " << offset_bytes
                      << " fora do limite (0.." << (it->second.tam_bytes - 1) << ").\n";
        }
        return -1;
    }

    int bloco_alvo = it->second.bloco_inicial + (offset_bytes / tam_bloco);
    leituras_io++;

    if (!silencioso) {
        std::cout << "Leitura '" << nome << "' (offset " << offset_bytes
                  << "): bloco " << bloco_alvo << ", 1 leitura.\n";
    }
    return bloco_alvo;
}

void AlocacaoContigua::compactar(bool silencioso) {
    std::vector<EntradaContigua*> ordenados;
    ordenados.reserve(diretorio.size());
    for (auto& par : diretorio) {
        ordenados.push_back(&par.second);
    }

    std::sort(ordenados.begin(), ordenados.end(), [](const EntradaContigua* a, const EntradaContigua* b) {
        return a->bloco_inicial < b->bloco_inicial;
    });

    std::fill(livre.begin(), livre.end(), 0);
    std::fill(disco.begin(), disco.end(), "");

    int cursor = 0;
    long long movidos_agora = 0;

    for (EntradaContigua* arq : ordenados) {
        if (arq->bloco_inicial != cursor) {
            movidos_agora += arq->num_blocos;
            arq->bloco_inicial = cursor;
        }
        for (int b = cursor; b < cursor + arq->num_blocos; b++) {
            livre[b] = 1;
            disco[b] = arq->nome;
        }
        cursor += arq->num_blocos;
    }

    blocos_movidos += movidos_agora;

    if (!silencioso) {
        std::cout << "Compactacao concluida (" << movidos_agora << " blocos movidos).\n";
    }
}

void AlocacaoContigua::mapa() const {
    for (int i = 0; i < num_blocos; i++) {
        if (disco[i].empty()) {
            std::cout << '.';
        } else {
            char inicial = static_cast<char>(std::toupper(static_cast<unsigned char>(disco[i][0])));
            std::cout << inicial;
        }
    }
    std::cout << "\n";
}

MetricasContigua AlocacaoContigua::obter_metricas() const {
    MetricasContigua m;
    m.total_blocos = num_blocos;
    m.blocos_ocupados = num_blocos - contar_blocos_livres();
    m.taxa_ocupacao = (num_blocos > 0) ? (static_cast<double>(m.blocos_ocupados) / num_blocos) : 0.0;
    m.falhas_falta_espaco = falhas_falta_espaco;
    m.falhas_fragmentacao_externa = falhas_fragmentacao_externa;
    m.blocos_movidos_compactacao = blocos_movidos;
    m.leituras_io = leituras_io;

    int i = 0;
    while (i < num_blocos) {
        if (livre[i] == 0) {
            m.qtd_buracos++;
            int tam = 0;
            while (i < num_blocos && livre[i] == 0) {
                tam++;
                i++;
            }
            if (tam > m.maior_buraco) m.maior_buraco = tam;
        } else {
            i++;
        }
    }

    long long bytes_uteis = 0;
    long long bytes_alocados = 0;
    for (const auto& par : diretorio) {
        const EntradaContigua& arq = par.second;
        long long alocado_arq = static_cast<long long>(arq.num_blocos) * tam_bloco;
        m.fragmentacao_interna_bytes += (alocado_arq - arq.tam_bytes);
        bytes_uteis += arq.tam_bytes;
        bytes_alocados += alocado_arq;
    }

    if (bytes_alocados > 0) {
        m.eficiencia_util = static_cast<double>(bytes_uteis) / static_cast<double>(bytes_alocados);
    }

    return m;
}

void AlocacaoContigua::estat() const {
    MetricasContigua m = obter_metricas();
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "=== Estatisticas (Alocacao Contigua) ===\n";
    std::cout << "Ocupacao: " << m.blocos_ocupados << "/" << m.total_blocos
              << " (" << (m.taxa_ocupacao * 100.0) << "%)\n";
    std::cout << "Buracos livres: " << m.qtd_buracos << " (maior buraco: " << m.maior_buraco << " blocos)\n";
    std::cout << "Fragmentacao interna: " << m.fragmentacao_interna_bytes << " bytes\n";
    std::cout << "Falhas (falta de espaco): " << m.falhas_falta_espaco << "\n";
    std::cout << "Falhas (fragmentacao externa): " << m.falhas_fragmentacao_externa << "\n";
    std::cout << "Blocos movidos na compactacao: " << m.blocos_movidos_compactacao << "\n";
    std::cout << "Leituras de disco (I/O): " << m.leituras_io << "\n";
    std::cout << "Indice de eficiencia util: " << (m.eficiencia_util * 100.0) << "%\n";
}

std::vector<std::string> AlocacaoContigua::listar_arquivos_ativos() const {
    std::vector<std::string> nomes;
    nomes.reserve(diretorio.size());
    for (const auto& par : diretorio) {
        nomes.push_back(par.first);
    }
    return nomes;
}

void AlocacaoContigua::resetar() {
    std::fill(livre.begin(), livre.end(), 0);
    std::fill(disco.begin(), disco.end(), "");
    diretorio.clear();
    falhas_falta_espaco = 0;
    falhas_fragmentacao_externa = 0;
    blocos_movidos = 0;
    leituras_io = 0;
}