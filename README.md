# Simulador de Alocação de Arquivos em Disco — Trabalho 3 de Sistemas Operacionais

Simulador de mecanismos de alocação de arquivos em disco, escrito em C++17.
Todo o cenário é descrito por um **arquivo de setup** recebido por linha de
comando: não é preciso recompilar para trocar de cenário.

```bash
make
./simulador setup.txt
make test      # casos de teste (inclui o caso obrigatório dos i-nodes)
```

---

## 1. Arquitetura

```
include/                       src/
  tipos.hpp        enums, métricas, unidades      tipos.cpp
  disco.hpp        núcleo do disco + mapa de bits  disco.cpp        <- MÓDULO 1
  setup.hpp        configuração + comandos         setup.cpp        <- MÓDULO 2
  alocacao.hpp     interface IMecanismo + base      alocacao.cpp
  alocacao_contigua.hpp                             alocacao_contigua.cpp
  alocacao_encadeada.hpp                            alocacao_encadeada.cpp
  alocacao_fat.hpp                                  alocacao_fat.cpp
  alocacao_inode.hpp                                alocacao_inode.cpp  <- MÓDULO 3
  simulador.hpp                                    simulador.cpp
                                                   main.cpp
```

O projeto segue o padrão já existente no repositório: **um módulo por
mecanismo de alocação**, todos derivados de uma base comum.

| Camada | Responsabilidade |
|---|---|
| `Disco` | núcleo do disco: `N` blocos de `B` bytes, mapa de bits (0 = livre, 1 = ocupado), metadados de controle do bloco (tipo + dono), contagem de buracos |
| `MecanismoBase` | diretório de arquivos (id ↔ nome), formatação uniforme das mensagens, métricas comuns de `estat` |
| `IMecanismo` | interface comum: `criar`, `remover`, `ler`, `linha_mapa`, `metricas`, `imprimir_estat` |
| `Setup` | leitura e validação do arquivo de setup |
| `Simulador` | orquestração: fase manual, carga automática, `metodo=todos` |

Cada método de alocação possui o **seu próprio disco**; com `metodo=todos` os
quatro métodos rodam em paralelo, cada um com um disco independente.

---

## 2. Módulo 1 — Núcleo do disco e gerenciamento de espaço livre

* Unidades: `1 KB = 1024 B`, `1 MB = 1024 KB`, `1 GB = 1024 MB`, `1 TB = 1024 GB` (`tipos.hpp`).
* O disco é um array linear de `N` blocos; cada bloco tem `B` bytes e os ponteiros
  têm `p` bytes.
* **Mapa de bits**: `livre[i] == 0` → livre, `livre[i] == 1` → ocupado (dados ou indireto).
* **Regra de alocação**: ao alocar **1** bloco, a busca é uma varredura linear e o
  bloco escolhido é sempre o **livre de menor índice** (`Disco::alocar`).
  A alocação contígua usa `Disco::alocar_em`, que reserva um índice já
  determinado pela busca do buraco, para preservar a contiguidade.
* Metadados por bloco: `TipoBloco` (`DADOS`, `INDIRETO`, `INDIRETO_DUPLO`,
  `METADADOS`) e o id do arquivo dono.

### Operações

| Comando | Comportamento |
|---|---|
| `criar <nome> <tamanho>` | **Atômico**: nada é alocado se o nome já existir, se o tamanho for inválido ou se não couber. A falha informa o motivo. |
| `remover <nome>` | Libera todos os blocos do arquivo (dados e indiretos) e mostra os blocos liberados. |
| `ler <nome> <offset>` | Calcula o bloco lógico (`offset / B`, ou `offset / (B − p)` na encadeada), informa o **bloco físico** e o **número de leituras de disco**. |
| `mapa` | **Uma única linha**, 1 caractere por bloco: letra **maiúscula** = dado, letra **minúscula** = indireto, `.` = livre. |
| `estat` | Métricas (ver seção 5). |

Exemplo de mapa: `AAADDDDCCdDD....`

---

## 3. Módulo 2 — Parse do arquivo de setup

Regras de leitura implementadas:

* arquivo ASCII simples;
* quebras de linha Linux (`\n`) **e** Windows (`\r\n`);
* linhas em branco e linhas de comentário iniciadas por `#` são ignoradas;
* espaços em branco ao redor do `=` são ignorados;
* a linha `---` separa os **parâmetros** dos **comandos**.

### Parâmetros

| Chave | Valores | Default |
|---|---|---|
| `metodo` | `contigua`, `encadeada`, `fat`, `inode`, `todos` | `contigua` |
| `blocos` | inteiro `N > 0` | `16` |
| `tam_bloco` | inteiro `B > 0` | `512` |
| `tam_ponteiro` | inteiro `p > 0` | `4` |
| `politica` | `first`, `best`, `worst` | `first` |
| `compactacao` | `sim`, `nao` | `nao` |
| `diretos` | inteiro `D ≥ 0` | `4` |
| `arquivos` | inteiro (tentativas da carga automática; `0` = sem carga) | `0` |
| `tam_min`, `tam_max` | faixa de tamanhos em bytes | `1024`, `131072` |
| `distribuicao` | `uniforme`, `pequenos` | `uniforme` |
| `prob_remocao` | float em `[0,1]` | `0.0` |
| `semente` | inteiro (semente do PRNG) | `0` |

### Comandos

`criar <nome> <tamanho>`, `remover <nome>`, `ler <nome> <offset>`, `mapa`, `estat`.

### Ordem de execução

1. **primeiro** os comandos manuais (seção após `---`);
2. **depois**, se `arquivos > 0`, a carga automática — **partindo sempre de um
   disco vazio**, sem os arquivos criados pelos comandos manuais, com os mesmos
   parâmetros.

A carga automática cria `arquivos` arquivos com tamanho sorteado na faixa
`[tam_min, tam_max]`, faz uma leitura aleatória em um arquivo existente e
remove um arquivo existente com probabilidade `prob_remocao`. O PRNG é semeado
com `semente`, portanto a execução é **reproduzível**.

Erros de sintaxe são reportados com o número da linha
(ex.: `linha 7: chave desconhecida 'foo'`).

---

## 4. Módulo 3 — Alocação por i-nodes

**Estrutura do i-node** (em RAM, **não** ocupa blocos do disco simulado):

```
tamanho do arquivo + D endereços diretos + 1 ponteiro indireto simples + 1 ponteiro indireto duplo
=> i-node = 4 * (D + 3) bytes
```

* `E = floor(B / p)` endereços por bloco indireto.
* Capacidade máxima de blocos de dados: `D + E + (E * E)`.
* Apenas os **blocos indiretos** ocupam blocos do disco.

### Alocação (`criar`)

1. `qtd_dados = ceil(tamanho / B)` (`0` se `tamanho == 0`).
2. Indiretos necessários: `0` se `qtd_dados ≤ D`; caso contrário `1` indireto
   simples primário; quando `qtd_dados > D + E`, soma-se também `1` indireto
   duplo + `ceil((qtd_dados - D - E) / E)` simples secundários (a fórmula
   precisa casar exatamente com o que as fases de alocação reservam).
3. **Atomicidade**: verifica-se, **antes** de alocar, se o nome não existe, se
   `qtd_dados ≤ D + E + E*E` e se há blocos livres suficientes. Se não couber,
   falha **sem alocar nada**.
4. **Ordem exata** (1 bloco por vez, sempre o livre de menor índice):
   * blocos de dados diretos, em ordem;
   * o **indireto simples é alocado imediatamente antes** do primeiro bloco de
     dados que precisa dele;
   * na região do **indireto duplo**: primeiro o bloco duplo, depois o simples
     secundário correspondente e só então o bloco de dados.

### Leitura (`ler`)

| Índice lógico `k` | Região | Leituras |
|---|---|---|
| `k < D` | direto | **1** |
| `D ≤ k < D + E` | indireto simples | **2** |
| `k ≥ D + E` | indireto duplo | **3** |

### Remoção (`remover`)

Libera no mapa de bits os blocos de dados, os indiretos simples (primário e
secundários) e o duplo, e remove o i-node da memória.

---

## 5. Métricas do comando `estat`

| Métrica | Definição |
|---|---|
| Ocupação do disco | blocos ocupados / `N` |
| Falhas de criação | total de `criar` que falharam (e as falhas por falta de espaço) |
| Falhas por fragmentação externa | `criar` que falharam por não haver um buraco contíguo suficiente (contígua) |
| Buracos livres | número de sequências contíguas de blocos livres, e o tamanho da maior |
| Fragmentação interna | `(blocos de dados × bytes úteis por bloco) − tamanho do arquivo`, somada e média por arquivo; os bytes úteis são `B`, exceto na encadeada (`B − p`), para não contar os ponteiros duas vezes |
| Espaço em disco para localizar blocos | bytes de blocos indiretos + ponteiros da encadeada + blocos de metadados (o total e as três parcelas) |
| Índice de eficiência útil | `bytes úteis / bytes alocados no disco` (soma dos tamanhos dos arquivos ativos ÷ `blocos_ocupados × B`) |
| Memória em RAM | estruturas do método: FAT = `N · p`; i-node = `arquivos abertos · 4 · (D + 3)`; a RAM do diretório é reportada separadamente (`≈ 32 bytes` por arquivo ativo) |
| Espalhamento dos arquivos | número de `trechos` contíguos de blocos de dados que o arquivo ocupa (um arquivo contíguo = `1`); média e máximo por arquivo |
| Blocos movidos pela compactação | blocos reposicionados pela compactação (contígua) |
| Leituras por acesso aleatório | média de leituras por acesso (1, 2 ou 3 nos i-nodes; `k+1` na alocação encadeada; 1 na contígua e na FAT, cuja tabela fica na memória) |

Métricas específicas: fragmentação externa e blocos movidos na compactação
(contígua), i-nodes ativos (i-node).

---

## 6. Caso de teste obrigatório (i-nodes)

`blocos=16`, `tam_bloco=512`, `tam_ponteiro=4`, `diretos=4` (`E = 128`):

| Comando | Resultado |
|---|---|
| `criar A 1500` | dados nos blocos `0, 1, 2` |
| `criar B 2048` | dados nos blocos `3, 4, 5, 6` |
| `criar C 1000` | dados nos blocos `7, 8` |
| `remover B` | libera `3, 4, 5, 6` |
| `criar D 3000` | diretos `3, 4, 5, 6`; indireto simples `9` (alocado imediatamente antes do 5º dado); dados restantes `10, 11` |
| `criar E 2500` | **falha**: precisa de 5 dados + 1 indireto = 6 blocos, há 4 livres |
| `ler D 2600` | `k = floor(2600/512) = 5` → bloco **11**, **2 leituras** |
| `mapa` | `AAADDDDCCdDD....` |

O arquivo `tests/setup_inode.txt` reproduz o caso e `tests/esperado_inode.txt`
contém a saída exata esperada; `tests/run_tests.sh` compara as duas.

---

## 7. Métodos de alocação

| Método | Blocos por arquivo | Leituras por acesso | Observações |
|---|---|---|---|
| `contigua` | sequência contígua | 1 | políticas `first`/`best`/`worst`; compactação opcional move os arquivos para o início do disco |
| `encadeada` | cadeia com ponteiro no bloco; cada bloco tem `B − p` bytes úteis | `k+1` | o ponteiro para o próximo bloco vive dentro do bloco |
| `fat` | cadeia com a FAT em RAM | 1 | a FAT não reserva blocos do disco simulado e já está na memória |
| `inode` | diretos + indireto simples + indireto duplo | 1, 2 ou 3 | i-nodes em RAM; só os blocos indiretos ocupam disco |

No mapa, blocos de dados aparecem em **maiúscula** e blocos indiretos em
**minúscula**. Blocos de metadados (reservados ao sistema de arquivos) usariam
`*`.
