#ifndef ALOCACAO_HPP
#define ALOCACAO_HPP

#include "disco.hpp"
#include "setup.hpp"
#include "tipos.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// ===========================================================================
// Interface comum a todos os metodos de alocacao.
//
// Cada metodo (contigua, encadeada, FAT, i-node) possui o SEU PROPRIO disco,
// ou seja, quando 'metodo=todos' cada instancia mantem um Disco independente.
// ===========================================================================
class IMecanismo {
public:
    virtual ~IMecanismo() = default;

    // Nome do metodo, usado nos cabecalhos de relatorio.
    virtual std::string nome_metodo() const = 0;

    // Cria um arquivo. Em caso de falha, nada e alocado no disco e o motivo
    // e impresso. Retorna true em caso de sucesso.
    virtual bool criar(const std::string& nome, long long tam_bytes) = 0;

    // Remove um arquivo, liberando todos os seus blocos (dados e indiretos).
    virtual bool remover(const std::string& nome) = 0;

    // Le o bloco logico que contem o byte 'offset'. Escreve o bloco fisico em
    // 'bloco_fisico' e a quantidade de leituras de disco em 'leituras'.
    // 'aleatorio' marca o acesso como aleatorio (alimenta a metrica
    // 'leituras por acesso aleatorio'); no simulador atual todo acesso e
    // tratado como aleatorio.
    virtual bool ler(const std::string& nome, long long offset,
                     int& bloco_fisico, int& leituras, bool aleatorio = true) = 0;

    // Mapa do disco em uma unica linha (1 caractere por bloco).
    virtual std::string linha_mapa() const = 0;

    // Metricas (parte comum + especificas do metodo).
    virtual MetricasComuns metricas() const = 0;

    // Nomes dos arquivos ativos (usado pela carga automatica).
    virtual std::vector<std::string> listar_arquivos() const = 0;

    // Tamanho em bytes de um arquivo (0 quando o arquivo nao existe).
    virtual long long tamanho_de(const std::string& nome) const = 0;

    // Imprime o relatorio do comando 'estat'.
    virtual void imprimir_estat() const = 0;
};

// ===========================================================================
// Implementacao base comum a todos os metodos.
//
// Concentra o que NAO depende da estrategia de alocacao:
//   - o nucleo do disco (mapa de bits + metadados de bloco);
//   - o diretorio de arquivos (id <-> nome) e os blocos de cada arquivo;
//   - a formatacao das mensagens (identica em todos os metodos);
//   - o calculo das metricas comuns de 'estat'.
//
// As metricas de fragmentacao interna e espalhamento sao calculadas sobre os
// blocos de DADOS de cada arquivo:
//   fragmentacao interna = (blocos de dados * B) - tamanho do arquivo
//   espalhamento         = numero de trechos contiguos de blocos de dados
// ===========================================================================
class MecanismoBase : public IMecanismo {
public:
    MecanismoBase(int num_blocos, int tam_bloco, int tam_ponteiro = 4)
        : disco_(num_blocos, tam_bloco, tam_ponteiro) {}

    std::string linha_mapa() const override;
    MetricasComuns metricas() const override;
    void imprimir_estat() const override;

    std::vector<std::string> listar_arquivos() const override;
    long long tamanho_de(const std::string& nome) const override;

protected:
    // Registro de um arquivo ativo no diretorio.
    struct InfoArquivo {
        std::string nome;
        long long tamanho = 0;
        std::vector<int> blocos_dados;      // blocos de dados, em ordem logica
        std::vector<int> blocos_indiretos;  // blocos indiretos do arquivo
        bool ativo = true;                  // false depois que o arquivo e removido
    };

    Disco disco_;
    std::vector<InfoArquivo> arquivos_;              // indexado pelo id do arquivo
    std::unordered_map<std::string, int> id_por_nome_;

    int falhas_criacao_ = 0;
    int falhas_falta_espaco_ = 0;
    int falhas_fragmentacao_externa_ = 0;
    long long leituras_totais_ = 0;
    long long acessos_aleatorios_ = 0;
    long long leituras_aleatorias_ = 0;

    // -----------------------------------------------------------------------
    // Utilitarios de diretorio.
    // -----------------------------------------------------------------------
    bool existe(const std::string& nome) const;
    int id_de(const std::string& nome) const;   // -1 quando inexistente
    int registrar(const std::string& nome);      // cria um novo id de arquivo
    void remover_registro(int id);               // apaga o registro (sem liberar blocos)
    int arquivos_ativos() const;                 // registros com ativo == true

    // -----------------------------------------------------------------------
    // Formatacao das mensagens (identica em todos os metodos).
    // -----------------------------------------------------------------------
    void imprimir_criado(const std::string& nome, const InfoArquivo& arquivo) const;
    void imprimir_criacao_falha(const std::string& nome, const std::string& motivo) const;
    void imprimir_removido(const std::string& nome, const std::vector<int>& blocos) const;
    void imprimir_remocao_falha(const std::string& nome) const;
    void imprimir_leitura(const std::string& nome, long long offset,
                          int bloco_fisico, int leituras) const;
    void imprimir_leitura_falha(const std::string& nome, const std::string& motivo) const;

    // -----------------------------------------------------------------------
    // Metricas.
    // -----------------------------------------------------------------------
    MetricasComuns metricas_comuns() const;
    void imprimir_metricas_comuns(const std::string& rotulo_memoria) const;

    // Registra as leituras de disco decorrentes de um acesso.
    void registrar_leitura(int leituras, bool aleatorio);

    // Bytes de disco ocupados por ponteiros de localizacao de blocos.
    virtual long long bytes_ponteiros() const { return 0; }

    // Bytes uteis de dados por bloco de dados. Os blocos de dados normais
    // guardam B bytes; na encadeada cada bloco reserva p bytes ao ponteiro,
    // restando B - p bytes uteis (usado no calculo da fragmentacao interna).
    virtual long long bytes_uteis_por_bloco() const;

    // Blocos movidos pela compactacao (0 nos mecanismos sem compactacao).
    virtual long long blocos_movidos_compactacao() const { return 0; }

    // RAM ocupada pelo diretorio de arquivos (~32 bytes por arquivo ativo).
    virtual long long memoria_diretorio_bytes() const;

    // Bytes de RAM consumidos pelas estruturas em memoria (i-node, FAT, ...).
    virtual long long memoria_ram_bytes() const { return 0; }
};

// ===========================================================================
// Fabrica: cria o mecanismo correspondente ao metodo configurado.
// Para 'metodo=todos' a fabrica e chamada uma vez por metodo, cada um com o
// seu proprio disco.
// ===========================================================================
std::unique_ptr<IMecanismo> criar_mecanismo(const Configuracao& config);

#endif
