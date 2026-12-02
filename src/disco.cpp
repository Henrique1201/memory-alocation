// ===========================================================================
// MODULO 1: NUCLEO DO DISCO E GERENCIAMENTO DE ESPACO LIVRE.
//
// Implementacao da classe Disco declarada em include/disco.hpp.
//
// Convencao do mapa de bits (mapa_bits_):
//     bit == 0  -> bloco LIVRE
//     bit == 1  -> bloco OCUPADO (dados, indireto ou metadados)
//
// REGRA OBRIGATORIA DE ALOCACAO (alocar):
//     A busca por um bloco livre e uma varredura linear a partir do indice 0,
//     e o bloco escolhido e SEMPRE o livre de MENOR INDICE. Isso mantem o
//     disco compactado a esquerda e torna o comportamento deterministico.
// ===========================================================================

#include "../include/disco.hpp"

#include <cctype>

namespace {

// Verifica se um indice esta dentro dos limites do disco.
bool indice_valido(int indice, int num_blocos) {
    return indice >= 0 && indice < num_blocos;
}

}  // namespace

// ---------------------------------------------------------------------------
// Construtor: cria o disco com todos os blocos LIVRES (bit 0), sem dono.
// O tamanho de ponteiro invalido (<= 0) cai no padrao de 4 bytes.
// ---------------------------------------------------------------------------
Disco::Disco(int num_blocos, int tam_bloco, int tam_ponteiro)
    : num_blocos_(num_blocos),
      tam_bloco_(tam_bloco),
      tam_ponteiro_(tam_ponteiro > 0 ? tam_ponteiro : 4),
      mapa_bits_(static_cast<std::size_t>(num_blocos), 0),
      tipo_(static_cast<std::size_t>(num_blocos), TipoBloco::LIVRE),
      dono_(static_cast<std::size_t>(num_blocos), -1) {}

// Capacidade total do disco em bytes.
long long Disco::capacidade_bytes() const {
    return static_cast<long long>(num_blocos_) * static_cast<long long>(tam_bloco_);
}

// ---------------------------------------------------------------------------
// Aloca o bloco livre de MENOR INDICE (varredura linear a partir de 0).
//
// Ao alocar, o bloco e marcado provisoriamente como DADOS e sem dono; quem
// chamou pode refinar o tipo depois (por exemplo, transformando-o em bloco
// indireto de um i-node) com definir_tipo / definir_dono.
//
// Retorna false e escreve indice = -1 quando nao existe nenhum bloco livre.
// ---------------------------------------------------------------------------
bool Disco::alocar(int& indice) {
    for (int i = 0; i < num_blocos_; ++i) {
        if (mapa_bits_[static_cast<std::size_t>(i)] == 0) {
            // Primeiro bloco livre encontrado: e o de menor indice.
            mapa_bits_[static_cast<std::size_t>(i)] = 1;
            tipo_[static_cast<std::size_t>(i)] = TipoBloco::DADOS;
            dono_[static_cast<std::size_t>(i)] = -1;
            indice = i;
            return true;
        }
    }
    // Disco cheio: nao altera nenhum bloco e sinaliza a falha.
    indice = -1;
    return false;
}

// ---------------------------------------------------------------------------
// Aloca um bloco ESPECIFICO. Usado pela alocacao contigua, em que o indice
// do buraco ja foi determinado pela politica de encaixe (first/best/worst).
//
// Falha (sem alterar nada) se o indice for invalido ou o bloco ja estiver
// ocupado. Em caso de sucesso a marcacao e identica a de alocar().
// ---------------------------------------------------------------------------
bool Disco::alocar_em(int indice) {
    if (!indice_valido(indice, num_blocos_)) {
        return false;
    }
    std::size_t pos = static_cast<std::size_t>(indice);
    if (mapa_bits_[pos] != 0) {
        return false;  // bloco ja ocupado
    }
    mapa_bits_[pos] = 1;
    tipo_[pos] = TipoBloco::DADOS;
    dono_[pos] = -1;
    return true;
}

// Libera um bloco: zera o bit de ocupacao e limpa os metadados de controle.
void Disco::liberar(int indice) {
    if (!indice_valido(indice, num_blocos_)) {
        return;  // indice invalido: nada a fazer
    }
    std::size_t pos = static_cast<std::size_t>(indice);
    mapa_bits_[pos] = 0;
    tipo_[pos] = TipoBloco::LIVRE;
    dono_[pos] = -1;
}

// Indice dentro do disco e com bit 0 -> livre.
bool Disco::eh_livre(int indice) const {
    if (!indice_valido(indice, num_blocos_)) {
        return false;
    }
    return mapa_bits_[static_cast<std::size_t>(indice)] == 0;
}

// Indice fora do disco e tratado como ocupado (padrao mais seguro).
bool Disco::eh_ocupado(int indice) const {
    if (!indice_valido(indice, num_blocos_)) {
        return true;
    }
    return mapa_bits_[static_cast<std::size_t>(indice)] != 0;
}

// Numero de blocos com bit 0.
int Disco::contar_livres() const {
    int total = 0;
    for (int i = 0; i < num_blocos_; ++i) {
        if (mapa_bits_[static_cast<std::size_t>(i)] == 0) {
            ++total;
        }
    }
    return total;
}

// Numero de blocos com bit 1.
int Disco::contar_ocupados() const {
    return num_blocos_ - contar_livres();
}

// Setters/getters de metadados, todos com verificacao de limites.
void Disco::definir_tipo(int indice, TipoBloco tipo) {
    if (!indice_valido(indice, num_blocos_)) {
        return;
    }
    tipo_[static_cast<std::size_t>(indice)] = tipo;
}

void Disco::definir_dono(int indice, int id_arquivo) {
    if (!indice_valido(indice, num_blocos_)) {
        return;
    }
    dono_[static_cast<std::size_t>(indice)] = id_arquivo;
}

TipoBloco Disco::tipo_de(int indice) const {
    if (!indice_valido(indice, num_blocos_)) {
        return TipoBloco::LIVRE;
    }
    return tipo_[static_cast<std::size_t>(indice)];
}

int Disco::dono_de(int indice) const {
    if (!indice_valido(indice, num_blocos_)) {
        return -1;
    }
    return dono_[static_cast<std::size_t>(indice)];
}

// ---------------------------------------------------------------------------
// Numero de buracos: cada sequencia maxima de blocos livres (entre blocos
// ocupados ou nas bordas do disco) conta como um buraco. Uma unica passada.
// ---------------------------------------------------------------------------
int Disco::quantidade_buracos() const {
    int buracos = 0;
    bool dentro_de_buraco = false;
    for (int i = 0; i < num_blocos_; ++i) {
        bool livre = mapa_bits_[static_cast<std::size_t>(i)] == 0;
        if (livre && !dentro_de_buraco) {
            ++buracos;          // comeco de um novo buraco
            dentro_de_buraco = true;
        } else if (!livre) {
            dentro_de_buraco = false;
        }
    }
    return buracos;
}

// Tamanho, em blocos, da maior sequencia contigua de blocos livres.
int Disco::maior_buraco() const {
    int maior = 0;
    int atual = 0;
    for (int i = 0; i < num_blocos_; ++i) {
        if (mapa_bits_[static_cast<std::size_t>(i)] == 0) {
            ++atual;
            if (atual > maior) {
                maior = atual;
            }
        } else {
            atual = 0;
        }
    }
    return maior;
}

// Blocos indiretos = indireto simples + indireto duplo.
int Disco::blocos_indiretos() const {
    int total = 0;
    for (int i = 0; i < num_blocos_; ++i) {
        TipoBloco t = tipo_[static_cast<std::size_t>(i)];
        if (t == TipoBloco::INDIRETO || t == TipoBloco::INDIRETO_DUPLO) {
            ++total;
        }
    }
    return total;
}

long long Disco::bytes_indiretos() const {
    return static_cast<long long>(blocos_indiretos()) * static_cast<long long>(tam_bloco_);
}

// Blocos reservados a metadados do sistema de arquivos.
int Disco::blocos_metadados() const {
    int total = 0;
    for (int i = 0; i < num_blocos_; ++i) {
        if (tipo_[static_cast<std::size_t>(i)] == TipoBloco::METADADOS) {
            ++total;
        }
    }
    return total;
}

long long Disco::bytes_metadados() const {
    return static_cast<long long>(blocos_metadados()) * static_cast<long long>(tam_bloco_);
}

// Espaco total ocupado = todos os blocos com bit 1 * tamanho do bloco.
long long Disco::bytes_ocupados() const {
    return static_cast<long long>(contar_ocupados()) * static_cast<long long>(tam_bloco_);
}

// ---------------------------------------------------------------------------
// Mapa do disco: UMA linha, exatamente 1 caractere por bloco.
//
//   '.'  -> bloco livre (bit 0)
//   'X'  -> bloco de dados do arquivo X (primeira letra MAIUSCULA)
//   'x'  -> bloco indireto do arquivo X (primeira letra MINUSCULA)
//   '*'  -> bloco de METADADOS (reservado ao sistema de arquivos; nao ha
//           atualmente nenhum mecanismo que reserve tais blocos)
//   '?'  -> bloco ocupado sem dono valido (estado inconsistente)
//
// nome_por_id e indexado pelo id do arquivo dono.
// ---------------------------------------------------------------------------
std::string Disco::linha_mapa(const std::vector<std::string>& nome_por_id) const {
    std::string linha;
    linha.reserve(static_cast<std::size_t>(num_blocos_));

    for (int i = 0; i < num_blocos_; ++i) {
        std::size_t pos = static_cast<std::size_t>(i);
        if (mapa_bits_[pos] == 0) {
            linha.push_back('.');
            continue;
        }

        TipoBloco t = tipo_[pos];
        if (t == TipoBloco::METADADOS) {
            linha.push_back('*');
            continue;
        }

        int id = dono_[pos];
        bool dono_valido = id >= 0 && id < static_cast<int>(nome_por_id.size());
        if (!dono_valido || nome_por_id[static_cast<std::size_t>(id)].empty()) {
            linha.push_back('?');
            continue;
        }

        char inicial = nome_por_id[static_cast<std::size_t>(id)][0];
        if (t == TipoBloco::DADOS) {
            inicial = static_cast<char>(std::toupper(static_cast<unsigned char>(inicial)));
        } else if (t == TipoBloco::INDIRETO || t == TipoBloco::INDIRETO_DUPLO) {
            inicial = static_cast<char>(std::tolower(static_cast<unsigned char>(inicial)));
        } else {
            // Bloco ocupado com tipo inesperado: trata como inconsistente.
            linha.push_back('?');
            continue;
        }
        linha.push_back(inicial);
    }

    return linha;
}
