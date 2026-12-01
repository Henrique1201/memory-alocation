// ===========================================================================
// MODULO 2: PARSE DO ARQUIVO DE SETUP.
//
// Implementacao de Setup::carregar e das conversoes texto -> enum declaradas
// em include/setup.hpp.
//
// Regras gerais:
//   - leitura linha a linha com std::getline;
//   - aceita fim de linha Linux ("\n") e Windows ("\r\n");
//   - remove espacos/tabulacoes das extremidades de cada linha;
//   - ignora linhas vazias e comentarios (a partir do primeiro '#');
//   - "---" separa a secao de parametros da secao de comandos;
//   - por conveniencia, parametros (linhas com '=') e comandos (linhas sem
//     '=') sao aceitos em qualquer secao; a distincao e feita pela presenca
//     do '=' e nao pela posicao no arquivo (documentado aqui);
//   - toda mensagem de erro inclui o numero da linha (base 1).
// ===========================================================================

#include "../include/setup.hpp"

#include <cerrno>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

// Converte para minusculas (usado nas comparacoes case-insensitive).
std::string minusculas(const std::string& texto) {
    std::string saida;
    saida.reserve(texto.size());
    for (char c : texto) {
        saida.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return saida;
}

// Remove espacos e tabulacoes das extremidades.
std::string aparar(const std::string& texto) {
    std::size_t ini = 0;
    while (ini < texto.size()) {
        char c = texto[ini];
        if (c != ' ' && c != '\t' && c != '\r') {
            break;
        }
        ++ini;
    }
    std::size_t fim = texto.size();
    while (fim > ini) {
        char c = texto[fim - 1];
        if (c != ' ' && c != '\t' && c != '\r') {
            break;
        }
        --fim;
    }
    return texto.substr(ini, fim - ini);
}

// Inteiro (long long) estrito: aceita apenas digitos e sinal opcional.
bool parse_inteiro(const std::string& texto, long long& saida) {
    if (texto.empty()) {
        return false;
    }
    errno = 0;
    char* fim = nullptr;
    long long valor = std::strtoll(texto.c_str(), &fim, 10);
    if (fim == texto.c_str() || *fim != '\0' || errno == ERANGE) {
        return false;
    }
    saida = valor;
    return true;
}

// Inteiro sem sinal estrito (rejeita sinal negativo).
bool parse_sem_sinal(const std::string& texto, unsigned long long& saida) {
    if (texto.empty() || texto[0] == '-') {
        return false;
    }
    errno = 0;
    char* fim = nullptr;
    unsigned long long valor = std::strtoull(texto.c_str(), &fim, 10);
    if (fim == texto.c_str() || *fim != '\0' || errno == ERANGE) {
        return false;
    }
    saida = valor;
    return true;
}

// Ponto flutuante estrito e finito.
bool parse_real(const std::string& texto, double& saida) {
    if (texto.empty()) {
        return false;
    }
    errno = 0;
    char* fim = nullptr;
    double valor = std::strtod(texto.c_str(), &fim);
    if (fim == texto.c_str() || *fim != '\0' || errno == ERANGE || !std::isfinite(valor)) {
        return false;
    }
    saida = valor;
    return true;
}

// Quebra uma linha em tokens separados por espacos/tabulacoes.
std::vector<std::string> tokenizar(const std::string& linha) {
    std::vector<std::string> tokens;
    std::istringstream fluxo(linha);
    std::string token;
    while (fluxo >> token) {
        tokens.push_back(token);
    }
    return tokens;
}

// Compara texto normalizado com um rotulo (ambos ja em minusculas).
bool igual(const std::string& a, const char* b) {
    return a == b;
}

}  // namespace

// ---------------------------------------------------------------------------
// Conversoes texto -> enum. Retornam false sem tocar em 'saida' se invalido.
// ---------------------------------------------------------------------------
bool Setup::metodo_de(const std::string& texto, MetodoAlocacao& saida) {
    std::string t = minusculas(texto);
    if (igual(t, "contigua")) {
        saida = MetodoAlocacao::CONTIGUA;
    } else if (igual(t, "encadeada")) {
        saida = MetodoAlocacao::ENCADEADA;
    } else if (igual(t, "fat")) {
        saida = MetodoAlocacao::FAT;
    } else if (igual(t, "inode")) {
        saida = MetodoAlocacao::INODE;
    } else if (igual(t, "todos")) {
        saida = MetodoAlocacao::TODOS;
    } else {
        return false;
    }
    return true;
}

bool Setup::politica_de(const std::string& texto, PoliticaContigua& saida) {
    std::string t = minusculas(texto);
    if (igual(t, "first")) {
        saida = PoliticaContigua::FIRST_FIT;
    } else if (igual(t, "best")) {
        saida = PoliticaContigua::BEST_FIT;
    } else if (igual(t, "worst")) {
        saida = PoliticaContigua::WORST_FIT;
    } else {
        return false;
    }
    return true;
}

bool Setup::distribuicao_de(const std::string& texto, DistribuicaoCarga& saida) {
    std::string t = minusculas(texto);
    if (igual(t, "uniforme")) {
        saida = DistribuicaoCarga::UNIFORME;
    } else if (igual(t, "pequenos")) {
        saida = DistribuicaoCarga::PEQUENOS;
    } else {
        return false;
    }
    return true;
}

bool Setup::comando_de(const std::string& texto, TipoComando& saida) {
    std::string t = minusculas(texto);
    if (igual(t, "criar")) {
        saida = TipoComando::CRIAR;
    } else if (igual(t, "remover")) {
        saida = TipoComando::REMOVER;
    } else if (igual(t, "ler")) {
        saida = TipoComando::LER;
    } else if (igual(t, "mapa")) {
        saida = TipoComando::MAPA;
    } else if (igual(t, "estat")) {
        saida = TipoComando::ESTAT;
    } else {
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Leitura e validacao do arquivo de setup.
// ---------------------------------------------------------------------------
bool Setup::carregar(const std::string& caminho, std::string& erro) {
    std::ifstream arquivo(caminho.c_str());
    if (!arquivo.is_open()) {
        erro = "nao foi possivel abrir o arquivo de setup '" + caminho + "'";
        return false;
    }

    // Parse em estruturas locais; so sao publicadas em caso de sucesso.
    Configuracao cfg;
    std::vector<Comando> novos_comandos;

    // Numeros de linha onde tam_min/tam_max foram definidos, para a validacao
    // cruzada final poder apontar uma linha concreta.
    int linha_tam_min = 0;
    int linha_tam_max = 0;

    bool secao_comandos = false;  // vira true apos a linha "---"
    int numero_linha = 0;
    std::string linha;

    while (std::getline(arquivo, linha)) {
        ++numero_linha;

        // Remove CR de eventuais arquivos com fim de linha Windows.
        if (!linha.empty() && linha.back() == '\r') {
            linha.pop_back();
        }

        // Comentario: tudo a partir do primeiro '#' e ignorado, de modo que a
        // linha inteira pode ser um comentario ('# ...') ou o comentario pode
        // vir depois do conteudo ('blocos = 64   # N: numero de blocos').
        std::size_t pos_comentario = linha.find('#');
        if (pos_comentario != std::string::npos) {
            linha.erase(pos_comentario);
        }

        linha = aparar(linha);
        if (linha.empty()) {
            continue;  // linha em branco ou comentario integral
        }
        if (linha == "---") {
            secao_comandos = true;
            continue;
        }

        std::size_t pos_igual = linha.find('=');
        if (pos_igual != std::string::npos) {
            // ---- Parametro: chave = valor ---------------------------------
            (void)secao_comandos;  // parametros sao aceitos em qualquer secao
            std::string chave_original = aparar(linha.substr(0, pos_igual));
            std::string valor = aparar(linha.substr(pos_igual + 1));
            std::string chave = minusculas(chave_original);

            auto valor_invalido = [&]() {
                erro = "linha " + std::to_string(numero_linha) +
                       ": valor invalido para '" + chave_original + "': '" + valor + "'";
                return false;
            };

            if (chave == "metodo") {
                MetodoAlocacao m;
                if (!metodo_de(valor, m)) {
                    return valor_invalido();
                }
                cfg.metodo = m;
            } else if (chave == "blocos" || chave == "tam_bloco" || chave == "tam_ponteiro") {
                long long v;
                if (!parse_inteiro(valor, v) || v <= 0 || v > INT_MAX) {
                    return valor_invalido();
                }
                if (chave == "blocos") {
                    cfg.blocos = static_cast<int>(v);
                } else if (chave == "tam_bloco") {
                    cfg.tam_bloco = static_cast<int>(v);
                } else {
                    cfg.tam_ponteiro = static_cast<int>(v);
                }
            } else if (chave == "politica") {
                PoliticaContigua p;
                if (!politica_de(valor, p)) {
                    return valor_invalido();
                }
                cfg.politica = p;
            } else if (chave == "compactacao") {
                std::string v = minusculas(valor);
                if (v == "sim" || v == "true") {
                    cfg.compactacao = true;
                } else if (v == "nao" || v == "false") {
                    cfg.compactacao = false;
                } else {
                    return valor_invalido();
                }
            } else if (chave == "diretos") {
                long long v;
                if (!parse_inteiro(valor, v) || v < 0 || v > INT_MAX) {
                    return valor_invalido();
                }
                cfg.diretos = static_cast<int>(v);
            } else if (chave == "arquivos") {
                long long v;
                if (!parse_inteiro(valor, v) || v < 0 || v > INT_MAX) {
                    return valor_invalido();
                }
                cfg.arquivos = static_cast<int>(v);
            } else if (chave == "tam_min") {
                long long v;
                if (!parse_inteiro(valor, v) || v < 0) {
                    return valor_invalido();
                }
                cfg.tam_min = v;
                linha_tam_min = numero_linha;
            } else if (chave == "tam_max") {
                long long v;
                if (!parse_inteiro(valor, v) || v < 0) {
                    return valor_invalido();
                }
                cfg.tam_max = v;
                linha_tam_max = numero_linha;
            } else if (chave == "distribuicao") {
                DistribuicaoCarga d;
                if (!distribuicao_de(valor, d)) {
                    return valor_invalido();
                }
                cfg.distribuicao = d;
            } else if (chave == "prob_remocao") {
                double v;
                if (!parse_real(valor, v) || v < 0.0 || v > 1.0) {
                    return valor_invalido();
                }
                cfg.prob_remocao = v;
            } else if (chave == "semente") {
                unsigned long long v;
                if (!parse_sem_sinal(valor, v)) {
                    return valor_invalido();
                }
                cfg.semente = v;
            } else {
                erro = "linha " + std::to_string(numero_linha) +
                       ": chave desconhecida '" + chave_original + "'";
                return false;
            }
        } else {
            // ---- Comando: nome [arg1] [arg2] ------------------------------
            (void)secao_comandos;  // comandos tambem sao aceitos em qualquer secao
            std::vector<std::string> tokens = tokenizar(linha);
            if (tokens.empty()) {
                continue;
            }

            TipoComando tipo;
            if (!comando_de(tokens[0], tipo)) {
                erro = "linha " + std::to_string(numero_linha) +
                       ": comando invalido: '" + tokens[0] + "'";
                return false;
            }

            Comando cmd;
            cmd.tipo = tipo;

            switch (tipo) {
                case TipoComando::CRIAR: {
                    if (tokens.size() < 3) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": 'criar' exige nome e tamanho";
                        return false;
                    }
                    if (tokens.size() > 3) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": 'criar' nao aceita argumentos extras";
                        return false;
                    }
                    long long tamanho;
                    if (!parse_inteiro(tokens[2], tamanho)) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": valor invalido para 'tamanho': '" + tokens[2] + "'";
                        return false;
                    }
                    cmd.nome = tokens[1];
                    cmd.valor = tamanho;
                    break;
                }
                case TipoComando::REMOVER: {
                    if (tokens.size() < 2) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": 'remover' exige nome";
                        return false;
                    }
                    if (tokens.size() > 2) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": 'remover' nao aceita argumentos extras";
                        return false;
                    }
                    cmd.nome = tokens[1];
                    cmd.valor = 0;
                    break;
                }
                case TipoComando::LER: {
                    if (tokens.size() < 3) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": 'ler' exige nome e offset";
                        return false;
                    }
                    if (tokens.size() > 3) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": 'ler' nao aceita argumentos extras";
                        return false;
                    }
                    long long offset;
                    if (!parse_inteiro(tokens[2], offset)) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": valor invalido para 'offset': '" + tokens[2] + "'";
                        return false;
                    }
                    cmd.nome = tokens[1];
                    cmd.valor = offset;
                    break;
                }
                case TipoComando::MAPA:
                case TipoComando::ESTAT: {
                    if (tokens.size() != 1) {
                        erro = "linha " + std::to_string(numero_linha) +
                               ": '" + tokens[0] + "' nao aceita argumentos";
                        return false;
                    }
                    cmd.nome.clear();
                    cmd.valor = 0;
                    break;
                }
            }

            novos_comandos.push_back(cmd);
        }
    }

    // Validacao cruzada final: a faixa de tamanhos da carga automatica precisa
    // ser coerente. Aponta a linha de tam_min quando possivel.
    if (cfg.tam_max < cfg.tam_min) {
        int linha_ref = (linha_tam_min > 0) ? linha_tam_min
                                            : (linha_tam_max > 0 ? linha_tam_max : 1);
        erro = "linha " + std::to_string(linha_ref) +
               ": 'tam_max' (" + std::to_string(cfg.tam_max) +
               ") deve ser maior ou igual a 'tam_min' (" + std::to_string(cfg.tam_min) + ")";
        return false;
    }

    // Publica o resultado e ACRESCENTA os comandos lidos aos ja existentes.
    config_ = cfg;
    comandos_.insert(comandos_.end(), novos_comandos.begin(), novos_comandos.end());
    return true;
}
