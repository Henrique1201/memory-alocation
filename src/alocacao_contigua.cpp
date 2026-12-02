#include "../include/alocacao_contigua.hpp"

#include <iostream>
#include <string>
#include <vector>

// ===========================================================================
// ALOCACAO CONTIGUA - implementacao sobre o nucleo compartilhado.
//
// Um arquivo ocupa uma sequencia CONTIGUA de blocos. O buraco (sequencia de
// blocos livres) e escolhido pela politica configurada:
//   FIRST_FIT -> primeiro buraco com espaco suficiente;
//   BEST_FIT  -> menor buraco com espaco suficiente;
//   WORST_FIT -> maior buraco com espaco suficiente.
//
// Diferente dos outros metodos, os blocos NAO sao reivindicados com
// Disco::alocar() (que sempre devolve o livre de menor indice e quebraria a
// contiguidade). Usa-se Disco::alocar_em(inicio + k) para reservar exatamente
// a faixa escolhida pela busca do buraco.
//
// A criacao e ATOMICA: nome duplicado, tamanho invalido, falta de espaco ou
// (sem compactacao) fragmentacao externa nao reservam nenhum bloco.
// ===========================================================================

AlocacaoContigua::AlocacaoContigua(int num_blocos, int tam_bloco,
                                   PoliticaContigua politica, bool compactacao)
    : MecanismoBase(num_blocos, tam_bloco),
      politica_(politica),
      compactacao_(compactacao) {}

// ---------------------------------------------------------------------------
// Busca do buraco que comporta 'qtd' blocos, em UMA passada linear.
//
// Percorre as sequencias maximas de blocos livres e aplica a politica:
// FIRST_FIT para no primeiro buraco valido; BEST_FIT guarda o menor tamanho
// valido; WORST_FIT guarda o maior. Retorna o indice inicial ou -1.
// ---------------------------------------------------------------------------
int AlocacaoContigua::buscar_buraco(int qtd) const {
    const int n = disco_.num_blocos();
    // Um pedido maior que o disco nunca cabe em nenhum buraco.
    if (qtd > n) {
        return -1;
    }
    int escolhido = -1;

    // Valor inicial de comparacao conforme a politica (best: +infinito,
    // worst: -infinito). FIRST_FIT nao usa 'melhor'.
    int melhor = 0;
    if (politica_ == PoliticaContigua::BEST_FIT) {
        melhor = n + 1;
    } else if (politica_ == PoliticaContigua::WORST_FIT) {
        melhor = -1;
    }

    int i = 0;
    while (i < n) {
        if (!disco_.eh_livre(i)) {
            ++i;
            continue;
        }

        // Mede a sequencia contigua de blocos livres a partir de 'i'.
        const int inicio = i;
        int tamanho = 0;
        while (i < n && disco_.eh_livre(i)) {
            ++tamanho;
            ++i;
        }

        if (tamanho < qtd) {
            continue;  // buraco pequeno demais
        }

        if (politica_ == PoliticaContigua::FIRST_FIT) {
            return inicio;
        }
        if (politica_ == PoliticaContigua::BEST_FIT) {
            if (tamanho < melhor) {
                melhor = tamanho;
                escolhido = inicio;
            }
        } else {  // WORST_FIT
            if (tamanho > melhor) {
                melhor = tamanho;
                escolhido = inicio;
            }
        }
    }

    return escolhido;
}

// ---------------------------------------------------------------------------
// Criacao de arquivo contiguo (atomica).
// ---------------------------------------------------------------------------
bool AlocacaoContigua::criar(const std::string& nome, long long tam_bytes) {
    // 1. Nome ja cadastrado: falha sem tocar no disco.
    if (existe(nome)) {
        falhas_criacao_++;
        imprimir_criacao_falha(nome, "arquivo ja existe");
        return false;
    }

    // 2. Tamanho invalido: nao cria arquivo vazio nesta politica.
    if (tam_bytes <= 0) {
        falhas_criacao_++;
        imprimir_criacao_falha(nome, "tamanho invalido");
        return false;
    }

    const int tam_bloco = disco_.tam_bloco();
    // Numero de blocos sem overflow: tam_bytes / tam_bloco + 1 se houver resto.
    const long long qtd =
        tam_bytes / tam_bloco + (tam_bytes % tam_bloco != 0 ? 1 : 0);
    const int livres = disco_.contar_livres();

    // 3. Espaco total insuficiente: nada e alocado (atomicidade).
    if (static_cast<long long>(livres) < qtd) {
        falhas_criacao_++;
        falhas_falta_espaco_++;
        imprimir_criacao_falha(nome, "falta de espaco (precisa de " +
                                         std::to_string(qtd) + ", ha " +
                                         std::to_string(livres) + " livres)");
        return false;
    }

    // 4. Procura um buraco que caiba o arquivo. qtd ja cabe no disco (passou
    //    pelo teste de espaco), portanto a conversao para int e segura.
    int inicio = (qtd <= disco_.num_blocos())
                     ? buscar_buraco(static_cast<int>(qtd))
                     : -1;

    if (inicio == -1) {
        if (compactacao_) {
            // Fragmentacao externa: compacta e tenta UMA vez de novo.
            compactar();
            inicio = buscar_buraco(static_cast<int>(qtd));
        }

        if (inicio == -1) {
            // Sem compactacao, ou ainda sem buraco apos compactar.
            falhas_criacao_++;
            falhas_fragmentacao_externa_++;
            imprimir_criacao_falha(
                nome, "fragmentacao externa (" + std::to_string(livres) +
                          " livres, maior buraco com " +
                          std::to_string(disco_.maior_buraco()) + " blocos)");
            return false;
        }
    }

    // 5. Reserva exatamente a faixa contigua encontrada.
    std::vector<int> blocos;
    blocos.reserve(static_cast<std::size_t>(qtd));
    for (long long k = 0; k < qtd; ++k) {
        const int bloco = inicio + static_cast<int>(k);
        if (!disco_.alocar_em(bloco)) {
            // Falha inesperada: desfaz o que ja foi reservado.
            for (int b : blocos) {
                disco_.liberar(b);
            }
            falhas_criacao_++;
            imprimir_criacao_falha(nome, "falha inesperada ao alocar bloco");
            return false;
        }
        blocos.push_back(bloco);
    }

    // 6. Registra o arquivo no diretorio e marca tipo/dono dos blocos.
    const int id = registrar(nome);
    for (int b : blocos) {
        disco_.definir_tipo(b, TipoBloco::DADOS);
        disco_.definir_dono(b, id);
    }

    arquivos_[id].tamanho = tam_bytes;
    arquivos_[id].blocos_dados = blocos;
    arquivos_[id].blocos_indiretos.clear();

    imprimir_criado(nome, arquivos_[id]);
    return true;
}

// ---------------------------------------------------------------------------
// Remocao: libera toda a faixa contigua e apaga o registro do diretorio.
// ---------------------------------------------------------------------------
bool AlocacaoContigua::remover(const std::string& nome) {
    const int id = id_de(nome);
    if (id < 0) {
        imprimir_remocao_falha(nome);
        return false;
    }

    std::vector<int> blocos = arquivos_[id].blocos_dados;
    for (int b : blocos) {
        disco_.liberar(b);
    }
    remover_registro(id);

    imprimir_removido(nome, blocos);
    return true;
}

// ---------------------------------------------------------------------------
// Leitura: o bloco logico k e o proprio bloco de dados inicio + k.
// Custa 1 leitura de disco.
// ---------------------------------------------------------------------------
bool AlocacaoContigua::ler(const std::string& nome, long long offset,
                           int& bloco_fisico, int& leituras, bool aleatorio) {
    const int id = id_de(nome);
    if (id < 0) {
        imprimir_leitura_falha(nome, "arquivo inexistente");
        return false;
    }

    const InfoArquivo& arq = arquivos_[id];
    if (offset < 0 || offset >= arq.tamanho) {
        imprimir_leitura_falha(
            nome, "offset " + std::to_string(offset) + " fora do limite (0.." +
                      std::to_string(arq.tamanho - 1) + ")");
        return false;
    }

    const long long k = offset / disco_.tam_bloco();
    if (k < 0 || k >= static_cast<long long>(arq.blocos_dados.size())) {
        imprimir_leitura_falha(nome, "bloco logico invalido");
        return false;
    }
    bloco_fisico = arq.blocos_dados[static_cast<std::size_t>(k)];
    leituras = 1;

    registrar_leitura(leituras, aleatorio);
    imprimir_leitura(nome, offset, bloco_fisico, leituras);
    return true;
}

// ---------------------------------------------------------------------------
// Compactacao: move os arquivos para o inicio do disco preservando a ordem de
// criacao (ordem dos ids em arquivos_). Blocos cujo inicio muda contam em
// blocos_movidos_.
// ---------------------------------------------------------------------------
void AlocacaoContigua::compactar() {
    // Limpa o mapa de bits por completo antes de realocar.
    for (int i = 0; i < disco_.num_blocos(); ++i) {
        disco_.liberar(i);
    }

    int cursor = 0;
    const int total = static_cast<int>(arquivos_.size());
    for (int id = 0; id < total; ++id) {
        InfoArquivo& arq = arquivos_[static_cast<std::size_t>(id)];

        // Ignora registros removidos (tombstones) e ids reaproveitados.
        if (arq.nome.empty() || id_de(arq.nome) != id) {
            continue;
        }

        const int n = static_cast<int>(arq.blocos_dados.size());
        if (n == 0) {
            continue;  // arquivo sem blocos de dados
        }

        // Se o inicio muda, todos os blocos do arquivo foram movidos.
        if (arq.blocos_dados.front() != cursor) {
            blocos_movidos_ += n;
        }

        for (int k = 0; k < n; ++k) {
            const int bloco = cursor + k;
            disco_.alocar_em(bloco);
            disco_.definir_tipo(bloco, TipoBloco::DADOS);
            disco_.definir_dono(bloco, id);
            arq.blocos_dados[static_cast<std::size_t>(k)] = bloco;
        }
        cursor += n;
    }
}

// ---------------------------------------------------------------------------
// Metricas: comuns (a alocacao contigua nao mantem estruturas proprias em RAM).
// ---------------------------------------------------------------------------
MetricasComuns AlocacaoContigua::metricas() const {
    MetricasComuns m = metricas_comuns();
    m.memoria_ram_bytes = memoria_ram_bytes();
    return m;
}

// ---------------------------------------------------------------------------
// Relatorio 'estat': linhas especificas e depois as metricas comuns.
// ---------------------------------------------------------------------------
void AlocacaoContigua::imprimir_estat() const {
    std::cout << "=== Estatisticas (Contigua) ===\n";
    imprimir_metricas_comuns("contiguas");
}
