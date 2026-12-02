#include "../include/alocacao_inode.hpp"

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

// ===========================================================================
// ALOCACAO POR I-NODES - implementacao.
//
// O i-node vive apenas em RAM (inodes_), portanto NAO consome blocos do disco
// simulado. Os blocos indiretos (simples e duplo), ao contrario, sao blocos
// reais do disco e aparecem no mapa em minusculas.
//
// Toda a alocacao e feita bloco a bloco com Disco::alocar(), que sempre devolve
// o bloco livre de menor indice. A checagem de espaco e feita ANTES de qualquer
// alocacao para garantir atomicidade: ou o arquivo inteiro e criado, ou nada
// e reservado no disco.
// ===========================================================================

// ---------------------------------------------------------------------------
// Construtor: deriva os parametros do i-node a partir da configuracao.
//   E = floor(B / p)               (0 quando o ponteiro tem tamanho invalido)
//   capacidade = D + E + E * E     (calculada em 64 bits; E * E pode estourar
//                                   o int para blocos muito grandes)
// ---------------------------------------------------------------------------
AlocacaoInode::AlocacaoInode(int num_blocos, int tam_bloco, int tam_ponteiro, int diretos)
    : MecanismoBase(num_blocos, tam_bloco, tam_ponteiro),
      diretos_(diretos),
      enderecos_por_bloco_(tam_ponteiro > 0
                               ? static_cast<long long>(tam_bloco) / tam_ponteiro
                               : 0),
      capacidade_maxima_(0),
      tam_ponteiro_(tam_ponteiro) {
    // D + E + E*E blocos de dados enderecaveis pelo i-node (64 bits).
    capacidade_maxima_ = static_cast<long long>(diretos_) + enderecos_por_bloco_ +
                         enderecos_por_bloco_ * enderecos_por_bloco_;
}

// ---------------------------------------------------------------------------
// Quantidade de blocos de dados necessarios para 'tam_bytes'.
// Arquivo vazio (ou tamanho invalido) nao ocupa blocos de dados. A divisao e
// feita sem overflow: quociente + 1 quando houver resto.
// ---------------------------------------------------------------------------
long long AlocacaoInode::blocos_de_dados(long long tam_bytes, int tam_bloco) {
    if (tam_bytes <= 0 || tam_bloco <= 0) {
        return 0;
    }
    return tam_bytes / tam_bloco + (tam_bytes % tam_bloco != 0 ? 1 : 0);
}

// ---------------------------------------------------------------------------
// Quantidade exata de blocos indiretos necessarios para 'qtd_dados':
//   qtd_dados <= D              -> 0
//   D < qtd_dados <= D + E      -> 1 (indireto simples primario, fase 2)
//   qtd_dados > D + E           -> 2 (simples primario + duplo) +
//                                  ceil((qtd_dados - D - E) / E) secundarios
// A contagem precisa casar EXATAMENTE com o que as fases de alocacao reservam.
// ---------------------------------------------------------------------------
int AlocacaoInode::blocos_indiretos_necessarios(long long qtd_dados) const {
    if (qtd_dados <= diretos_ || enderecos_por_bloco_ <= 0) {
        return 0;
    }
    int total = 1;  // indireto simples primario (fase 2)
    if (qtd_dados > static_cast<long long>(diretos_) + enderecos_por_bloco_) {
        ++total;  // indireto duplo (fase 3)
        const long long excedente = qtd_dados - diretos_ - enderecos_por_bloco_;
        total += static_cast<int>((excedente + enderecos_por_bloco_ - 1) /
                                  enderecos_por_bloco_);
    }
    return total;
}

// ---------------------------------------------------------------------------
// Criacao de arquivo.
//
// Sequencia (sempre 1 bloco por vez, o livre de menor indice):
//   fase 1: blocos de dados diretos (k = 0 .. min(qtd, D) - 1);
//   fase 2: se qtd > D, aloca o indireto simples IMEDIATAMENTE antes do
//           primeiro bloco de dados que depende dele e depois k = D ..;
//   fase 3: se qtd > D + E, aloca o indireto duplo, depois para cada
//           secundario j o indireto simples secundario e so entao os dados
//           de k = D + E + j*E .. min(qtd, D + E + (j+1)*E) - 1.
// ---------------------------------------------------------------------------
bool AlocacaoInode::criar(const std::string& nome, long long tam_bytes) {
    // 1. Nome duplicado: falha sem tocar no disco.
    if (existe(nome)) {
        falhas_criacao_++;
        imprimir_criacao_falha(nome, "arquivo ja existe");
        return false;
    }

    // 1b. Tamanho nao positivo: rejeita (evita fragmentacao interna negativa).
    if (tam_bytes <= 0) {
        falhas_criacao_++;
        imprimir_criacao_falha(nome, "tamanho invalido");
        return false;
    }

    const int tam_bloco = disco_.tam_bloco();
    const long long qtd_dados = blocos_de_dados(tam_bytes, tam_bloco);

    // 2. Limite de enderecamento do i-node.
    if (qtd_dados > capacidade_maxima_) {
        falhas_criacao_++;
        imprimir_criacao_falha(
            nome, "tamanho acima do limite do i-node (maximo " +
                      std::to_string(capacidade_maxima_) + " blocos de dados)");
        return false;
    }

    const long long qtd_indiretos = blocos_indiretos_necessarios(qtd_dados);
    const long long necessario = qtd_dados + qtd_indiretos;
    const long long livres = disco_.contar_livres();

    // 3. Espaco suficiente? Nada e alocado caso contrario (atomicidade).
    if (livres < necessario) {
        falhas_criacao_++;
        falhas_falta_espaco_++;
        imprimir_criacao_falha(nome, "falta de espaco (precisa de " +
                                         std::to_string(necessario) + ", ha " +
                                         std::to_string(livres) + " livres)");
        return false;
    }

    // 4. A partir daqui a criacao vai ate o fim; registra o arquivo para obter
    //    o id usado como dono de cada bloco.
    const int id = registrar(nome);

    INode inode;
    inode.nome = nome;
    inode.tamanho = tam_bytes;

    // Aloca um bloco ja marcando tipo e dono. Retorna -1 em falha inesperada.
    auto alocar_bloco = [this, id](TipoBloco tipo) -> int {
        int bloco = -1;
        if (!disco_.alocar(bloco)) {
            return -1;
        }
        disco_.definir_tipo(bloco, tipo);
        disco_.definir_dono(bloco, id);
        return bloco;
    };

    // Desfaz tudo caso haja uma falha inesperada de alocacao no meio do caminho.
    auto desfazer = [this, &inode, id]() {
        for (int b : inode.blocos_dados) {
            disco_.liberar(b);
        }
        if (inode.indireto_simples >= 0) {
            disco_.liberar(inode.indireto_simples);
        }
        if (inode.indireto_duplo >= 0) {
            disco_.liberar(inode.indireto_duplo);
        }
        for (int b : inode.indiretos_secundarios) {
            disco_.liberar(b);
        }
        remover_registro(id);
    };

    // ---- Fase 1: blocos de dados diretos -----------------------------------
    const long long fim_diretos = std::min<long long>(qtd_dados, diretos_);
    for (long long k = 0; k < fim_diretos; ++k) {
        int bloco = alocar_bloco(TipoBloco::DADOS);
        if (bloco < 0) {
            desfazer();
            falhas_criacao_++;
            falhas_falta_espaco_++;
            imprimir_criacao_falha(nome, "falta de espaco ao alocar bloco de dados");
            return false;
        }
        inode.blocos_dados.push_back(bloco);
    }

    // ---- Fase 2: indireto simples ------------------------------------------
    if (qtd_dados > diretos_) {
        int bloco_indireto = alocar_bloco(TipoBloco::INDIRETO);
        if (bloco_indireto < 0) {
            desfazer();
            falhas_criacao_++;
            falhas_falta_espaco_++;
            imprimir_criacao_falha(nome, "falta de espaco ao alocar indireto simples");
            return false;
        }
        inode.indireto_simples = bloco_indireto;

        const long long fim_regiao =
            std::min<long long>(qtd_dados, static_cast<long long>(diretos_) + enderecos_por_bloco_);
        for (long long k = diretos_; k < fim_regiao; ++k) {
            int bloco = alocar_bloco(TipoBloco::DADOS);
            if (bloco < 0) {
                desfazer();
                falhas_criacao_++;
                falhas_falta_espaco_++;
                imprimir_criacao_falha(nome, "falta de espaco ao alocar bloco de dados");
                return false;
            }
            inode.blocos_dados.push_back(bloco);
        }
    }

    // ---- Fase 3: indireto duplo + indiretos simples secundarios ------------
    const long long inicio_duplo = static_cast<long long>(diretos_) + enderecos_por_bloco_;
    if (qtd_dados > inicio_duplo) {
        int bloco_duplo = alocar_bloco(TipoBloco::INDIRETO_DUPLO);
        if (bloco_duplo < 0) {
            desfazer();
            falhas_criacao_++;
            falhas_falta_espaco_++;
            imprimir_criacao_falha(nome, "falta de espaco ao alocar indireto duplo");
            return false;
        }
        inode.indireto_duplo = bloco_duplo;

        const long long restante = qtd_dados - inicio_duplo;
        const long long n_secundarios =
            (restante + enderecos_por_bloco_ - 1) / enderecos_por_bloco_;

        for (long long j = 0; j < n_secundarios; ++j) {
            // Primeiro o indireto simples secundario...
            int bloco_sec = alocar_bloco(TipoBloco::INDIRETO);
            if (bloco_sec < 0) {
                desfazer();
                falhas_criacao_++;
                falhas_falta_espaco_++;
                imprimir_criacao_falha(nome,
                                       "falta de espaco ao alocar indireto simples secundario");
                return false;
            }
            inode.indiretos_secundarios.push_back(bloco_sec);

            // ...e so entao os blocos de dados da faixa correspondente.
            const long long k_inicio = inicio_duplo + j * enderecos_por_bloco_;
            const long long k_fim = std::min<long long>(
                qtd_dados, inicio_duplo + (j + 1) * enderecos_por_bloco_);
            for (long long k = k_inicio; k < k_fim; ++k) {
                int bloco = alocar_bloco(TipoBloco::DADOS);
                if (bloco < 0) {
                    desfazer();
                    falhas_criacao_++;
                    falhas_falta_espaco_++;
                    imprimir_criacao_falha(nome, "falta de espaco ao alocar bloco de dados");
                    return false;
                }
                inode.blocos_dados.push_back(bloco);
            }
        }
    }

    // ---- Registro no diretorio/base e i-node em RAM ------------------------
    arquivos_[id].tamanho = tam_bytes;
    arquivos_[id].blocos_dados = inode.blocos_dados;

    std::vector<int> indiretos;
    indiretos.reserve(2 + inode.indiretos_secundarios.size());
    if (inode.indireto_simples >= 0) {
        indiretos.push_back(inode.indireto_simples);
    }
    if (inode.indireto_duplo >= 0) {
        indiretos.push_back(inode.indireto_duplo);
    }
    for (int b : inode.indiretos_secundarios) {
        indiretos.push_back(b);
    }
    arquivos_[id].blocos_indiretos = indiretos;

    inodes_[id] = inode;

    imprimir_criado(nome, arquivos_[id]);
    return true;
}

// ---------------------------------------------------------------------------
// Remocao: libera no mapa de bits os blocos de dados, os indiretos simples
// (primario e secundarios) e o indireto duplo; apaga o i-node e o registro do
// diretorio. Reporta os blocos liberados.
// ---------------------------------------------------------------------------
bool AlocacaoInode::remover(const std::string& nome) {
    const int id = id_de(nome);
    if (id < 0) {
        imprimir_remocao_falha(nome);
        return false;
    }

    // Copia a lista de blocos antes de apagar o registro do diretorio.
    std::vector<int> blocos;
    if (id < static_cast<int>(arquivos_.size())) {
        const InfoArquivo& arq = arquivos_[id];
        blocos.reserve(arq.blocos_dados.size() + arq.blocos_indiretos.size());
        for (int b : arq.blocos_dados) {
            blocos.push_back(b);
        }
        for (int b : arq.blocos_indiretos) {
            blocos.push_back(b);
        }
    }

    for (int b : blocos) {
        disco_.liberar(b);
    }
    inodes_.erase(id);
    remover_registro(id);

    imprimir_removido(nome, blocos);
    return true;
}

// ---------------------------------------------------------------------------
// Leitura do bloco logico que contem 'offset'.
//   k < D            -> 1 leitura  (endereco direto no i-node em RAM)
//   D <= k < D + E   -> 2 leituras (indireto simples + dados)
//   k >= D + E       -> 3 leituras (indireto duplo + simples secundario + dados)
// O bloco fisico retornado e sempre o bloco de DADOS do indice logico k.
// ---------------------------------------------------------------------------
bool AlocacaoInode::ler(const std::string& nome, long long offset,
                        int& bloco_fisico, int& leituras, bool aleatorio) {
    const int id = id_de(nome);
    if (id < 0) {
        imprimir_leitura_falha(nome, "arquivo inexistente");
        return false;
    }

    auto it = inodes_.find(id);
    if (it == inodes_.end()) {
        imprimir_leitura_falha(nome, "arquivo inexistente");
        return false;
    }
    const INode& inode = it->second;

    if (offset < 0 || offset >= inode.tamanho) {
        // Limite superior seguro mesmo para arquivo de tamanho 0.
        const long long limite = (inode.tamanho > 0) ? inode.tamanho - 1 : 0;
        imprimir_leitura_falha(
            nome, "offset " + std::to_string(offset) + " fora do limite (0.." +
                      std::to_string(limite) + ")");
        return false;
    }

    const long long k = offset / disco_.tam_bloco();
    if (k < 0 || k >= static_cast<long long>(inode.blocos_dados.size())) {
        imprimir_leitura_falha(nome, "bloco logico invalido");
        return false;
    }
    // O i-node guarda os blocos de dados em ordem logica, o que permite obter
    // o bloco fisico diretamente; as leituras apenas simulam os blocos
    // indiretos percorridos no disco real.
    bloco_fisico = inode.blocos_dados[static_cast<std::size_t>(k)];

    if (k < diretos_) {
        leituras = 1;
    } else if (k < static_cast<long long>(diretos_) + enderecos_por_bloco_) {
        leituras = 2;
    } else {
        leituras = 3;
    }

    registrar_leitura(leituras, aleatorio);
    imprimir_leitura(nome, offset, bloco_fisico, leituras);
    return true;
}

// ---------------------------------------------------------------------------
// Metricas: comuns + memoria em RAM ocupada pelos i-nodes ativos.
// ---------------------------------------------------------------------------
MetricasComuns AlocacaoInode::metricas() const {
    MetricasComuns m = metricas_comuns();
    m.memoria_ram_bytes = memoria_ram_bytes();
    return m;
}

// ---------------------------------------------------------------------------
// Relatorio 'estat': cabecalho do metodo, linhas especificas do i-node e as
// metricas comuns (a RAM e rotulada como "i-nodes").
// ---------------------------------------------------------------------------
void AlocacaoInode::imprimir_estat() const {
    std::cout << "=== Estatisticas (I-node) ===\n";
    std::cout << "i-nodes ativos: " << inodes_.size() << "\n";
    std::cout << "Tamanho de cada i-node: " << memoria_inode_bytes() << " bytes\n";
    // O rotulo "i-nodes" e usado pelo relatorio comum para a linha de RAM.
    imprimir_metricas_comuns("i-nodes");
}

// ---------------------------------------------------------------------------
// RAM consumida apenas pelos i-nodes ativos: 4 * (D + 3) bytes por i-node.
// ---------------------------------------------------------------------------
long long AlocacaoInode::memoria_ram_bytes() const {
    return static_cast<long long>(inodes_.size()) * 4LL * (diretos_ + 3);
}
