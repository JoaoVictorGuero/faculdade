/// 3.1 . Introdução e Inclusão de Bibliotecas

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// ============================================================================
// Estruturas de Gerenciamento de Arquivos Abertos e Processos
// ============================================================================

enum class Etapa {
    ABERTURA,
    LEITURA,
    ATUALIZACAO,
    ESCRITA,
    FINALIZACAO,
    CONCLUIDO
};

/// 3.2. As Structs: Tabelas de Arquivos, Processos e Cadeado

/**
 * @brief Converte um valor do enum Etapa para uma string legível no log.
 *
 * - Por que existe: o enum class Etapa representa estados internos da máquina
 *   de estados de cada processo; esta função traduz esses estados para texto
 *   claro nas mensagens de depuração e bloqueio.
 *
 * - Como é utilizada: recebe uma Etapa por valor e retorna a descrição textual
 *   correspondente via switch.
 *
 * - Quando é chamada: sempre que um processo é bloqueado pelo mutex em
 *   executar_etapa() e precisa exibir qual etapa tentava executar.
 *
 * @return Representação textual da etapa.
 */
inline std::string etapa_para_string(
    Etapa e ///< Estado atual do processo.
) {
    switch (e) {
        case Etapa::ABERTURA:    return "ABERTURA (open)";
        case Etapa::LEITURA:     return "LEITURA (read)";
        case Etapa::ATUALIZACAO: return "ATUALIZACAO";
        case Etapa::ESCRITA:     return "ESCRITA (write)";
        case Etapa::FINALIZACAO: return "FINALIZACAO (close)";
        case Etapa::CONCLUIDO:   return "CONCLUIDO";
    }
    return "DESCONHECIDA";
}

// Entrada na Tabela Global de Arquivos Abertos do Sistema Operacional
struct EntradaArquivoAberto {
    int id_entrada;
    std::string caminho;
    int contador_referencias;
    bool ativo;
};

// Descritor de Arquivo (File Descriptor - FD) na tabela local do processo
struct DescritorArquivo {
    int fd;
    int indice_tabela_global;
    bool aberto;
};

// Simulador simplificado da tabela global de arquivos abertos
struct SistemaArquivosSimulado {
    std::vector<EntradaArquivoAberto> tabela_global;
};

// Estrutura que representa um processo simulado (PCB simplificado)
struct Processo {
    int pid;
    std::string nome;
    int incremento;
    int valor_local;
    int fd_atual;
    Etapa etapa_atual;
    std::vector<DescritorArquivo> tabela_fd;
};

// Mecanismo simplificado de exclusão mútua (Mutex)
struct MutexSimulado {
    bool bloqueado = false;
    int pid_detentor = -1;
};

///3.3. Preparação e Auditoria do Arquivo Real (dados.txt)

// ============================================================================
// Funções Auxiliares de Arquivo Real (dados.txt)
// ============================================================================

/**
 * @brief Cria ou reinicializa o arquivo compartilhado dados.txt com um valor base.
 *
 * - Por que existe: garante que cada cenário comece em um estado limpo e
 *   determinístico (valor 100), evitando que o resultado do Cenário A contamine
 *   o Cenário B.
 *
 * - Como é utilizada: abre o arquivo em modo std::ios::trunc (sobrescrevendo
 *   qualquer conteúdo anterior), grava valor_inicial e fecha o stream.
 *
 * - Quando é chamada: no início de executar_cenario_a() e executar_cenario_b().
 */
void inicializar_arquivo_dados(
    const std::string& caminho, ///< Caminho do arquivo compartilhado (ex.: "dados.txt").
    int valor_inicial           ///< Valor inteiro inicial a ser gravado (ex.: 100).
) {
    std::ofstream arq(caminho, std::ios::trunc);
    if (!arq.is_open()) {
        std::cerr << "[ERRO] Nao foi possivel inicializar o arquivo " << caminho << "\n";
        return;
    }
    arq << valor_inicial << "\n";
    arq.close();
}

/**
 * @brief Lê diretamente o valor atual armazenado no arquivo compartilhado.
 *
 * - Por que existe: permite ao programa principal auditar o conteúdo real em
 *   disco antes e depois da execução dos processos, sem interferir nas tabelas
 *   de descritores (FDs) simuladas.
 *
 * - Como é utilizada: abre um std::ifstream temporário, extrai o inteiro
 *   gravado e fecha o arquivo.
 *
 * - Quando é chamada: no início (para confirmar o valor 100) e no encerramento
 *   de executar_cenario_a() e executar_cenario_b() (para verificar 130 vs. 180).
 *
 * @return Valor inteiro lido do arquivo (ou 0 se não puder ser aberto).
 */
int inspecionar_arquivo_dados(
    const std::string& caminho ///< Caminho do arquivo a ser inspecionado.
) {
    std::ifstream arq(caminho);
    int valor = 0;
    if (arq.is_open()) {
        arq >> valor;
        arq.close();
    }
    return valor;
}

///3.4. Sistema 1: As 4 Chamadas de Sistema Simuladas (open, read, write, close)

// ============================================================================
// Operações Equivalentes às Chamadas de Sistema: open, read, write, close
// ============================================================================

/**
 * @brief Simula a chamada de sistema open() do sistema operacional.
 *
 * - Por que existe: modela a abertura de um arquivo em duas camadas como no
 *   kernel UNIX/POSIX: registra (ou reutiliza) uma entrada na tabela global de
 *   arquivos abertos e aloca um File Descriptor (FD) exclusivo na tabela local
 *   do processo.
 *
 * - Como é utilizada: recebe a tabela global fs, o processo solicitante proc e
 *   o caminho do arquivo; incrementa contador_referencias se o arquivo já
 *   estiver aberto por outro processo e adiciona um novo DescritorArquivo
 *   (FD >= 3) em proc.tabela_fd.
 *
 * - Quando é chamada: dentro de executar_etapa() durante a etapa Etapa::ABERTURA.
 *
 * @return Número do descritor de arquivo (FD) local alocado para o processo.
 */
int sim_open(
    SistemaArquivosSimulado& fs, ///< Tabela global de arquivos abertos simulada.
    Processo& proc,              ///< Processo que está abrindo o arquivo.
    const std::string& caminho   ///< Caminho do arquivo (ex.: "dados.txt").
) {
    // Procura entrada existente na tabela global para o mesmo caminho
    int idx_global = -1;
    for (size_t i = 0; i < fs.tabela_global.size(); ++i) {
        if (fs.tabela_global[i].ativo && fs.tabela_global[i].caminho == caminho) {
            idx_global = static_cast<int>(i);
            fs.tabela_global[i].contador_referencias++;
            break;
        }
    }

    // Se não existir, cria nova entrada na tabela global de arquivos abertos
    if (idx_global == -1) {
        EntradaArquivoAberto nova_entrada;
        nova_entrada.id_entrada = static_cast<int>(fs.tabela_global.size());
        nova_entrada.caminho = caminho;
        nova_entrada.contador_referencias = 1;
        nova_entrada.ativo = true;
        fs.tabela_global.push_back(nova_entrada);
        idx_global = nova_entrada.id_entrada;
    }

    // Aloca File Descriptor local (iniciando em 3: 0=stdin, 1=stdout, 2=stderr)
    int novo_fd = 3 + static_cast<int>(proc.tabela_fd.size());
    DescritorArquivo desc{novo_fd, idx_global, true};
    proc.tabela_fd.push_back(desc);

    return novo_fd;
}

/**
 * @brief Simula a chamada de sistema read() usando um descritor de arquivo (FD).
 *
 * - Por que existe: desacopla a leitura do arquivo da manipulação direta de
 *   caminhos pelo processo, obrigando-o a passar pelo seu FD local e pela
 *   tabela global de arquivos abertos.
 *
 * - Como é utilizada: valida se fd está aberto em proc.tabela_fd e ativo em fs;
 *   em caso positivo, lê o inteiro do arquivo físico para valor_lido.
 *
 * - Quando é chamada: dentro de executar_etapa() durante a etapa Etapa::LEITURA.
 *
 * @return true se a leitura foi bem-sucedida; false se o FD for inválido/fechado.
 */
bool sim_read(
    const SistemaArquivosSimulado& fs, ///< Tabela global de arquivos abertos simulada.
    const Processo& proc,              ///< Processo que realiza a leitura.
    int fd,                            ///< Descritor de arquivo local obtido em sim_open().
    int& valor_lido                    ///< Variável de saída que receberá o valor lido.
) {
    for (const auto& desc : proc.tabela_fd) {
        if (desc.fd == fd && desc.aberto) {
            const auto& entrada = fs.tabela_global[desc.indice_tabela_global];
            if (!entrada.ativo) {
                return false;
            }
            std::ifstream arq(entrada.caminho);
            if (!arq.is_open()) {
                return false;
            }
            arq >> valor_lido;
            arq.close();
            return true;
        }
    }
    return false;
}

/**
 * @brief Simula a chamada de sistema write() usando um descritor de arquivo (FD).
 *
 * - Por que existe: representa a gravação de dados no recurso compartilhado
 *   através do FD do processo, permitindo evidenciar como escritas concorrentes
 *   sem sincronização sobrescrevem atualizações anteriores.
 *
 * - Como é utilizada: valida o FD em proc.tabela_fd e a entrada em fs; abre o
 *   arquivo físico em modo truncado, grava novo_valor e força flush().
 *
 * - Quando é chamada: dentro de executar_etapa() durante a etapa Etapa::ESCRITA.
 *
 * @return true se a gravação foi bem-sucedida; false se o FD for inválido/fechado.
 */
bool sim_write(
    const SistemaArquivosSimulado& fs, ///< Tabela global de arquivos abertos simulada.
    const Processo& proc,              ///< Processo que realiza a escrita.
    int fd,                            ///< Descritor de arquivo local obtido em sim_open().
    int novo_valor                     ///< Valor inteiro atualizado a ser gravado em disco.
) {
    for (const auto& desc : proc.tabela_fd) {
        if (desc.fd == fd && desc.aberto) {
            const auto& entrada = fs.tabela_global[desc.indice_tabela_global];
            if (!entrada.ativo) {
                return false;
            }
            std::ofstream arq(entrada.caminho, std::ios::trunc);
            if (!arq.is_open()) {
                return false;
            }
            arq << novo_valor << "\n";
            arq.flush();
            arq.close();
            return true;
        }
    }
    return false;
}

/**
 * @brief Simula a chamada de sistema close() para liberar um descritor de arquivo.
 *
 * - Por que existe: garante o ciclo completo de vida de arquivos abertos no SO,
 *   fechando o FD local do processo e decrementando o contador de referências
 *   na tabela global (desativando a entrada quando chega a zero).
 *
 * - Como é utilizada: localiza fd em proc.tabela_fd, marca aberto = false e
 *   decrementa contador_referencias da entrada correspondente em fs.
 *
 * - Quando é chamada: dentro de executar_etapa() na etapa Etapa::FINALIZACAO.
 *
 * @return true se o FD estava aberto e foi fechado; false caso contrário.
 */
bool sim_close(
    SistemaArquivosSimulado& fs, ///< Tabela global de arquivos abertos simulada.
    Processo& proc,              ///< Processo que está fechando o arquivo.
    int fd                       ///< Descritor de arquivo local a ser fechado.
) {
    for (auto& desc : proc.tabela_fd) {
        if (desc.fd == fd && desc.aberto) {
            desc.aberto = false;
            auto& entrada = fs.tabela_global[desc.indice_tabela_global];
            entrada.contador_referencias--;
            if (entrada.contador_referencias <= 0) {
                entrada.ativo = false;
            }
            return true;
        }
    }
    return false;
}

///3.5. Sistema 2: O Cadeado de Exclusão Mútua (Mutex)

// ============================================================================
// Operações de Exclusão Mútua (Mutex Simulado)
// ============================================================================

/**
 * @brief Tenta adquirir o bloqueio de exclusão mútua (mutex) para um processo.
 *
 * - Por que existe: implementa a entrada na seção crítica do Cenário B,
 *   impedindo que dois processos acessem e modifiquem dados.txt ao mesmo tempo.
 *
 * - Como é utilizada: se mtx estiver livre, marca bloqueado = true e registra
 *   proc.pid como pid_detentor; se já pertencer a proc.pid, permite continuar;
 *   se pertencer a outro PID, retorna false.
 *
 * - Quando é chamada: no início de executar_etapa() sempre que mtx != nullptr
 *   (Cenário B) e o processo ainda não detém o bloqueio.
 *
 * @return true se o processo obteve (ou já detinha) o bloqueio; false se bloqueado.
 */
bool tentar_adquirir_bloqueio(
    MutexSimulado& mtx,   ///< Estrutura do mutex simulado.
    const Processo& proc  ///< Processo que solicita o bloqueio.
) {
    if (!mtx.bloqueado) {
        mtx.bloqueado = true;
        mtx.pid_detentor = proc.pid;
        return true;
    }
    return mtx.pid_detentor == proc.pid;
}

/**
 * @brief Libera o bloqueio de exclusão mútua (mutex) detido por um processo.
 *
 * - Por que existe: sinaliza o término da seção crítica para que o próximo
 *   processo aguardando possa adquirir o mutex e acessar dados.txt com segurança.
 *
 * - Como é utilizada: verifica se mtx está bloqueado pelo próprio proc.pid e,
 *   em caso positivo, redefine bloqueado = false e pid_detentor = -1.
 *
 * - Quando é chamada: ao final da etapa Etapa::FINALIZACAO dentro de
 *   executar_etapa(), somente quando mtx != nullptr (Cenário B).
 */
void liberar_bloqueio(
    MutexSimulado& mtx,   ///< Estrutura do mutex simulado.
    const Processo& proc  ///< Processo que está saindo da seção crítica.
) {
    if (mtx.bloqueado && mtx.pid_detentor == proc.pid) {
        mtx.bloqueado = false;
        mtx.pid_detentor = -1;
    }
}

///3.6. Sistema 3 (Função Obrigatória — Vale 3,0 Pontos): executar_etapa()

// ============================================================================
// FUNÇÃO OBRIGATÓRIA: Controle Individual das Etapas de Execução
// ============================================================================
// Executa exatamente uma etapa por chamada para o processo informado, mantendo
// o estado em `proc.etapa_atual`. Se `mtx != nullptr`, aplica exclusão mútua
// protegendo toda a sequência crítica (abertura, leitura, atualização, escrita
// e fechamento). Retorna `true` se uma etapa foi executada e `false` se o
// processo já concluiu ou se foi bloqueado pelo mutex.

/**
 * @brief Função obrigatória de controle granular das etapas de execução.
 *
 * - Por que existe: é o núcleo exigido pelo trabalho para permitir que o
 *   programa execute exatamente uma etapa por vez de cada processo, mantendo o
 *   estado intermediário em proc.etapa_atual entre chamadas e possibilitando
 *   intercalar Proc1 e Proc2 de forma determinística.
 *
 * - Como é utilizada: recebe o processo alvo, a tabela global fs, o caminho do
 *   arquivo, um ponteiro opcional para MutexSimulado (nullptr no Cenário A;
 *   &mutex no Cenário B) e o contador global de passos. Executa apenas a etapa
 *   atual no switch e avança proc.etapa_atual para a próxima.
 *
 * - Quando é chamada: repetidamente pelos escalonadores de executar_cenario_a()
 *   e executar_cenario_b() até que ambos os processos atinjam Etapa::CONCLUIDO.
 *
 * @return true se uma etapa foi executada; false se já concluiu ou foi bloqueado.
 */
bool executar_etapa(
    Processo& proc,                     ///< Processo simulado cujo próximo passo será executado.
    SistemaArquivosSimulado& fs,        ///< Tabela global de arquivos abertos.
    const std::string& caminho_arquivo, ///< Caminho do arquivo compartilhado ("dados.txt").
    MutexSimulado* mtx,                 ///< Ponteiro para o mutex (nullptr desativa sincronização).
    int& passo_global                   ///< Contador incremental de passos executados com sucesso.
) {
    if (proc.etapa_atual == Etapa::CONCLUIDO) {
        return false;
    }

    // Controle de exclusão mútua (quando ativado no Cenário B)
    if (mtx != nullptr) {
        bool ja_detem = (mtx->bloqueado && mtx->pid_detentor == proc.pid);
        if (!ja_detem) {
            if (!tentar_adquirir_bloqueio(*mtx, proc)) {
                std::cout << "  [BLOQUEIO] " << proc.nome << " (PID " << proc.pid
                          << ") tentou executar " << etapa_para_string(proc.etapa_atual)
                          << ", mas o mutex pertence ao PID " << mtx->pid_detentor
                          << ". Aguardando...\n";
                return false;
            }
            std::cout << "  [MUTEX]    " << proc.nome << " (PID " << proc.pid
                      << ") adquiriu o bloqueio.\n";
        }
    }

    passo_global++;
    std::cout << "  [Passo " << std::setw(2) << passo_global << "] "
              << proc.nome << " (PID " << proc.pid << ") -> ";

    switch (proc.etapa_atual) {
        case Etapa::ABERTURA: {
            proc.fd_atual = sim_open(fs, proc, caminho_arquivo);
            int idx_global = proc.tabela_fd.back().indice_tabela_global;
            std::cout << "open(\"" << caminho_arquivo << "\") => FD=" << proc.fd_atual
                      << " (Tabela Global #" << idx_global
                      << ", refs=" << fs.tabela_global[idx_global].contador_referencias << ")\n";
            proc.etapa_atual = Etapa::LEITURA;
            break;
        }
        case Etapa::LEITURA: {
            if (sim_read(fs, proc, proc.fd_atual, proc.valor_local)) {
                std::cout << "read(FD=" << proc.fd_atual << ") => valor_local = "
                          << proc.valor_local << "\n";
            } else {
                std::cout << "FALHA em read(FD=" << proc.fd_atual << ")\n";
            }
            proc.etapa_atual = Etapa::ATUALIZACAO;
            break;
        }
        case Etapa::ATUALIZACAO: {
            int anterior = proc.valor_local;
            proc.valor_local += proc.incremento;
            std::cout << "Atualizacao local: " << anterior << " + " << proc.incremento
                      << " = " << proc.valor_local << "\n";
            proc.etapa_atual = Etapa::ESCRITA;
            break;
        }
        case Etapa::ESCRITA: {
            if (sim_write(fs, proc, proc.fd_atual, proc.valor_local)) {
                std::cout << "write(FD=" << proc.fd_atual << ", " << proc.valor_local
                          << ") => gravado em \"" << caminho_arquivo << "\"\n";
            } else {
                std::cout << "FALHA em write(FD=" << proc.fd_atual << ")\n";
            }
            proc.etapa_atual = Etapa::FINALIZACAO;
            break;
        }
        case Etapa::FINALIZACAO: {
            sim_close(fs, proc, proc.fd_atual);
            std::cout << "close(FD=" << proc.fd_atual << ") => operacao finalizada.\n";
            proc.fd_atual = -1;
            proc.etapa_atual = Etapa::CONCLUIDO;

            if (mtx != nullptr) {
                liberar_bloqueio(*mtx, proc);
                std::cout << "  [MUTEX]    " << proc.nome << " (PID " << proc.pid
                          << ") liberou o bloqueio.\n";
            }
            break;
        }
        case Etapa::CONCLUIDO:
            break;
    }

    return true;
}

// ============================================================================
// Execução dos Cenários (Situação A e Situação B)
// ============================================================================

/**
 * @brief Função fábrica que inicializa um processo simulado no estado inicial.
 *
 * - Por que existe: evita repetição de código na criação de Proc1 e Proc2,
 *   garantindo que ambos iniciem com valor_local = 0, fd_atual = -1 e
 *   etapa_atual = Etapa::ABERTURA.
 *
 * - Como é utilizada: recebe PID, nome identificador e incremento desejado,
 *   retornando uma struct Processo pronta para ser escalonada.
 *
 * - Quando é chamada: no início de executar_cenario_a() e executar_cenario_b().
 *
 * @return Instância inicializada de Processo.
 */
Processo criar_processo(
    int pid,                 ///< Identificador numérico do processo (ex.: 1001 ou 1002).
    const std::string& nome, ///< Nome legível do processo (ex.: "Proc1" ou "Proc2").
    int incremento           ///< Valor a ser somado ao dado lido (ex.: 50 ou 30).
) {
    Processo p;
    p.pid = pid;
    p.nome = nome;
    p.incremento = incremento;
    p.valor_local = 0;
    p.fd_atual = -1;
    p.etapa_atual = Etapa::ABERTURA;
    return p;
}

/**
 * @brief Executa a Situação A: acesso concorrente sem sincronização.
 *
 * - Por que existe: demonstra na prática a condição de corrida (lost update)
 *   quando dois processos leem o mesmo valor inicial antes de gravar suas
 *   atualizações.
 *
 * - Como é utilizada: reinicializa dados.txt com 100, cria Proc1 (+50) e
 *   Proc2 (+30) e invoca executar_etapa() com mtx = nullptr seguindo uma escala
 *   intercalada (P1 lê -> P2 lê -> P1 escreve 150 -> P2 escreve 130).
 *
 * - Quando é chamada: uma vez por execução do programa, a partir de main().
 *
 * @return Valor final gravado em dados.txt ao término do cenário (130).
 */
int executar_cenario_a(
    const std::string& caminho_arquivo ///< Caminho do arquivo compartilhado ("dados.txt").
) {
    std::cout << "====================================================================\n";
    std::cout << "SITUACAO A - ACESSO SEM SINCRONIZACAO (CONDICAO DE CORRIDA)\n";
    std::cout << "====================================================================\n";

    inicializar_arquivo_dados(caminho_arquivo, 100);
    std::cout << "Valor inicial em \"" << caminho_arquivo << "\": "
              << inspecionar_arquivo_dados(caminho_arquivo) << "\n\n";

    SistemaArquivosSimulado fs;
    Processo p1 = criar_processo(1001, "Proc1", 50);
    Processo p2 = criar_processo(1002, "Proc2", 30);

    // Ordem intercalada para reproduzir a condição de corrida:
    // P1 abre e lê (100) -> P2 abre e lê (100) -> P1 atualiza/escreve/fecha (150)
    // -> P2 atualiza/escreve/fecha (130)
    std::vector<Processo*> escala = {
        &p1, &p1, // P1: ABERTURA, LEITURA (100)
        &p2, &p2, // P2: ABERTURA, LEITURA (100)
        &p1, &p1, &p1, // P1: ATUALIZACAO (150), ESCRITA (150), FINALIZACAO
        &p2, &p2, &p2  // P2: ATUALIZACAO (130), ESCRITA (130), FINALIZACAO
    };

    int passo = 0;
    for (Processo* alvo : escala) {
        executar_etapa(*alvo, fs, caminho_arquivo, nullptr, passo);
    }

    int valor_final = inspecionar_arquivo_dados(caminho_arquivo);
    std::cout << "\nResumo Situacao A:\n";
    std::cout << "  - Valor esperado : 180 (100 + 50 + 30)\n";
    std::cout << "  - Valor obtido   : " << valor_final << "\n";
    std::cout << "  - Diagnostico    : Condicao de corrida (lost update do incremento +50 de Proc1).\n\n";

    return valor_final;
}

/**
 * @brief Executa a Situação B: acesso concorrente protegido por exclusão mútua.
 *
 * - Por que existe: demonstra como um mecanismo de bloqueio (mutex) serializa
 *   a seção crítica e preserva a consistência do arquivo compartilhado.
 *
 * - Como é utilizada: reinicializa dados.txt com 100, cria Proc1 (+50), Proc2
 *   (+30) e um MutexSimulado, e alterna chamadas a executar_etapa() em laço
 *   round-robin passando mtx = &mutex. Proc2 é bloqueado até Proc1 liberar.
 *
 * - Quando é chamada: logo após o Cenário A, a partir de main().
 *
 * @return Valor final gravado em dados.txt ao término do cenário (180).
 */
int executar_cenario_b(
    const std::string& caminho_arquivo ///< Caminho do arquivo compartilhado ("dados.txt").
) {
    std::cout << "====================================================================\n";
    std::cout << "SITUACAO B - ACESSO COM SINCRONIZACAO (EXCLUSAO MUTUA)\n";
    std::cout << "====================================================================\n";

    inicializar_arquivo_dados(caminho_arquivo, 100);
    std::cout << "Valor inicial em \"" << caminho_arquivo << "\": "
              << inspecionar_arquivo_dados(caminho_arquivo) << "\n\n";

    SistemaArquivosSimulado fs;
    MutexSimulado mutex;
    Processo p1 = criar_processo(1001, "Proc1", 50);
    Processo p2 = criar_processo(1002, "Proc2", 30);

    // Escalonamento alternado (round-robin): tenta intercalar P1 e P2 a cada passo.
    // O mutex impede que P2 entre na seção crítica antes de P1 concluir e liberar.
    int passo = 0;
    bool vez_p1 = true;
    while (p1.etapa_atual != Etapa::CONCLUIDO || p2.etapa_atual != Etapa::CONCLUIDO) {
        if (vez_p1 && p1.etapa_atual != Etapa::CONCLUIDO) {
            executar_etapa(p1, fs, caminho_arquivo, &mutex, passo);
        } else if (!vez_p1 && p2.etapa_atual != Etapa::CONCLUIDO) {
            executar_etapa(p2, fs, caminho_arquivo, &mutex, passo);
        }
        vez_p1 = !vez_p1;
    }

    int valor_final = inspecionar_arquivo_dados(caminho_arquivo);
    std::cout << "\nResumo Situacao B:\n";
    std::cout << "  - Valor esperado : 180 (100 + 50 + 30)\n";
    std::cout << "  - Valor obtido   : " << valor_final << "\n";
    std::cout << "  - Diagnostico    : Consistencia preservada pela exclusao mutua.\n\n";

    return valor_final;
}

///3.7. Os Escalonadores (Situação A vs. Situação B) e o main()

/**
 * @brief Ponto de entrada do simulador.
 *
 * - Por que existe: coordena a execução sequencial dos dois cenários (Situação A
 *   e Situação B) sobre dados.txt e exibe o comparativo final dos resultados.
 *
 * - Como é utilizada: executada automaticamente pelo sistema operacional ao
 *   iniciar o binário ./simulador.
 *
 * - Quando é chamada: no início da execução do programa.
 *
 * @return 0 indicando término bem-sucedido.
 */
int main() {
    const std::string arquivo_dados = "dados.txt";

    std::cout << "SIMULACAO DE GERENCIAMENTO DE ARQUIVOS ABERTOS E ACESSO CONCORRENTE\n";
    std::cout << "Processos: Proc1 (PID 1001, +50) e Proc2 (PID 1002, +30)\n\n";

    int res_a = executar_cenario_a(arquivo_dados);
    int res_b = executar_cenario_b(arquivo_dados);

    std::cout << "====================================================================\n";
    std::cout << "COMPARATIVO FINAL\n";
    std::cout << "====================================================================\n";
    std::cout << "  Situacao A (sem sincronizacao) : " << res_a << "\n";
    std::cout << "  Situacao B (com exclusao mutua): " << res_b << "\n";
    std::cout << "====================================================================\n";

    return 0;
}
