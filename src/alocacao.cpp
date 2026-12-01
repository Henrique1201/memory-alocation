#include "../include/alocacao.hpp"

#include "../include/alocacao_contigua.hpp"
#include "../include/alocacao_encadeada.hpp"
#include "../include/alocacao_fat.hpp"
#include "../include/alocacao_inode.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>

// ===========================================================================
// Implementacao da base comum a todos os metodos de alocacao.
//
// Este arquivo concentra o que NAO depende da estrategia de alocacao:
//   - o diretorio de arquivos (id <-> nome) e o registro dos blocos de cada
//     arquivo;
//   - a formatacao das mensagens (identica em todos os metodos);
//   - o calculo das metricas comuns do comando 'estat';
//   - a fabrica de mecanismos (criar_mecanismo).
// ===========================================================================

namespace {

// Formata uma lista de blocos como "0, 1, 2" (ordenada crescente).
std::string lista_blocos(std::vector<int> blocos) {
    std::sort(blocos.begin(), blocos.end());
    std::ostringstream oss;
    for (std::size_t i = 0; i < blocos.size(); i++) {
        if (i > 0) oss << ", ";
        oss << blocos[i];
    }
    return oss.str();
}

}  // namespace

// ---------------------------------------------------------------------------
// Diretorio de arquivos.
// ---------------------------------------------------------------------------

bool MecanismoBase::existe(const std::string& nome) const {
    return id_por_nome_.find(nome) != id_por_nome_.end();
}

int MecanismoBase::id_de(const std::string& nome) const {
    auto it = id_por_nome_.find(nome);
    return (it == id_por_nome_.end()) ? -1 : it->second;
}

int MecanismoBase::registrar(const std::string& nome) {
    int id = static_cast<int>(arquivos_.size());
    InfoArquivo arquivo;
    arquivo.nome = nome;
    arquivos_.push_back(arquivo);
    id_por_nome_[nome] = id;
    return id;
}

void MecanismoBase::remover_registro(int id) {
    if (id < 0 || id >= static_cast<int>(arquivos_.size())) return;

    // O id precisa continuar estavel (o vetor e indexado por id), portanto o
    // registro nao e apagado: ele e apenas marcado como inativo.
    InfoArquivo& arquivo = arquivos_[static_cast<std::size_t>(id)];
    id_por_nome_.erase(arquivo.nome);
    arquivo.nome.clear();
    arquivo.tamanho = 0;
    arquivo.blocos_dados.clear();
    arquivo.blocos_indiretos.clear();
    arquivo.ativo = false;
}

std::vector<std::string> MecanismoBase::listar_arquivos() const {
    std::vector<std::string> nomes;
    nomes.reserve(arquivos_.size());
    for (const InfoArquivo& arq : arquivos_) {
        if (arq.ativo) nomes.push_back(arq.nome);
    }
    return nomes;
}

long long MecanismoBase::tamanho_de(const std::string& nome) const {
    int id = id_de(nome);
    if (id < 0) return 0;
    return arquivos_[static_cast<std::size_t>(id)].tamanho;
}

// ---------------------------------------------------------------------------
// Mensagens (formato uniforme para todos os metodos).
// ---------------------------------------------------------------------------

void MecanismoBase::imprimir_criado(const std::string& nome,
                                    const InfoArquivo& arquivo) const {
    std::cout << "Arquivo '" << nome << "' criado: "
              << arquivo.blocos_dados.size() << " bloco(s) de dados nos blocos "
              << lista_blocos(arquivo.blocos_dados);
    if (!arquivo.blocos_indiretos.empty()) {
        std::cout << "; " << arquivo.blocos_indiretos.size()
                  << " bloco(s) indireto(s) nos blocos "
                  << lista_blocos(arquivo.blocos_indiretos);
    }
    std::cout << ".\n";
}

void MecanismoBase::imprimir_criacao_falha(const std::string& nome,
                                           const std::string& motivo) const {
    std::cout << "Falha ao criar '" << nome << "': " << motivo << ".\n";
}

void MecanismoBase::imprimir_removido(const std::string& nome,
                                      const std::vector<int>& blocos) const {
    std::cout << "Arquivo '" << nome << "' removido: " << blocos.size()
              << " bloco(s) liberados (" << lista_blocos(blocos) << ").\n";
}

void MecanismoBase::imprimir_remocao_falha(const std::string& nome) const {
    std::cout << "Erro ao remover '" << nome << "': arquivo inexistente.\n";
}

void MecanismoBase::imprimir_leitura(const std::string& nome, long long offset,
                                     int bloco_fisico, int leituras) const {
    std::cout << "Leitura '" << nome << "' (offset " << offset
              << "): bloco fisico " << bloco_fisico << ", " << leituras
              << " leitura(s) de disco.\n";
}

void MecanismoBase::imprimir_leitura_falha(const std::string& nome,
                                           const std::string& motivo) const {
    std::cout << "Erro ao ler '" << nome << "': " << motivo << ".\n";
}

// ---------------------------------------------------------------------------
// Mapa e leituras.
// ---------------------------------------------------------------------------

std::string MecanismoBase::linha_mapa() const {
    // O mapa precisa do nome do arquivo dono de cada bloco: reconstroi a
    // tabela nome_por_id a partir do diretorio (indexado pelo id do arquivo).
    std::vector<std::string> nome_por_id;
    nome_por_id.reserve(arquivos_.size());
    for (const InfoArquivo& arq : arquivos_) nome_por_id.push_back(arq.nome);
    return disco_.linha_mapa(nome_por_id);
}

void MecanismoBase::registrar_leitura(int leituras, bool aleatorio) {
    leituras_totais_ += leituras;
    if (aleatorio) {
        acessos_aleatorios_++;
        leituras_aleatorias_ += leituras;
    }
}

// ---------------------------------------------------------------------------
// Metricas.
// ---------------------------------------------------------------------------

MetricasComuns MecanismoBase::metricas_comuns() const {
    MetricasComuns m;

    m.total_blocos = disco_.num_blocos();
    m.blocos_ocupados = disco_.contar_ocupados();
    m.taxa_ocupacao = (m.total_blocos > 0)
                          ? static_cast<double>(m.blocos_ocupados) / m.total_blocos
                          : 0.0;

    m.qtd_arquivos = 0;
    for (const InfoArquivo& arq : arquivos_) {
        if (arq.ativo) m.qtd_arquivos++;
    }
    m.falhas_criacao = falhas_criacao_;
    m.falhas_falta_espaco = falhas_falta_espaco_;

    m.qtd_buracos = disco_.quantidade_buracos();
    m.maior_buraco = disco_.maior_buraco();

    m.bytes_indiretos = disco_.bytes_indiretos();
    m.blocos_indiretos = disco_.blocos_indiretos();
    m.bytes_metadados = disco_.bytes_metadados();
    m.blocos_metadados = disco_.blocos_metadados();

    m.leituras_totais = leituras_totais_;
    m.acessos_aleatorios = acessos_aleatorios_;
    m.leituras_aleatorias = leituras_aleatorias_;
    m.leituras_acesso_aleatorio = (acessos_aleatorios_ > 0)
                                      ? static_cast<double>(leituras_aleatorias_) /
                                            static_cast<double>(acessos_aleatorios_)
                                      : 0.0;

    m.memoria_ram_bytes = memoria_ram_bytes();

    // Fragmentacao interna: bytes wasted no ULTIMO bloco de cada arquivo.
    //   (blocos de dados * B) - tamanho do arquivo
    // Espalhamento: quantos blocos do disco o arquivo ocupa sem ser dele,
    //   isto e, a distancia entre o primeiro e o ultimo bloco de dados.
    long long fragmentacao_total = 0;
    long long fragmentacao_maxima = 0;
    double soma_espalhamento = 0.0;
    int espalhamento_maximo = 0;
    int arquivos = 0;

    for (const InfoArquivo& arq : arquivos_) {
        if (!arq.ativo) continue;
        arquivos++;
        long long alocado = static_cast<long long>(arq.blocos_dados.size()) *
                            disco_.tam_bloco();
        long long fragmentacao = alocado - arq.tamanho;
        if (fragmentacao < 0) fragmentacao = 0;
        fragmentacao_total += fragmentacao;
        if (fragmentacao > fragmentacao_maxima) fragmentacao_maxima = fragmentacao;

        if (!arq.blocos_dados.empty()) {
            int primeiro = *std::min_element(arq.blocos_dados.begin(),
                                             arq.blocos_dados.end());
            int ultimo = *std::max_element(arq.blocos_dados.begin(),
                                           arq.blocos_dados.end());
            int abrangencia = ultimo - primeiro + 1;
            int espalhamento = abrangencia - static_cast<int>(arq.blocos_dados.size());
            if (espalhamento < 0) espalhamento = 0;
            soma_espalhamento += espalhamento;
            if (espalhamento > espalhamento_maximo) espalhamento_maximo = espalhamento;
        }
    }

    m.fragmentacao_interna_bytes = fragmentacao_total;
    m.fragmentacao_interna_maxima = fragmentacao_maxima;
    m.fragmentacao_interna_media = (arquivos > 0)
                                       ? static_cast<double>(fragmentacao_total) /
                                             static_cast<double>(arquivos)
                                       : 0.0;
    m.espalhamento_medio = (arquivos > 0)
                               ? soma_espalhamento / static_cast<double>(arquivos)
                               : 0.0;
    m.espalhamento_maximo = espalhamento_maximo;

    return m;
}

MetricasComuns MecanismoBase::metricas() const {
    return metricas_comuns();
}

void MecanismoBase::imprimir_metricas_comuns(const std::string& rotulo_memoria) const {
    MetricasComuns m = metricas_comuns();

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Ocupacao do disco: " << m.blocos_ocupados << "/"
              << m.total_blocos << " blocos (" << (m.taxa_ocupacao * 100.0) << "%)\n";
    std::cout << "Arquivos ativos: " << m.qtd_arquivos << "\n";
    std::cout << "Falhas de criacao: " << m.falhas_criacao << "\n";
    std::cout << "Falhas por falta de espaco: " << m.falhas_falta_espaco << "\n";
    std::cout << "Buracos livres: " << m.qtd_buracos << " (maior buraco: "
              << m.maior_buraco << " blocos)\n";
    std::cout << "Fragmentacao interna: " << m.fragmentacao_interna_bytes
              << " bytes (media " << m.fragmentacao_interna_media << " por arquivo)\n";
    std::cout << "Espaco em disco com metadados/indiretos: " << m.bytes_indiretos
              << " bytes (" << m.blocos_indiretos << " bloco(s) indireto(s))\n";
    std::cout << "Memoria em RAM: " << m.memoria_ram_bytes << " bytes (" << rotulo_memoria
              << ")\n";
    std::cout << "Espalhamento dos arquivos: media " << m.espalhamento_medio
              << ", maximo " << m.espalhamento_maximo << "\n";
    std::cout << "Leituras por acesso aleatorio: media " << m.leituras_acesso_aleatorio
              << " (" << m.acessos_aleatorios << " acesso(s), " << m.leituras_aleatorias
              << " leitura(s))\n";
    std::cout << "Leituras de disco (total): " << m.leituras_totais << "\n";
}

void MecanismoBase::imprimir_estat() const {
    // O cabecalho e impresso pelo mecanismo; aqui vao apenas as metricas
    // comuns a todos os metodos.
    std::cout << "=== Estatisticas (" << nome_metodo() << ") ===\n";
    imprimir_metricas_comuns("diretorio");
}

// ---------------------------------------------------------------------------
// Fabrica de mecanismos.
// ---------------------------------------------------------------------------

std::unique_ptr<IMecanismo> criar_mecanismo(const Configuracao& config) {
    switch (config.metodo) {
        case MetodoAlocacao::CONTIGUA:
            return std::make_unique<AlocacaoContigua>(config.blocos, config.tam_bloco,
                                                      config.politica, config.compactacao);
        case MetodoAlocacao::ENCADEADA:
            return std::make_unique<AlocacaoEncadeada>(config.blocos, config.tam_bloco,
                                                       config.tam_ponteiro);
        case MetodoAlocacao::FAT:
            return std::make_unique<AlocacaoFat>(config.blocos, config.tam_bloco);
        case MetodoAlocacao::INODE:
            return std::make_unique<AlocacaoInode>(config.blocos, config.tam_bloco,
                                                   config.tam_ponteiro, config.diretos);
        case MetodoAlocacao::TODOS:
            // 'todos' e tratado pelo simulador, que cria um mecanismo por
            // metodo, cada um com o seu proprio disco.
            return nullptr;
    }
    return nullptr;
}
