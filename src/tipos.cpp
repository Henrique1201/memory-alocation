// ===========================================================================
// Conversoes enum -> texto (declaradas em include/tipos.hpp).
//
// Estes rotulos em portugues sao usados em mensagens e no parse do setup.
// ===========================================================================

#include "../include/tipos.hpp"

std::string to_string(MetodoAlocacao metodo) {
    switch (metodo) {
        case MetodoAlocacao::CONTIGUA:  return "contigua";
        case MetodoAlocacao::ENCADEADA: return "encadeada";
        case MetodoAlocacao::FAT:       return "fat";
        case MetodoAlocacao::INODE:     return "inode";
        case MetodoAlocacao::TODOS:     return "todos";
    }
    return "desconhecido";
}

std::string to_string(TipoBloco tipo) {
    switch (tipo) {
        case TipoBloco::LIVRE:          return "livre";
        case TipoBloco::DADOS:          return "dados";
        case TipoBloco::INDIRETO:       return "indireto";
        case TipoBloco::INDIRETO_DUPLO: return "indireto_duplo";
        case TipoBloco::METADADOS:      return "metadados";
    }
    return "desconhecido";
}

std::string to_string(PoliticaContigua politica) {
    switch (politica) {
        case PoliticaContigua::FIRST_FIT: return "first";
        case PoliticaContigua::BEST_FIT:  return "best";
        case PoliticaContigua::WORST_FIT: return "worst";
    }
    return "desconhecido";
}

std::string to_string(DistribuicaoCarga distribuicao) {
    switch (distribuicao) {
        case DistribuicaoCarga::UNIFORME: return "uniforme";
        case DistribuicaoCarga::PEQUENOS: return "pequenos";
    }
    return "desconhecido";
}

std::string to_string(TipoComando comando) {
    switch (comando) {
        case TipoComando::CRIAR:   return "criar";
        case TipoComando::REMOVER: return "remover";
        case TipoComando::LER:     return "ler";
        case TipoComando::MAPA:    return "mapa";
        case TipoComando::ESTAT:   return "estat";
    }
    return "desconhecido";
}
