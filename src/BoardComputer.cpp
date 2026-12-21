#include "BoardComputer.h"
#include "WidgetUIGlobals.h"
#include "IniReaderWriter.hpp"
#include "ModData.h"
#include "CleoFunctions.h"
#include "NearbyStolenSystem.h"
#include "Callouts.h"
#include "BottomMessage.h"
#include "TestWindow.h"
#include "RadioWindow.h"
#ifdef AML64
#include "menucompat/MenuCompat.h"   // V131: teclado na tela (MenuSZK 2.x)
#endif

#include <cstring>
#include <utility>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <random>

extern bool g_onACallout;

namespace
{
    // ------------------------------------------------------------------
    // Dados
    // ------------------------------------------------------------------
    enum Status : int { ST_NEW = 0, ST_ACTIVE, ST_DONE, ST_CANCEL, ST_EXPIRED, ST_ATTENDED };

    struct Entry
    {
        int id = 0;
        std::string time;
        std::string type;
        std::string location;
        std::string instruction;
        int mode = 0;     // g_workMode no momento do chamado
        int kind = 0;     // 0 callout | 1 veiculo roubado
        int status = ST_NEW;
        bool unread = true;
        int ageMs = 0;            // tempo desde que a ocorrencia chegou (so conta se nao foi aceita por voce)
        CalloutBase* callout = nullptr;  // so em memoria: permite aceitar de novo se voce cancelar
        bool reopened = false;    // foi cancelada e voltou a ficar ATIVA (da pra aceitar de novo)
        std::string unit;         // viatura que atendeu (ex.: M-09241) quando status = ST_ATTENDED
    };

    // Depois de 3 minutos: 60% EXPIRADA | 40% ATENDIDO M-xxxxx (viatura sorteada)
    const int kResolveMs = 180000;
    const int kExpireChance = 60;     // %
    const char* kUnits[] = { "M-09241", "M-09472", "M-09728", "M-09718", "M-09281",
                             "M-09918", "M-09001", "M-09072", "M-09087",
                             // V130: +20 unidades ativas
                             "M-09113", "M-09156", "M-09204", "M-09267", "M-09319",
                             "M-09342", "M-09388", "M-09405", "M-09431", "M-09497",
                             "M-09526", "M-09563", "M-09617", "M-09644", "M-09689",
                             "M-09733", "M-09765", "M-09802", "M-09846", "M-09873" };

    // Papeis fixos do chat (V128)
    //  - M-09001 e o COMANDANTE DO BATALHAO: nunca entra como unidade comum nas conversas sorteadas,
    //    so fala nas conversas em que o comandante participa (who = 3).
    //  - CORREGEDORIA participa de algumas conversas (who = 4).
    //  - COPOM (central de despacho) coordena chamados, perseguicoes e apoios (who = 5).
    const char* kCmtCode   = "M-09001";
    const char* kCmtLabel  = "M-09001 - CMT BATALHAO";   // como aparece no cabecalho da mensagem
    const char* kCorLabel  = "CORREGEDORIA";
    const char* kCopLabel  = "COPOM";                     // Centro de Operacoes (despacho / central de radio)
    // unidades comuns (todas menos o comandante)
    const char* kChatPool[] = { "M-09241", "M-09472", "M-09728", "M-09718", "M-09281",
                                "M-09918", "M-09072", "M-09087",
                                // V130: +20 unidades ativas
                                "M-09113", "M-09156", "M-09204", "M-09267", "M-09319",
                                "M-09342", "M-09388", "M-09405", "M-09431", "M-09497",
                                "M-09526", "M-09563", "M-09617", "M-09644", "M-09689",
                                "M-09733", "M-09765", "M-09802", "M-09846", "M-09873" };
    std::mt19937& Rng()
    {
        static std::mt19937 g((unsigned)std::time(nullptr) ^ 0x9E3779B9u);
        return g;
    }

    std::vector<Entry> s_entries;   // mais antiga -> mais nova
    int s_nextId = 1;
    int s_pendingId = -1;           // chamado recebido, ainda nao aceito
    int s_activeId = -1;            // chamado aceito em andamento
    int s_stolenId = -1;            // denuncia de veiculo roubado
    int s_stolenAgeMs = 0;
    const size_t kMaxEntries = 60;

    // ------------------------------------------------------------------
    // Chat entre unidades (V127)
    // Outras unidades de IA (M-09xxx) conversando pelo radio. As conversas sao
    // sorteadas e "digitadas" aos poucos, com intervalo entre as mensagens.
    // Tokens no texto: {0} {1} {2} = codigo da 1a / 2a / 3a unidade da conversa.
    //                  {C} = M-09001 (comandante) | {R} = Corregedoria
    //                  {L} / {M} = dois bairros sorteados | {V} = veiculo (modelo + cor) | {P} = placa
    //                  {D} / {E} = dois pontos cardeais diferentes (norte, sul, leste, oeste)
    //                  ({L}, {M}, {V}, {P}, {D}, {E} sao sorteados a cada conversa e repetem iguais dentro dela)
    // Sem acentos e sem o caractere de til (a fonte do jogo nao tem / usa para cores).
    // ------------------------------------------------------------------
    struct ChatMsg
    {
        std::string unit;     // ex.: M-09241
        std::string time;     // HH:MM
        std::string text;
        bool unread = true;
    };
    struct ChatQueued { int delayMs = 0; std::string unit; std::string text; };
    // who: 0 / 1 / 2 = unidade comum da conversa | 3 = M-09001 (comandante) | 4 = CORREGEDORIA | 5 = COPOM
    // units = quantas unidades comuns a conversa usa (o comandante e a corregedoria nao contam)
    struct ChatLine   { int who; const char* text; };
    struct ChatThread { int units; ChatLine l[8]; };            // l[] termina no 1o text == nullptr

    const ChatThread kChatThreads[] = {
        { 2, { {0, "{1}, aqui {0}. Estou abordando um veiculo suspeito na via principal, 3 ocupantes."},
               {1, "{0}, {1} em QAP. Precisa de apoio?"},
               {0, "Negativo por enquanto, so conferindo documentos. Fico na escuta."},
               {1, "QSL. Estou a duas quadras daqui, qualquer coisa me chame."} } },
        { 3, { {0, "Central, {0}. Veiculo constando como roubado visto sentido centro, cor escura."},
               {1, "{0}, acompanhe sem acionar o giroflex. {1} se desloca para apoiar."},
               {2, "{2} tambem a caminho. Passe a direcao toda vez que ele mudar de via, {0}."},
               {0, "QSL. Seguindo a duas viaturas de distancia, aguardando o reforco."} } },
        { 2, { {0, "{1}, voce sabe se o posto da zona sul esta aberto? Estou na reserva."},
               {1, "Esta aberto, {0}. A fila esta pequena, vai la agora."},
               {0, "Valeu. Abasteco rapido e volto para a patrulha."} } },
        { 3, { {0, "Atencao todas as unidades, {0} em acompanhamento. Fuga sentido rodovia."},
               {1, "{1} em QAP, {0}. Posso cortar pela marginal."},
               {2, "{2} tambem na escuta. Passe a velocidade do alvo, {0}."},
               {0, "Alvo a uns 120 por hora, desviando do transito. Cuidado nos cruzamentos."},
               {1, "QSL. Cortando pela marginal agora."} } },
        { 2, { {0, "{1}, recebi denuncia de trafico de drogas perto da praca em Idlewood. Esta livre?"},
               {1, "Livre, {0}. Chego em uns 3 minutos pela rua de tras."},
               {0, "Positivo. Aguardo voce para fazer a aproximacao juntos."} } },
        { 2, { {0, "{1}, a blitz da avenida esta rendendo. Ja foram 2 conduzidos ate agora."},
               {1, "Boa, {0}. Algum deles passou no bafometro?"},
               {0, "Um deles estourou o teste. Vou encaminhar para a delegacia."},
               {1, "QSL. Se precisar de guincho eu peco pela central."} } },
        { 3, { {0, "Central, {0}. Alarme disparado no banco de Commerce, estou a 1 minuto."},
               {1, "{1} no apoio, {0}. Nao entre sozinho, aguarde a equipe."},
               {2, "{2} tambem a caminho. Vou isolar a rua de acesso."},
               {0, "Entendido. Aguardo no ponto de encontro, sem contato visual por enquanto."} } },
        { 2, { {0, "{1}, tudo tranquilo no seu setor?"},
               {1, "Tranquilo, {0}. So um desentendimento que se resolveu na conversa."},
               {0, "Melhor assim. Na proxima ronda eu passo ai."} } },
        { 3, { {0, "Atencao, {0} ouviu disparos na comunidade. Estou a uma distancia segura."},
               {1, "{1} na escuta. Ha feridos, {0}?"},
               {0, "Sem confirmacao ainda. Solicito apoio e ambulancia."},
               {2, "{2} aciona o resgate, {0}. Mantenha posicao ate o reforco chegar."} } },
        { 2, { {0, "{1}, a pericia ja liberou o local do chamado anterior?"},
               {1, "Liberou agora, {0}. Pode desfazer o isolamento."},
               {0, "QSL. Liberando a via."} } },
        { 2, { {0, "{1}, achei um carro abandonado na rodovia. Pode pedir o guincho?"},
               {1, "Deixa comigo, {0}. Ja estou falando com a central."},
               {0, "Valeu. Fico sinalizando o local ate o guincho chegar."} } },
        { 3, { {0, "Alguem tem apoio aereo na regiao? Suspeito a pe entrou numa viela."},
               {1, "O helicoptero esta cobrindo outra ocorrencia, {0}."},
               {2, "{2} esta a 5 minutos, {0}. Feche o perimetro pelo lado leste."},
               {0, "QSL. Fechando o perimetro e aguardando."} } },
        { 2, { {0, "{1}, vitima com ferimento leve na ocorrencia. O resgate ja foi acionado?"},
               {1, "Acionado, {0}. Chega em uns 4 minutos. Mantenha a vitima consciente."},
               {0, "Ciente. Fico com ela ate a equipe chegar."} } },
        { 2, { {0, "{1}, faltam 20 minutos para o fim do turno. Algo pendente?"},
               {1, "So um relatorio, {0}. O resto esta resolvido."},
               {0, "Beleza. Vamos fechar o turno com tudo em ordem."} } },
        { 3, { {0, "Central, {0}. Denuncia de assalto em caixa eletronico, 2 suspeitos de moto."},
               {1, "{1} proximo do local, {0}. Vou fazer o cerco pela esquerda."},
               {2, "{2} cobre a saida pela avenida. Atencao, podem estar armados."},
               {0, "QSL. Aguardem meu sinal para a aproximacao."} } },
        { 2, { {0, "Teste de radio. {1}, como me recebe?"},
               {1, "Recebo 5 por 5, {0}. E eu, como estou?"},
               {0, "Tambem 5 por 5. Obrigado."} } },
        { 2, { {0, "{1}, qual o seu QTH? Preciso de apoio em uma abordagem."},
               {1, "Uns 800 metros de voce, {0}. Chego em 1 minuto."},
               {0, "QSL. Aguardo sem iniciar a revista."} } },
        { 2, { {0, "{1}, o suspeito do chamado de agora pouco foi liberado ou conduzido?"},
               {1, "Conduzido, {0}. Esta a caminho da delegacia no banco de tras."},
               {0, "Ok. Bom trabalho."} } },
        { 2, { {0, "{1}, atencao na rodovia, tem um grupo de motos sem placa vindo no seu sentido."},
               {1, "Visualizei, {0}. Vou tentar a abordagem no proximo posto."},
               {0, "QSL. Cuidado, eles estao em velocidade alta."} } },

        // ---- V128: conversas com o COMANDANTE (M-09001) e a CORREGEDORIA ----
        { 2, { {3, "Todas as unidades, aqui o comandante. Reforcar o patrulhamento nos pontos criticos hoje."},
               {0, "{0} QSL, comandante. Ja estou no meu setor."},
               {1, "{1} tambem QSL. Fico na escuta para qualquer reforco."},
               {3, "Quero relatorio parcial no fim do turno. Bom servico a todos."} } },
        { 1, { {3, "{0}, preciso de um status da sua ocorrencia. Como esta a situacao?"},
               {0, "Comandante, situacao sob controle. Suspeito contido, aguardando transporte."},
               {3, "Perfeito. Qualquer problema, me acione direto."},
               {0, "Positivo, senhor."} } },
        { 2, { {3, "{0} e {1}, apresentem-se na base. Reuniao rapida com o comando."},
               {0, "{0} QSL, comandante. Deslocando agora."},
               {1, "{1} QSL. Chego em 5 minutos."},
               {3, "Aguardo os dois. Sem atraso."} } },
        { 1, { {0, "Comandante, {0}. Solicito autorizacao para acompanhar o veiculo ate fora da cidade."},
               {3, "Autorizado, {0}. Mantenha o radio aberto e peca apoio aereo se precisar."},
               {0, "QSL, senhor. Acompanhando."},
               {3, "Nao assuma riscos desnecessarios. A prioridade e a vida de todos."} } },
        { 1, { {3, "Parabens, {0}. A ocorrencia do banco foi bem conduzida, sem feridos."},
               {0, "Obrigado, comandante. Foi um trabalho de toda a equipe."},
               {3, "Vou registrar o elogio no seu prontuario."},
               {0, "Agradeco, senhor."} } },
        { 2, { {0, "Comandante, {0}. Preciso de reforco na rodovia, ocorrencia de grande porte."},
               {3, "{1}, voce esta mais proximo. Desloque para apoiar {0} imediatamente."},
               {1, "{1} QSL, comandante. A caminho, chego em 2 minutos."},
               {3, "Mantenham contato. Quero atualizacao a cada minuto."},
               {0, "Ciente, senhor. Reporto assim que o reforco chegar."} } },
        { 2, { {3, "Atencao, vamos montar uma blitz na avenida central. Quem esta livre?"},
               {0, "{0} livre, comandante. Posso montar a barreira."},
               {1, "{1} tambem livre. Levo o bafometro."},
               {3, "{0} e {1} confirmados. Iniciem em 10 minutos."} } },
        { 1, { {3, "{0}, sua viatura esta parada ha um bom tempo. Algum problema?"},
               {0, "Negativo, comandante. Estava concluindo um relatorio de abordagem."},
               {3, "Entendido. Volte para a patrulha assim que terminar."},
               {0, "QSL, senhor. Retomando agora."} } },
        { 3, { {3, "Troca de turno em 30 minutos. Finalizem as ocorrencias e abastecam as viaturas."},
               {0, "{0} QSL. Indo ao posto agora."},
               {1, "{1} QSL. Ja estou voltando para a base."},
               {2, "{2} QSL, comandante. Tenho so um relatorio pendente."},
               {3, "Relatorios entregues antes de sair. Bom descanso."} } },
        { 1, { {3, "{0}, ha um acidente na avenida principal. Desloque e organize o transito."},
               {0, "QSL, comandante. A caminho."},
               {3, "Peca o resgate se houver vitimas."},
               {0, "Positivo. Aciono assim que chegar ao local."} } },
        { 1, { {3, "{0}, o combustivel da sua viatura esta no limite? Pergunto para evitar pane."},
               {0, "Esta na reserva, comandante. Estou indo ao posto agora."},
               {3, "Faca isso. Viatura parada e patrulha perdida."} } },
        { 2, { {0, "Comandante, {0} em perseguicao. Suspeito armado, fuga sentido rodovia."},
               {3, "Todas as unidades, prioridade total para {0}. Liberem o canal."},
               {1, "{1} QAP. Posso fechar a saida da rodovia."},
               {3, "Autorizado, {1}. Sem tiro em area de transito. Repito, sem tiro."},
               {0, "QSL, comandante. Seguindo o alvo."} } },
        { 1, { {3, "O helicoptero esta disponivel. {0}, quer que eu envie para a sua regiao?"},
               {0, "Afirmativo, comandante. Suspeito fugiu a pe, preciso de visao de cima."},
               {3, "Helicoptero decolando. Mantenha a posicao e passe a referencia."},
               {0, "QSL. Estou perto do mercado, suspeito de camisa vermelha."} } },
        { 2, { {3, "{0}, quero voce na abordagem de rotina da zona sul. {1} vai com voce."},
               {0, "{0} QSL, comandante. Alguma orientacao especial?"},
               {3, "Atencao nos documentos dos veiculos e use a camera corporal."},
               {1, "{1} QSL. Vamos seguir o protocolo."} } },
        { 3, { {3, "Atencao unidades, ouvi relatos de tiros na comunidade. Quem esta mais proximo?"},
               {0, "{0} a 4 minutos, comandante. Posso chegar primeiro."},
               {1, "{1} tambem a caminho, vou pelo lado oposto."},
               {2, "{2} aciona o resgate preventivamente."},
               {3, "Aproximem com cautela. Nenhuma unidade entra sozinha."},
               {0, "QSL, comandante."} } },
        { 1, { {0, "Comandante, {0}. Sofri um acidente leve com a viatura, sem feridos."},
               {3, "Voce esta bem, {0}? Precisa de resgate?"},
               {0, "Estou bem, senhor. So danos na lataria."},
               {3, "Peca o guincho e faca o boletim de ocorrencia. Depois me avise."} } },
        { 2, { {3, "{0}, o capitao pediu o relatorio da ocorrencia do posto de gasolina. Pronto?"},
               {0, "Quase, comandante. Falta so anexar as fotos."},
               {3, "Entregue ate o fim do turno. {1}, auxilie {0} se precisar."},
               {1, "{1} QSL. Ja estou indo ajudar."} } },
        { 1, { {4, "{0}, aqui a Corregedoria. Sua ultima abordagem gerou uma reclamacao. Pode se manifestar?"},
               {0, "Corregedoria, {0}. Segui o procedimento padrao e a camera estava ligada."},
               {4, "Entendido. Vamos analisar a gravacao. Mantenha o relatorio atualizado."},
               {0, "QSL. Entrego o relatorio hoje."} } },
        { 1, { {4, "Atencao {0}, a Corregedoria fara fiscalizacao na sua viatura. Aguarde no local."},
               {0, "QSL. Estou parado na avenida central, podem vir."},
               {4, "Vamos conferir documentos, equipamentos e o diario de bordo."},
               {0, "Tudo em ordem, Corregedoria. Aguardo."} } },
        { 2, { {4, "{0} e {1}, a Corregedoria viu divergencia no registro da ultima apreensao."},
               {0, "{0} aqui. Qual divergencia, Corregedoria?"},
               {4, "A quantidade declarada difere da que consta no deposito. Apresentem-se na base."},
               {1, "{1} QSL. Vamos conferir nossas anotacoes e comparecer."} } },
        { 1, { {4, "{0}, recebemos denuncia de uso indevido da viatura fora do horario de servico."},
               {0, "Negativo, Corregedoria. Era um deslocamento autorizado ate a base."},
               {4, "Apresente o registro do deslocamento. Prazo ate o fim do turno."},
               {0, "QSL. Providencio agora."} } },
        { 2, { {4, "Lembrete a todas as unidades: o uso de camera corporal e obrigatorio em abordagens."},
               {0, "{0} QSL. Camera ligada desde o inicio do turno."},
               {1, "{1} QSL. Ja conferi a bateria."},
               {4, "As gravacoes serao auditadas por amostragem esta semana."} } },
        { 1, { {4, "{0}, parabens pela conduta. A analise da Corregedoria nao encontrou irregularidades."},
               {0, "Obrigado, Corregedoria. Sempre seguindo o protocolo."},
               {4, "Processo arquivado. Bom servico."} } },
        { 2, { {4, "{0}, houve uso de forca na ultima ocorrencia. Preciso do relatorio detalhado."},
               {0, "Corregedoria, o suspeito resistiu a prisao. Havia testemunhas e camera."},
               {4, "Anexe as imagens ao relatorio e envie ate o fim do turno."},
               {1, "{1} confirma a versao de {0}. Eu estava no local."},
               {0, "QSL. Ja estou redigindo."} } },
        { 1, { {4, "{0}, sua viatura consta com abastecimento acima do consumo normal. Pode explicar?"},
               {0, "Fiz muitas horas de patrulha e perseguicoes esta semana, Corregedoria."},
               {4, "Vamos cruzar com o diario de bordo. Se confirmar, esta tudo certo."},
               {0, "QSL. Sem problemas."} } },
        { 1, { {4, "Comandante, a Corregedoria solicita acesso aos relatorios da unidade {0}."},
               {3, "Autorizado, Corregedoria. {0}, colabore com a auditoria."},
               {0, "QSL, comandante. Estou a disposicao."},
               {4, "Obrigado. Retornamos assim que terminar a analise."} } },
        { 1, { {3, "Corregedoria, o que consta sobre a denuncia contra {0}?"},
               {4, "Comandante, ainda em apuracao. Ate agora nao ha provas contra o policial."},
               {3, "Entendido. {0}, siga trabalhando normalmente e colabore."},
               {0, "QSL, comandante. Estou tranquilo, nada a esconder."} } },
        { 2, { {4, "Comandante, a Corregedoria acompanhara a blitz de hoje para observar a conduta."},
               {3, "Perfeito. {0} e {1}, a Corregedoria estara no local."},
               {0, "{0} QSL. Seguiremos o protocolo."},
               {1, "{1} QSL. Tudo conforme o manual."} } },
        { 1, { {4, "{0}, a Corregedoria recebeu um elogio de um cidadao sobre o seu atendimento hoje."},
               {0, "Fico feliz, Corregedoria. So fiz o meu trabalho."},
               {4, "O elogio sera registrado no seu prontuario. Continue assim."} } },
        { 2, { {4, "Atencao {0}, voce ficou com o radio fechado na ultima ocorrencia. Isso e falta de protocolo."},
               {0, "Entendido, Corregedoria. Era defeito no fone, ja corrigi."},
               {1, "{1} confirma, o fone de {0} estava falhando."},
               {4, "Registrado como orientacao. Nao se repita."} } },
        { 1, { {4, "{0}, a Corregedoria avaliou a perseguicao de hoje. Houve excesso de velocidade em via movimentada."},
               {0, "Corregedoria, o suspeito estava armado e em alta velocidade."},
               {4, "Entendido. Vamos analisar o caso e o risco imposto a terceiros."},
               {0, "QSL. Aguardo o parecer."} } },
        { 1, { {3, "{0}, a Corregedoria vai acompanhar a sua proxima abordagem. Siga o procedimento."},
               {0, "QSL, comandante. Sem problemas."},
               {4, "Corregedoria na escuta. Podem continuar, nao vamos interferir."},
               {3, "Boa sorte, {0}."} } },
        { 2, { {4, "{0} e {1}, a Corregedoria pede o registro das camera corporais da ocorrencia do banco."},
               {0, "{0} QSL. Envio as gravacoes agora."},
               {1, "{1} QSL. As minhas ja estao na base."},
               {4, "Recebido. Analise concluida em 24 horas."} } },
        { 1, { {4, "{0}, a Corregedoria identificou documento irregular no ultimo conduzido. Pode explicar?"},
               {0, "Corregedoria, confirmei o documento na hora, estava valido."},
               {4, "Apresente o numero do registro. Vamos conferir no sistema."},
               {0, "QSL. Passo em seguida."} } },
        { 2, { {0, "{1}, vi um carro com farol quebrado na avenida. Vou fazer a abordagem."},
               {1, "QSL, {0}. Aplique a multa se for o caso."},
               {0, "Documentos em dia, so orientei o motorista."} } },
        { 3, { {0, "Central, {0}. Briga de bar com varias pessoas. Preciso de unidades na regiao."},
               {1, "{1} QAP, {0}. Chego em 2 minutos."},
               {2, "{2} tambem a caminho. Vou pela rua lateral."},
               {0, "QSL. Aguardem minha confirmacao para entrar."} } },
        { 2, { {0, "{1}, o hospital esta lotado. Vou levar a vitima para outra unidade."},
               {1, "QSL, {0}. Avise a central para direcionar o resgate."},
               {0, "Positivo. Seguindo para o hospital mais proximo."} } },
        { 2, { {0, "{1}, viatura em chamas na rodovia. Os bombeiros ja foram acionados?"},
               {1, "Acionados, {0}. Isole a pista ate eles chegarem."},
               {0, "QSL. Desviando o transito."} } },
        { 3, { {0, "Atencao, carro forte abordado na avenida. {0} avistou os suspeitos fugindo."},
               {1, "{1} QAP. Acompanho pela esquerda."},
               {2, "{2} fecha o outro lado. Cuidado, armamento pesado."},
               {0, "QSL. Aguardo apoio aereo para seguir."} } },
        { 2, { {0, "{1}, os pneus da sua viatura estao em dia? A minha esta com pneu careca."},
               {1, "Revisei ontem, {0}. Peca a troca na oficina da base."},
               {0, "Vou pedir ao comandante. Valeu."} } },
        { 2, { {0, "{1}, recebi denuncia de sequestro na zona norte. Pode me acompanhar?"},
               {1, "Positivo, {0}. Chego em 3 minutos."},
               {0, "QSL. Aguardo no ponto de encontro."} } },
        { 2, { {0, "{1}, a central avisou chamado de perturbacao em festa. Pode assumir?"},
               {1, "Posso, {0}. Vou conversar com os moradores."},
               {0, "QSL. Qualquer coisa, estou por perto."} } },
        { 2, { {0, "{1}, o cafe da base acabou. Alguem vai passar na padaria?"},
               {1, "Eu passo agora, {0}. Quer pao de queijo tambem?"},
               {0, "Quero sim. Valeu!"} } },
        { 2, { {0, "{1}, voce ficou com o conduzido da ocorrencia de ontem?"},
               {1, "Afirmativo, {0}. Ele esta na delegacia aguardando audiencia."},
               {0, "QSL. Obrigado pela informacao."} } },

        // ---- V129: +200 conversas (Copom, pedidos de apoio, perseguicoes, consultas, papo entre unidades) ----
        { 1, { {5, "{0}, Copom. Chamado de roubo a residencia em {L}. Esta livre para atender?"},
               {0, "{0} livre, Copom. Assumo o chamado."},
               {5, "Copom QSL. Vitima aguarda no local, suspeitos fugiram a pe."},
               {0, "QSL. Seguindo para {L}."} } },
        { 1, { {5, "{0}, Copom. Denuncia de som alto em {L}. Chamado de baixa prioridade."},
               {0, "Copom, {0}. Estou em outra ocorrencia, atendo em 20 minutos."},
               {5, "Copom QSL. Passo para outra unidade."} } },
        { 2, { {5, "{0} e {1}, Copom. Tentativa de assalto em {L}, vitima ainda no local."},
               {0, "{0} QAP, Copom. Chego em 3 minutos."},
               {1, "{1} tambem a caminho. Vou pelos fundos."},
               {5, "Copom QSL. Atualizem ao chegar."} } },
        { 1, { {5, "{0}, Copom. Violencia domestica em {L}. Vizinhos ouviram gritos e vidro quebrando."},
               {0, "{0} QSL. A caminho, chego em 4 minutos."},
               {5, "Atencao, agressor pode estar armado. Aguarde apoio antes de entrar."},
               {0, "QSL, Copom. Aguardo reforco na esquina."} } },
        { 1, { {5, "{0}, Copom. Cidadao relata homem suspeito rondando carros em {L}."},
               {0, "Copom, {0}. Vou fazer a ronda no local."},
               {0, "Copom, {0}. Cheguei, nada de anormal. Cidadao foi orientado."},
               {5, "Copom QSL. Retome a patrulha."} } },
        { 2, { {5, "{0}, Copom. Colisao entre dois veiculos em {L}. Ha vitimas presas."},
               {0, "{0} QSL. Estou a 2 minutos. Aciono o resgate."},
               {5, "Resgate ja acionado. Isole a pista ate a chegada."},
               {1, "{1} de apoio, {0}. Faco o desvio do transito."} } },
        { 1, { {5, "Todas as unidades, Copom. Alerta de roubo de carga, caminhao bau branco sentido {L}."},
               {0, "{0} QAP, Copom. Estou proximo, vou procurar o caminhao."},
               {5, "Copom QSL. Se localizar, nao aborde sozinho."},
               {0, "Positivo. Qualquer sinal eu aviso."} } },
        { 1, { {5, "{0}, Copom. Verifique um carro parado ha horas em {L}. Moradores acharam suspeito."},
               {0, "QSL, Copom. Chego em 3 minutos."},
               {0, "Veiculo abandonado, sem ocupantes. Peco o guincho."},
               {5, "Copom QSL. Guincho acionado, ETA 15 minutos."} } },
        { 2, { {5, "{0} e {1}, Copom. Assalto a comercio em andamento em {L}. Dois suspeitos armados."},
               {0, "{0} QAP. Chegando pela esquerda."},
               {1, "{1} QAP. Cubro a saida lateral."},
               {5, "Copom QSL. Aguardem posicionamento antes da entrada."},
               {0, "Posicionado. Sem contato visual com os suspeitos."} } },
        { 1, { {5, "{0}, Copom. Verificar pessoa ferida na calcada em {L}. Resgate a caminho."},
               {0, "QSL, Copom. Chego em 1 minuto."},
               {0, "Chegando. Vitima consciente, perdeu bastante sangue."},
               {5, "Resgate chega em 3 minutos. Mantenha a vitima acordada."} } },
        { 3, { {5, "Unidades da regiao, Copom. Disparos em {L}. Alguma unidade proxima?"},
               {0, "{0} a 2 minutos, Copom."},
               {1, "{1} no apoio. Vou pelo lado sul."},
               {2, "{2} tambem. Aguardem sinal para aproximar."},
               {5, "Copom QSL. Cuidado com civis na area."} } },
        { 1, { {5, "{0}, Copom. Sua viatura esta parada ha 15 minutos. Esta tudo bem?"},
               {0, "Copom, {0}. Tudo bem, estava fazendo um relatorio."},
               {5, "QSL. Retome a patrulha em {L}."},
               {0, "Positivo. Retomando."} } },
        { 2, { {5, "{0}, Copom. Troca de setor: assuma a patrulha de {L}. {1} cobre {M}."},
               {0, "{0} QSL. Assumindo {L}."},
               {1, "{1} QSL. Indo para {M}."} } },
        { 1, { {5, "{0}, Copom. Denuncia anonima de trafico em {L}. Aborde com cautela."},
               {0, "QSL, Copom. Vou observar antes de abordar."},
               {5, "Copom QSL. Peca apoio se necessario."} } },
        { 1, { {0, "Copom, {0}. Preciso de ambulancia em {L}. Pedestre atropelado."},
               {5, "{0}, ambulancia acionada. ETA 4 minutos."},
               {0, "QSL. Sinalizando a via."},
               {5, "Copom informa: condutor fugiu. Passe a descricao se tiver."} } },
        { 1, { {0, "Copom, {0}. Encerrei a ocorrencia em {L}. Disponivel para novo chamado."},
               {5, "{0}, Copom QSL. Proximo chamado: alarme disparado em {M}."},
               {0, "QSL. A caminho."} } },
        { 2, { {5, "{0}, Copom. Chamado de arrombamento em {L}. {1} de apoio."},
               {0, "{0} QSL. Chegando."},
               {1, "{1} QSL. Estou 5 minutos atras."},
               {0, "Cheguei. Porta arrombada, residencia vazia. Aguardo a vitima."} } },
        { 1, { {5, "{0}, Copom. Chamado em {L} liberado. Qual a situacao final?"},
               {0, "Copom, {0}. Conduzido um suspeito, apreendida uma arma."},
               {5, "QSL. Registre tudo no relatorio e desloque para {M}."} } },
        { 1, { {5, "Copom para {0}. Mulher denunciou perseguicao do ex-companheiro em {L}."},
               {0, "{0} QSL. A caminho. Oriente a vitima a ficar em local seguro."},
               {5, "Copom QSL. Ela aguarda dentro de uma loja na esquina."} } },
        { 1, { {5, "{0}, Copom. Cidadao reporta incendio em veiculo em {L}."},
               {0, "QSL, Copom. Chegando. Aciono os bombeiros pelo radio."},
               {5, "Bombeiros ja acionados, ETA 5 minutos."},
               {0, "Isolando a via. Sem feridos ate agora."} } },
        { 1, { {5, "{0}, Copom. Preciso da sua ETA para o chamado de {L}."},
               {0, "Copom, 3 minutos. Fechando a ocorrencia anterior."},
               {5, "QSL. Chamado em espera, prioridade media."} } },
        { 2, { {5, "{0} e {1}, Copom. Reforcem o patrulhamento em {L}. Aumento de ocorrencias."},
               {0, "{0} QSL. Fico circulando por la."},
               {1, "{1} QSL. Cubro o entorno."} } },
        { 1, { {5, "{0}, Copom. Chamado de pessoa em surto na via em {L}."},
               {0, "QSL. Vou abordar com calma e acionar o resgate se precisar."},
               {5, "Positivo. Resgate em espera."},
               {0, "Cheguei. Homem agitado mas sem arma. Tentando acalmar."} } },
        { 1, { {5, "{0}, Copom. Atualizacao: o suspeito do chamado anterior foi visto em {L}."},
               {0, "QSL, Copom. Desloco para {L} agora."},
               {5, "Descricao: homem, camiseta escura, mochila."},
               {0, "QSL. Procurando."} } },
        { 2, { {5, "Todas as unidades, Copom. Chuva forte prevista. Redobrem a atencao no transito."},
               {0, "{0} QSL, Copom."},
               {1, "{1} QSL. Ja estou reduzindo a velocidade."} } },
        { 1, { {5, "{0}, Copom. Pedido de apoio de uma loja em {L}. Cliente alterado ameacando funcionarios."},
               {0, "QSL, Copom. Chego em 2 minutos."},
               {5, "Sem arma visivel. Funcionarios aguardam do lado de fora."} } },
        { 1, { {5, "Copom para {0}. Placa fria vista num veiculo em {L}. Pode averiguar?"},
               {0, "QSL, Copom. Desloco agora."},
               {0, "Veiculo localizado, placa adulterada. Aguardo apoio para a conducao."},
               {5, "Copom QSL. Unidade de apoio a caminho."} } },
        { 3, { {0, "Copom, {0}. Apoio urgente em {L}! Policial sob ataque!"},
               {5, "Todas as unidades, Copom. {0} pede apoio imediato em {L}. Quem estiver proximo, desloque!"},
               {1, "{1} a 1 minuto de {0}. Chegando!"},
               {2, "{2} a caminho tambem, ETA 2 minutos."},
               {0, "Estou abrigado atras da viatura. Dois suspeitos armados."},
               {3, "Atencao todas as unidades, aqui o comandante. Apoio total para {0}. Ninguem avanca sozinho."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Suspeito escondido numa casa abandonada."},
               {5, "{1}, Copom. Desloque para apoiar {0}. ETA?"},
               {1, "{1} a 4 minutos. Pode aguardar, {0}?"},
               {0, "Aguardo, nao vou entrar sozinho."},
               {1, "{1} no local. Entramos juntos pelos fundos."} } },
        { 2, { {0, "{1}, voce esta proximo de {L}? Preciso de apoio numa abordagem."},
               {1, "Positivo, {0}. Estou a duas quadras, chego em 1 minuto."},
               {0, "QSL. Aguardo sem iniciar a revista."},
               {1, "No local. Cobrindo pela direita."} } },
        { 3, { {0, "Alguem na escuta? {0} em {L}, preciso de reforco. Muita gente na rua, clima pesado."},
               {1, "{1} na escuta, {0}. Chego em 3 minutos."},
               {2, "{2} tambem. Vou pela rua de tras."},
               {0, "QSL. Nao vou intervir ate chegarem."} } },
        { 2, { {3, "{0}, o Copom informou pedido de apoio seu em {L}. Qual a situacao?"},
               {0, "Comandante, abordagem com resistencia. Suspeito tentando fugir a pe."},
               {3, "{1}, desloque para apoiar {0}. Prioridade alta."},
               {1, "{1} QSL, comandante. Chegando em 2 minutos."} } },
        { 2, { {0, "{1}, tiro na minha direcao em {L}! Peco apoio!"},
               {1, "{0}, voce esta ferido? {1} a caminho!"},
               {0, "Negativo, abrigado. Atirador no segundo andar."},
               {5, "Copom QSL. Todas as unidades, tiros em {L}. Resgate acionado preventivamente."},
               {1, "{1} no local. Cubro seu lado, {0}."} } },
        { 2, { {0, "{1}, preciso de ajuda aqui em {L}. Dois suspeitos tentando fugir de moto."},
               {1, "QSL, {0}. Estou na avenida, vou tentar corta-los."},
               {0, "Eles pegaram o sentido de {M}. Camisa azul e camisa branca."},
               {1, "Visualizei, estou na cola. Passo a direcao."} } },
        { 1, { {0, "Copom, {0}. Apoio medico em {L}, policial ferido durante abordagem."},
               {5, "{0}, Copom. Resgate acionado, ETA 3 minutos. Qual a gravidade?"},
               {0, "Ferimento no braco, consciente. Sem risco de vida."},
               {5, "Copom QSL. Mantenha a pressao no ferimento ate o resgate chegar."} } },
        { 3, { {0, "Copom, {0}. Veiculo com 4 ocupantes recusando descer. Preciso de reforco em {L}."},
               {5, "{1}, {2}, Copom. Reforcem {0} em {L}."},
               {1, "{1} QAP, a caminho."},
               {2, "{2} QAP. Chego em 3 minutos."},
               {0, "Aguardando. Eles estao calmos por enquanto."} } },
        { 2, { {0, "Copom, {0}. Fui atingido por um objeto lancado de um predio em {L}. Peco apoio."},
               {5, "{0}, Copom. Esta ferido? Resgate acionado?"},
               {0, "Nada grave. Preciso de apoio para identificar o autor."},
               {1, "{1} chegando, {0}. Cerco o predio."} } },
        { 2, { {0, "Copom, {0}. Fui furado numa abordagem em {L}. {V}, fuga sentido {M}."},
               {5, "{0}, Copom QSL. Unidades, perseguicao em andamento. Mantenham o canal livre."},
               {0, "{0} modulando. Alvo passou por {M}, alta velocidade, vindo na contramao."},
               {5, "Copom informa: helicoptero decolando. ETA 4 minutos."},
               {0, "Alvo entrou na rodovia. Passando de 140 por hora."},
               {3, "Todas as unidades, aqui o comandante. Perseguicao autorizada. Sem tiro em area de transito."},
               {1, "{1} QAP, na rodovia. Entrando pelo acesso lateral."},
               {0, "Alvo perdeu o controle! Capotou na rodovia. Solicito resgate!"} } },
        { 2, { {1, "Copom, {0}. Helicoptero na escuta? Alvo entrou numa viela em {L}."},
               {5, "{0}, o helicoptero esta a 2 minutos. Mantenha o alvo em vista."},
               {0, "Perdi o visual. Vi um homem pular o muro dos fundos."},
               {5, "Helicoptero chegou. Visualizo suspeito subindo a escada de incendio."},
               {0, "QSL. Estou cercando o predio. Unidades, fechem o quarteirao."},
               {1, "{1} fechando a lateral. Ninguem sai."} } },
        { 1, { {0, "Copom, {0}. {V} em fuga, placa {P}. Passando por {L} agora."},
               {5, "Copom QSL, {0}. Informe numero de ocupantes."},
               {0, "Dois ocupantes. Motorista de moletom escuro, passageiro armado, pelo que vi."},
               {5, "Copom QSL. Todas as unidades, alvo armado. Cuidado nos cruzamentos."},
               {0, "Alvo entrou em {M}. Vou tentar a tecnica de contencao se a via ficar livre."},
               {3, "{0}, negativo. Nao execute a manobra com ocupante armado. Aguarde o apoio."},
               {0, "QSL, comandante. Mantendo distancia."} } },
        { 2, { {0, "{0} para todas as unidades. Alvo vai em direcao a {M}, preciso de um cinto de espinhos!"},
               {1, "{1} QAP, tenho um no porta-malas. Posiciono em {M} agora."},
               {0, "Alvo a 2 minutos do ponto. Velocidade alta."},
               {1, "Cinto posicionado. Saindo da pista!"},
               {0, "Alvo passou por cima! Pneus furados, reduzindo."},
               {1, "Alvo parando em {M}. Ocupantes descendo, abordagem!"} } },
        { 2, { {0, "Copom, {0}. Perseguicao a moto em {L}. Dois ocupantes, sem placa."},
               {5, "{0}, Copom QSL. Mantenha a distancia, moto e arriscado em alta velocidade."},
               {0, "QSL. Alvo entrou no meio do transito parado, passando entre os carros."},
               {5, "Unidades proximas, apoiem {0}. Evitem colisao com pedestres."},
               {0, "Passageiro derrubou a mochila. Vou parar para recolher e peco apoio no alvo."},
               {1, "{1} assume o acompanhamento, {0}. Obrigado."} } },
        { 2, { {5, "Copom. Fuga de presidiarios em {L}. Dois suspeitos a pe, sentido {M}."},
               {0, "{0} QAP, Copom. Estou perto, vou procurar."},
               {1, "{1} fechando a saida de {M}."},
               {3, "Atencao, aqui o comandante. Perimetro total. Eles estao desarmados mas sao perigosos."},
               {0, "Avistei um deles num beco. Preciso de apoio, {1}."},
               {1, "{1} chegando pela outra ponta. Rendeu?"},
               {0, "Rendido. O outro fugiu para {M}."} } },
        { 1, { {0, "Copom, {0}. Consulta de CNH de um condutor abordado em {L}."},
               {5, "{0}, Copom. Passe nome completo e numero de registro."},
               {0, "Nome confirmado, numero conforme documento."},
               {5, "Copom QSL. CNH valida, sem pendencias. Libere o condutor."} } },
        { 1, { {0, "Copom, {0}. Preciso de confirmacao de mandado de prisao. Nome passado por telefone."},
               {5, "{0}, Copom QSL. Mandado em aberto confirmado. Aguarde apoio para a conducao."},
               {0, "QSL. Suspeito calmo, sem resistencia."} } },
        { 1, { {0, "Copom, {0}. Solicito checagem de antecedentes de um suspeito abordado em {L}."},
               {5, "{0}, Copom. Sem antecedentes criminais. Passagem antiga por furto."},
               {0, "QSL, Copom. Vou liberar apos a orientacao."} } },
        { 1, { {0, "Copom, {0}. Fim de turno. Posso encerrar?"},
               {5, "{0}, Copom QSL. Falta o relatorio da ocorrencia em {L}. Entregue antes de sair."},
               {0, "Positivo. Faco agora, Copom."} } },
        { 1, { {0, "Copom, {0}. Viatura com problema na embreagem. Posso ir para a oficina?"},
               {5, "{0}, Copom QSL. Va para a base. Vamos escalar outra viatura para a sua area."},
               {0, "QSL. Deslocando."} } },
        { 1, { {0, "Copom, {0}. Abastecimento concluido. Voltando ao patrulhamento."},
               {5, "{0}, Copom QSL. Assuma a patrulha de {L}."},
               {0, "QSL. A caminho."} } },
        { 1, { {0, "Copom, {0}. Radio falhando, repita a ultima mensagem."},
               {5, "{0}, Copom. Recebo fraco. Repito: patrulhe {L}."},
               {0, "Agora recebi bem, Copom. QSL."} } },
        { 3, { {5, "Todas as unidades, Copom. Teste de radio geral. Confirmem a escuta."},
               {0, "{0} recebendo 5 por 5, Copom."},
               {1, "{1} 5 por 5."},
               {2, "{2} recebendo com chiado, Copom."},
               {5, "Copom QSL. {2}, verifique a antena da viatura."} } },
        { 2, { {5, "Todas as unidades, Copom. Boletim: sem ocorrencias graves na ultima hora. Mantenham a patrulha."},
               {0, "{0} QSL, Copom."},
               {1, "{1} QSL."} } },
        { 1, { {5, "{0}, Copom. O comandante pede que voce apresente o relatorio do dia."},
               {0, "Copom, {0}. Vou preparar agora e levo ate a base."},
               {5, "Copom QSL. Obrigado."} } },
        { 1, { {3, "Copom, aqui o comandante. Quantas ocorrencias em aberto neste momento?"},
               {5, "Comandante, Copom. Quatro em aberto, uma de prioridade alta em {L}."},
               {3, "Mande {0} para a de prioridade alta. Quero atualizacao em 10 minutos."},
               {5, "Copom QSL, comandante. {0}, desloque para {L}, prioridade alta."},
               {0, "{0} QSL, Copom. Desloco agora."} } },
        { 2, { {5, "Comandante, Copom. Ocorrencia de grande porte em {L}. Pedido de reforco de varias unidades."},
               {3, "Copom, mande todas as unidades livres. Eu mesmo vou para o local."},
               {5, "Copom QSL. {0}, {1}, desloquem para {L}."},
               {0, "{0} QSL. A caminho."},
               {1, "{1} QSL. Chego em 3 minutos."} } },
        { 1, { {3, "Copom, o que consta da ocorrencia em {L}? Quero detalhes."},
               {5, "Comandante, assalto com refens, um suspeito armado. Unidade {0} no local."},
               {3, "{0}, comandante. Mantenha o isolamento e aguarde o negociador."},
               {0, "QSL, comandante. Isolamento mantido."} } },
        { 2, { {3, "Copom, as unidades estao com combustivel suficiente para o turno?"},
               {5, "Comandante, duas unidades no limite: {0} e {1}. Ja orientei abastecer."},
               {3, "Perfeito. Quero todas abastecidas em 15 minutos."},
               {0, "{0} QSL. Indo ao posto agora."} } },
        { 2, { {3, "Copom, comunique todas as unidades. Reuniao de comando no fim do turno."},
               {5, "Comandante, Copom QSL. Todas as unidades, reuniao de comando no fim do turno."},
               {0, "{0} QSL, Copom."},
               {1, "{1} QSL."} } },
        { 2, { {5, "Comandante, Copom. Uma unidade nao responde ao radio ha 10 minutos."},
               {3, "Copom, qual unidade e qual a ultima posicao?"},
               {5, "{0}, ultima posicao em {L}. Mandei {1} verificar."},
               {1, "{1} no local. Viatura parada, policial bem. So estava sem bateria no radio."},
               {3, "Entendido. Oriente a troca da bateria e faca registro."} } },
        { 0, { {3, "Copom, quero um relatorio da perseguicao de ontem. Quantas unidades participaram?"},
               {5, "Comandante, 5 unidades e o helicoptero. Relatorio completo sera enviado hoje."},
               {3, "Quero o relatorio com horario de cada modulacao."},
               {5, "Copom QSL. Providencio."} } },
        { 2, { {3, "Todas as unidades, aqui o comandante. Copom, abra o canal de ocorrencia grave."},
               {5, "Canal aberto, comandante. Todas as unidades, canal de ocorrencia grave ativo."},
               {0, "{0} na escuta."},
               {1, "{1} na escuta, comandante."} } },
        { 0, { {5, "Comandante, Copom. Imprensa na frente da base querendo informacoes sobre o caso de {L}."},
               {3, "Copom, nenhuma declaracao por radio. Eu falo com eles."},
               {5, "Copom QSL, comandante."} } },
        { 1, { {3, "Copom, mande uma viatura para escoltar um comboio de {L} ate {M}."},
               {5, "Comandante, {0} disponivel. Mando agora."},
               {0, "{0} QSL. Deslocando para {L}."} } },
        { 1, { {4, "Copom, aqui a Corregedoria. Preciso do audio das chamadas da unidade {0} de ontem."},
               {5, "Corregedoria, Copom QSL. Audios disponiveis. Qual horario?"},
               {4, "Entre 14h e 16h. Registro de denuncia em andamento."},
               {5, "Providenciado. Envio em 30 minutos."} } },
        { 1, { {4, "Copom, a Corregedoria solicita registro de posicao da viatura {0} durante a ocorrencia de {L}."},
               {5, "Corregedoria, Copom QSL. Rastreamento anexado ao protocolo."},
               {4, "Obrigado. Retornamos assim que concluirmos."} } },
        { 1, { {4, "{0}, a Corregedoria identificou que sua abordagem em {L} nao foi comunicada ao Copom."},
               {0, "Corregedoria, {0}. Foi uma abordagem rapida, esqueci de comunicar."},
               {5, "Copom confirma que nao houve registro de {0} na hora."},
               {4, "Registrado como orientacao. Comunique todas as abordagens."} } },
        { 1, { {3, "Corregedoria, o que consta sobre {0}? Ele esta recebendo elogios pelo atendimento."},
               {4, "Comandante, nada consta. Conduta exemplar nos ultimos tres meses."},
               {3, "Otimo. Vou propor um reconhecimento oficial."},
               {0, "Obrigado, comandante e Corregedoria."} } },
        { 2, { {4, "Todas as unidades, a Corregedoria informa: abordagens sem comunicacao ao Copom serao notificadas."},
               {0, "{0} QSL, Corregedoria."},
               {1, "{1} QSL. Vamos comunicar sempre."},
               {5, "Copom QSL. Facilitamos o registro pelo canal normal."} } },
        { 1, { {4, "{0}, a Corregedoria viu a sua viatura em alta velocidade em {L} sem giroflex ligado."},
               {0, "Corregedoria, {0}. Estava atendendo chamado urgente do Copom."},
               {5, "Copom confirma, chamado de prioridade alta para {0}."},
               {4, "QSL. Arquivado. Mantenha o giroflex ligado em deslocamento urgente."} } },
        { 2, { {4, "{0} e {1}, a Corregedoria vai ouvir voces sobre a abordagem em {L}. Venham amanha."},
               {0, "{0} QSL. Estarei la."},
               {1, "{1} QSL. Levo o relatorio e as imagens da camera."} } },
        { 2, { {0, "{1}, cuidado em {L}. Tem um carro suspeito rodando em circulos por la."},
               {1, "Valeu, {0}. Vou passar la agora."},
               {1, "Cheguei. Parece so um motorista perdido. Orientei."},
               {0, "QSL. Obrigado por verificar."} } },
        { 2, { {0, "{1}, voce ja almocou? O restaurante perto de {L} esta com prato do dia."},
               {1, "Ainda nao, {0}. Vou passar la agora."},
               {0, "Boa. Quando terminar, volte para a patrulha."} } },
        { 2, { {0, "{1}, essa noite esta calma. Algum movimento por ai?"},
               {1, "So um desentendimento em {L}. Mais calmo que ontem."},
               {0, "Melhor assim. Vamos manter a atencao."} } },
        { 2, { {0, "{1}, o cafe da base esta pronto. Quer que eu guarde um copo?"},
               {1, "Pode guardar, {0}. Chego em 10 minutos."},
               {0, "QSL. Deixo na bancada."} } },
        { 2, { {0, "{1}, viu o jogo ontem? O time perdeu de novo."},
               {1, "Vi, {0}. Nao tem jeito. Vamos focar no trabalho."},
               {0, "Verdade. Sem distracao no servico."} } },
        { 2, { {0, "{1}, sua viatura esta fazendo barulho estranho no motor?"},
               {1, "Esta sim, {0}. Vou passar na oficina antes de acabar o turno."},
               {0, "Faca isso. Nao deixe para depois."} } },
        { 2, { {0, "{1}, passei por {L} e tem um buraco enorme na pista. Cuidado com o pneu."},
               {1, "Valeu pelo aviso, {0}. Vou evitar a via."} } },
        { 2, { {0, "{1}, a delegacia de {L} esta cheia. Melhor levar o conduzido para outra."},
               {1, "QSL, {0}. Vou direto para a central entao."},
               {0, "Positivo. Boa sorte."} } },
        { 2, { {0, "{1}, vi um grupo suspeito em {L}, mas ainda sem motivo para abordar."},
               {1, "Fica de olho, {0}. Eu passo la mais tarde."},
               {0, "QSL. Se mudar alguma coisa eu aviso."} } },
        { 2, { {0, "{1}, voce lembra a placa daquele carro que vimos ontem em {L}?"},
               {1, "Era {P}, {V}. Estava perto do posto."},
               {0, "Isso mesmo. Vou pedir a consulta ao Copom."} } },
        { 2, { {0, "{1}, pedido de transferencia aprovado? Soube que voce vai para outro batalhao."},
               {1, "Ainda nao, {0}. Estou aguardando o comandante assinar."},
               {0, "Tomara que saia logo. Sentiremos sua falta."} } },
        { 2, { {0, "{1}, quantos conduzidos voce teve hoje?"},
               {1, "Tres, {0}. E voce?"},
               {0, "Dois. Turno puxado."} } },
        { 2, { {0, "{1}, vou fazer uma pausa rapida em {L}. Qualquer chamado, me avise."},
               {1, "QSL, {0}. Fico na escuta."},
               {0, "Valeu. Volto em 10 minutos."} } },
        { 2, { {0, "{1}, voce viu a noticia sobre a fuga de ontem? Os suspeitos foram presos."},
               {1, "Vi sim, {0}. Foi um otimo trabalho de equipe."},
               {0, "Verdade. Esse e o resultado do apoio mutuo."} } },
        { 2, { {0, "{1}, preciso de um favor: pode cobrir meu setor por 10 minutos?"},
               {1, "Posso sim, {0}. Qualquer coisa me avise."},
               {0, "Valeu, devo uma."} } },
        { 2, { {0, "{1}, o comandante vai passar em {L} para vistoria. Arrume a viatura."},
               {1, "QSL, {0}. Vou lavar rapidinho."},
               {0, "Boa. Ele costuma olhar tudo."} } },
        { 2, { {0, "{1}, onde voce esta? Preciso entregar uma cautela de arma."},
               {1, "Estou em {L}, {0}. Pode vir."},
               {0, "QSL. Chego em 5 minutos."} } },
        { 2, { {0, "{1}, recebi informacao de que tem um veiculo roubado circulando em {L}."},
               {1, "QSL, {0}. Estou perto, vou procurar."},
               {0, "Cor e modelo: {V}. Placa {P}."},
               {1, "Anotado. Aviso se localizar."} } },
        { 3, { {0, "Copom, {0}. Briga de torcidas em {L}. Preciso de varias unidades."},
               {5, "{0}, Copom QSL. Todas as unidades, desloquem para {L}. Mais de 30 pessoas envolvidas."},
               {1, "{1} a caminho, ETA 3 minutos."},
               {2, "{2} QSL, trago o cassetete e o escudo."},
               {3, "Todas as unidades, aqui o comandante. Use de forca moderada. Priorizem dispersar o grupo."},
               {0, "QSL, comandante. Chegaram as unidades, iniciando dispersao."} } },
        { 3, { {0, "Copom, {0}. Roubo a joalheria em {L}. Suspeitos ainda dentro."},
               {5, "{0}, Copom. Nao entre sozinho. Unidades de apoio a caminho."},
               {1, "{1} QAP. Chegando pela lateral, ETA 1 minuto."},
               {2, "{2} QAP. Fecho a saida dos fundos."},
               {0, "Dois suspeitos saindo armados! Atencao!"},
               {1, "{1} vendo. Aguardando sinal para a abordagem."} } },
        { 2, { {0, "Copom, {0}. Cidadao reporta homem armado dentro de um bar em {L}."},
               {5, "{0}, Copom QSL. Mantenha distancia. {1} em apoio."},
               {1, "{1} QSL. Chego em 3 minutos. Nao aborde sozinho."},
               {0, "Aguardando. Sem contato visual com o suspeito."},
               {1, "No local. Entramos juntos, {0}."} } },
        { 2, { {0, "Copom, {0}. Corpo encontrado em {L}. Solicito pericia."},
               {5, "{0}, Copom QSL. Pericia e IML acionados. ETA 15 minutos."},
               {0, "QSL. Isolando o local."},
               {1, "{1} chegando para apoiar no isolamento."} } },
        { 2, { {0, "Copom, {0}. Fogo em residencia em {L}. Bombeiros acionados?"},
               {5, "{0}, Copom. Bombeiros acionados, ETA 4 minutos."},
               {0, "Ha pessoas dentro. Vou ajudar na retirada dos moradores."},
               {5, "Copom QSL. Tenha cuidado com a fumaca."},
               {1, "{1} chegando. Ajudo na retirada."} } },
        { 3, { {0, "Copom, {0}. Homem armado em fuga a pe por {L}. Pulou o muro de uma escola."},
               {5, "{0}, Copom QSL. Unidades, cerquem a escola. Cuidado com civis."},
               {1, "{1} QSL. Fecho a entrada principal."},
               {2, "{2} QSL. Fecho a de tras."},
               {0, "Suspeito localizado no patio. Vou tentar render sem disparo."} } },
        { 2, { {0, "Copom, {0}. Carro forte arrombado em {L}. Suspeitos fugiram em dois carros."},
               {5, "{0}, Copom. Alerta de roubo a carro forte. Dois carros em fuga, sentido {M}."},
               {1, "{1} proximo de {M}. Posso interceptar."},
               {3, "Atencao, aqui o comandante. Eles tem armamento pesado. Nao aproximem sem apoio."},
               {1, "QSL, comandante. Aguardo mais viaturas."} } },
        { 2, { {0, "Copom, {0}. Reintegracao de posse em {L}, moradores resistindo."},
               {5, "{0}, Copom QSL. Unidade de apoio a caminho. Aguarde."},
               {1, "{1} chegando. Vamos dialogar antes de qualquer acao."},
               {0, "Positivo. Mantenho a calma e aguardo."} } },
        { 2, { {0, "Copom, {0}. Crianca perdida encontrada em {L}. Pais nao localizados."},
               {5, "{0}, Copom QSL. Mantenha a crianca em seguranca e aguarde o conselho tutelar."},
               {0, "QSL. Esta calma e com fome. Vou buscar um lanche."},
               {1, "{1} a caminho com agua e biscoito, {0}."} } },
        { 1, { {0, "Copom, {0}. Motorista embriagado bateu em poste em {L}. Aplicando bafometro."},
               {5, "{0}, Copom QSL. Resgate em espera."},
               {0, "Teste positivo. Conduzindo para a delegacia."},
               {5, "Copom QSL. Guincho acionado para o veiculo."} } },
        { 3, { {0, "Copom, {0}. Posto de combustivel em {L} sendo assaltado. Dois suspeitos de moto."},
               {5, "{0}, Copom QSL. Todas as unidades, assalto a posto em {L}. Suspeitos de moto."},
               {1, "{1} QAP. Estou na avenida principal, vou procurar."},
               {2, "{2} tambem na area. Fecho a saida norte."},
               {1, "Avistei motos sentido {M}. Dois ocupantes, camisa verde."} } },
        { 1, { {0, "Copom, {0}. Roubo de carro em {L}, vitima ferida. Preciso de resgate."},
               {5, "{0}, Copom QSL. Resgate acionado. Passe a descricao do veiculo."},
               {0, "{V}, placa {P}, sentido {M}."},
               {5, "Copom QSL. Todas as unidades, veiculo roubado, {V}, placa {P}."} } },
        { 2, { {0, "{1}, soube que vai ter um comboio de motos hoje na rodovia."},
               {1, "Ouvi tambem, {0}. O Copom ja alertou as unidades."},
               {0, "Vou posicionar perto de {L} para acompanhar."},
               {1, "QSL. Eu cubro {M}."} } },
        { 2, { {0, "Copom, {0}. Apreensao de drogas em {L}. Preciso de unidade para lacrar o material."},
               {5, "{0}, Copom QSL. Unidade de apoio a caminho."},
               {1, "{1} a caminho, {0}. Levo o material de lacre."},
               {0, "Aguardando. Suspeito algemado, material sob controle."} } },
        { 1, { {0, "Copom, {0}. Encontrei uma mochila abandonada em {L}. Possivel artefato."},
               {5, "{0}, Copom. Afaste-se e isole a area. Esquadrao anti-bomba acionado."},
               {0, "QSL. Isolando 50 metros. Aguardando."},
               {3, "Todas as unidades, atencao. Area isolada em {L}. Ninguem se aproxima."} } },
        { 1, { {0, "Copom, {0}. Dois suspeitos de roubo detidos em {L}. Solicito viatura de transporte."},
               {5, "{0}, Copom QSL. Viatura de transporte a caminho, ETA 8 minutos."},
               {0, "QSL. Mantenho os suspeitos algemados."} } },
        { 3, { {0, "Copom, {0}. Seguindo {V}, placa {P}, roubado. Sentido {M}."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Dois ocupantes no veiculo. Passageiro fazendo gestos pela janela."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {2, "{2} QSL. Cuidado com o transito, {0}."},
               {0, "Alvo parou em {M}. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca resgate e transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. Suspeito ignorou a ordem de parada. {V}, fuga sentido {M}."},
               {5, "Copom QSL. Unidades da regiao, {0} em acompanhamento. Canal livre."},
               {0, "Passando no sinal fechado em {L}. Atencao nos cruzamentos."},
               {0, "Peco apoio aereo e unidades para fechar {M}."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {1, "{1} QAP. Subindo por {M} para cortar o alvo."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando acompanhamento. Retorne ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Fuga de abordagem em {L}. {V}, placa {P}, em alta velocidade."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Passando no sinal fechado em {L}. Atencao nos cruzamentos."},
               {0, "Peco apoio aereo e unidades para fechar {M}."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {1, "{1} QSL, Copom. Entrando na perseguicao pela lateral, a duas quadras de {0}."},
               {3, "{0}, encerre a perseguicao. O risco para a populacao e alto demais."},
               {0, "QSL, comandante. Encerrando o acompanhamento."} } },
        { 3, { {0, "Copom, {0}. Suspeito ignorou a ordem de parada. {V}, fuga sentido {M}."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "{0} modulando: passando por {L}, velocidade alta, transito moderado."},
               {0, "Peco apoio aereo e unidades para fechar {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} posicionado. Aguardo sinal para fechar o cruzamento."},
               {0, "Alvo bateu em {M}. Dois ocupantes fugindo a pe, aguardo apoio."},
               {1, "{1} no perimetro, {0}. Cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. Seguindo {V}, placa {P}, roubado. Sentido {M}."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "Alvo acelerou, passando de 130 por hora. Sentido {M}."},
               {0, "Peco apoio aereo e unidades para fechar {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} assume o cerco pelo lado oposto, {0}."},
               {0, "Alvo capotou em {M}. Condutor ferido, solicito resgate."},
               {5, "{0}, resgate acionado, ETA 4 minutos. Isole o local."} } },
        { 3, { {0, "Atencao Copom, {0} em perseguicao a {V}. Ocupantes possivelmente armados."},
               {5, "Copom QSL. Unidades da regiao, {0} em acompanhamento. Canal livre."},
               {0, "{0} modulando: passando por {L}, velocidade alta, transito moderado."},
               {0, "Peco apoio aereo e unidades para fechar {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} assume o cerco pelo lado oposto, {0}."},
               {0, "Alvo bateu em {M}. Dois ocupantes fugindo a pe, aguardo apoio."},
               {1, "{1} no perimetro, {0}. Cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Suspeito jogou um objeto pela janela. Sigo a 50 metros."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {1, "{1} QSL, Copom. Entrando na perseguicao pela lateral, a duas quadras de {0}."},
               {2, "{2} interceptou o alvo em {M}. Suspeito rendido."},
               {0, "QSL, {2}. Chegando ao local para auxiliar."} } },
        { 3, { {0, "Copom, {0}. Fuga de abordagem em {L}. {V}, placa {P}, em alta velocidade."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "Alvo entrou em {M}, na contramao. Cuidado, unidades."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {1, "{1} QSL, Copom. Entrando na perseguicao pela lateral, a duas quadras de {0}."},
               {0, "Alvo capotou em {M}. Condutor ferido, solicito resgate."},
               {5, "{0}, resgate acionado, ETA 4 minutos. Isole o local."} } },
        { 3, { {0, "Copom, {0}. Disparos vindos de {V} em {L}. Iniciando acompanhamento."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Passando no sinal fechado em {L}. Atencao nos cruzamentos."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis. Sem tiro em via movimentada."},
               {3, "{0}, encerre a perseguicao. O risco para a populacao e alto demais."},
               {0, "QSL, comandante. Encerrando o acompanhamento."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "Copom QSL. Unidades da regiao, {0} em acompanhamento. Canal livre."},
               {0, "Alvo fez curva fechada em {L}. Perdi 2 segundos, recuperando."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {0, "Alvo capotou em {M}. Condutor ferido, solicito resgate."},
               {5, "{0}, resgate acionado, ETA 4 minutos. Isole o local."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Alvo entrou em {M}, na contramao. Cuidado, unidades."},
               {0, "Peco apoio aereo e unidades para fechar {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {2, "{2} QSL. Cuidado com o transito, {0}."},
               {2, "{2} interceptou o alvo em {M}. Suspeito rendido."},
               {0, "QSL, {2}. Chegando ao local para auxiliar."} } },
        { 3, { {0, "Atencao Copom, {0} em perseguicao a {V}. Ocupantes possivelmente armados."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Suspeito jogou um objeto pela janela. Sigo a 50 metros."},
               {0, "Peco apoio aereo e unidades para fechar {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} posicionado. Aguardo sinal para fechar o cruzamento."},
               {2, "{2} interceptou o alvo em {M}. Suspeito rendido."},
               {0, "QSL, {2}. Chegando ao local para auxiliar."} } },
        { 3, { {0, "Copom, {0}. Seguindo {V}, placa {P}, roubado. Sentido {M}."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "{0} modulando: passando por {L}, velocidade alta, transito moderado."},
               {0, "Preciso de reforco para cercar o alvo. Estou no limite da viatura."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {2, "{2} posicionado. Aguardo sinal para fechar o cruzamento."},
               {0, "Alvo parou em {M}. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca resgate e transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. Disparos vindos de {V} em {L}. Iniciando acompanhamento."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Alvo fez curva fechada em {L}. Perdi 2 segundos, recuperando."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {2, "{2} QSL. Cuidado com o transito, {0}."},
               {0, "Alvo bateu em {M}. Dois ocupantes fugindo a pe, aguardo apoio."},
               {1, "{1} no perimetro, {0}. Cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Alvo fez curva fechada em {L}. Perdi 2 segundos, recuperando."},
               {0, "Preciso de reforco para cercar o alvo. Estou no limite da viatura."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {2, "{2} QSL. Cuidado com o transito, {0}."},
               {0, "Alvo bateu em {M}. Dois ocupantes fugindo a pe, aguardo apoio."},
               {1, "{1} no perimetro, {0}. Cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. Disparos vindos de {V} em {L}. Iniciando acompanhamento."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Alvo desviou de dois carros, quase colidiu. Mantenho distancia segura."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {3, "{0}, encerre a perseguicao. O risco para a populacao e alto demais."},
               {0, "QSL, comandante. Encerrando o acompanhamento."} } },
        { 3, { {0, "Copom, {0}. Disparos vindos de {V} em {L}. Iniciando acompanhamento."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Alvo entrou em {M}, na contramao. Cuidado, unidades."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {1, "{1} QSL, Copom. Entrando na perseguicao pela lateral, a duas quadras de {0}."},
               {0, "Alvo parou em {M}. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca resgate e transporte se necessario."} } },
        { 3, { {0, "Atencao Copom, {0} em perseguicao a {V}. Ocupantes possivelmente armados."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "Suspeito jogou um objeto pela janela. Sigo a 50 metros."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {1, "{1} QSL, Copom. Entrando na perseguicao pela lateral, a duas quadras de {0}."},
               {3, "{0}, encerre a perseguicao. O risco para a populacao e alto demais."},
               {0, "QSL, comandante. Encerrando o acompanhamento."} } },
        { 3, { {0, "Atencao Copom, {0} em perseguicao a {V}. Ocupantes possivelmente armados."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Veiculo do alvo soltando fumaca. Pode estar com problema no motor."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {1, "{1} QAP. Subindo por {M} para cortar o alvo."},
               {2, "{2} interceptou o alvo em {M}. Suspeito rendido."},
               {0, "QSL, {2}. Chegando ao local para auxiliar."} } },
        { 3, { {0, "Copom, {0}. Suspeito ignorou a ordem de parada. {V}, fuga sentido {M}."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Suspeito jogou um objeto pela janela. Sigo a 50 metros."},
               {0, "Preciso de reforco para cercar o alvo. Estou no limite da viatura."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {2, "{2} assume o cerco pelo lado oposto, {0}."},
               {0, "Alvo bateu em {M}. Dois ocupantes fugindo a pe, aguardo apoio."},
               {1, "{1} no perimetro, {0}. Cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. Disparos vindos de {V} em {L}. Iniciando acompanhamento."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Veiculo do alvo soltando fumaca. Pode estar com problema no motor."},
               {0, "Preciso de reforco para cercar o alvo. Estou no limite da viatura."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {3, "{0}, encerre a perseguicao. O risco para a populacao e alto demais."},
               {0, "QSL, comandante. Encerrando o acompanhamento."} } },
        { 3, { {0, "Copom, {0}. Fuga de abordagem em {L}. {V}, placa {P}, em alta velocidade."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "Alvo reduziu em {M}. Atencao, pode tentar entrar numa viela."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis. Sem tiro em via movimentada."},
               {3, "{0}, encerre a perseguicao. O risco para a populacao e alto demais."},
               {0, "QSL, comandante. Encerrando o acompanhamento."} } },
        { 3, { {0, "Copom, {0}. Disparos vindos de {V} em {L}. Iniciando acompanhamento."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Alvo desviou de dois carros, quase colidiu. Mantenho distancia segura."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis. Sem tiro em via movimentada."},
               {2, "{2} interceptou o alvo em {M}. Suspeito rendido."},
               {0, "QSL, {2}. Chegando ao local para auxiliar."} } },
        { 3, { {0, "Copom, {0}. Fuga de abordagem em {L}. {V}, placa {P}, em alta velocidade."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Alvo fez curva fechada em {L}. Perdi 2 segundos, recuperando."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {2, "{2} posicionado. Aguardo sinal para fechar o cruzamento."},
               {0, "Alvo bateu em {M}. Dois ocupantes fugindo a pe, aguardo apoio."},
               {1, "{1} no perimetro, {0}. Cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. Disparos vindos de {V} em {L}. Iniciando acompanhamento."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "{0} modulando: passando por {L}, velocidade alta, transito moderado."},
               {0, "Preciso de reforco para cercar o alvo. Estou no limite da viatura."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {1, "{1} QAP. Subindo por {M} para cortar o alvo."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando acompanhamento. Retorne ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Seguindo {V}, placa {P}, roubado. Sentido {M}."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "{0} modulando: passando por {L}, velocidade alta, transito moderado."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {1, "{1} na escuta. Posicionado em {M}, aguardo o alvo."},
               {2, "{2} interceptou o alvo em {M}. Suspeito rendido."},
               {0, "QSL, {2}. Chegando ao local para auxiliar."} } },
        { 3, { {0, "Atencao Copom, {0} em perseguicao a {V}. Ocupantes possivelmente armados."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "Suspeito jogou um objeto pela janela. Sigo a 50 metros."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {1, "{1} QAP. Subindo por {M} para cortar o alvo."},
               {0, "Alvo capotou em {M}. Condutor ferido, solicito resgate."},
               {5, "{0}, resgate acionado, ETA 4 minutos. Isole o local."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Veiculo do alvo soltando fumaca. Pode estar com problema no motor."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {2, "{2} QSL. Cuidado com o transito, {0}."},
               {0, "Alvo parou em {M}. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca resgate e transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. Seguindo {V}, placa {P}, roubado. Sentido {M}."},
               {5, "Copom QSL. Unidades da regiao, {0} em acompanhamento. Canal livre."},
               {0, "{0} modulando: passando por {L}, velocidade alta, transito moderado."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis. Sem tiro em via movimentada."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando acompanhamento. Retorne ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Alvo acelerou, passando de 130 por hora. Sentido {M}."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {2, "{2} assume o cerco pelo lado oposto, {0}."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando acompanhamento. Retorne ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Suspeito ignorou a ordem de parada. {V}, fuga sentido {M}."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Alvo fez curva fechada em {L}. Perdi 2 segundos, recuperando."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "{1}, {2}, Copom. Interceptem o alvo em {M}. {0} segue modulando."},
               {2, "{2} posicionado. Aguardo sinal para fechar o cruzamento."},
               {2, "{2} interceptou o alvo em {M}. Suspeito rendido."},
               {0, "QSL, {2}. Chegando ao local para auxiliar."} } },
        { 3, { {0, "Copom, {0}. Fuga de abordagem em {L}. {V}, placa {P}, em alta velocidade."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Alvo reduziu em {M}. Atencao, pode tentar entrar numa viela."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} assume o cerco pelo lado oposto, {0}."},
               {0, "Alvo capotou em {M}. Condutor ferido, solicito resgate."},
               {5, "{0}, resgate acionado, ETA 4 minutos. Isole o local."} } },
        { 3, { {0, "Atencao Copom, {0} em perseguicao a {V}. Ocupantes possivelmente armados."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Alvo entrou em {M}, na contramao. Cuidado, unidades."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} QSL. Cuidado com o transito, {0}."},
               {3, "{0}, encerre a perseguicao. O risco para a populacao e alto demais."},
               {0, "QSL, comandante. Encerrando o acompanhamento."} } },
        { 3, { {0, "Copom, {0}. Seguindo {V}, placa {P}, roubado. Sentido {M}."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Alvo entrou em {M}, na contramao. Cuidado, unidades."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis. Sem tiro em via movimentada."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando acompanhamento. Retorne ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Seguindo {V}, placa {P}, roubado. Sentido {M}."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "Veiculo do alvo soltando fumaca. Pode estar com problema no motor."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} assume o cerco pelo lado oposto, {0}."},
               {2, "{2} interceptou o alvo em {M}. Suspeito rendido."},
               {0, "QSL, {2}. Chegando ao local para auxiliar."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "Copom QSL. Unidades da regiao, {0} em acompanhamento. Canal livre."},
               {0, "Veiculo do alvo soltando fumaca. Pode estar com problema no motor."},
               {0, "Preciso de reforco para cercar o alvo. Estou no limite da viatura."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} QSL. Cuidado com o transito, {0}."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando acompanhamento. Retorne ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "Alvo desviou de dois carros, quase colidiu. Mantenho distancia segura."},
               {0, "Preciso de reforco para cercar o alvo. Estou no limite da viatura."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {1, "{1} na escuta. Posicionado em {M}, aguardo o alvo."},
               {0, "Alvo parou em {M}. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca resgate e transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. {V} furou a abordagem em {L} e esta em fuga."},
               {5, "{0}, Copom QSL. Todas as unidades, perseguicao em andamento. Liberem o canal."},
               {0, "Alvo reduziu em {M}. Atencao, pode tentar entrar numa viela."},
               {0, "Peco apoio aereo e unidades para fechar {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {2, "{2} QSL. Cuidado com o transito, {0}."},
               {0, "Alvo bateu em {M}. Dois ocupantes fugindo a pe, aguardo apoio."},
               {1, "{1} no perimetro, {0}. Cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. Disparos vindos de {V} em {L}. Iniciando acompanhamento."},
               {5, "{0}, Copom na escuta. Passe cor, ocupantes e sentido a cada mudanca."},
               {0, "Veiculo do alvo soltando fumaca. Pode estar com problema no motor."},
               {0, "QAP, unidades da regiao. Preciso de cerco em {M}."},
               {5, "{1} e {2}, desloquem para apoiar {0}. Cada um por um lado."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis. Sem tiro em via movimentada."},
               {3, "{0}, encerre a perseguicao. O risco para a populacao e alto demais."},
               {0, "QSL, comandante. Encerrando o acompanhamento."} } },
        { 3, { {0, "Atencao Copom, {0} em perseguicao a {V}. Ocupantes possivelmente armados."},
               {5, "Copom ciente, {0}. Mantenha as modulacoes a cada cruzamento."},
               {0, "Veiculo do alvo soltando fumaca. Pode estar com problema no motor."},
               {0, "Solicito apoio de unidades proximas. Alvo segue sentido {M}."},
               {5, "Copom aciona {1} e {2}. Fechem a saida de {M}."},
               {2, "{2} posicionado. Aguardo sinal para fechar o cruzamento."},
               {0, "Alvo bateu em {M}. Dois ocupantes fugindo a pe, aguardo apoio."},
               {1, "{1} no perimetro, {0}. Cercando o quarteirao."} } },
        { 1, { {0, "Copom, {0}. Consulta de placa {P}, {V}, abordado em {L}."},
               {5, "{0}, Copom. Placa {P} sem restricao. Veiculo regular, documentacao em dia."},
               {0, "QSL, Copom. Liberando o condutor."},
               {5, "Copom QSL. Bom servico."} } },
        { 2, { {0, "Copom, {0}. Consulta de placa {P}, {V}, abordado em {L}."},
               {5, "{0}, Copom. Placa {P} consta como roubada. Aborde com cautela e aguarde apoio."},
               {0, "QSL, Copom. Solicito apoio em {L}. Nao aborde ainda."},
               {1, "{1} QAP. Chego em 2 minutos, {0}."},
               {5, "Copom QSL. {1} em apoio a {0}."} } },
        { 1, { {0, "Copom, {0}. Consulta de placa {P}, {V}, abordado em {L}."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "QSL. Vou conduzir o veiculo para a delegacia."},
               {5, "Copom QSL. Siga o procedimento e registre o boletim."} } },
        { 2, { {0, "Copom, {0}. Consulta de placa {P}, {V}, abordado em {L}."},
               {5, "{0}, Copom. Condutor com mandado de prisao em aberto. Proceda com cautela."},
               {0, "QSL. Solicito apoio para a conducao."},
               {1, "{1} QSL. Estou a caminho, {0}."},
               {0, "Apoio no local. Suspeito algemado, sem resistencia."} } },
        { 1, { {0, "Copom, {0}. Consulta de placa {P}, {V}, abordado em {L}."},
               {5, "{0}, Copom. Licenciamento do veiculo atrasado e CNH vencida."},
               {0, "QSL. Vou aplicar a multa e liberar o veiculo."},
               {5, "Copom QSL. Registre a infracao."} } },
        { 1, { {0, "Copom, {0}. Preciso checar a placa {P}. {V} parado em {L}."},
               {5, "{0}, Copom. Placa {P} sem restricao. Veiculo regular, documentacao em dia."},
               {0, "QSL, Copom. Liberando o condutor."},
               {5, "Copom QSL. Bom servico."} } },
        { 2, { {0, "Copom, {0}. Preciso checar a placa {P}. {V} parado em {L}."},
               {5, "{0}, Copom. Placa {P} consta como roubada. Aborde com cautela e aguarde apoio."},
               {0, "QSL, Copom. Solicito apoio em {L}. Nao aborde ainda."},
               {1, "{1} QAP. Chego em 2 minutos, {0}."},
               {5, "Copom QSL. {1} em apoio a {0}."} } },
        { 1, { {0, "Copom, {0}. Preciso checar a placa {P}. {V} parado em {L}."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "QSL. Vou conduzir o veiculo para a delegacia."},
               {5, "Copom QSL. Siga o procedimento e registre o boletim."} } },
        { 2, { {0, "Copom, {0}. Preciso checar a placa {P}. {V} parado em {L}."},
               {5, "{0}, Copom. Condutor com mandado de prisao em aberto. Proceda com cautela."},
               {0, "QSL. Solicito apoio para a conducao."},
               {1, "{1} QSL. Estou a caminho, {0}."},
               {0, "Apoio no local. Suspeito algemado, sem resistencia."} } },
        { 1, { {0, "Copom, {0}. Preciso checar a placa {P}. {V} parado em {L}."},
               {5, "{0}, Copom. Licenciamento do veiculo atrasado e CNH vencida."},
               {0, "QSL. Vou aplicar a multa e liberar o veiculo."},
               {5, "Copom QSL. Registre a infracao."} } },
        { 1, { {0, "Copom, {0}. Solicito consulta da placa {P}, veiculo suspeito em {L}."},
               {5, "{0}, Copom. Placa {P} sem restricao. Veiculo regular, documentacao em dia."},
               {0, "QSL, Copom. Liberando o condutor."},
               {5, "Copom QSL. Bom servico."} } },
        { 2, { {0, "Copom, {0}. Solicito consulta da placa {P}, veiculo suspeito em {L}."},
               {5, "{0}, Copom. Placa {P} consta como roubada. Aborde com cautela e aguarde apoio."},
               {0, "QSL, Copom. Solicito apoio em {L}. Nao aborde ainda."},
               {1, "{1} QAP. Chego em 2 minutos, {0}."},
               {5, "Copom QSL. {1} em apoio a {0}."} } },
        { 1, { {0, "Copom, {0}. Solicito consulta da placa {P}, veiculo suspeito em {L}."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "QSL. Vou conduzir o veiculo para a delegacia."},
               {5, "Copom QSL. Siga o procedimento e registre o boletim."} } },
        { 2, { {0, "Copom, {0}. Solicito consulta da placa {P}, veiculo suspeito em {L}."},
               {5, "{0}, Copom. Condutor com mandado de prisao em aberto. Proceda com cautela."},
               {0, "QSL. Solicito apoio para a conducao."},
               {1, "{1} QSL. Estou a caminho, {0}."},
               {0, "Apoio no local. Suspeito algemado, sem resistencia."} } },
        { 1, { {0, "Copom, {0}. Solicito consulta da placa {P}, veiculo suspeito em {L}."},
               {5, "{0}, Copom. Licenciamento do veiculo atrasado e CNH vencida."},
               {0, "QSL. Vou aplicar a multa e liberar o veiculo."},
               {5, "Copom QSL. Registre a infracao."} } },
        { 1, { {0, "Copom, {0}. Verifique a placa {P}, {V}, estacionado em {L}."},
               {5, "{0}, Copom. Placa {P} sem restricao. Veiculo regular, documentacao em dia."},
               {0, "QSL, Copom. Liberando o condutor."},
               {5, "Copom QSL. Bom servico."} } },
        { 2, { {0, "Copom, {0}. Verifique a placa {P}, {V}, estacionado em {L}."},
               {5, "{0}, Copom. Placa {P} consta como roubada. Aborde com cautela e aguarde apoio."},
               {0, "QSL, Copom. Solicito apoio em {L}. Nao aborde ainda."},
               {1, "{1} QAP. Chego em 2 minutos, {0}."},
               {5, "Copom QSL. {1} em apoio a {0}."} } },
        { 1, { {0, "Copom, {0}. Verifique a placa {P}, {V}, estacionado em {L}."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "QSL. Vou conduzir o veiculo para a delegacia."},
               {5, "Copom QSL. Siga o procedimento e registre o boletim."} } },
        { 2, { {0, "Copom, {0}. Verifique a placa {P}, {V}, estacionado em {L}."},
               {5, "{0}, Copom. Condutor com mandado de prisao em aberto. Proceda com cautela."},
               {0, "QSL. Solicito apoio para a conducao."},
               {1, "{1} QSL. Estou a caminho, {0}."},
               {0, "Apoio no local. Suspeito algemado, sem resistencia."} } },
        { 1, { {0, "Copom, {0}. Verifique a placa {P}, {V}, estacionado em {L}."},
               {5, "{0}, Copom. Licenciamento do veiculo atrasado e CNH vencida."},
               {0, "QSL. Vou aplicar a multa e liberar o veiculo."},
               {5, "Copom QSL. Registre a infracao."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL. ETA 2 minutos."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Solicito reforco em {L}. Suspeito escondido numa residencia."},
               {5, "Copom aciona {1} para apoio a {0} em {L}."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Solicito reforco em {L}. Suspeito escondido numa residencia."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Suspeito armado resistindo a abordagem."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QSL. ETA 2 minutos."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Briga generalizada, varias pessoas feridas."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Reforco em {L}. Aglomeracao hostil se formando em volta da viatura."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Solicito apoio em {L}. Quatro ocupantes e um deles esta nervoso."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL. ETA 2 minutos."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Solicito apoio em {L}. Quatro ocupantes e um deles esta nervoso."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Solicito apoio em {L}. Quatro ocupantes e um deles esta nervoso."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Solicito apoio em {L}. Quatro ocupantes e um deles esta nervoso."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL. ETA 2 minutos."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Briga generalizada, varias pessoas feridas."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Reforco em {L}. Aglomeracao hostil se formando em volta da viatura."},
               {5, "Copom aciona {1} para apoio a {0} em {L}."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Briga generalizada, varias pessoas feridas."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Briga generalizada, varias pessoas feridas."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Solicito reforco em {L}. Suspeito escondido numa residencia."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QSL. ETA 2 minutos."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "Copom aciona {1} para apoio a {0} em {L}."},
               {1, "{1} QSL. ETA 2 minutos."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Reforco em {L}. Aglomeracao hostil se formando em volta da viatura."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Solicito reforco em {L}. Suspeito escondido numa residencia."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL. ETA 2 minutos."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Reforco em {L}. Aglomeracao hostil se formando em volta da viatura."},
               {5, "Copom aciona {1} para apoio a {0} em {L}."},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "Copom aciona {1} para apoio a {0} em {L}."},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Suspeito armado resistindo a abordagem."},
               {5, "Copom aciona {1} para apoio a {0} em {L}."},
               {1, "{1} QSL. ETA 2 minutos."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Solicito apoio em {L}. Quatro ocupantes e um deles esta nervoso."},
               {5, "Copom aciona {1} para apoio a {0} em {L}."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Solicito reforco em {L}. Suspeito escondido numa residencia."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Briga generalizada, varias pessoas feridas."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },
        { 2, { {0, "Copom, {0}. Solicito reforco em {L}. Suspeito escondido numa residencia."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Preciso de apoio em {L}. Suspeito armado resistindo a abordagem."},
               {5, "Copom aciona {1} para apoio a {0} em {L}."},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} chegou. Assumo a cobertura enquanto voce faz a abordagem."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Solicito apoio em {L}. Quatro ocupantes e um deles esta nervoso."},
               {5, "{1}, Copom. Desloque para {L} e apoie {0}. Qual a sua ETA?"},
               {1, "{1} QAP. Estou a duas quadras, chego em 1 minuto."},
               {0, "Sigo conversando com o suspeito. Aguardo reforco."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Situacao controlada, Copom. Suspeitos conduzidos."} } },
        { 2, { {0, "Copom, {0}. Solicito apoio em {L}. Quatro ocupantes e um deles esta nervoso."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "Mantenho a posicao. Sem agressao nova ate o momento."},
               {1, "{1} no apoio. Posicionado atras da viatura."},
               {0, "Sem feridos. Encerrando a ocorrencia, Copom."},
               {1, "{1} segue com voce ate a delegacia, {0}."} } },
        { 2, { {0, "Copom, {0}. Apoio urgente em {L}. Policial agredido durante a abordagem."},
               {5, "{1}, voce esta mais proximo. Apoie {0} em {L}, prioridade alta."},
               {1, "{1} QSL, Copom. Chego em 3 minutos pela via principal."},
               {0, "{0} informa: situacao ainda tensa, aguardo o apoio sem iniciar a revista."},
               {1, "{1} no local, {0}. Cobrindo pela direita."},
               {0, "Tudo resolvido, Copom. Agradeco o apoio, {1}."},
               {5, "Copom QSL. Pode liberar a ocorrencia."} } },

        // ---- V130: +500 conversas (blitz, cerco, patrulhamento, cafe, apoio, perseguicao, transito, roubo...) ----
        { 2, { {3, "Atencao unidades, hoje a noite teremos blitz conjunta. Escalem as viaturas para {L}."},
               {0, "{0} QSL, comandante. Estarei la as 20h."},
               {1, "{1} QSL. Levo os cones e o bafometro."},
               {3, "Quero fiscalizacao rigorosa, mas educada. Sem excessos."} } },
        { 1, { {0, "Copom, {0}. Blitz em {L} concluida. Doze veiculos abordados, dois autuados."},
               {5, "{0}, Copom QSL. Desloque para {M}, chamado de perturbacao."},
               {0, "QSL. Seguindo para {M}."} } },
        { 2, { {0, "{1}, a blitz de {L} esta parada. Muitos motoristas reclamando da fila."},
               {1, "{0}, oriente com calma. Se precisar, libere uma faixa."},
               {0, "QSL. Liberei a faixa da direita, transito fluindo."} } },
        { 2, { {0, "Copom, {0}. Motorista fugiu da blitz em {L}. {V}, placa {P}."},
               {5, "Todas as unidades, veiculo fugiu de blitz em {L}. {V}, sentido {M}."},
               {1, "{1} QAP. Vou procurar pela avenida."},
               {1, "Localizado, parado em {M}. Motorista sem CNH."},
               {0, "QSL, {1}. Aguardo na blitz."} } },
        { 1, { {4, "{0}, a Corregedoria vai passar na sua blitz em {L} para acompanhar o procedimento."},
               {0, "QSL, Corregedoria. Estamos seguindo o protocolo."},
               {4, "Observando. Tudo conforme ate agora. Parabens."} } },
        { 2, { {0, "{1}, a blitz esta rendendo. Apreendemos um carro com documentacao falsa."},
               {1, "Boa, {0}. Chego ai para ajudar na conducao."} } },
        { 1, { {0, "Copom, {0}. Solicito guincho para a blitz em {L}. Veiculo irregular recolhido."},
               {5, "{0}, Copom QSL. Guincho acionado, ETA 12 minutos."},
               {0, "QSL. Aguardando no local."} } },
        { 1, { {3, "{0}, como esta a blitz de {L}?"},
               {0, "Comandante, tudo tranquilo. Alguns autuados, nenhum problema."},
               {3, "Perfeito. Mantenham ate as 2h da manha."} } },
        { 2, { {0, "{1}, voce tem mais cones na viatura? Faltou um aqui na blitz."},
               {1, "Tenho sim, {0}. Levo agora."},
               {0, "Valeu."} } },
        { 2, { {5, "Todas as unidades, Copom. Alerta de motoristas embriagados fugindo de blitz em {L}."},
               {0, "{0} QAP. Estou na regiao, vou observar."},
               {1, "{1} tambem. Fico atento nas vias paralelas."} } },
        { 1, { {0, "Copom, {0}. Cerco montado em {L}. Aguardo autorizacao para a entrada."},
               {5, "{0}, Copom QSL. Aguarde o esquadrao tatico."},
               {0, "QSL. Perimetro mantido."} } },
        { 2, { {3, "O cerco ao quarteirao de {L} esta sob minha ordem. Ninguem sai da posicao."},
               {0, "{0} no lado {D}. Sem movimento."},
               {1, "{1} no lado {E}. Sem movimento."},
               {3, "Mantenham a calma e aguardem."} } },
        { 2, { {0, "{1}, preciso que voce feche a rua de {M} para o cerco em {L}."},
               {1, "QSL, {0}. Fechando agora."},
               {0, "Obrigado. Ninguem entra e ninguem sai."} } },
        { 2, { {5, "Todas as unidades, Copom. Cerco encerrado em {L}. Suspeito rendido."},
               {0, "{0} QSL. Liberando o perimetro."},
               {1, "{1} QSL. Voltando ao patrulhamento."} } },
        { 2, { {0, "Copom, {0}. Suspeito no telhado em {L}. Preciso de apoio aereo e cerco."},
               {5, "{0}, o helicoptero esta a 3 minutos. Cerco com {1}."},
               {1, "{1} QSL. Chego em 2 minutos e fecho o lado {E}."} } },
        { 2, { {1, "{0}, o cerco em {L} esta com um buraco no lado {D}. Alguem cobre?"},
               {0, "{0} cobre agora. Obrigado por avisar."} } },
        { 1, { {0, "Copom, {0}. Fim da ronda em {L}. Sem ocorrencias."},
               {5, "{0}, Copom QSL. Siga para {M}."} } },
        { 1, { {5, "{0}, Copom. O comandante pediu ronda reforcada em {L} hoje."},
               {0, "QSL, Copom. Vou passar por la a cada 20 minutos."} } },
        { 2, { {0, "{1}, vamos intercalar a patrulha? Voce cobre {L}, eu cubro {M}."},
               {1, "Fechado, {0}. Se algo ocorrer, o apoio e mutuo."} } },
        { 1, { {0, "Copom, {0}. Patrulhamento a pe iniciado em {L}. Contato com os comerciantes."},
               {5, "QSL, {0}. Bom trabalho, mantenha a comunicacao."} } },
        { 2, { {0, "{1}, vi moradores reclamando de rodeios em {L}. Pode dar uma passada?"},
               {1, "Passo la agora, {0}. Aviso se achar alguem."} } },
        { 1, { {0, "Copom, {0}. Patrulhamento escolar em {L} concluido. Entrada tranquila."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 1, { {5, "{0}, Copom. Cidadao reporta falta de policiamento em {L}. Pode reforcar?"},
               {0, "QSL. Ja estou a caminho."} } },
        { 2, { {0, "{1}, madrugada calma por aqui. E por ai?"},
               {1, "Tambem, {0}. So um morador reclamando do vizinho."},
               {0, "Melhor assim. Fico em {L}."} } },
        { 2, { {0, "{1}, sera que o cafe da base ja esta pronto?"},
               {1, "Pelo cheiro, ja, {0}. Mas o comandante tomou tudo."},
               {0, "Que injustica. Vamos na padaria entao."} } },
        { 2, { {0, "{1}, voce trouxe marmita hoje?"},
               {1, "Trouxe sim, {0}. Arroz, feijao e bife."},
               {0, "Que inveja. Eu vou de pastel."} } },
        { 2, { {0, "{1}, so tenho 5 minutos para o cafe. Alguem de olho no radio?"},
               {1, "Pode ir, {0}. Eu escuto."},
               {0, "Valeu, volto ja."} } },
        { 2, { {0, "{1}, o homem da padaria de {L} me deu um brinde. Bolo de cenoura!"},
               {1, "Guarda um pedaco para mim."},
               {0, "Ja guardei."} } },
        { 2, { {0, "{1}, o sono bateu forte. Madrugada puxada."},
               {1, "Toma um cafe forte, {0}. E fica de olho aberto."} } },
        { 2, { {0, "{1}, vou passar na lanchonete de {L}. Quer algo?"},
               {1, "Um suco de laranja e um pao na chapa."},
               {0, "Anotado."} } },
        { 2, { {5, "Unidades, Copom. O comandante autorizou pausa de 15 minutos para o cafe."},
               {0, "{0} QSL. Valeu, Copom."},
               {1, "{1} QSL."} } },
        { 2, { {0, "{1}, qual e o seu cafe preferido, com leite ou puro?"},
               {1, "Com leite, {0}. Puro me deixa agitado."} } },
        { 2, { {0, "{1}, a garrafa termica quebrou. Estou sem cafe."},
               {1, "Eu tenho uma sobra aqui, {0}. Passa na base."} } },
        { 2, { {0, "{1}, lembra do policial novo que errou o radio ontem?"},
               {1, "Lembro. Chamou o comandante de querido."},
               {0, "Rimos a tarde toda."} } },
        { 2, { {0, "{1}, noite fria hoje. Um chocolate quente cairia bem."},
               {1, "Com certeza, {0}. Quando tiver, me chama."} } },
        { 2, { {0, "{1}, voce viu o novo cardapio da padaria de {L}?"},
               {1, "Vi sim. O sanduiche natural e bom."},
               {0, "Amanha eu provo."} } },
        { 2, { {0, "{1}, cheguei na base e nao tem pao nem leite. O que houve?"},
               {1, "A turma da madrugada deu cabo de tudo, {0}."},
               {0, "Vou ter que ir ao mercado de {L}."} } },
        { 2, { {0, "{1}, preciso de apoio na abordagem aqui em {L}."},
               {1, "{0}, chego em 2 minutos."},
               {0, "QSL. Aguardo."} } },
        { 2, { {0, "{1}, estou com tres suspeitos aqui em {L}. Pode vir?"},
               {1, "A caminho, {0}. Nao aborde sozinho."},
               {1, "No local. Cubro o seu lado."} } },
        { 3, { {0, "Copom, {0}. Reforco para fechar rua em {L}, ocorrencia grande."},
               {5, "{1} e {2}, desloquem para ajudar {0} em {L}."},
               {1, "{1} QSL, a caminho."},
               {2, "{2} QSL, saindo de {M}."} } },
        { 2, { {1, "{0}, ouvi o seu pedido de apoio. Estou chegando por {M}."},
               {0, "Obrigado, {1}. Aguardo com o suspeito."} } },
        { 1, { {0, "Copom, {0}. O apoio ja chegou, pode cancelar a viatura extra."},
               {5, "{0}, Copom QSL. Cancelando."} } },
        { 2, { {3, "Bom dia, unidades. Aqui o comandante. Inicio de turno, revisem as viaturas e o radio."},
               {0, "{0} QSL, comandante. Bom dia."},
               {1, "{1} QSL. Viatura revisada."},
               {5, "Copom QSL, comandante. Turno iniciado."} } },
        { 0, { {3, "Copom, quero um boletim das ocorrencias da madrugada."},
               {5, "Comandante, 6 ocorrencias, nenhuma de grande porte. Relatorio em preparo."},
               {3, "Mande para minha sala."} } },
        { 1, { {3, "{0}, voce esta de patrulha em {L}. Alguma novidade no setor?"},
               {0, "Nada de anormal, comandante. Movimento calmo."},
               {3, "Ok. Fique atento, soube de aumento de furtos por ai."} } },
        { 2, { {3, "Todas as unidades, hoje e dia de inspecao de armamento. Passem pela base."},
               {0, "{0} QSL, comandante. Passo no intervalo."},
               {1, "{1} QSL. Vou depois do almoco."} } },
        { 1, { {3, "{0}, boa conducao na ocorrencia de {L}. Continue assim."},
               {0, "Obrigado, comandante. Equipe unida."} } },
        { 2, { {3, "Atencao, o governador visitara a cidade. Reforcem o patrulhamento em {L}."},
               {5, "Copom QSL, comandante. Todas as unidades, reforcem {L}."},
               {0, "{0} QSL. Indo para {L}."},
               {1, "{1} QSL. Cobrindo {M}."} } },
        { 1, { {3, "{0}, passe na base. Preciso falar sobre a escala do proximo mes."},
               {0, "QSL, comandante. Chego em 10 minutos."} } },
        { 2, { {3, "Fim de turno, unidades. Obrigado pelo trabalho de hoje."},
               {0, "{0} QSL, comandante. Bom descanso."},
               {1, "{1} QSL. Ate amanha."},
               {5, "Copom QSL. Turno encerrado."} } },
        { 1, { {3, "Atencao todas as unidades. Tolerancia zero com abordagem fora do protocolo."},
               {0, "{0} QSL, comandante."},
               {4, "Corregedoria apoia a orientacao. Seguiremos fiscalizando."} } },
        { 2, { {3, "{0} e {1}, bom trabalho na perseguicao de ontem. Voces serao reconhecidos."},
               {0, "{0} agradece, comandante."},
               {1, "{1} agradece. Foi trabalho de equipe."} } },
        { 1, { {4, "{0}, a Corregedoria encerrou a apuracao do seu caso. Nenhuma irregularidade."},
               {0, "Obrigado, Corregedoria. Fico aliviado."},
               {4, "Bom servico."} } },
        { 2, { {4, "Todas as unidades, Corregedoria. Revisao do manual de abordagem esta disponivel na base."},
               {0, "{0} QSL. Vou ler no intervalo."},
               {1, "{1} QSL."} } },
        { 1, { {4, "{0}, a Corregedoria viu seu cuidado com o suspeito na ocorrencia. Muito bem."},
               {0, "Obrigado. Sempre seguimos o procedimento."} } },
        { 1, { {4, "{0}, qual foi o motivo da abordagem em {L} ontem a noite?"},
               {0, "Veiculo suspeito com ocupantes nervosos, Corregedoria. Esta no relatorio."},
               {4, "Entendido. Vou conferir. Obrigado."} } },
        { 1, { {4, "Atencao, Corregedoria na area. Lembrem de comunicar toda ocorrencia ao Copom."},
               {5, "Copom QSL. Obrigado, Corregedoria."},
               {0, "{0} QSL."} } },
        { 1, { {4, "{0}, apresente seu equipamento para conferencia na base."},
               {0, "QSL, Corregedoria. Passo agora."} } },
        { 2, { {5, "Todas as unidades, Copom. Teste de alarme: ignorem as mensagens de teste ate as 15h."},
               {0, "{0} QSL, Copom."},
               {1, "{1} QSL."} } },
        { 1, { {5, "{0}, Copom. Fim de turno para voce. Passe o relatorio e a viatura."},
               {0, "QSL, Copom. Indo para a base."} } },
        { 2, { {5, "Unidades, Copom. Atualizacao: queda de energia em {L}. Atencao ao transito sem semaforo."},
               {0, "{0} QSL. Passo por la e organizo o fluxo."},
               {1, "{1} QSL. Cubro {M}."} } },
        { 1, { {5, "{0}, Copom. Preciso confirmar a sua localizacao. Informe o QTH."},
               {0, "Copom, {0}. Estou em {L}, sentido {M}."},
               {5, "Copom QSL. Obrigado."} } },
        { 2, { {5, "Atencao unidades, Copom. Reforcem a atencao: alerta de fuga de preso na regiao de {L}."},
               {0, "{0} QAP. Vou procurar na area."},
               {1, "{1} QAP. Fecho a saida de {M}."} } },
        { 1, { {5, "{0}, Copom. Reporte sobre a abordagem em {L}. Ha pendencia no registro."},
               {0, "Copom, {0}. Falta anexar a lista de documentos. Envio agora."},
               {5, "QSL. Obrigado."} } },
        { 1, { {0, "Copom, {0}. Radio com ruido. Poderia repetir o ultimo chamado?"},
               {5, "{0}, Copom. Repito: ocorrencia em {L}. Esta livre?"},
               {0, "Livre. Estou indo."} } },
        { 2, { {5, "Unidades, Copom. Mudanca de frequencia em 5 minutos. Aguardem instrucoes."},
               {0, "{0} QSL, Copom."},
               {1, "{1} QSL, na escuta."} } },
        { 1, { {5, "{0}, Copom. Cidadao agradece o atendimento em {L}. Parabens."},
               {0, "Obrigado, Copom. Fico feliz em ajudar."} } },
        { 1, { {5, "{0}, Copom. Ha uma viatura sem identificacao na area de {L}. Reporte se avistar."},
               {0, "QSL. Atento por aqui, Copom."} } },
        { 2, { {0, "{1}, passei por {L} e a pista esta escorregadia. Cuidado."},
               {1, "Valeu, {0}. Vou devagar por la."} } },
        { 2, { {0, "{1}, vi um {V} suspeito parado em {L}. Voce passou por aqui?"},
               {1, "Nao vi, {0}. Vou verificar a placa. Qual era?"},
               {0, "Placa {P}. Passo a consulta ao Copom."} } },
        { 2, { {1, "{0}, que cheiro de queimado e esse por ai?"},
               {0, "Alguem esta queimando lixo em {L}, {1}. Vou orientar."} } },
        { 2, { {0, "{1}, o chamado de {L} foi falso alarme. Alguem testando o sistema."},
               {1, "Entendido, {0}. Vou conferir se houve outro por perto."} } },
        { 2, { {0, "{1}, jogo acabou e o transito esta complicado em {L}."},
               {1, "QSL, {0}. Estou indo ajudar no fluxo."} } },
        { 2, { {0, "{1}, preciso de gelo para o cafe gelado. Tem na sua viatura?"},
               {1, "So tenho agua, {0}. Passa na padaria."} } },
        { 2, { {0, "{1}, tem {V} estacionado em local proibido em {L}. Pode multar?"},
               {1, "Passo la, {0}. Se estiver, eu aplico."} } },
        { 2, { {0, "{1}, o comandante falou que vai ter sorteio de folga na semana que vem."},
               {1, "Serio, {0}? Ja estou torcendo."} } },
        { 3, { {0, "{1}, escuta so: viatura {2} esta com sirene falhando. Avisem a oficina."},
               {1, "Vou passar o recado, {0}."} } },
        { 1, { {3, "Copom, mande uma unidade verificar a iluminacao em {L}. Moradores reclamaram."},
               {5, "Comandante, {0} disponivel. Enviando."},
               {0, "{0} QSL. Indo para {L}."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {2, "{2}: motociclista sem capacete tentou fugir, mas parou na abordagem."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Vou montar uma blitz na saida de {L}. Pode liberar apoio?"},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Carro com placa adulterada. Solicito consulta ao Copom."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Vou montar uma blitz na saida de {L}. Pode liberar apoio?"},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Vou montar uma blitz na saida de {L}. Pode liberar apoio?"},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Veiculo roubado identificado na fila da blitz! Mantenham posicao."},
               {1, "{1} QSL. Cubro a saida, {0}."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Veiculo com documentacao irregular. Vou recolher para o patio."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Veiculo roubado identificado na fila da blitz! Mantenham posicao."},
               {1, "{1} QSL. Cubro a saida, {0}."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: arma sem registro no porta-luvas. Conduzindo o motorista."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Carro com placa adulterada. Solicito consulta ao Copom."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Carro com placa adulterada. Solicito consulta ao Copom."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Veiculo roubado identificado na fila da blitz! Mantenham posicao."},
               {1, "{1} QSL. Cubro a saida, {0}."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Vou montar uma blitz na saida de {L}. Pode liberar apoio?"},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: arma sem registro no porta-luvas. Conduzindo o motorista."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Veiculo com documentacao irregular. Vou recolher para o patio."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Vou montar uma blitz na saida de {L}. Pode liberar apoio?"},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Veiculo roubado identificado na fila da blitz! Mantenham posicao."},
               {1, "{1} QSL. Cubro a saida, {0}."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: arma sem registro no porta-luvas. Conduzindo o motorista."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Veiculo roubado identificado na fila da blitz! Mantenham posicao."},
               {1, "{1} QSL. Cubro a saida, {0}."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Carro com placa adulterada. Solicito consulta ao Copom."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Vou montar uma blitz na saida de {L}. Pode liberar apoio?"},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: arma sem registro no porta-luvas. Conduzindo o motorista."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: arma sem registro no porta-luvas. Conduzindo o motorista."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Veiculo roubado identificado na fila da blitz! Mantenham posicao."},
               {1, "{1} QSL. Cubro a saida, {0}."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {2, "{2}: motociclista sem capacete tentou fugir, mas parou na abordagem."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: arma sem registro no porta-luvas. Conduzindo o motorista."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Veiculo com documentacao irregular. Vou recolher para o patio."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Veiculo roubado identificado na fila da blitz! Mantenham posicao."},
               {1, "{1} QSL. Cubro a saida, {0}."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Blitz de rotina em {L}, sentido {M}. Solicito reforco."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {1, "{1}: arma sem registro no porta-luvas. Conduzindo o motorista."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Vou montar uma blitz na saida de {L}. Pode liberar apoio?"},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Carro com placa adulterada. Solicito consulta ao Copom."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Carro com placa adulterada. Solicito consulta ao Copom."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Veiculo roubado identificado na fila da blitz! Mantenham posicao."},
               {1, "{1} QSL. Cubro a saida, {0}."},
               {0, "Blitz encerrada em {L}. Balanco: varios veiculos abordados e multas aplicadas."},
               {5, "{0}, Copom QSL. Registre o relatorio e retorne a patrulha."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {2, "{2}: motociclista sem capacete tentou fugir, mas parou na abordagem."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: motorista recusou o bafometro. Procedimento de conducao iniciado."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Vou montar uma blitz na saida de {L}. Pode liberar apoio?"},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {1, "{1}: bafometro positivo num condutor. Conduzindo para a delegacia."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Blitz noturna em {L}. Solicito unidades com bafometro."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {1, "{1} QSL. Levo o bafometro, chego em 2 minutos."},
               {0, "Blitz montada em {L}. Sinalizacao em ordem, iniciando abordagens."},
               {0, "Carro com placa adulterada. Solicito consulta ao Copom."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "Encerrando em {L}. Resultado: dois conduzidos e um veiculo apreendido."},
               {5, "Copom QSL. Parabens pelo trabalho."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Carro com placa adulterada. Solicito consulta ao Copom."},
               {5, "{0}, Copom. Placa {P} nao confere com o modelo. Possivel clonagem."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Operacao de fiscalizacao em {L}. Preciso de unidades para a via."},
               {5, "Copom autoriza a blitz em {L}. {1} e {2} em apoio a {0}."},
               {1, "{1} QSL, Copom. Chegando em 3 minutos com os cones."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {0, "Primeiro condutor com CNH vencida. Aplicando a multa."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom na escuta. Apoio de {1} e {2} a caminho de {L}."},
               {2, "{2} QAP. Posiciono a viatura adiante para travar quem fugir."},
               {0, "Pista parcialmente interditada. Transito fluindo devagar."},
               {1, "{1}: arma sem registro no porta-luvas. Conduzindo o motorista."},
               {0, "Fim da blitz. Liberando a pista, Copom."},
               {5, "Copom QSL. Obrigado pelo apoio, unidades."} } },
        { 3, { {0, "Copom, {0}. Iniciando blitz em {L}. Peco 2 unidades de apoio."},
               {5, "{0}, Copom QSL. {1} e {2}, desloquem para a blitz de {0} em {L}."},
               {2, "{2} QSL. Fico na retaguarda sinalizando a pista."},
               {0, "Cones e giroflex posicionados. Iniciando a fiscalizacao."},
               {0, "Veiculo com documentacao irregular. Vou recolher para o patio."},
               {3, "Boa blitz, {0}. Quero o relatorio completo hoje."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {3, "Atencao unidades, aqui o comandante. Cerco total em {L}. Suspeitos nao podem sair."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {2, "{2}: helicoptero sobrevoando. Sem visual do suspeito por enquanto."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {2, "{2}: helicoptero sobrevoando. Sem visual do suspeito por enquanto."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {2, "{2}: helicoptero sobrevoando. Sem visual do suspeito por enquanto."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {2, "{2}: helicoptero sobrevoando. Sem visual do suspeito por enquanto."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {3, "Atencao unidades, aqui o comandante. Cerco total em {L}. Suspeitos nao podem sair."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {3, "Atencao unidades, aqui o comandante. Cerco total em {L}. Suspeitos nao podem sair."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {3, "Atencao unidades, aqui o comandante. Cerco total em {L}. Suspeitos nao podem sair."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {2, "{2}: helicoptero sobrevoando. Sem visual do suspeito por enquanto."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {3, "Atencao unidades, aqui o comandante. Cerco total em {L}. Suspeitos nao podem sair."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {3, "Atencao unidades, aqui o comandante. Cerco total em {L}. Suspeitos nao podem sair."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {3, "Atencao unidades, aqui o comandante. Cerco total em {L}. Suspeitos nao podem sair."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {3, "Atencao: nao disparem sem ordem. Tentem a negociacao primeiro."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {3, "Atencao unidades, aqui o comandante. Cerco total em {L}. Suspeitos nao podem sair."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {0, "Suspeito apareceu na janela e voltou. Sigo observando."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {3, "Cerco mantido. Aguardem o esquadrao tatico."},
               {0, "QSL, comandante. Aguardando."} } },
        { 3, { {0, "Copom, {0}. Suspeito saltou o muro em {L}. Preciso de cerco no quarteirao."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {0, "Entrada realizada. Imovel vazio, suspeito fugiu antes."},
               {3, "Entendido. Mantenham o perimetro por mais 10 minutos."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {0, "{0} em posicao no lado {D}. Sem movimento."},
               {1, "{1} posicionado no lado {E}. Cobrindo a saida."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {2, "{2}: helicoptero sobrevoando. Sem visual do suspeito por enquanto."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {2, "{2}: helicoptero sobrevoando. Sem visual do suspeito por enquanto."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {0, "Copom, {0}. Suspeito escondido numa casa em {L}. Solicito unidades para o cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {5, "Unidades da regiao, Copom. Fuga de criminosos a pe em {L}. Fechem o perimetro."},
               {3, "{0} no lado {D}, {1} no lado {E}. {2}, cubra a entrada. Ninguem entra sem ordem."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {1, "{1}: vi uma sombra na janela. Aguardando ordem."},
               {1, "{1}: suspeito tentou fugir pelos fundos. Contido."},
               {0, "QSL, {1}. Cerco encerrado."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {0, "{0} fechando o lado {D}. {1}, assume o lado {E}. {2}, retaguarda."},
               {1, "{1} em posicao no lado {E}. Sem contato visual."},
               {2, "{2} na retaguarda. Tenho visual da entrada principal."},
               {0, "Ouvi barulho no segundo andar. Mantenham a posicao."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 3, { {5, "Todas as unidades, Copom. Suspeito armado entrou num predio em {L}. Preciso de cerco."},
               {5, "{0} cobre o lado {D}, {1} o lado {E}. {2}, fique com a retaguarda."},
               {2, "{2} em posicao na retaguarda. Tudo calmo."},
               {0, "{0} no lado {D}. Cobrindo as janelas."},
               {5, "Copom informa: moradores evacuados. Area livre de civis."},
               {0, "Suspeito se rendeu. Saindo com as maos na cabeca."},
               {5, "Copom QSL. Peca o transporte e finalize o relatorio."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Reforcem a atencao no horario de saida das escolas."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Reforcem a atencao no horario de saida das escolas."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} em patrulha por {L}. Sem alteracoes."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} QSL. Passando por {M} agora."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} em ronda a pe em {L}. Comerciantes tranquilos."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Avise se avistar o {V} de placa {P}, alerta de furto."},
               {1, "{1} QSL. Passando por {M} agora."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Atencao para furtos de veiculos na regiao nas ultimas horas."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Avise se avistar o {V} de placa {P}, alerta de furto."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Reforcem a atencao no horario de saida das escolas."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Avise se avistar o {V} de placa {P}, alerta de furto."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Atencao para furtos de veiculos na regiao nas ultimas horas."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0} em patrulha por {L}. Sem alteracoes."},
               {5, "Copom QSL. Reforcem a atencao no horario de saida das escolas."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} QSL. Passando por {M} agora."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} em ronda a pe em {L}. Comerciantes tranquilos."},
               {5, "Copom QSL. Atencao para furtos de veiculos na regiao nas ultimas horas."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0} em ronda a pe em {L}. Comerciantes tranquilos."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} QSL. Passando por {M} agora."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Reforcem a atencao no horario de saida das escolas."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Reforcem a atencao no horario de saida das escolas."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} em ronda a pe em {L}. Comerciantes tranquilos."},
               {5, "Copom QSL. Atencao para furtos de veiculos na regiao nas ultimas horas."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Avise se avistar o {V} de placa {P}, alerta de furto."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} em patrulha por {L}. Sem alteracoes."},
               {5, "Copom QSL. Atencao para furtos de veiculos na regiao nas ultimas horas."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Avise se avistar o {V} de placa {P}, alerta de furto."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} em patrulha por {L}. Sem alteracoes."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Avise se avistar o {V} de placa {P}, alerta de furto."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} QAP. Cobrindo {M}, qualquer alteracao eu informo."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} em patrulha por {L}. Sem alteracoes."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Avise se avistar o {V} de placa {P}, alerta de furto."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0} em ronda a pe em {L}. Comerciantes tranquilos."},
               {5, "Copom QSL. Avise se avistar o {V} de placa {P}, alerta de furto."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} no setor de {L}. Movimento suspeito, sem acao por enquanto."},
               {5, "Copom QSL. Reforcem a atencao no horario de saida das escolas."},
               {1, "{1} QSL. Passando por {M} agora."},
               {0, "QSL, Copom. Seguimos em patrulha."} } },
        { 2, { {5, "{0}, Copom. Status da patrulha, favor informar."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Mantenha a patrulha e informe qualquer alteracao."},
               {1, "{1} QSL. Passando por {M} agora."},
               {0, "Positivo. Reforco a atencao no setor."} } },
        { 2, { {5, "{0}, Copom. Qual a sua situacao e setor de patrulha?"},
               {0, "{0} circulando em {L}. Movimento calmo."},
               {5, "Copom QSL. Passe tambem por {M} no seu trajeto."},
               {1, "{1} tambem em patrulha por perto. Estou na escuta."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {5, "Todas as unidades, Copom. Confirmem setor e situacao."},
               {0, "{0}, setor {L}, transito normal e sem ocorrencias."},
               {5, "Copom QSL. Atencao para furtos de veiculos na regiao nas ultimas horas."},
               {1, "{1} cobrindo a regiao. Qualquer coisa me chamem."},
               {0, "Entendido. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Iniciando o patrulhamento de {L}."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} no setor vizinho. Se precisar de apoio, estou perto."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Iniciando o patrulhamento de {L}."},
               {5, "{0}, Copom na escuta. Qualquer anormalidade, informe."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Chegando em {L} para ronda preventiva."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Assumindo o setor de {L}."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Iniciando o patrulhamento de {L}."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Chegando em {L} para ronda preventiva."},
               {5, "{0}, Copom na escuta. Qualquer anormalidade, informe."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Chegando em {L} para ronda preventiva."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} no setor vizinho. Se precisar de apoio, estou perto."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "{0}, Copom na escuta. Qualquer anormalidade, informe."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Chegando em {L} para ronda preventiva."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} no setor vizinho. Se precisar de apoio, estou perto."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Iniciando o patrulhamento de {L}."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} no setor vizinho. Se precisar de apoio, estou perto."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Iniciando o patrulhamento de {L}."},
               {5, "{0}, Copom na escuta. Qualquer anormalidade, informe."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Assumindo o setor de {L}."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} no setor vizinho. Se precisar de apoio, estou perto."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Iniciando o patrulhamento de {L}."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Iniciando o patrulhamento de {L}."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Assumindo o setor de {L}."},
               {5, "{0}, Copom na escuta. Qualquer anormalidade, informe."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Assumindo o setor de {L}."},
               {5, "{0}, Copom na escuta. Qualquer anormalidade, informe."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Assumindo o setor de {L}."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Chegando em {L} para ronda preventiva."},
               {5, "{0}, Copom na escuta. Qualquer anormalidade, informe."},
               {1, "{1} no setor vizinho. Se precisar de apoio, estou perto."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Assumindo o setor de {L}."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "{0}, Copom na escuta. Qualquer anormalidade, informe."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "Copom, {0}. Assumindo o setor de {L}."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} no setor vizinho. Se precisar de apoio, estou perto."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Em patrulha a pe em {L}, contato com a comunidade."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "QSL. Seguindo a ronda."} } },
        { 2, { {0, "Copom, {0}. Iniciando o patrulhamento de {L}."},
               {5, "{0}, Copom QSL. Bom servico no setor."},
               {1, "{1} na escuta. Passo por {L} mais tarde."},
               {0, "Obrigado, {1}. Qualquer coisa eu aviso."} } },
        { 2, { {0, "Copom, {0}. Chegando em {L} para ronda preventiva."},
               {5, "Copom QSL. Mantenha a atencao nas esquinas."},
               {1, "{1} QAP. Patrulhando {M}. Abrimos o cerco se precisar."},
               {0, "Positivo. Boa patrulha para voce tambem."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "A fila esta grande, mas vale a pena."},
               {1, "O pior e que o cafe da base parece agua de lavar louca."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, o cafe da base acabou de novo. Alguem passa no mercado?"},
               {1, "Quero sim! Guarda um para mim."},
               {0, "A fila esta grande, mas vale a pena."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, estou morrendo de sono. Preciso de um cafe urgente."},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {0, "Terminei. Voltando para a patrulha."},
               {1, "QSL, {0}. Saio daqui a pouco tambem."} } },
        { 2, { {0, "{1}, passei na padaria em {L}. Tem pao de queijo quentinho, quer?"},
               {1, "Bora, {0}. Estou chegando em 5 minutos."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "A fila esta grande, mas vale a pena."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, o cafe da base acabou de novo. Alguem passa no mercado?"},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, passei na padaria em {L}. Tem pao de queijo quentinho, quer?"},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Quero sim! Guarda um para mim."},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, estou morrendo de sono. Preciso de um cafe urgente."},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, passei na padaria em {L}. Tem pao de queijo quentinho, quer?"},
               {1, "Bora, {0}. Estou chegando em 5 minutos."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, o cafe da base acabou de novo. Alguem passa no mercado?"},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, passei na padaria em {L}. Tem pao de queijo quentinho, quer?"},
               {1, "Hoje e sua vez, {0}. Eu paguei na semana passada."},
               {0, "A fila esta grande, mas vale a pena."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, passei na padaria em {L}. Tem pao de queijo quentinho, quer?"},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, e hora do cafe. Bora na padaria de {L}?"},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, estou morrendo de sono. Preciso de um cafe urgente."},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, o cafe da base acabou de novo. Alguem passa no mercado?"},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "O pior e que o cafe da base parece agua de lavar louca."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Quero sim! Guarda um para mim."},
               {0, "A fila esta grande, mas vale a pena."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Bora, {0}. Estou chegando em 5 minutos."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, e hora do cafe. Bora na padaria de {L}?"},
               {1, "Bora, {0}. Estou chegando em 5 minutos."},
               {0, "A fila esta grande, mas vale a pena."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {0, "Terminei. Voltando para a patrulha."},
               {1, "QSL, {0}. Saio daqui a pouco tambem."} } },
        { 2, { {0, "{1}, e hora do cafe. Bora na padaria de {L}?"},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Quero sim! Guarda um para mim."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, passei na padaria em {L}. Tem pao de queijo quentinho, quer?"},
               {1, "Quero sim! Guarda um para mim."},
               {0, "A fila esta grande, mas vale a pena."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, e hora do cafe. Bora na padaria de {L}?"},
               {1, "Bora, {0}. Estou chegando em 5 minutos."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, e hora do cafe. Bora na padaria de {L}?"},
               {1, "Hoje e sua vez, {0}. Eu paguei na semana passada."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {0, "Terminei. Voltando para a patrulha."},
               {1, "QSL, {0}. Saio daqui a pouco tambem."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Hoje e sua vez, {0}. Eu paguei na semana passada."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {0, "Terminei. Voltando para a patrulha."},
               {1, "QSL, {0}. Saio daqui a pouco tambem."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Bora, {0}. Estou chegando em 5 minutos."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Bora, {0}. Estou chegando em 5 minutos."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, o cafe da base acabou de novo. Alguem passa no mercado?"},
               {1, "Quero sim! Guarda um para mim."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Quero sim! Guarda um para mim."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, e hora do cafe. Bora na padaria de {L}?"},
               {1, "Quero sim! Guarda um para mim."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "O pior e que o cafe da base parece agua de lavar louca."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Hoje e sua vez, {0}. Eu paguei na semana passada."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "O pior e que o cafe da base parece agua de lavar louca."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Quero sim! Guarda um para mim."},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, vou fazer uma pausa de 10 minutos em {L}. Me cobre no radio?"},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Hoje e sua vez, {0}. Eu paguei na semana passada."},
               {0, "A fila esta grande, mas vale a pena."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, o cafe da base acabou de novo. Alguem passa no mercado?"},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {0, "Terminei. Voltando para a patrulha."},
               {1, "QSL, {0}. Saio daqui a pouco tambem."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, o cafe da base acabou de novo. Alguem passa no mercado?"},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, e hora do cafe. Bora na padaria de {L}?"},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "O pior e que o cafe da base parece agua de lavar louca."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Cafe puro, sem acucar. Quem quer fraco que tome cha."},
               {1, "O pior e que o cafe da base parece agua de lavar louca."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, estou morrendo de sono. Preciso de um cafe urgente."},
               {1, "Tambem estou precisando. Me espera ai."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, passei na padaria em {L}. Tem pao de queijo quentinho, quer?"},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Fechado. Mas so 10 minutos, pode vir chamado."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "O pior e que o cafe da base parece agua de lavar louca."},
               {0, "Pausa encerrada. Voltando ao setor."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Hoje e sua vez, {0}. Eu paguei na semana passada."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {0, "Terminei. Voltando para a patrulha."},
               {1, "QSL, {0}. Saio daqui a pouco tambem."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Bora, {0}. Estou chegando em 5 minutos."},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "So nao deixa o comandante saber que paramos duas vezes hoje."},
               {0, "Terminei. Voltando para a patrulha."},
               {1, "QSL, {0}. Saio daqui a pouco tambem."} } },
        { 2, { {0, "{1}, quem vai pagar o cafe hoje? Eu paguei ontem."},
               {1, "Quero sim! Guarda um para mim."},
               {0, "Pega tambem um pao na chapa para mim."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Hoje e sua vez, {0}. Eu paguei na semana passada."},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Se o Copom chamar, a gente larga tudo e corre."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, passei na padaria em {L}. Tem pao de queijo quentinho, quer?"},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "O balconista errou o troco, mas deixa para la."},
               {1, "Ano que vem vou comprar uma garrafa termica so minha."},
               {5, "Unidades em pausa, o Copom esta de olho. Dez minutos, nao mais."},
               {0, "QSL, Copom. Voltando em 10."} } },
        { 2, { {0, "{1}, abriu uma lanchonete nova em {L}. Dizem que o cafe e bom."},
               {1, "Eu passo la, {0}. Qual cafe voce quer?"},
               {0, "Ja pedi dois cafes e um pao de queijo. Venha logo."},
               {1, "Esse cafe vai me deixar ligado ate o fim do turno."},
               {3, "Unidades em pausa, retornem ao patrulhamento. Boa pausa a todos."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Reforco urgente em {L}. Tentaram atropelar minha equipe."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio em {L}. Tres suspeitos recusando a ordem."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Reforco urgente em {L}. Tentaram atropelar minha equipe."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio em {L}. Tres suspeitos recusando a ordem."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Reforco urgente em {L}. Tentaram atropelar minha equipe."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Multidao hostil cercando a viatura."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Multidao hostil cercando a viatura."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Multidao hostil cercando a viatura."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Reforco urgente em {L}. Tentaram atropelar minha equipe."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Multidao hostil cercando a viatura."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio em {L}. Tres suspeitos recusando a ordem."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Multidao hostil cercando a viatura."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio em {L}. Tres suspeitos recusando a ordem."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Multidao hostil cercando a viatura."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Multidao hostil cercando a viatura."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {1, "{1} QAP. Estou a duas quadras, ETA 1 minuto."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio em {L}. Tres suspeitos recusando a ordem."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Reforco urgente em {L}. Tentaram atropelar minha equipe."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio em {L}. Abordagem de risco, {V} suspeito."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Podemos avancar quando quiser."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Preciso de apoio aereo e terrestre em {L}."},
               {5, "{1} e {2}, Copom. Apoiem {0} em {L}. Prioridade alta."},
               {2, "{2} a caminho. Deslocando com giroflex e sirene."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 3, { {0, "Copom, {0}. Solicito apoio para escolta de preso em {L}."},
               {5, "{1}, {2}, desloquem agora para {L}. Apoio a {0}."},
               {1, "{1} QSL, Copom. Saindo de {M}, chego em 3 minutos."},
               {0, "{0}: suspeitos se movimentando, aguardo o apoio."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Situacao controlada. Obrigado pelo apoio, equipe."},
               {5, "Copom QSL. Pode liberar o apoio."} } },
        { 3, { {0, "Copom, {0}. Apoio em {L}. Residencia com suspeitos armados."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: sem agressao nova. Mantenho a cobertura."},
               {1, "{1} no local. Cobrindo a lateral, {0}."},
               {0, "Tudo resolvido, Copom. Sem feridos."},
               {5, "Copom QSL. Retornem ao patrulhamento."} } },
        { 3, { {0, "Copom, {0}. Reforco urgente em {L}. Tentaram atropelar minha equipe."},
               {5, "Copom aciona {1} e {2} para apoio em {L}."},
               {2, "{2} QSL. Cortando por {M}, chego em 2 minutos."},
               {0, "{0}: situacao tensa, mantenho a posicao ate o reforco."},
               {2, "{2} chegando. Posicionado atras da viatura."},
               {0, "Suspeitos conduzidos. Obrigado, {1}."},
               {1, "Disponha, {0}. Sempre juntos."} } },
        { 2, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "Copom, {0}. Fuga em {V}, placa {P}. Passando por {L}."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 2, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 3, { {0, "Copom, {0}. Furaram a blitz em {L}. {V}, fuga sentido {M}."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo desviou pelo canteiro central. Mantenho a distancia."},
               {5, "{1} e {2}, Copom. Interceptem pela rua paralela."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo desviou pelo canteiro central. Mantenho a distancia."},
               {5, "{1} e {2}, Copom. Interceptem pela rua paralela."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Furaram a blitz em {L}. {V}, fuga sentido {M}."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. Caminhonete roubada em fuga por {L}. Motorista imprudente."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo entrou em {M}, sentido {D}. Velocidade alta."},
               {5, "{1} e {2}, Copom. Interceptem pela rua paralela."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 3, { {0, "Copom, {0}. Caminhonete roubada em fuga por {L}. Motorista imprudente."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo desviou pelo canteiro central. Mantenho a distancia."},
               {5, "{1} e {2}, Copom. Interceptem pela rua paralela."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Fuga em {V}, placa {P}. Passando por {L}."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. Caminhonete roubada em fuga por {L}. Motorista imprudente."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Alvo entrou em {M}, sentido {D}. Velocidade alta."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 2, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {0, "Alvo bateu em {M}. Ocupantes fugiram a pe."},
               {1, "{1} no perimetro, cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. Caminhonete roubada em fuga por {L}. Motorista imprudente."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {5, "{1} e {2}, Copom. Interceptem pela rua paralela."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 2, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 2, { {0, "Copom, {0}. Caminhonete roubada em fuga por {L}. Motorista imprudente."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo entrou em {M}, sentido {D}. Velocidade alta."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 2, { {0, "Copom, {0}. Suspeito a pe correndo por {L}. Camisa escura e mochila."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Suspeito a pe correndo por {L}. Camisa escura e mochila."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo entrou em {M}, sentido {D}. Velocidade alta."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Alvo desviou pelo canteiro central. Mantenho a distancia."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 2, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo desviou pelo canteiro central. Mantenho a distancia."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {0, "Alvo bateu em {M}. Ocupantes fugiram a pe."},
               {1, "{1} no perimetro, cercando o quarteirao."} } },
        { 2, { {0, "Copom, {0}. Furaram a blitz em {L}. {V}, fuga sentido {M}."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 2, { {0, "Copom, {0}. Furaram a blitz em {L}. {V}, fuga sentido {M}."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Alvo entrou em {M}, sentido {D}. Velocidade alta."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 2, { {0, "Copom, {0}. Fuga em {V}, placa {P}. Passando por {L}."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 2, { {0, "Copom, {0}. Fuga em {V}, placa {P}. Passando por {L}."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 2, { {0, "Copom, {0}. Furaram a blitz em {L}. {V}, fuga sentido {M}."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Suspeito a pe correndo por {L}. Camisa escura e mochila."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 2, { {0, "Copom, {0}. Fuga em {V}, placa {P}. Passando por {L}."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Alvo entrou em {M}, sentido {D}. Velocidade alta."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 2, { {0, "Copom, {0}. Furaram a blitz em {L}. {V}, fuga sentido {M}."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo entrou em {M}, sentido {D}. Velocidade alta."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Furaram a blitz em {L}. {V}, fuga sentido {M}."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "Todas as unidades, perseguicao em {L}. Liberem o canal."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Alvo bateu em {M}. Ocupantes fugiram a pe."},
               {1, "{1} no perimetro, cercando o quarteirao."} } },
        { 3, { {0, "Copom, {0}. Suspeito a pe correndo por {L}. Camisa escura e mochila."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo desviou pelo canteiro central. Mantenho a distancia."},
               {5, "{1} e {2}, Copom. Interceptem pela rua paralela."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 2, { {0, "Copom, {0}. Fuga em {V}, placa {P}. Passando por {L}."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {1, "{1} na cola do alvo, {0}. Cobrindo pelo lado {E}."},
               {0, "Alvo bateu em {M}. Ocupantes fugiram a pe."},
               {1, "{1} no perimetro, cercando o quarteirao."} } },
        { 2, { {0, "Copom, {0}. Suspeito a pe correndo por {L}. Camisa escura e mochila."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Alvo passou no sinal fechado. Segue sentido {M}."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {1, "{1} fechando a saida de {M}. {0}, passe a direcao."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Suspeito a pe correndo por {L}. Camisa escura e mochila."},
               {5, "{0}, Copom QSL. Mantenha a distancia e passe a direcao a cada esquina."},
               {0, "Alvo desviou pelo canteiro central. Mantenho a distancia."},
               {5, "{1} e {2}, Copom. Interceptem pela rua paralela."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {3, "{0}, encerre a perseguicao. O risco e alto demais."},
               {0, "QSL, comandante."} } },
        { 3, { {0, "Copom, {0}. Moto em fuga de abordagem em {L}. Dois ocupantes, sem placa."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Alvo entrou em {M}, sentido {D}. Velocidade alta."},
               {5, "Helicoptero a caminho. ETA 3 minutos."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Alvo parou. Ocupantes rendidos, abordagem concluida."},
               {5, "{0}, Copom QSL. Peca transporte se necessario."} } },
        { 3, { {0, "Copom, {0}. Suspeito a pe correndo por {L}. Camisa escura e mochila."},
               {5, "{0}, Copom na escuta. Helicoptero sera acionado se precisar."},
               {0, "Suspeito derrubou um cone e continua. Cuidado nas esquinas."},
               {3, "Todas as unidades, aqui o comandante. Prioridade e a seguranca de civis."},
               {2, "{2} posicionado. Aguardo o alvo no cruzamento."},
               {0, "Perdi o alvo em {M}. Sem contato visual."},
               {5, "{0}, Copom QSL. Encerrando o acompanhamento."} } },
        { 2, { {0, "Copom, {0}. Colisao em {L}, tres veiculos. Preciso de resgate."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Combustivel vazando. Afastando curiosos."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 2, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Vitima com ferimentos leves. Consciente."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Guincho no local. Removendo os veiculos."},
               {5, "Copom QSL. Encerre o chamado quando liberar."} } },
        { 2, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Combustivel vazando. Afastando curiosos."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 3, { {0, "Copom, {0}. Colisao em {L}, tres veiculos. Preciso de resgate."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Condutor fugiu a pe. Passo a descricao."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Condutor fugiu a pe. Passo a descricao."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 3, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Vitima com ferimentos leves. Consciente."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {5, "{0}, Copom. Atropelamento em {L}. Pedestre ferido, resgate a caminho."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Combustivel vazando. Afastando curiosos."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 3, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Condutor fugiu a pe. Passo a descricao."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 2, { {0, "Copom, {0}. Capotamento em {L}. Condutor preso nas ferragens."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Vitima com ferimentos leves. Consciente."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {5, "{0}, Copom. Atropelamento em {L}. Pedestre ferido, resgate a caminho."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Combustivel vazando. Afastando curiosos."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 3, { {0, "Copom, {0}. Capotamento em {L}. Condutor preso nas ferragens."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Condutor fugiu a pe. Passo a descricao."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 3, { {0, "Copom, {0}. Colisao em {L}, tres veiculos. Preciso de resgate."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Transito parado em {M}. Preciso de uma unidade para o desvio."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {0, "Copom, {0}. Capotamento em {L}. Condutor preso nas ferragens."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Condutor fugiu a pe. Passo a descricao."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 3, { {5, "{0}, Copom. Atropelamento em {L}. Pedestre ferido, resgate a caminho."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Transito parado em {M}. Preciso de uma unidade para o desvio."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Guincho no local. Removendo os veiculos."},
               {5, "Copom QSL. Encerre o chamado quando liberar."} } },
        { 2, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Vitima com ferimentos leves. Consciente."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 2, { {0, "Copom, {0}. Colisao em {L}, tres veiculos. Preciso de resgate."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Vitima com ferimentos leves. Consciente."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 3, { {0, "Copom, {0}. Capotamento em {L}. Condutor preso nas ferragens."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Transito parado em {M}. Preciso de uma unidade para o desvio."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {5, "{0}, Copom. Atropelamento em {L}. Pedestre ferido, resgate a caminho."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Vitima com ferimentos leves. Consciente."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 2, { {0, "Copom, {0}. Colisao em {L}, tres veiculos. Preciso de resgate."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Combustivel vazando. Afastando curiosos."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {5, "{0}, Copom. Atropelamento em {L}. Pedestre ferido, resgate a caminho."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Vitima com ferimentos leves. Consciente."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Guincho no local. Removendo os veiculos."},
               {5, "Copom QSL. Encerre o chamado quando liberar."} } },
        { 2, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Vitima com ferimentos leves. Consciente."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 2, { {0, "Copom, {0}. Colisao em {L}, tres veiculos. Preciso de resgate."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Combustivel vazando. Afastando curiosos."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {0, "Copom, {0}. Capotamento em {L}. Condutor preso nas ferragens."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Transito parado em {M}. Preciso de uma unidade para o desvio."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Condutor fugiu a pe. Passo a descricao."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 2, { {0, "Copom, {0}. Capotamento em {L}. Condutor preso nas ferragens."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Transito parado em {M}. Preciso de uma unidade para o desvio."},
               {1, "{1} no local. Faco o desvio do transito."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {5, "{0}, Copom. Acidente com vitimas em {L}. Desloque e isole a pista."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Combustivel vazando. Afastando curiosos."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 3, { {0, "Copom, {0}. Capotamento em {L}. Condutor preso nas ferragens."},
               {5, "Bombeiros e resgate em deslocamento, ETA 5 minutos."},
               {0, "Transito parado em {M}. Preciso de uma unidade para o desvio."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 2, { {0, "Copom, {0}. Colisao em {L}, tres veiculos. Preciso de resgate."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Combustivel vazando. Afastando curiosos."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 3, { {0, "Copom, {0}. Capotamento em {L}. Condutor preso nas ferragens."},
               {5, "SAMU a caminho. Mantenha a pista isolada."},
               {0, "Condutor fugiu a pe. Passo a descricao."},
               {2, "{2} no local. Ajudo no isolamento."},
               {0, "Resgate chegou. Vitimas encaminhadas ao hospital."},
               {5, "Copom QSL. Libere a via assim que possivel."} } },
        { 2, { {5, "{0}, Copom. Atropelamento em {L}. Pedestre ferido, resgate a caminho."},
               {5, "Resgate e guincho acionados. ETA 6 minutos."},
               {0, "Transito parado em {M}. Preciso de uma unidade para o desvio."},
               {1, "{1} chegando. Cubro o lado de {M}."},
               {0, "Via liberada. Transito normalizado."},
               {5, "Copom QSL. Obrigado, {0}."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QSL. Saindo agora."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QSL. Saindo agora."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} QSL. Saindo agora."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QSL. Saindo agora."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QSL. Saindo agora."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QSL. Saindo agora."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QSL. Saindo agora."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QSL. Saindo agora."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QSL. Saindo agora."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QSL. Saindo agora."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QSL. Saindo agora."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QSL. Saindo agora."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} QSL. Saindo agora."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QSL. Saindo agora."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Cheguei. Vitima abalada, mas sem ferimentos graves."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QSL, Copom. Estou a 3 minutos."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Roubo de moto em {L}. Vitima aguarda no local."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Roubo a pedestre em {L}. Suspeito fugiu a pe sentido {M}."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {0, "Objetos recuperados e devolvidos a vitima."},
               {5, "Copom QSL. Bom trabalho, unidades."} } },
        { 2, { {5, "{0}, Copom. Assalto a mercado em {L}. Funcionarios sob ameaca."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, fecha o outro lado enquanto {0} atende a vitima."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "No local. Suspeito ja fugiu, colhendo descricao."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QSL. Chegando pela {M}."},
               {5, "{1}, apoie {0} no perimetro. Cuidado, suspeito possivelmente armado."},
               {1, "{1} QAP. Passo pelos fundos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: suspeito localizado e contido em {M}."},
               {5, "Copom QSL. Encerre o chamado."} } },
        { 2, { {5, "{0}, Copom. Furto a loja em {L}. Suspeito ainda no local."},
               {0, "{0} QAP. Desloco agora para {L}."},
               {5, "{1}, desloque tambem para o apoio. ETA?"},
               {1, "{1} a caminho, ETA 2 minutos."},
               {0, "Vitima ilesa. Suspeito vestia camisa escura e usava capuz."},
               {1, "{1}: perdi o suspeito em {M}. Aviso se achar."},
               {5, "Copom QSL. Registre o boletim."} } },
    };

    const size_t kMaxChat = 80;
    const int    kChatRows = 4;            // mensagens visiveis por tela
    std::vector<ChatMsg>    s_chat;        // mais antiga -> mais nova (nao e salvo em arquivo)
    std::vector<ChatQueued> s_chatQueue;   // mensagens agendadas (cada delay conta a partir da anterior)
    std::vector<int>        s_chatBag;     // ordem sorteada das conversas (nao repete ate acabar)
    int s_chatLastThread = -1;
    int s_chatIdleMs = 0;                  // tempo sem conversa rolando
    int s_chatGapMs = 12000;               // espera ate a proxima conversa (a 1a vem rapido)
    int s_chatOff = 0;                     // 0 = ultimas mensagens | n = rolou n mensagens para cima

    // ------------------------------------------------------------------
    // Configuracoes
    // ------------------------------------------------------------------
    bool  s_enabled = true;
    bool  s_alwaysVisible = false;  // mostrar widget tambem a pe
    bool  s_menuOpen = false;       // menu "Computador de bordo" aberto: mostra widget/painel mesmo a pe (para posicionar)
    float s_widgetX = 1700.f, s_widgetY = 250.f, s_widgetSize = 150.f;
    float s_panelX = 560.f, s_panelY = 150.f;
    int   s_panelSize = 80;         // % (30..150)
    bool  s_showBadge = true;                       // mostra o brasao (quadrado do topo esquerdo)
    std::string s_badgeFile = "brasao.png";         // arquivo dentro de assets/computer/badge/
    std::string s_widgetIconFile = "widget_computer.png"; // arquivo dentro de assets/computer/widget/

    std::string IniPath()     { return modData->GetFile("settingscomputer.ini"); }
    std::string HistoryPath() { return modData->GetFile("callout_history.txt"); }
    std::string Tex(const char* f) { return modData->GetFileFromAssets(std::string("computer/") + f); }

    bool FileOk(const std::string& p)
    {
        try { return !p.empty() && std::filesystem::exists(p) && std::filesystem::is_regular_file(p); }
        catch (...) { return false; }
    }

    // Brasao: assets/computer/badge/<badge_png>. Se o nome do ini nao existir, usa o 1o .png
    // da pasta (ordem alfabetica). Se a pasta estiver vazia, tenta o antigo assets/computer/badge.png.
    std::string BadgePath()
    {
        if (!s_badgeFile.empty())
        {
            std::string p = modData->GetFileFromAssets("computer/badge/" + s_badgeFile);
            if (FileOk(p)) return p;
        }
        try {
            std::string dir = modData->GetFileFromAssets("computer/badge/");
            if (std::filesystem::exists(dir) && std::filesystem::is_directory(dir))
            {
                std::vector<std::string> pngs;
                for (auto& e : std::filesystem::directory_iterator(dir))
                {
                    if (!e.is_regular_file()) continue;
                    std::string ext = e.path().extension().string();
                    for (auto& ch : ext) ch = (char)std::tolower((unsigned char)ch);
                    if (ext == ".png") pngs.push_back(e.path().string());
                }
                std::sort(pngs.begin(), pngs.end());
                if (!pngs.empty()) return pngs.front();
            }
        } catch (...) {}
        std::string legacy = Tex("badge.png");
        return FileOk(legacy) ? legacy : std::string();
    }

    // Icone do widget: assets/computer/widget/<widget_icon>; fallback no antigo assets/widgets/widget_computer.png
    std::string WidgetIconPath()
    {
        std::string p = modData->GetFileFromAssets("computer/widget/" + s_widgetIconFile);
        if (FileOk(p)) return p;
        std::string legacy = modData->GetFileFromAssets("widgets/widget_computer.png");
        return FileOk(legacy) ? legacy : std::string();
    }

    // Recarga automatica do .ini (voce edita o arquivo com o jogo aberto e o computador atualiza)
    std::filesystem::file_time_type s_iniMtime{};
    bool s_iniMtimeValid = false;
    int  s_iniCheckMs = 0;
    bool s_needBadgeRefresh = false;
    bool s_needWidgetRebuild = false;

    void RememberIniMtime()
    {
        try {
            if (std::filesystem::exists(IniPath()))
            {
                s_iniMtime = std::filesystem::last_write_time(IniPath());
                s_iniMtimeValid = true;
            }
        } catch (...) {}
    }

    // ------------------------------------------------------------------
    // V131 - CHAT: DIGITAR E MENSAGENS RAPIDAS
    // Categorias de resposta: as unidades respondem conforme o assunto da sua mensagem.
    // ------------------------------------------------------------------
    enum ChatCat : int
    {
        CC_SUPPORT = 0, CC_SHOTS, CC_AMBU, CC_FIRE, CC_IML, CC_HELI, CC_QTH, CC_CHASE, CC_PLATE, CC_TOW,
        CC_STOP, CC_ARREST, CC_DONE, CC_RADIO, CC_CMT, CC_COR, CC_FUEL, CC_COFFEE, CC_THANKS, CC_GREET,
        CC_GENERIC
    };
    struct QuickMsg { const char* label; const char* text; int cat; };   // label = texto do botao (max ~24 letras)
    const int kQuickCount = 12;
    const QuickMsg kQuick[kQuickCount] = {
        { "SOLICITAR APOIO",      "Copom, solicito apoio na minha posicao.",                  CC_SUPPORT },
        { "ENVIAR MEU QTH",       "Copom, informando meu QTH. Acompanhem pelo mapa.",         CC_QTH },
        { "ABORDAGEM",            "Copom, iniciando abordagem a veiculo suspeito.",           CC_STOP },
        { "SUSPEITO EM FUGA",     "Copom, suspeito em fuga. Estou em acompanhamento.",        CC_CHASE },
        { "CONSULTAR PLACA",      "Copom, solicito consulta de placa de um veiculo.",         CC_PLATE },
        { "PEDIR AMBULANCIA",     "Copom, preciso de ambulancia na minha posicao.",           CC_AMBU },
        { "PEDIR AGUIA",          "Copom, solicito apoio aereo. Aguia na regiao.",            CC_HELI },
        { "DISPAROS NO LOCAL",    "Copom, disparos de arma de fogo no local. Apoio urgente.", CC_SHOTS },
        { "SUSPEITO PRESO",       "Copom, suspeito detido. Conduzindo para a delegacia.",     CC_ARREST },
        { "SITUACAO CONTROLADA",  "Copom, codigo 4. Situacao sob controle.",                  CC_DONE },
        { "SOLICITAR GUINCHO",    "Copom, preciso de guincho na minha posicao.",              CC_TOW },
        { "TESTE DE RADIO",       "Copom, teste de radio. Como me recebe?",                   CC_RADIO },
    };
    const size_t kMaxTypedChars = 100;   // 2 linhas de 54 letras no chat

    // ------------------------------------------------------------------
    // UI
    // ------------------------------------------------------------------
    const int   kRows = 5;
    const float kPanelW = 760.f, kPanelH = 670.f;   // V131: +50 para a barra de digitar do chat

    IContainer* s_widget = nullptr;
    IContainer* s_notif = nullptr;       // bolinha vermelha de "nova ocorrencia"
    IContainer* s_root = nullptr;        // moldura preta
    IContainer* s_screen = nullptr;      // tela azul marinho

    struct Btn { IContainer* c = nullptr; IContainer* lbl = nullptr; };
    const int kTabCount = 5;
    Btn s_tab[5];                        // TODAS | ATIVAS | HISTORICO | CHAT | APOIO

    // V133 - aba APOIO: pede apoio igual ao radio (QTH, viatura, Aguia, SAMU, IML, bombeiros)
    struct SupItem { const char* label; const char* id; bool menu; };   // menu = abre uma lista (fecha o computador)
    const int kSupCount = 6;
    const SupItem kSup[kSupCount] = {
        { "APOIO DE VIATURA",      "call_backup",     true  },
        { "ENVIAR MEU QTH",        "send_qth",        false },
        { "APOIO AEREO (AGUIA)",   "call_helicopter", false },
        { "AMBULANCIA (SAMU)",     "call_medic",      false },
        { "IML",                   "call_iml",        true  },
        { "BOMBEIROS",             "call_firemen",    false },
    };
    Btn s_sup[6];
    IContainer* s_supHint = nullptr;
    int s_supCdMs = 0;                   // anti-spam: nao deixa pedir o mesmo apoio varias vezes seguidas
    Btn s_prev, s_next, s_back, s_close;
    Btn s_accept, s_acceptD, s_cancelD, s_szMinus, s_szPlus;
    IContainer* s_handle = nullptr;      // alca de arrastar (topo do painel)
    IContainer* s_badge = nullptr;       // brasao (quadrado do topo esquerdo)
    bool s_lastCanAccept = false;
    bool s_moveSavePending = false;
    IContainer* s_statusBar = nullptr;
    IContainer* s_statusLbl = nullptr;
    IContainer* s_pageLbl = nullptr;
    IContainer* s_emptyLbl = nullptr;
    IContainer* s_subtitle = nullptr;
    IContainer* s_title = nullptr;
    IContainer* s_footerL = nullptr;
    IContainer* s_footerR = nullptr;

    struct Row { IContainer* c = nullptr; IContainer* l1 = nullptr; IContainer* l2 = nullptr; IContainer* st = nullptr; int entryId = -1; };
    Row s_rows[5];

    struct ChatRow { IContainer* c = nullptr; IContainer* hd = nullptr; IContainer* tm = nullptr;
                     IContainer* t1 = nullptr; IContainer* t2 = nullptr; };
    ChatRow s_crows[kChatRows];
    IContainer* s_chatEmpty = nullptr;

    // V131: barra de digitar (campo + RAPIDAS + ENVIAR) e painel de mensagens rapidas
    Btn s_inField, s_inQuick, s_inSend;
    Btn s_qr[kQuickCount];
    bool s_qrOpen = false;               // painel de mensagens rapidas aberto
    std::string s_draft;                 // texto digitado, ainda nao enviado
    bool s_kbPending = false;            // aguardando o resultado do teclado
    int  s_sendCdMs = 0;                 // anti-spam do envio

    IContainer* s_detail[8] = {};        // linhas do detalhe

    bool s_open = false;
    int  s_filter = 0;                   // 0 todas | 1 ativas | 2 historico
    int  s_page = 0;
    int  s_detailId = -1;                // >=0 => mostrando detalhe
    bool s_dirty = true;                 // precisa redesenhar lista
    int  s_blinkMs = 0;

    // Se o PNG existe, usa a imagem (cor branca = sem tintura). Se NAO existe, o fundo fica PRETO
    // (nunca branco), assim o texto branco sempre aparece.
    void MakeSafeBg(IContainer* c, const std::string& path)
    {
        if (!c) return;
        try {
            if (!path.empty() && std::filesystem::exists(path))
            {
                // igual ao radio: fundo solido DESLIGADO, so a imagem (cantos transparentes ficam transparentes)
                c->drawBackground = false;
                c->SetBackgroundImage(path);
                return;
            }
        } catch (...) {}
        c->drawBackground = true;
        c->backgroundColor = CRGBA(0, 0, 0, 255);
    }

    void DestroyNode(IContainer*& c)
    {
        if (!c || !menuSZK) { c = nullptr; return; }
        auto* root = menuSZK->GetRootContainer();
        if (root) root->RemoveChild(c, true);
        c = nullptr;
    }

    IContainer* MakeBox(IContainer* parent, const char* tag, float x, float y, float w, float h, CRGBA col)
    {
        auto* c = menuSZK->CreateContainer(tag);
        c->localOffset = CVector2D(x, y);
        c->size = CVector2D(w, h);
        c->drawBackground = true;
        c->backgroundColor = col;
        c->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        parent->AddChild(c);
        return c;
    }

    IContainer* MakeLabel(IContainer* parent, const char* tag, float x, float y, float w, float h,
                          float fontSize, CRGBA col, eFontAlignment al = eFontAlignment::ALIGN_LEFT)
    {
        auto* c = menuSZK->CreateContainer(tag);
        c->drawBackground = false;
        c->localOffset = CVector2D(x, y);
        c->size = CVector2D(w, h);
        c->text = "";
        c->textHorizontalAlign = (al == eFontAlignment::ALIGN_RIGHT) ? HorizontalAlign::Right :
                                 (al == eFontAlignment::ALIGN_CENTER) ? HorizontalAlign::Middle : HorizontalAlign::Left;
        c->textVerticalAlign = VerticalAlign::Middle;
        c->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        c->textFont.fontSize = fontSize;
        c->textFont.color = col;
        c->textFont.align = al;
        parent->AddChild(c);
        return c;
    }

    // Botao laranja arredondado (igual ao teclado da foto)
    void MakeButton(IContainer* parent, Btn& b, const char* tag, float x, float y, float w, float h,
                    const char* label, const char* tex, std::function<void()> onClick)
    {
        b.c = menuSZK->CreateContainer(tag);
        b.c->localOffset = CVector2D(x, y);
        b.c->size = CVector2D(w, h);
        b.c->drawBackground = true;
        b.c->backgroundColor = CRGBA(0, 0, 0, 255);
        b.c->highlightColor = CRGBA(255, 255, 255, 60);
        b.c->clickThroughMode = ClickThroughMode::CantClickThrough;
        MakeSafeBg(b.c, Tex(tex));
        b.c->onClick->Add([onClick]() {
            if (WidgetUIGlobals::dragMode) return;
            onClick();
        });
        parent->AddChild(b.c);
        b.lbl = MakeLabel(b.c, "btn_lbl", 0, 0, w, h, 1.2f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_CENTER);
        b.lbl->text = label;
    }

    std::string Trunc(const std::string& s, size_t n)
    {
        if (s.size() <= n) return s;
        if (n <= 3) return s.substr(0, n);
        return s.substr(0, n - 3) + "...";
    }

    void WrapText(const std::string& input, int maxChars, int maxLines, std::vector<std::string>& out)
    {
        out.clear();
        std::string rem = input;
        while (!rem.empty() && (int)out.size() < maxLines)
        {
            if ((int)rem.size() <= maxChars) { out.push_back(rem); rem.clear(); break; }
            int br = maxChars;
            for (int i = maxChars; i > maxChars / 3; --i)
                if (rem[i] == ' ') { br = i; break; }
            out.push_back(rem.substr(0, br));
            rem = rem.substr(br);
            while (!rem.empty() && rem[0] == ' ') rem.erase(0, 1);
        }
        if (!rem.empty() && !out.empty()) out.back() = Trunc(out.back() + "...", maxChars);
        while ((int)out.size() < maxLines) out.push_back("");
    }

    const char* StatusName(int st)
    {
        switch (st) {
        case ST_NEW: return "NOVA";
        case ST_ACTIVE: return "EM ANDAMENTO";
        case ST_DONE: return "CONCLUIDA";
        case ST_CANCEL: return "CANCELADA";
        case ST_ATTENDED: return "ATENDIDO";
        default: return "EXPIRADA";
        }
    }
    std::string StatusText(const Entry& e)
    {
        if (e.status == ST_ATTENDED && !e.unit.empty())
            return std::string("ATENDIDO ") + e.unit;
        if (e.status == ST_NEW && e.reopened) return "ATIVA";
        return StatusName(e.status);
    }
    CRGBA StatusColor(int st)
    {
        switch (st) {
        default: return CRGBA(255, 255, 255);
        }
    }
    const char* StatusTex(int st)
    {
        switch (st) {
        case ST_NEW: return "btn_sel.png";      // vermelho vivo + borda branca
        case ST_ACTIVE: return "btn_red.png";   // vermelho
        default: return "btn_dark.png";         // preto com borda vermelha
        }
    }
    const char* ModeName(int m)
    {
        switch (m) {
        case 1: return "RESGATE";
        case 2: return "PERICIA";
        case 3: return "BOMBEIROS";
        default: return "POLICIAL";
        }
    }

    std::string NowHHMM()
    {
        std::time_t t = std::time(nullptr);
        std::tm* tmv = std::localtime(&t);
        char buf[16] = "--:--";
        if (tmv) std::snprintf(buf, sizeof(buf), "%02d:%02d", tmv->tm_hour, tmv->tm_min);
        return buf;
    }

    Entry* FindEntry(int id)
    {
        if (id < 0) return nullptr;
        for (auto& e : s_entries) if (e.id == id) return &e;
        return nullptr;
    }

    int UnreadCount()
    {
        int n = 0;
        for (auto& e : s_entries) if (e.unread) n++;
        return n;
    }

    bool PassFilter(const Entry& e)
    {
        if (s_filter == 1) return e.status == ST_NEW || e.status == ST_ACTIVE;
        if (s_filter == 2) return e.status != ST_NEW && e.status != ST_ACTIVE;
        return true;
    }

    // Lista filtrada, mais nova primeiro
    std::vector<int> FilteredIds()
    {
        std::vector<int> v;
        for (int i = (int)s_entries.size() - 1; i >= 0; --i)
            if (PassFilter(s_entries[i])) v.push_back(s_entries[i].id);
        return v;
    }

    // ------------------------------------------------------------------
    // Chat entre unidades: logica
    // ------------------------------------------------------------------
    int RandInt(int lo, int hi) { return lo + (int)(Rng()() % (unsigned)(hi - lo + 1)); }

    std::string HHMMAgo(int minutesAgo)
    {
        std::time_t t = std::time(nullptr) - (std::time_t)minutesAgo * 60;
        std::tm* tmv = std::localtime(&t);
        char buf[16] = "--:--";
        if (tmv) std::snprintf(buf, sizeof(buf), "%02d:%02d", tmv->tm_hour, tmv->tm_min);
        return buf;
    }

    bool ChatViewing() { return s_open && s_filter == 3 && s_detailId < 0; }

    int ChatUnread()
    {
        int n = 0;
        for (auto& m : s_chat) if (m.unread) n++;
        return n;
    }

    // dir > 0: mensagens mais antigas | dir < 0: mais novas
    void ChatScroll(int dir)
    {
        const int maxOff = std::max(0, (int)s_chat.size() - kChatRows);
        s_chatOff = std::clamp(s_chatOff + dir * kChatRows, 0, maxOff);
    }

    void ChatPost(const std::string& unit, const std::string& text, const std::string& when = std::string())
    {
        const bool viewing = ChatViewing();
        ChatMsg m;
        m.unit = (unit == kCmtCode) ? std::string(kCmtLabel) : unit;   // comandante aparece com o cargo
        m.time = when.empty() ? NowHHMM() : when;
        m.text = text;
        m.unread = !(viewing && s_chatOff == 0);   // se voce esta vendo o fim do chat, ja conta como lida
        s_chat.push_back(m);
        while (s_chat.size() > kMaxChat) s_chat.erase(s_chat.begin());
        if (viewing && s_chatOff > 0) s_chatOff++; // mantem a tela estavel se voce rolou para cima
        s_dirty = true;
    }

    // front = true: entra na frente da fila (intercala com a conversa em andamento)
    void ChatEnqueue(int delayMs, const std::string& unit, const std::string& text, bool front = false)
    {
        ChatQueued q;
        q.delayMs = delayMs; q.unit = unit; q.text = text;
        if (front) s_chatQueue.insert(s_chatQueue.begin(), q);
        else       s_chatQueue.push_back(q);
    }

    // Contexto da conversa atual (sorteado em ChatRollContext): locais, veiculo e placa
    std::string s_ctxL = "Idlewood", s_ctxM = "Ganton", s_ctxV = "Sentinel preto", s_ctxP = "ABC-1234";
    std::string s_ctxD = "norte", s_ctxE = "sul";

    void ChatRollContext()
    {
        static const char* kLocs[] = { "Idlewood", "Ganton", "Jefferson", "Commerce", "Market", "Downtown",
                                       "Mulholland", "Vinewood", "Rodeo", "El Corona", "Willowfield", "East Beach",
                                       "Glen Park", "Las Colinas", "Temple", "Little Mexico", "Verona Beach",
                                       "Santa Maria" };
        static const char* kModels[] = { "Sentinel", "Elegy", "Buffalo", "Tahoma", "Premier", "Admiral", "Blista",
                                         "Sultan", "Sabre", "Primo", "Voodoo", "Bobcat", "Huntley", "Feltzer" };
        static const char* kColors[] = { "preto", "branco", "prata", "azul", "verde", "cinza", "vermelho", "amarelo" };
        const int nl = (int)(sizeof(kLocs) / sizeof(kLocs[0]));
        const int a = (int)(Rng()() % (unsigned)nl);
        int b = (int)(Rng()() % (unsigned)(nl - 1));
        if (b >= a) b++;                                    // {M} sempre diferente de {L}
        s_ctxL = kLocs[a];
        s_ctxM = kLocs[b];
        s_ctxV = std::string(kModels[Rng()() % (sizeof(kModels) / sizeof(kModels[0]))]) + " " +
                 kColors[Rng()() % (sizeof(kColors) / sizeof(kColors[0]))];
        static const char kLet[] = "ABCDEFGHJKLMNPRSTUVWXYZ";
        char pl[16];
        std::snprintf(pl, sizeof(pl), "%c%c%c-%04d", kLet[Rng()() % 23], kLet[Rng()() % 23], kLet[Rng()() % 23],
                      (int)(Rng()() % 10000));
        s_ctxP = pl;
        static const char* kDirs[] = { "norte", "sul", "leste", "oeste" };
        const int d1 = (int)(Rng()() % 4);
        int d2 = (int)(Rng()() % 3);
        if (d2 >= d1) d2++;                                 // {E} sempre diferente de {D}
        s_ctxD = kDirs[d1];
        s_ctxE = kDirs[d2];
    }

    std::string ChatReplace(std::string s, const std::string* u)
    {
        const std::pair<std::string, std::string> fixed[] = {
            { "{C}", kCmtCode }, { "{R}", "Corregedoria" },
            { "{L}", s_ctxL }, { "{M}", s_ctxM }, { "{V}", s_ctxV }, { "{P}", s_ctxP },
            { "{D}", s_ctxD }, { "{E}", s_ctxE } };
        for (auto& f : fixed)
        {
            size_t q = 0;
            while ((q = s.find(f.first, q)) != std::string::npos) { s.replace(q, f.first.size(), f.second); q += f.second.size(); }
        }
        for (int i = 0; i < 3; i++)
        {
            const std::string tok = std::string("{") + (char)('0' + i) + "}";
            size_t p = 0;
            while ((p = s.find(tok, p)) != std::string::npos)
            {
                s.replace(p, tok.size(), u[i]);
                p += u[i].size();
            }
        }
        return s;
    }

    // sorteia n unidades diferentes
    void ChatPickUnits(int n, std::string* out)
    {
        const int total = (int)(sizeof(kChatPool) / sizeof(kChatPool[0]));
        int idx[64];   // V130: pool de unidades passou de 16
        for (int i = 0; i < total && i < 64; i++) idx[i] = i;
        for (int i = 0; i < n && i < total && i < 3; i++)
        {
            int j = i + (int)(Rng()() % (unsigned)(total - i));
            std::swap(idx[i], idx[j]);
            out[i] = kChatPool[idx[i]];
        }
    }

    // quem fala na linha: 0-2 = unidade sorteada | 3 = comandante | 4 = corregedoria
    // (o comandante devolve o codigo M-09001; o cargo e aplicado em ChatPost / ChatSeed)
    std::string ChatSpeaker(int who, const std::string* u)
    {
        if (who == 3) return kCmtCode;
        if (who == 4) return kCorLabel;
        if (who == 5) return kCopLabel;
        if (who < 0 || who > 2) who = 0;
        return u[who];
    }

    int ChatThreadLines(const ChatThread& th)
    {
        int n = 0;
        while (n < 8 && th.l[n].text) n++;
        return n;
    }

    void ChatStartThread()
    {
        const int count = (int)(sizeof(kChatThreads) / sizeof(kChatThreads[0]));
        if (count <= 0) return;
        if (s_chatBag.empty())
        {
            for (int i = 0; i < count; i++) s_chatBag.push_back(i);
            std::shuffle(s_chatBag.begin(), s_chatBag.end(), Rng());
            if (s_chatBag.size() > 1 && s_chatBag.back() == s_chatLastThread)
                std::swap(s_chatBag.front(), s_chatBag.back());
        }
        const int ti = s_chatBag.back();
        s_chatBag.pop_back();
        s_chatLastThread = ti;

        const ChatThread& th = kChatThreads[ti];
        std::string u[3];
        ChatPickUnits(th.units, u);
        ChatRollContext();
        const int n = ChatThreadLines(th);
        for (int i = 0; i < n; i++)
        {
            const int delay = (i == 0) ? 0 : RandInt(4000, 11000);
            ChatEnqueue(delay, ChatSpeaker(th.l[i].who, u), ChatReplace(th.l[i].text, u));
        }
    }

    // Ao abrir o jogo o chat ja tem uma conversa recente (como se estivesse rolando antes)
    void ChatSeed()
    {
        s_chat.clear();
        s_chatQueue.clear();
        s_chatBag.clear();
        s_chatOff = 0;
        const int count = (int)(sizeof(kChatThreads) / sizeof(kChatThreads[0]));
        if (count <= 0) return;
        const int ti = RandInt(0, count - 1);
        s_chatLastThread = ti;
        const ChatThread& th = kChatThreads[ti];
        std::string u[3];
        ChatPickUnits(th.units, u);
        ChatRollContext();
        const int n = ChatThreadLines(th);
        for (int i = 0; i < n; i++)
        {
            ChatMsg m;
            const std::string who = ChatSpeaker(th.l[i].who, u);
            m.unit = (who == kCmtCode) ? std::string(kCmtLabel) : who;
            m.time = HHMMAgo(n - i + 1);
            m.text = ChatReplace(th.l[i].text, u);
            m.unread = false;
            s_chat.push_back(m);
        }
    }

    // ------------------------------------------------------------------
    // V130 - PEDIDO DE APOIO DO JOGADOR PELO RADIO
    // Sempre que voce pede apoio, as unidades respondem no chat do computador de bordo
    // (Copom aciona, unidades dizem que estao se deslocando e depois que chegaram).
    // kind: 0 = viatura | 1 = helicoptero (Aguia) | 2 = QTH enviado | 3 = SAMU | 4 = IML | 5 = bombeiros
    // ------------------------------------------------------------------
    const char* kPlayerLabel = "VOCE";
    std::string s_respA, s_respB;     // unidades que responderam ao ultimo pedido
    int s_respLeft = 0;               // chegadas reais ainda para atribuir a elas (2 = A, 1 = B)
    int s_reqCdMs = 0;                // anti-spam do pedido
    int s_arriveCdMs = 0;             // anti-spam da chegada

    std::string ChatServiceLabel(const char* base)
    {
        char b[40];
        std::snprintf(b, sizeof(b), "%s-%02d", base, RandInt(1, 19));
        return b;
    }
    template <size_t N> const char* ChatPick(const char* (&arr)[N]) { return arr[Rng()() % N]; }

    // playerSpoke = true: a mensagem do jogador (digitada / rapida) ja foi postada, so faltam as respostas.
    // Retorna false se o pedido foi ignorado pelo anti-spam.
    bool ChatBackupRequest(int kind, bool playerSpoke = false)
    {
        if (s_reqCdMs > 0) return false;
        s_reqCdMs = 6000;

        std::string u[3];
        ChatPickUnits(2, u);
        s_respA = u[0];
        s_respB = u[1];
        s_respLeft = (kind == 0 || kind == 2) ? 2 : 0;

        // o pedido do jogador tem prioridade sobre o papo normal
        s_chatQueue.clear();
        s_chatIdleMs = 0;
        s_chatGapMs = RandInt(25000, 45000);

        char b[200];
        if (kind == 0 || kind == 2)
        {
            static const char* kPlayer0[] = { "Copom, solicito apoio na minha posicao.",
                                              "Copom, preciso de reforco aqui. Suspeitos resistindo.",
                                              "Copom, peco apoio de viatura na minha localizacao." };
            static const char* kPlayer2[] = { "Copom, QTH atualizado. Peco apoio na minha posicao.",
                                              "Copom, enviando minha posicao. Preciso de reforco.",
                                              "Copom, QTH informado. Suspeitos em fuga, solicito apoio." };
            static const char* kAck[] = { "Copom QSL. Apoio solicitado, acionando as unidades mais proximas.",
                                          "Copom na escuta. Acionando viaturas da regiao para apoiar voce.",
                                          "Copom QSL. Reforco acionado, mantenha o radio aberto." };
            static const char* kA[] = { "%s QSL, Copom. Deslocando para apoiar. ETA 2 minutos.",
                                        "%s a caminho do apoio. ETA 3 minutos.",
                                        "%s QAP. Saindo agora para a sua posicao, ETA 2 minutos." };
            static const char* kB[] = { "%s tambem a caminho para o apoio. Chego em 3 minutos.",
                                        "%s QSL. Deslocando pela via principal, ETA 4 minutos.",
                                        "%s QAP. Estou perto, cubro o outro lado." };
            static const char* kFin[] = { "Unidades %s e %s deslocando para apoiar. Informem ao chegar.",
                                          "Copom QSL. %s e %s a caminho de voce. Mantenha a posicao.",
                                          "Apoio confirmado: %s e %s a caminho. Mantenha o radio aberto." };
            if (!playerSpoke) ChatEnqueue(600, kPlayerLabel, kind == 2 ? ChatPick(kPlayer2) : ChatPick(kPlayer0));
            ChatEnqueue(RandInt(2500, 4000), kCopLabel, ChatPick(kAck));
            std::snprintf(b, sizeof(b), ChatPick(kA), s_respA.c_str());
            ChatEnqueue(RandInt(3000, 5000), s_respA, b);
            std::snprintf(b, sizeof(b), ChatPick(kB), s_respB.c_str());
            ChatEnqueue(RandInt(3000, 5000), s_respB, b);
            std::snprintf(b, sizeof(b), ChatPick(kFin), s_respA.c_str(), s_respB.c_str());
            ChatEnqueue(RandInt(3000, 4500), kCopLabel, b);
        }
        else if (kind == 1)
        {
            static const char* kPlayer[] = { "Copom, solicito apoio aereo na minha posicao.",
                                             "Copom, preciso do Aguia aqui. Suspeito em fuga." };
            static const char* kAck[] = { "Copom QSL. Acionando o Aguia. Aguarde.",
                                          "Copom na escuta. Helicoptero Aguia sera acionado agora." };
            static const char* kHeli[] = { "Aguia 01 QSL, Copom. Decolando agora. Visual da regiao em 2 minutos.",
                                           "Aguia 01 QAP. A caminho da sua posicao, ETA 3 minutos." };
            static const char* kFin[] = { "Aguia 01 a caminho. Mantenha a posicao e sinalize se precisar.",
                                          "Copom QSL. Aguia 01 em deslocamento, mantenha o radio aberto." };
            if (!playerSpoke) ChatEnqueue(600, kPlayerLabel, ChatPick(kPlayer));
            if (HELI_MESSAGES_ENABLED == 1)   // V225: sem respostas sobre o helicoptero quando desligado
            {
                ChatEnqueue(RandInt(2500, 4000), kCopLabel, ChatPick(kAck));
                ChatEnqueue(RandInt(3000, 5000), "AGUIA-01", ChatPick(kHeli));
                ChatEnqueue(RandInt(3000, 4500), kCopLabel, ChatPick(kFin));
            }
        }
        else
        {
            // 3 = SAMU | 4 = IML | 5 = bombeiros (nao tem "chegada" real, entao a chegada e simulada)
            const char* base   = (kind == 3) ? "SAMU" : (kind == 4) ? "IML" : "BOMBEIROS";
            const std::string svc = ChatServiceLabel(base);
            static const char* kPlayer3[] = { "Copom, preciso de ambulancia na minha posicao.",
                                              "Copom, solicito o SAMU. Ha vitima no local." };
            static const char* kPlayer4[] = { "Copom, solicito o IML no local.",
                                              "Copom, preciso da pericia e do IML na minha posicao." };
            static const char* kPlayer5[] = { "Copom, preciso dos bombeiros na minha posicao.",
                                              "Copom, solicito o caminhao de bombeiros. Ha fogo no local." };
            const char* player = (kind == 3) ? ChatPick(kPlayer3) : (kind == 4) ? ChatPick(kPlayer4) : ChatPick(kPlayer5);
            const char* ack    = (kind == 3) ? "Copom QSL. SAMU acionado, mantenha a vitima estavel."
                               : (kind == 4) ? "Copom QSL. IML acionado. Mantenha o local isolado."
                                             : "Copom QSL. Bombeiros acionados. Afaste-se do fogo.";
            const char* go     = (kind == 3) ? "%s QSL, Copom. Saindo da base, ETA 4 minutos."
                               : (kind == 4) ? "%s QSL, Copom. Equipe a caminho, ETA 6 minutos."
                                             : "%s QSL, Copom. Caminhao saindo, ETA 5 minutos.";
            const char* there  = (kind == 3) ? "%s chegando ao local. Preparando o atendimento."
                               : (kind == 4) ? "%s no local. Aguardando a liberacao da pericia."
                                             : "%s no local. Iniciando o combate ao fogo.";
            if (!playerSpoke) ChatEnqueue(600, kPlayerLabel, player);
            ChatEnqueue(RandInt(2500, 4000), kCopLabel, ack);
            std::snprintf(b, sizeof(b), go, svc.c_str());
            ChatEnqueue(RandInt(3000, 5000), svc, b);
            std::snprintf(b, sizeof(b), there, svc.c_str());
            ChatEnqueue(RandInt(16000, 26000), svc, b);
        }
        return true;
    }

    void ChatBackupArrived(int kind)
    {
        if (s_arriveCdMs > 0) return;
        s_arriveCdMs = 4000;

        if (kind == 1)
        {
            if (HELI_MESSAGES_ENABLED != 1) return;   // V224: mensagens do helicoptero desligadas por padrao
            static const char* kHeli[] = { "Aguia 01 com visual da sua posicao. Orbitando a area.",
                                           "Aguia 01 no local. Acompanhando os suspeitos do alto.",
                                           "Aguia 01 sobre a regiao. Informe se precisar de iluminacao." };
            ChatEnqueue(RandInt(1500, 3500), "AGUIA-01", ChatPick(kHeli), true);
            return;
        }
        std::string who;
        if (s_respLeft > 0) { who = (s_respLeft == 2) ? s_respA : s_respB; s_respLeft--; }
        else { std::string u[3]; ChatPickUnits(1, u); who = u[0]; }

        static const char* kArr[] = { "%s no local. Cobrindo a sua posicao.",
                                      "%s chegando. Assumindo a cobertura.",
                                      "%s no local, pronto para apoiar.",
                                      "%s chegou. Sem novidades, aguardando suas ordens." };
        char b[160];
        std::snprintf(b, sizeof(b), ChatPick(kArr), who.c_str());
        ChatEnqueue(RandInt(1500, 3500), who, b, true);
    }

    void ChatUpdate(int dtMs)
    {
        if (s_reqCdMs > 0)    s_reqCdMs    -= dtMs;
        if (s_arriveCdMs > 0) s_arriveCdMs -= dtMs;
        if (s_sendCdMs > 0)   s_sendCdMs   -= dtMs;
        if (s_supCdMs > 0)    s_supCdMs    -= dtMs;
        if (!s_chatQueue.empty())
        {
            s_chatIdleMs = 0;
            ChatQueued& q = s_chatQueue.front();
            q.delayMs -= dtMs;
            if (q.delayMs <= 0)
            {
                ChatQueued done = q;
                s_chatQueue.erase(s_chatQueue.begin());
                ChatPost(done.unit, done.text);
            }
            return;
        }
        s_chatIdleMs += dtMs;
        if (s_chatIdleMs >= s_chatGapMs)
        {
            s_chatIdleMs = 0;
            s_chatGapMs = RandInt(20000, 55000);   // proxima conversa daqui a 20-55 s
            ChatStartThread();
        }
    }

    // Chegou ocorrencia nova: as vezes uma unidade comenta no chat
    void ChatReactNewCall(int entryId)
    {
        if (RandInt(0, 99) >= 45) return;
        char buf[128];
        // metade dos avisos vem do Copom
        if (RandInt(0, 99) < 50)
        {
            static const char* kCopFmt[] = {
                "Copom para todas as unidades. Novo chamado #%02d em aberto na regiao. Unidade livre, assuma.",
                "Chamado #%02d aguardando atendimento. Unidades proximas, confirmem pelo radio.",
                "Copom informa: chamado #%02d sem viatura designada. Quem estiver livre, assuma."
            };
            std::snprintf(buf, sizeof(buf), kCopFmt[Rng()() % 3], entryId);
            ChatEnqueue(RandInt(3000, 8000), kCopLabel, buf, true);
            return;
        }
        // 1 em cada 4 dos comentarios restantes vem do comandante
        if (RandInt(0, 99) < 25)
        {
            static const char* kCmtFmt[] = {
                "Chamado #%02d em aberto. Unidade mais proxima, assuma e confirme no radio.",
                "Atencao, chamado #%02d aguardando atendimento. Quem esta livre?",
                "Chamado #%02d na regiao. Quero uma viatura la o quanto antes."
            };
            std::snprintf(buf, sizeof(buf), kCmtFmt[Rng()() % 3], entryId);
            ChatEnqueue(RandInt(6000, 14000), kCmtCode, buf, true);
            return;
        }
        static const char* kFmt[] = {
            "Ouvi o chamado #%02d no radio, estou longe daqui. Alguem mais proximo assume?",
            "Chamado #%02d visto no computador. Estou empenhado em outra ocorrencia.",
            "Novo chamado #%02d na regiao. Quem estiver livre, assuma."
        };
        std::snprintf(buf, sizeof(buf), kFmt[Rng()() % 3], entryId);
        ChatEnqueue(RandInt(6000, 14000), kChatPool[Rng()() % (sizeof(kChatPool) / sizeof(kChatPool[0]))], buf, true);
    }

    // Uma viatura atendeu a ocorrencia que voce nao aceitou: ela avisa no chat
    void ChatReactAttended(int entryId, const std::string& unit)
    {
        if (unit.empty()) return;
        static const char* kFmt[] = {
            "Ocorrencia #%02d atendida. Situacao sob controle, local liberado.",
            "Chegamos na ocorrencia #%02d. Tudo resolvido, sem feridos.",
            "Ocorrencia #%02d finalizada por aqui. Seguimos em patrulha."
        };
        char buf[128];
        std::snprintf(buf, sizeof(buf), kFmt[Rng()() % 3], entryId);
        // o Copom confirma logo depois (entra na fila antes, assim a ordem final e: unidade -> Copom)
        char cop[128];
        std::snprintf(cop, sizeof(cop), "%s, Copom QSL. Ocorrencia #%02d encerrada. Unidade disponivel.",
                      unit.c_str(), entryId);
        ChatEnqueue(RandInt(3000, 7000), kCopLabel, cop, true);
        ChatEnqueue(RandInt(3000, 8000), unit, buf, true);
    }

    // ------------------------------------------------------------------
    // V131 - VOCE ESCREVE NO CHAT (teclado ou mensagens rapidas) E AS UNIDADES RESPONDEM
    // ------------------------------------------------------------------

    // Deixa so o que a fonte do jogo aceita: ASCII, sem acento e sem til ('~' e usado para cores).
    std::string ChatSanitize(const std::string& in)
    {
        std::string out;
        out.reserve(in.size());
        for (size_t i = 0; i < in.size();)
        {
            const unsigned char c = (unsigned char)in[i];
            if (c < 0x80)
            {
                if (c == '~') { i++; continue; }
                out.push_back(c < 32 ? ' ' : (char)c);
                i++;
            }
            else if (c == 0xC3 && i + 1 < in.size())
            {
                const unsigned char d = (unsigned char)in[i + 1];
                char r = 0;
                if      (d >= 0x80 && d <= 0x85) r = 'A';
                else if (d == 0x87)              r = 'C';
                else if (d >= 0x88 && d <= 0x8B) r = 'E';
                else if (d >= 0x8C && d <= 0x8F) r = 'I';
                else if (d == 0x91)              r = 'N';
                else if (d >= 0x92 && d <= 0x96) r = 'O';
                else if (d >= 0x99 && d <= 0x9C) r = 'U';
                else if (d == 0x9D)              r = 'Y';
                else if (d >= 0xA0 && d <= 0xA5) r = 'a';
                else if (d == 0xA7)              r = 'c';
                else if (d >= 0xA8 && d <= 0xAB) r = 'e';
                else if (d >= 0xAC && d <= 0xAF) r = 'i';
                else if (d == 0xB1)              r = 'n';
                else if (d >= 0xB2 && d <= 0xB6) r = 'o';
                else if (d >= 0xB9 && d <= 0xBC) r = 'u';
                else if (d == 0xBD || d == 0xBF) r = 'y';
                if (r) out.push_back(r);
                i += 2;
            }
            else
            {
                // qualquer outro caractere nao ASCII (emoji, etc.): descarta a sequencia UTF-8 inteira
                i += (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : 2;
            }
        }
        // colapsa espacos e apara as pontas
        std::string t;
        for (char ch : out)
        {
            if (ch == ' ' && (t.empty() || t.back() == ' ')) continue;
            t.push_back(ch);
        }
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (t.size() > kMaxTypedChars) { t.resize(kMaxTypedChars); while (!t.empty() && t.back() == ' ') t.pop_back(); }
        return t;
    }

    bool CcHas(const std::string& t, const char* w) { return t.find(w) != std::string::npos; }
    // palavra inteira (para palavras curtas como "oi", "qth")
    bool CcWord(const std::string& t, const char* w)
    {
        const size_t n = std::strlen(w);
        size_t p = 0;
        while ((p = t.find(w, p)) != std::string::npos)
        {
            const bool l = (p == 0) || !std::isalnum((unsigned char)t[p - 1]);
            const bool r = (p + n >= t.size()) || !std::isalnum((unsigned char)t[p + n]);
            if (l && r) return true;
            p++;
        }
        return false;
    }

    // Descobre o assunto da mensagem digitada (palavras-chave, sem acento). A ordem e a prioridade.
    int ChatClassify(const std::string& raw)
    {
        std::string t = raw;
        for (auto& ch : t) ch = (char)std::tolower((unsigned char)ch);

        if (CcWord(t, "tiro") || CcWord(t, "tiros") || CcHas(t, "tiroteio") || CcHas(t, "disparo") ||
            CcHas(t, "atirando") || CcHas(t, "atiraram") || CcHas(t, "baleado")) return CC_SHOTS;
        if (CcHas(t, "ambulancia") || CcHas(t, "samu") || CcHas(t, "ferido") || CcHas(t, "resgate") ||
            CcHas(t, "medico") || CcHas(t, "vitima")) return CC_AMBU;
        if (CcHas(t, "bombeiro") || CcHas(t, "incendio") || CcHas(t, "fogo") || CcHas(t, "pegando fogo")) return CC_FIRE;
        if (CcWord(t, "iml") || CcHas(t, "pericia") || CcHas(t, "cadaver") || CcWord(t, "corpo") || CcHas(t, "morto")) return CC_IML;
        if (CcHas(t, "aguia") || CcHas(t, "helicopt") || CcHas(t, "apoio aereo") || CcHas(t, "aereo")) return CC_HELI;
        if (CcHas(t, "apoio") || CcHas(t, "reforco") || CcHas(t, "socorro") || CcHas(t, "ajuda") ||
            CcHas(t, "backup")) return CC_SUPPORT;
        if (CcHas(t, "fuga") || CcHas(t, "fugindo") || CcHas(t, "fugiu") || CcHas(t, "persegu") ||
            CcHas(t, "acompanhamento") || CcHas(t, "acompanhando")) return CC_CHASE;
        if (CcHas(t, "placa") || CcHas(t, "consulta") || CcHas(t, "roubado") || CcHas(t, "furtado")) return CC_PLATE;
        if (CcHas(t, "guincho") || CcHas(t, "reboque")) return CC_TOW;
        if (CcHas(t, "conduz") || CcHas(t, "preso") || CcHas(t, "detido") || CcHas(t, "delegacia") ||
            CcHas(t, "algemado")) return CC_ARREST;
        if (CcHas(t, "abord") || CcHas(t, "revista") || CcHas(t, "suspeit") || CcHas(t, "blitz")) return CC_STOP;
        if (CcWord(t, "qth") || CcHas(t, "posicao") || CcHas(t, "localizacao") || CcHas(t, "onde estou") ||
            CcHas(t, "endereco")) return CC_QTH;
        if (CcHas(t, "controle") || CcHas(t, "resolvido") || CcHas(t, "finalizad") || CcHas(t, "encerrad") ||
            CcHas(t, "codigo 4") || CcHas(t, "tudo certo") || CcHas(t, "sem alteracao") || CcHas(t, "tranquilo")) return CC_DONE;
        if (CcHas(t, "teste de radio") || CcHas(t, "me recebe") || CcHas(t, "5 por 5") || CcHas(t, "copiou") ||
            CcHas(t, "radio check")) return CC_RADIO;
        if (CcHas(t, "comandante") || CcWord(t, "cmt") || CcHas(t, "coronel")) return CC_CMT;
        if (CcHas(t, "corregedoria")) return CC_COR;
        if (CcHas(t, "combustivel") || CcHas(t, "gasolina") || CcWord(t, "posto") || CcHas(t, "abastec")) return CC_FUEL;
        if (CcHas(t, "cafe") || CcHas(t, "pausa") || CcHas(t, "lanche") || CcHas(t, "marmita") || CcHas(t, "almoco")) return CC_COFFEE;
        if (CcHas(t, "valeu") || CcHas(t, "obrigad") || CcHas(t, "brigad")) return CC_THANKS;
        if (CcHas(t, "bom dia") || CcHas(t, "boa tarde") || CcHas(t, "boa noite") || CcWord(t, "oi") ||
            CcWord(t, "ola") || CcHas(t, "e ai") || CcHas(t, "tudo bem")) return CC_GREET;
        return CC_GENERIC;
    }

    // Enfileira as respostas das outras unidades / Copom conforme o assunto
    void ChatReply(int cat)
    {
        std::string u[3];
        ChatPickUnits(2, u);
        const std::string cop = kCopLabel;
        auto say = [](int lo, int hi, const std::string& who, const std::string& txt) {
            ChatEnqueue(RandInt(lo, hi), who, txt);
        };

        switch (cat)
        {
        case CC_SUPPORT:
            if (!ChatBackupRequest(0, true))
                say(1500, 3000, cop, "Copom QSL. Apoio ja foi acionado, mantenha a posicao e o radio aberto.");
            break;
        case CC_SHOTS:
            if (ChatBackupRequest(0, true))
                say(3000, 4500, cop, "Todas as unidades: disparos relatados na regiao. Resgate em prontidao.");
            else
                say(1500, 3000, cop, "Copom QSL. Disparos registrados, as unidades da regiao ja foram acionadas.");
            break;
        case CC_AMBU:
            if (!ChatBackupRequest(3, true)) say(1500, 3000, cop, "Copom QSL. Pedido ja registrado, aguarde a equipe.");
            break;
        case CC_FIRE:
            if (!ChatBackupRequest(5, true)) say(1500, 3000, cop, "Copom QSL. Pedido ja registrado, aguarde os bombeiros.");
            break;
        case CC_IML:
            if (!ChatBackupRequest(4, true)) say(1500, 3000, cop, "Copom QSL. Pedido ja registrado, aguarde a equipe.");
            break;
        case CC_HELI:
            if (!ChatBackupRequest(1, true)) say(1500, 3000, cop, "Copom QSL. Aguia ja foi acionado, aguarde.");
            break;
        case CC_QTH:
            say(1500, 3000, cop, "Copom QSL. QTH recebido e registrado. Informe se precisar de apoio.");
            say(3000, 5000, u[0], u[0] + " QAP. Estou a uns " + std::to_string(RandInt(4, 12) * 100) +
                                  " metros de voce, se precisar me chame.");
            break;
        case CC_CHASE:
            say(1500, 3000, cop, "Copom QSL. Atencao todas as unidades, policial em acompanhamento. Radio livre.");
            say(3000, 5000, u[0], u[0] + " QAP. Posso cortar pela via paralela. Passe o sentido do alvo.");
            say(3000, 5000, u[1], u[1] + " tambem na escuta. Informe a velocidade e a direcao do suspeito.");
            break;
        case CC_PLATE:
        {
            say(1500, 2500, cop, "Copom QSL. Consultando a placa, aguarde.");
            const int r = RandInt(0, 99);
            say(5000, 8000, cop,
                r < 55 ? "Placa consultada. Sem restricoes, veiculo e documentacao regulares."
              : r < 85 ? "Atencao: veiculo com restricao de roubo ou furto. Aborde com cautela e peca apoio."
                       : "Placa com licenciamento vencido. Documentacao irregular, proceda conforme o CTB.");
            break;
        }
        case CC_TOW:
        {
            const std::string svc = ChatServiceLabel("GUINCHO");
            say(1500, 3000, cop, "Copom QSL. Guincho acionado. Sinalize o local e aguarde.");
            say(3000, 5000, svc, svc + " QSL, Copom. Saindo da base, ETA " + std::to_string(RandInt(6, 12)) + " minutos.");
            break;
        }
        case CC_STOP:
            say(1500, 3000, cop, "Copom QSL. Abordagem registrada. Mantenha o radio aberto e peca apoio se precisar.");
            say(3500, 6000, u[0], u[0] + " em QAP. Estou perto, se a abordagem esquentar e so chamar.");
            break;
        case CC_ARREST:
            say(1500, 3000, cop, "Copom QSL. Conducao registrada. Siga para a delegacia e informe ao chegar.");
            say(3500, 6000, u[0], u[0] + ": Boa, colega. Se precisar de escolta, me chame.");
            break;
        case CC_DONE:
            say(1500, 3000, cop, "Copom QSL. Ocorrencia encerrada. Voce esta disponivel para novos chamados.");
            if (RandInt(0, 99) < 60) say(3500, 6000, u[0], u[0] + ": Bom trabalho, colega. Seguimos em patrulha.");
            break;
        case CC_RADIO:
            say(1500, 3000, cop, "Copom recebendo 5 por 5. Radio ok.");
            say(3000, 5000, u[0], u[0] + " tambem recebo 5 por 5, colega.");
            break;
        case CC_CMT:
            say(3000, 6000, kCmtCode, "Aqui e o comandante. Fale, estou na escuta.");
            break;
        case CC_COR:
            say(3000, 6000, kCorLabel, "Corregedoria na escuta. Lembrem de manter a camera corporal ligada nas abordagens.");
            break;
        case CC_FUEL:
            say(2000, 4000, u[0], u[0] + ": O posto da zona sul esta aberto e sem fila. Vai la rapido.");
            break;
        case CC_COFFEE:
            say(1500, 3000, cop, "Copom QSL. Pausa autorizada. Mantenha o radio ligado.");
            say(3500, 6000, u[0], u[0] + ": Aproveita e traz um cafe para mim, colega.");
            break;
        case CC_THANKS:
            say(2000, 4000, u[0], u[0] + ": Disponha, colega. Qualquer coisa e so chamar.");
            break;
        case CC_GREET:
        {
            std::time_t tt = std::time(nullptr);
            std::tm* tmv = std::localtime(&tt);
            const int h = tmv ? tmv->tm_hour : 12;
            const char* g = (h < 12) ? "Bom dia" : (h < 18) ? "Boa tarde" : "Boa noite";
            say(2000, 4000, u[0], u[0] + ": " + g + ", colega. Na escuta.");
            if (RandInt(0, 99) < 50) say(3000, 5000, cop, std::string("Copom na escuta. ") + g + " e bom servico.");
            break;
        }
        default:
            say(1500, 3000, cop, "Copom QSL. Mensagem recebida.");
            if (RandInt(0, 99) < 60) say(3000, 5500, u[0], u[0] + ": QAP, na escuta.");
            break;
        }
    }

    // Envia a mensagem do jogador. forcedCat < 0: descobre o assunto pelo texto.
    bool ChatPlayerSend(const std::string& raw, int forcedCat = -1)
    {
        if (s_sendCdMs > 0) return false;
        const std::string text = ChatSanitize(raw);
        if (text.empty()) return false;
        s_sendCdMs = 1200;

        s_chatOff = 0;                          // pula para o fim: ver a sua mensagem e as respostas
        s_chatQueue.clear();                    // a sua mensagem tem prioridade sobre o papo normal
        s_chatIdleMs = 0;
        s_chatGapMs = RandInt(25000, 45000);
        ChatPost(kPlayerLabel, text);           // aparece na hora
        ChatReply(forcedCat >= 0 ? forcedCat : ChatClassify(text));
        return true;
    }

    // Resultado do teclado da tela: vira o rascunho (ENVIAR manda)
    void ChatKeyboardDone(const std::string& result)
    {
        if (!s_kbPending) return;               // outro mod pediu o teclado: ignora
        s_kbPending = false;
        s_draft = ChatSanitize(result);
        s_dirty = true;
    }

    void ChatOpenKeyboard()
    {
#ifdef AML64
        s_kbPending = true;
        if (!MenuCompat_OpenKeyboard(s_draft, [](const std::string& r) { ChatKeyboardDone(r); }))
        {
            s_kbPending = false;
            BottomMessage::AddMessage("Teclado indisponivel. Use as mensagens rapidas.", 4000);
        }
#else
        BottomMessage::AddMessage("Teclado so no 64 bits. Use as mensagens rapidas.", 4000);
#endif
    }

    // ------------------------------------------------------------------
    // Persistencia do historico
    // ------------------------------------------------------------------
    std::string Clean(std::string s)
    {
        for (auto& ch : s) if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';
        return s;
    }

    void SaveHistory()
    {
        try {
            std::ofstream f(HistoryPath(), std::ios::trunc);
            if (!f) return;
            for (auto& e : s_entries)
            {
                f << e.id << '\t' << e.status << '\t' << e.mode << '\t' << e.kind << '\t'
                  << Clean(e.time) << '\t' << Clean(e.type) << '\t'
                  << Clean(e.location) << '\t' << Clean(e.instruction) << '\t' << Clean(e.unit) << '\n';
            }
        } catch (...) {}
    }

    void LoadHistory()
    {
        s_entries.clear();
        s_nextId = 1;
        try {
            std::ifstream f(HistoryPath());
            if (!f) return;
            std::string line;
            while (std::getline(f, line))
            {
                std::vector<std::string> p;
                size_t start = 0;
                while (true)
                {
                    size_t t = line.find('\t', start);
                    if (t == std::string::npos) { p.push_back(line.substr(start)); break; }
                    p.push_back(line.substr(start, t - start));
                    start = t + 1;
                }
                if (p.size() < 8) continue;
                Entry e;
                e.id = std::atoi(p[0].c_str());
                e.status = std::atoi(p[1].c_str());
                e.mode = std::atoi(p[2].c_str());
                e.kind = std::atoi(p[3].c_str());
                e.time = p[4]; e.type = p[5]; e.location = p[6]; e.instruction = p[7];
                if (p.size() > 8) e.unit = p[8];
                // ocorrencia que estava aberta quando o jogo fechou => expirada
                if (e.status == ST_NEW || e.status == ST_ACTIVE) e.status = ST_EXPIRED;
                e.unread = false;
                s_entries.push_back(e);
                if (e.id >= s_nextId) s_nextId = e.id + 1;
            }
        } catch (...) {}
    }

    // ------------------------------------------------------------------
    // Layout / refresh
    // ------------------------------------------------------------------
    float Sc()
    {
        int p = s_panelSize;
        if (p < 30) p = 30;
        if (p > 150) p = 150;
        return p / 100.0f;
    }

    // Todos os filhos usam coordenadas base; aplica escala em tudo ao reposicionar.
    // Para manter simples, guardamos o layout base e reaplicamos com Sc().
    struct Lay { IContainer* c; float x, y, w, h, font; };
    std::vector<Lay> s_lay;

    void Reg(IContainer* c, float x, float y, float w, float h, float font = 0.f)
    {
        if (!c) return;
        s_lay.push_back({ c, x, y, w, h, font });
    }

    void ApplyScale()
    {
        float s = Sc();
        for (auto& l : s_lay)
        {
            if (!l.c) continue;
            l.c->localOffset = CVector2D(l.x * s, l.y * s);
            l.c->size = CVector2D(l.w * s, l.h * s);
            if (l.font > 0.f) l.c->textFont.fontSize = l.font * s;
        }
        if (s_root)
        {
            s_root->size = CVector2D(kPanelW * s, kPanelH * s);
            s_root->localOffset = CVector2D(s_panelX, s_panelY);
        }
        if (s_handle)
        {
            s_handle->size = CVector2D(720 * s, 74 * s);
            s_handle->localOffset = CVector2D(s_panelX + 20 * s, s_panelY + 20 * s);
        }
    }

    bool CanAcceptNow();
    bool EntryCanAccept(const Entry& e);
    Entry* AcceptCandidate();
    void SetVisible(IContainer* c, bool v) { if (c) c->isVisible = v; }

    // V133: pede apoio pelo computador (mesmas funcoes do radio: RadioWindow::RequestSupport)
    void DoSupport(int idx)
    {
        if (idx < 0 || idx >= kSupCount) return;
        const SupItem& it = kSup[idx];

        if (s_supCdMs > 0)
        {
            BottomMessage::SetMessage(GetTranslatedText("t_wait_before_backup"), 2000);
            return;
        }

        if (it.menu)
        {
            // viatura / IML: abre a lista de escolha, entao o computador fecha (como o radio fecha)
            BoardComputer::Close();
            s_supCdMs = 1500;
            RadioWindow::RequestSupport(it.id);
            return;
        }

        if (!RadioWindow::RequestSupport(it.id)) return;   // ex.: QTH sem suspeitos (o aviso ja foi mostrado)

        s_supCdMs = 8000;
        // vai para o CHAT para voce ver o Copom e as unidades respondendo
        s_filter = 3; s_page = 0; s_chatOff = 0; s_detailId = -1; s_qrOpen = false;
        s_dirty = true;
    }

    void Refresh()
    {
        if (!s_root) return;

        const bool detail = s_detailId >= 0 && FindEntry(s_detailId);
        if (!detail) s_detailId = -1;

        const bool chat = !detail && s_filter == 3;   // aba CHAT (conversa entre unidades)
        const bool support = !detail && s_filter == 4; // aba APOIO (pedir apoio como no radio)

        // abas
        static const char* tabNames[5] = { "TODAS", "ATIVAS", "HISTORICO", "CHAT", "APOIO" };
        for (int i = 0; i < kTabCount; i++)
        {
            SetVisible(s_tab[i].c, !detail);
            if (s_tab[i].lbl)
            {
                if (i == 3 && !chat && ChatUnread() > 0)
                    s_tab[i].lbl->text = std::string("CHAT +") + std::to_string(std::min(ChatUnread(), 99));
                else
                    s_tab[i].lbl->text = tabNames[i];
            }
            if (s_tab[i].c) MakeSafeBg(s_tab[i].c, Tex(i == s_filter ? "btn_sel.png" : "btn_dark.png"));
        }

        auto ids = FilteredIds();
        int pages = (int)((ids.size() + kRows - 1) / kRows);
        if (pages < 1) pages = 1;
        if (s_page >= pages) s_page = pages - 1;
        if (s_page < 0) s_page = 0;

        // barra de status
        {
            int active = 0;
            for (auto& e : s_entries) if (e.status == ST_NEW || e.status == ST_ACTIVE) active++;
            char buf[128];
            if (support)
                std::snprintf(buf, sizeof(buf), "APOIO - COMO NO RADIO DA VIATURA");
            else if (chat)
                std::snprintf(buf, sizeof(buf), "UNIDADES NO AR: %d   MENSAGENS: %d",
                              (int)(sizeof(kUnits) / sizeof(kUnits[0])) + 2, (int)s_chat.size());   // +2 = Corregedoria e Copom
            else
                std::snprintf(buf, sizeof(buf), "TOTAL: %d   ATIVAS: %d   NOVAS: %d",
                              (int)s_entries.size(), active, UnreadCount());
            if (s_statusLbl) s_statusLbl->text = buf;
        }

        // linhas da lista
        for (int r = 0; r < kRows; r++)
        {
            Row& row = s_rows[r];
            int idx = s_page * kRows + r;
            if (detail || chat || support || idx >= (int)ids.size())
            {
                SetVisible(row.c, false);
                row.entryId = -1;
                continue;
            }
            Entry* e = FindEntry(ids[idx]);
            if (!e) { SetVisible(row.c, false); row.entryId = -1; continue; }
            row.entryId = e->id;
            SetVisible(row.c, true);
            MakeSafeBg(row.c, Tex(StatusTex(e->status)));
            char head[96];
            std::snprintf(head, sizeof(head), "#%02d   %s   %s", e->id, e->time.c_str(), ModeName(e->mode));
            row.l1->text = head;
            row.l2->text = Trunc(e->type, 46);
            row.st->text = StatusText(*e);
            row.st->textFont.color = StatusColor(e->status);
        }

        SetVisible(s_emptyLbl, !detail && !chat && !support && ids.empty());

        // chat entre unidades: mais antiga em cima, mais nova embaixo
        const int chatN = (int)s_chat.size();
        s_chatOff = std::clamp(s_chatOff, 0, std::max(0, chatN - kChatRows));
        const int chatEnd = chatN - s_chatOff;                    // exclusivo
        const int chatStart = std::max(0, chatEnd - kChatRows);
        for (int r = 0; r < kChatRows; r++)
        {
            ChatRow& cr = s_crows[r];
            const int idx = chatStart + r;
            if (!chat || s_qrOpen || idx >= chatEnd) { SetVisible(cr.c, false); continue; }
            const ChatMsg& m = s_chat[idx];
            SetVisible(cr.c, true);
            if (cr.hd) cr.hd->text = m.unit;
            if (cr.tm) cr.tm->text = m.time;
            std::vector<std::string> cl;
            WrapText(m.text, 54, 2, cl);
            if (cr.t1) cr.t1->text = cl[0];
            if (cr.t2) cr.t2->text = cl[1];
        }
        SetVisible(s_chatEmpty, chat && chatN == 0 && !s_qrOpen);

        // V131: barra de digitar + mensagens rapidas (so na aba CHAT)
        {
            SetVisible(s_inField.c, chat);
            SetVisible(s_inQuick.c, chat);
            SetVisible(s_inSend.c, chat);
            for (auto& qb : s_qr) SetVisible(qb.c, chat && s_qrOpen);
            if (s_inField.lbl)
            {
                if (s_draft.empty())
                {
                    s_inField.lbl->text = "TOQUE AQUI PARA DIGITAR...";
                    s_inField.lbl->textFont.color = CRGBA(170, 170, 170);
                }
                else
                {
                    std::string shown = s_draft;
                    if (shown.size() > 34) shown = "..." + shown.substr(shown.size() - 31);   // mostra o fim do texto
                    s_inField.lbl->text = shown;
                    s_inField.lbl->textFont.color = CRGBA(255, 255, 255);
                }
            }
            if (s_inQuick.lbl) s_inQuick.lbl->text = s_qrOpen ? "VOLTAR" : "RAPIDAS";
            if (s_inSend.c) MakeSafeBg(s_inSend.c, Tex(s_draft.empty() ? "btn_dark.png" : "btn_sel.png"));
        }

        // V133: botoes da aba APOIO
        for (auto& sb : s_sup) SetVisible(sb.c, support);
        SetVisible(s_supHint, support);

        // paginacao (a aba APOIO nao tem paginas)
        SetVisible(s_prev.c, !detail && !support);
        SetVisible(s_next.c, !detail && !support);
        SetVisible(s_pageLbl, !detail && !support);
        if (s_prev.lbl) s_prev.lbl->text = chat ? "< ANTIGAS" : "< ANTERIOR";
        if (s_next.lbl) s_next.lbl->text = chat ? "NOVAS >" : "PROXIMA >";
        if (s_pageLbl)
        {
            char buf[48];
            if (chat)
                std::snprintf(buf, sizeof(buf), "MSG %d-%d / %d", chatN ? chatStart + 1 : 0, chatEnd, chatN);
            else
                std::snprintf(buf, sizeof(buf), "PAG %d/%d", s_page + 1, pages);
            s_pageLbl->text = buf;
        }

        // detalhe
        SetVisible(s_back.c, detail);
        {
            const bool canAcc = CanAcceptNow();
            s_lastCanAccept = canAcc;
            SetVisible(s_accept.c, !detail && canAcc);
            if (s_accept.lbl && canAcc)
            {
                if (Entry* pe = AcceptCandidate())
                {
                    char b[40]; std::snprintf(b, sizeof(b), "ACEITAR #%02d", pe->id);
                    s_accept.lbl->text = b;
                }
            }
            Entry* de = detail ? FindEntry(s_detailId) : nullptr;
            SetVisible(s_acceptD.c, de && EntryCanAccept(*de));
            SetVisible(s_cancelD.c, de && (de->id == s_pendingId || de->id == s_activeId || de->id == s_stolenId));
        }
        for (auto* d : s_detail) SetVisible(d, detail);
        if (detail)
        {
            Entry* e = FindEntry(s_detailId);
            char buf[128];
            std::snprintf(buf, sizeof(buf), "OCORRENCIA #%02d", e->id);
            s_detail[0]->text = buf;
            std::snprintf(buf, sizeof(buf), "Horario: %s     Servico: %s", e->time.c_str(), ModeName(e->mode));
            s_detail[1]->text = buf;
            s_detail[2]->text = std::string("Situacao: ") + StatusText(*e);
            s_detail[2]->textFont.color = StatusColor(e->status);
            std::vector<std::string> ln;
            WrapText(std::string("Chamado: ") + e->type, 52, 3, ln);
            s_detail[3]->text = ln[0]; s_detail[4]->text = ln[1]; s_detail[5]->text = ln[2];
            s_detail[6]->text = Trunc(std::string("Local: ") + e->location, 52);
            s_detail[7]->text = Trunc(std::string("Ordem: ") + e->instruction, 52);
        }
    }

    // Pode aceitar esta ocorrencia agora?
    //  - a que acabou de chegar (chamado do radio ainda pendente), ou
    //  - uma que voce cancelou e voltou a ficar ATIVA (ate expirar).
    bool EntryCanAccept(const Entry& e)
    {
        if (e.status != ST_NEW || Callouts::IsInCallout()) return false;
        if (e.id == s_pendingId) return Callouts::HasCalloutToAccept();
        return e.reopened && e.callout && !Callouts::HasCalloutToAccept();
    }

    // Ocorrencia que o botao ACEITAR da lista vai aceitar (a pendente; senao a reativada mais nova)
    Entry* AcceptCandidate()
    {
        if (Entry* pe = FindEntry(s_pendingId)) if (EntryCanAccept(*pe)) return pe;
        for (int i = (int)s_entries.size() - 1; i >= 0; --i)
            if (EntryCanAccept(s_entries[i])) return &s_entries[i];
        return nullptr;
    }

    bool CanAcceptNow() { return AcceptCandidate() != nullptr; }

    void DoAccept(int entryId = -1)
    {
        Entry* e = entryId >= 0 ? FindEntry(entryId) : AcceptCandidate();
        if (!e || !EntryCanAccept(*e))
        {
            BottomMessage::SetMessage(GetTranslatedText("t_no_callout_to_accept"), 2000);
            s_dirty = true;
            return;
        }
        if (e->id == s_pendingId)
        {
            Callouts::AcceptCallout();
        }
        else
        {
            // ocorrencia cancelada que voltou a ficar ativa: aceita de novo
            s_pendingId = e->id;
            if (!Callouts::AcceptSpecific(e->callout))
            {
                s_pendingId = -1;
                BottomMessage::SetMessage(GetTranslatedText("t_cannot_accept_now"), 2000);
                s_dirty = true;
                return;
            }
            e->reopened = false;
        }
        BoardComputer::Close();   // fecha o computador para voce poder dirigir (igual ao radio)
    }

    void DoCancel()
    {
        Callouts::CancelPendingOrActive();
        s_dirty = true;
    }

    void ApplyBadge()
    {
        s_needBadgeRefresh = false;
        if (!s_badge) return;
        const std::string path = s_showBadge ? BadgePath() : std::string();
        if (path.empty())
        {
            s_badge->isVisible = false;   // sem PNG: nao desenha quadrado nenhum
            return;
        }
        s_badge->isVisible = true;
        MakeSafeBg(s_badge, path);
    }

    // ------------------------------------------------------------------
    // Construcao do painel (uma vez, sob demanda)
    // ------------------------------------------------------------------
    void BuildPanel()
    {
        if (s_root || !menuSZK) return;
        auto* top = menuSZK->GetRootContainer();
        if (!top) return;
        s_lay.clear();

        const CRGBA gold(205, 18, 30, 255);   // vermelho PMESP
        const CRGBA navy(14, 14, 16, 255);    // tela preta

        // moldura preta
        s_root = menuSZK->CreateContainer("board_computer");
        s_root->localOffset = CVector2D(s_panelX, s_panelY);
        s_root->size = CVector2D(kPanelW, kPanelH);
        s_root->drawBackground = true;
        s_root->backgroundColor = CRGBA(6, 6, 7, 250);
        s_root->clickThroughMode = ClickThroughMode::CantClickThrough;
        s_root->hideWhenPauseGame = true;
        s_root->isVisible = false;
        top->AddChild(s_root);

        // tela
        s_screen = MakeBox(s_root, "bc_screen", 20, 20, 720, 630, navy);
        Reg(s_screen, 20, 20, 720, 630);

        // cabecalho
        s_badge = MakeBox(s_screen, "bc_badge", 14, 6, 62, 62, CRGBA(0, 0, 0, 255));  // ApplyBadge desliga o fundo se houver PNG
        Reg(s_badge, 14, 6, 62, 62);
        s_needBadgeRefresh = true;   // aplica o PNG da pasta assets/computer/badge/ (ou esconde se nao houver)

        s_title = MakeLabel(s_screen, "bc_title", 90, 6, 616, 40, 1.9f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_RIGHT);
        s_title->text = "POLICIA MILITAR";
        Reg(s_title, 90, 6, 616, 40, 1.9f);

        s_subtitle = MakeLabel(s_screen, "bc_sub", 90, 44, 616, 24, 1.0f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_RIGHT);
        s_subtitle->text = "ESTADO DE SAO PAULO  -  COMPUTADOR DE BORDO";
        Reg(s_subtitle, 90, 44, 616, 24, 1.0f);

        auto* line1 = MakeBox(s_screen, "bc_line1", 0, 74, 720, 6, gold);
        Reg(line1, 0, 74, 720, 6);

        // barra de status (borda dourada)
        auto* sbOuter = MakeBox(s_screen, "bc_sb_o", 14, 90, 692, 44, gold);
        Reg(sbOuter, 14, 90, 692, 44);
        s_statusBar = MakeBox(sbOuter, "bc_sb_i", 3, 3, 686, 38, navy);
        Reg(s_statusBar, 3, 3, 686, 38);
        s_statusLbl = MakeLabel(s_statusBar, "bc_sb_l", 10, 0, 480, 38, 1.1f, CRGBA(255, 255, 255));
        Reg(s_statusLbl, 10, 0, 480, 38, 1.1f);
        MakeButton(s_screen, s_accept, "bc_accept", 506, 94, 196, 36, "ACEITAR", "btn_sel.png", []() { DoAccept(); });
        Reg(s_accept.c, 506, 94, 196, 36);
        Reg(s_accept.lbl, 0, 0, 196, 36, 1.1f);
        s_accept.c->isVisible = false;

        // abas
        const char* tabTag[5] = { "bc_tab0", "bc_tab1", "bc_tab2", "bc_tab3", "bc_tab4" };
        for (int i = 0; i < kTabCount; i++)
        {
            int f = i;
            float x = 14 + i * 139;
            MakeButton(s_screen, s_tab[i], tabTag[i], x, 144, 133, 42, "", "btn_red.png", [f]() {
                s_filter = f; s_page = 0; s_chatOff = 0; s_detailId = -1; s_qrOpen = false; s_dirty = true;
            });
            Reg(s_tab[i].c, x, 144, 133, 42);
            Reg(s_tab[i].lbl, 0, 0, 133, 42, 1.0f);
        }

        // linhas
        for (int r = 0; r < kRows; r++)
        {
            Row& row = s_rows[r];
            float y = 196 + r * 60;
            row.c = menuSZK->CreateContainer("bc_row");
            row.c->localOffset = CVector2D(14, y);
            row.c->size = CVector2D(692, 54);
            row.c->drawBackground = true;
            row.c->backgroundColor = CRGBA(0, 0, 0, 255);
            row.c->highlightColor = CRGBA(255, 255, 255, 60);
            row.c->clickThroughMode = ClickThroughMode::CantClickThrough;
            MakeSafeBg(row.c, Tex("btn_red.png"));
            int rr = r;
            row.c->onClick->Add([rr]() {
                if (WidgetUIGlobals::dragMode) return;
                int id = s_rows[rr].entryId;
                if (id < 0) return;
                if (Entry* e = FindEntry(id)) { e->unread = false; }
                s_detailId = id;
                s_dirty = true;
            });
            s_screen->AddChild(row.c);
            Reg(row.c, 14, y, 692, 54);

            row.l1 = MakeLabel(row.c, "bc_r1", 20, 2, 420, 26, 1.15f, CRGBA(255, 255, 255));
            Reg(row.l1, 20, 2, 420, 26, 1.15f);
            row.l2 = MakeLabel(row.c, "bc_r2", 20, 26, 640, 26, 1.05f, CRGBA(240, 240, 240));
            Reg(row.l2, 20, 26, 640, 26, 1.05f);
            row.st = MakeLabel(row.c, "bc_rs", 400, 2, 270, 26, 1.1f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_RIGHT);
            Reg(row.st, 400, 2, 270, 26, 1.1f);
            SetVisible(row.c, false);
        }

        s_emptyLbl = MakeLabel(s_screen, "bc_empty", 14, 300, 692, 40, 1.3f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_CENTER);
        s_emptyLbl->text = "NENHUMA OCORRENCIA REGISTRADA";
        Reg(s_emptyLbl, 14, 300, 692, 40, 1.3f);

        // aba CHAT: 4 mensagens por tela (cabecalho = codigo da unidade + horario, mais 2 linhas de texto)
        for (int r = 0; r < kChatRows; r++)
        {
            ChatRow& cr = s_crows[r];
            const float y = 196 + r * 74;
            cr.c = menuSZK->CreateContainer("bc_crow");
            cr.c->localOffset = CVector2D(14, y);
            cr.c->size = CVector2D(692, 70);
            cr.c->drawBackground = true;
            cr.c->backgroundColor = CRGBA(0, 0, 0, 255);
            cr.c->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
            MakeSafeBg(cr.c, Tex("btn_dark.png"));
            s_screen->AddChild(cr.c);
            Reg(cr.c, 14, y, 692, 70);

            cr.hd = MakeLabel(cr.c, "bc_ch", 20, 2, 360, 22, 1.1f, CRGBA(255, 255, 255));
            Reg(cr.hd, 20, 2, 360, 22, 1.1f);
            cr.tm = MakeLabel(cr.c, "bc_ct", 400, 2, 270, 22, 1.0f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_RIGHT);
            Reg(cr.tm, 400, 2, 270, 22, 1.0f);
            cr.t1 = MakeLabel(cr.c, "bc_c1", 20, 24, 660, 23, 1.0f, CRGBA(240, 240, 240));
            Reg(cr.t1, 20, 24, 660, 23, 1.0f);
            cr.t2 = MakeLabel(cr.c, "bc_c2", 20, 47, 660, 23, 1.0f, CRGBA(240, 240, 240));
            Reg(cr.t2, 20, 47, 660, 23, 1.0f);
            SetVisible(cr.c, false);
        }
        s_chatEmpty = MakeLabel(s_screen, "bc_cempty", 14, 300, 692, 40, 1.3f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_CENTER);
        s_chatEmpty->text = "SEM MENSAGENS NO RADIO";
        Reg(s_chatEmpty, 14, 300, 692, 40, 1.3f);
        s_chatEmpty->isVisible = false;

        // V131: barra de digitar (campo | RAPIDAS | ENVIAR) - so aparece na aba CHAT
        MakeButton(s_screen, s_inField, "bc_infield", 14, 494, 430, 42, "", "btn_dark.png", []() {
            s_qrOpen = false; s_dirty = true;
            ChatOpenKeyboard();                     // abre o teclado da tela; o texto vira rascunho
        });
        Reg(s_inField.c, 14, 494, 430, 42);
        if (s_inField.lbl)
        {
            s_inField.lbl->textHorizontalAlign = HorizontalAlign::Left;
            s_inField.lbl->textFont.align = eFontAlignment::ALIGN_LEFT;
        }
        Reg(s_inField.lbl, 12, 0, 406, 42, 1.0f);
        s_inField.c->isVisible = false;

        MakeButton(s_screen, s_inQuick, "bc_inquick", 452, 494, 130, 42, "RAPIDAS", "btn_red.png", []() {
            s_qrOpen = !s_qrOpen; s_dirty = true;
        });
        Reg(s_inQuick.c, 452, 494, 130, 42);
        Reg(s_inQuick.lbl, 0, 0, 130, 42, 1.1f);
        s_inQuick.c->isVisible = false;

        MakeButton(s_screen, s_inSend, "bc_insend", 590, 494, 116, 42, "ENVIAR", "btn_sel.png", []() {
            if (s_draft.empty())
            {
                BottomMessage::AddMessage("Digite uma mensagem ou use as RAPIDAS.", 3000);
                return;
            }
            const std::string t = s_draft;
            if (ChatPlayerSend(t)) { s_draft.clear(); s_qrOpen = false; s_dirty = true; }
        });
        Reg(s_inSend.c, 590, 494, 116, 42);
        Reg(s_inSend.lbl, 0, 0, 116, 42, 1.1f);
        s_inSend.c->isVisible = false;

        // mensagens rapidas: 2 colunas x 6 linhas por cima da lista do chat
        for (int i = 0; i < kQuickCount; i++)
        {
            const float qx = 14.f + (i % 2) * 352.f;
            const float qy = 196.f + (i / 2) * 48.f;
            const int qi = i;
            char tag[24];
            std::snprintf(tag, sizeof(tag), "bc_qr%d", i);
            MakeButton(s_screen, s_qr[i], tag, qx, qy, 340, 44, kQuick[i].label, "btn_red.png", [qi]() {
                if (ChatPlayerSend(kQuick[qi].text, kQuick[qi].cat)) { s_qrOpen = false; s_dirty = true; }
            });
            Reg(s_qr[i].c, qx, qy, 340, 44);
            Reg(s_qr[i].lbl, 0, 0, 340, 44, 1.05f);
            s_qr[i].c->isVisible = false;
        }

        // V133: aba APOIO - 2 colunas x 3 linhas, mesmas acoes do radio
        for (int i = 0; i < kSupCount; i++)
        {
            const float bx = 14.f + (i % 2) * 352.f;
            const float by = 200.f + (i / 2) * 84.f;
            const int si = i;
            char tag[24];
            std::snprintf(tag, sizeof(tag), "bc_sup%d", i);
            MakeButton(s_screen, s_sup[i], tag, bx, by, 340, 72, kSup[i].label, "btn_red.png", [si]() { DoSupport(si); });
            Reg(s_sup[i].c, bx, by, 340, 72);
            Reg(s_sup[i].lbl, 0, 0, 340, 72, 1.2f);
            s_sup[i].c->isVisible = false;
        }
        s_supHint = MakeLabel(s_screen, "bc_suphint", 14, 462, 692, 34, 1.0f, CRGBA(200, 200, 200), eFontAlignment::ALIGN_CENTER);
        s_supHint->text = "AS UNIDADES RESPONDEM NA ABA CHAT";
        Reg(s_supHint, 14, 462, 692, 34, 1.0f);
        s_supHint->isVisible = false;

        // detalhe
        {
            const float ys[8] = { 150, 196, 232, 280, 308, 336, 380, 416 };
            const float fs[8] = { 1.6f, 1.15f, 1.15f, 1.15f, 1.15f, 1.15f, 1.15f, 1.15f };
            for (int i = 0; i < 8; i++)
            {
                s_detail[i] = MakeLabel(s_screen, "bc_det", 24, ys[i], 672, 28, fs[i],
                                        CRGBA(255, 255, 255));
                Reg(s_detail[i], 24, ys[i], 672, 28, fs[i]);
                s_detail[i]->isVisible = false;
            }
            MakeButton(s_screen, s_back, "bc_back", 14, 470, 220, 46, "VOLTAR", "btn_red.png", []() {
                s_detailId = -1; s_dirty = true;
            });
            Reg(s_back.c, 14, 470, 220, 46);
            Reg(s_back.lbl, 0, 0, 220, 46, 1.2f);
            s_back.c->isVisible = false;

            MakeButton(s_screen, s_acceptD, "bc_acceptd", 250, 470, 220, 46, "ACEITAR", "btn_sel.png", []() { DoAccept(s_detailId); });
            Reg(s_acceptD.c, 250, 470, 220, 46);
            Reg(s_acceptD.lbl, 0, 0, 220, 46, 1.2f);
            s_acceptD.c->isVisible = false;

            MakeButton(s_screen, s_cancelD, "bc_cancel", 486, 470, 220, 46, "CANCELAR", "btn_dark.png", []() { DoCancel(); });
            Reg(s_cancelD.c, 486, 470, 220, 46);
            Reg(s_cancelD.lbl, 0, 0, 220, 46, 1.2f);
            s_cancelD.c->isVisible = false;
        }

        // paginacao
        MakeButton(s_screen, s_prev, "bc_prev", 14, 544, 190, 40, "< ANTERIOR", "btn_red.png", []() {
            if (s_filter == 3) { s_qrOpen = false; ChatScroll(+1); }        // chat: mensagens mais antigas
            else if (s_page > 0) s_page--;
            s_dirty = true;
        });
        Reg(s_prev.c, 14, 544, 190, 40);
        Reg(s_prev.lbl, 0, 0, 190, 40, 1.1f);

        s_pageLbl = MakeLabel(s_screen, "bc_page", 260, 544, 200, 40, 1.15f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_CENTER);
        Reg(s_pageLbl, 260, 544, 200, 40, 1.15f);

        MakeButton(s_screen, s_next, "bc_next", 516, 544, 190, 40, "PROXIMA >", "btn_red.png", []() {
            if (s_filter == 3) { s_qrOpen = false; ChatScroll(-1); }        // chat: mensagens mais novas
            else s_page++;
            s_dirty = true;
        });
        Reg(s_next.c, 516, 544, 190, 40);
        Reg(s_next.lbl, 0, 0, 190, 40, 1.1f);

        // rodape
        auto* line2 = MakeBox(s_screen, "bc_line2", 0, 592, 720, 6, gold);
        Reg(line2, 0, 592, 720, 6);

        MakeButton(s_screen, s_szMinus, "bc_szm", 14, 598, 40, 30, "-", "btn_red.png", []() {
            s_panelSize = std::max(30, s_panelSize - 10); ApplyScale(); BoardComputer::SaveSettings();
        });
        Reg(s_szMinus.c, 14, 598, 40, 30);
        Reg(s_szMinus.lbl, 0, 0, 40, 30, 1.2f);
        MakeButton(s_screen, s_szPlus, "bc_szp", 60, 598, 40, 30, "+", "btn_red.png", []() {
            s_panelSize = std::min(150, s_panelSize + 10); ApplyScale(); BoardComputer::SaveSettings();
        });
        Reg(s_szPlus.c, 60, 598, 40, 30);
        Reg(s_szPlus.lbl, 0, 0, 40, 30, 1.2f);
        s_footerL = MakeLabel(s_screen, "bc_fl", 108, 598, 200, 30, 1.0f, CRGBA(255, 255, 255));
        s_footerL->text = "TAMANHO";
        Reg(s_footerL, 108, 598, 200, 30, 1.0f);

        MakeButton(s_screen, s_close, "bc_close", 566, 598, 140, 30, "FECHAR", "btn_close.png", []() {
            BoardComputer::Close();
        });
        Reg(s_close.c, 566, 598, 140, 30);
        Reg(s_close.lbl, 0, 0, 140, 30, 1.0f);

        s_footerR = MakeLabel(s_screen, "bc_fr", 380, 598, 180, 28, 1.0f, CRGBA(255, 255, 255), eFontAlignment::ALIGN_RIGHT);
        s_footerR->text = "WIDGET  Fecha";
        Reg(s_footerR, 380, 598, 180, 28, 1.0f);

        // Alca de arrastar: cobre o cabecalho. Fica no topo (irmao do painel), igual aos widgets,
        // e o painel acompanha a posicao dela (ver Update).
        s_handle = menuSZK->CreateContainer("bc_handle");
        s_handle->drawBackground = true;
        s_handle->backgroundColor = CRGBA(255, 255, 255, 2);
        s_handle->clickThroughMode = ClickThroughMode::CantClickThrough;
        s_handle->canBeDragged = true;
        s_handle->hideWhenPauseGame = true;
        s_handle->isVisible = false;
        top->AddChild(s_handle);

        ApplyScale();
        s_dirty = true;
    }

    void DestroyPanel()
    {
        s_lay.clear();
        for (auto& r : s_rows) r = Row();
        for (auto& r : s_crows) r = ChatRow();
        s_chatEmpty = nullptr;
        for (auto& b : s_tab) b = Btn();
        s_prev = s_next = s_back = s_close = Btn();
        s_accept = s_acceptD = s_cancelD = s_szMinus = s_szPlus = Btn();
        s_inField = s_inQuick = s_inSend = Btn();
        for (auto& sb : s_sup) sb = Btn();
        s_supHint = nullptr;
        for (auto& qb : s_qr) qb = Btn();
        s_qrOpen = false;
        DestroyNode(s_handle);
        for (auto& d : s_detail) d = nullptr;
        s_statusBar = s_statusLbl = s_pageLbl = s_emptyLbl = s_subtitle = s_title = nullptr;
        s_footerL = s_footerR = s_screen = nullptr;
        s_badge = nullptr;
        DestroyNode(s_root);
        s_open = false;
    }

    // ------------------------------------------------------------------
    // Widget
    // ------------------------------------------------------------------
    bool PlayerInVehicle()
    {
        const int p = GetPlayerActor();
        return ACTOR_DEFINED(p) && IS_CHAR_IN_ANY_CAR(p);
    }

    bool CanShow()
    {
        if (!s_enabled) return false;
        if (s_alwaysVisible || s_menuOpen) return true;
        return PlayerInVehicle();
    }

    void DestroyWidgetNodes()
    {
        DestroyNode(s_notif);
        DestroyNode(s_widget);
    }

    void BuildWidget()
    {
        if (!menuSZK || !s_enabled) return;
        DestroyWidgetNodes();
        auto* root = menuSZK->GetRootContainer();
        if (!root) return;

        const std::string icon = WidgetIconPath();
        s_widget = menuSZK->CreateContainer("board_computer_widget");
        s_widget->localOffset = CVector2D(s_widgetX, s_widgetY);
        s_widget->size = CVector2D(s_widgetSize, s_widgetSize);
        s_widget->drawBackground = false;
        s_widget->clickThroughMode = ClickThroughMode::CantClickThrough;
        s_widget->canBeDragged = WidgetUIGlobals::dragMode;
        s_widget->hideWhenPauseGame = true;
        s_widget->isVisible = false;
        MakeSafeBg(s_widget, icon);   // sem PNG => fundo preto
        s_widget->onClick->Add([]() {
            if (WidgetUIGlobals::dragMode) return;
            BoardComputer::Toggle();
        });
        root->AddChild(s_widget);

        s_notif = menuSZK->CreateContainer("board_computer_notif");
        s_notif->size = CVector2D(40, 40);
        s_notif->drawBackground = true;
        s_notif->backgroundColor = CRGBA(10, 10, 10, 255);
        s_notif->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        s_notif->hideWhenPauseGame = true;
        s_notif->textHorizontalAlign = HorizontalAlign::Middle;
        s_notif->textVerticalAlign = VerticalAlign::Middle;
        s_notif->textFont.fontSize = 1.2f;
        s_notif->textFont.color = CRGBA(255, 255, 255);
        s_notif->textFont.align = eFontAlignment::ALIGN_CENTER;
        s_notif->isVisible = false;
        root->AddChild(s_notif);
    }

    bool SyncDrag(IContainer* c, float& x, float& y)
    {
        if (!c || !WidgetUIGlobals::dragMode) return false;
        float nx = c->localOffset.x, ny = c->localOffset.y;
        if ((int)nx != (int)x || (int)ny != (int)y) { x = nx; y = ny; return true; }
        return false;
    }

    // ------------------------------------------------------------------
    // Registro de entradas
    // ------------------------------------------------------------------
    int AddEntry(const std::string& type, const std::string& loc, const std::string& inst, int kind)
    {
        Entry e;
        e.id = s_nextId++;
        e.time = NowHHMM();
        e.type = type.empty() ? "Ocorrencia policial" : type;
        e.location = loc;
        e.instruction = inst;
        e.mode = g_workMode;
        e.kind = kind;
        e.status = ST_NEW;
        e.unread = !s_open;   // se o computador ja esta aberto, ja esta "visto"
        s_entries.push_back(e);
        while (s_entries.size() > kMaxEntries) s_entries.erase(s_entries.begin());
        s_dirty = true;
        SaveHistory();
        return e.id;
    }

    void SetStatus(int id, int st)
    {
        if (Entry* e = FindEntry(id))
        {
            if (e->status == st) return;
            e->status = st;
            s_dirty = true;
            SaveHistory();
        }
    }

    // 3 minutos sem voce aceitar: sorteia o desfecho (60% expirada | 40% atendido por uma viatura)
    void ResolveEntry(Entry& e)
    {
        const int roll = (int)(Rng()() % 100);
        if (roll < kExpireChance) { e.status = ST_EXPIRED; e.unit.clear(); }
        else
        {
            e.status = ST_ATTENDED;
            e.unit = kUnits[Rng()() % (sizeof(kUnits) / sizeof(kUnits[0]))];
        }
        if (e.id == s_pendingId) s_pendingId = -1;
        if (e.id == s_stolenId)  s_stolenId = -1;
        if (e.status == ST_ATTENDED) ChatReactAttended(e.id, e.unit);
        s_dirty = true;
        SaveHistory();
    }
}

// ----------------------------------------------------------------------
// API publica
// ----------------------------------------------------------------------
void BoardComputer::LoadSettings()
{
    IniReaderWriter ini;
    if (!std::filesystem::exists(IniPath()) || !ini.LoadFromFile(IniPath())) return;
    s_enabled = ini.GetInt("computer", "enabled", 1) != 0;
    s_alwaysVisible = ini.GetInt("computer", "always_visible", 0) != 0;
    s_widgetX = (float)ini.GetDouble("computer", "widget_x", s_widgetX);
    s_widgetY = (float)ini.GetDouble("computer", "widget_y", s_widgetY);
    s_widgetSize = (float)ini.GetDouble("computer", "widget_size", s_widgetSize);
    s_panelX = (float)ini.GetDouble("computer", "panel_x", s_panelX);
    s_panelY = (float)ini.GetDouble("computer", "panel_y", s_panelY);
    s_panelSize = ini.GetInt("computer", "panel_size", s_panelSize);
    s_showBadge = ini.GetInt("computer", "show_badge", 1) != 0;
    {
        std::string b = ini.Get("computer", "badge_png", s_badgeFile);
        if (b != s_badgeFile) { s_badgeFile = b; s_needBadgeRefresh = true; }
        std::string w = ini.Get("computer", "widget_icon", s_widgetIconFile);
        if (w.empty()) w = "widget_computer.png";
        if (w != s_widgetIconFile) { s_widgetIconFile = w; s_needWidgetRebuild = true; }
    }
    if (s_widgetSize < 40.f) s_widgetSize = 40.f;
    if (s_widgetSize > 400.f) s_widgetSize = 400.f;
    if (s_panelSize < 30) s_panelSize = 30;
    if (s_panelSize > 150) s_panelSize = 150;
    RememberIniMtime();
}

void BoardComputer::SaveSettings()
{
    IniReaderWriter ini;
    if (std::filesystem::exists(IniPath())) ini.LoadFromFile(IniPath());
    ini.SetInt("computer", "enabled", s_enabled ? 1 : 0);
    ini.SetInt("computer", "always_visible", s_alwaysVisible ? 1 : 0);
    ini.Set("computer", "widget_x", std::to_string((int)s_widgetX));
    ini.Set("computer", "widget_y", std::to_string((int)s_widgetY));
    ini.Set("computer", "widget_size", std::to_string((int)s_widgetSize));
    ini.Set("computer", "panel_x", std::to_string((int)s_panelX));
    ini.Set("computer", "panel_y", std::to_string((int)s_panelY));
    ini.SetInt("computer", "panel_size", s_panelSize);
    ini.SetInt("computer", "show_badge", s_showBadge ? 1 : 0);
    ini.Set("computer", "badge_png", s_badgeFile);
    ini.Set("computer", "widget_icon", s_widgetIconFile);
    ini.SaveToFile(IniPath());
    RememberIniMtime();
}

void BoardComputer::Initialize()
{
    LoadSettings();
    SaveSettings();
    LoadHistory();
    ChatSeed();
}

void BoardComputer::OnPlayerReady()
{
    s_menuOpen = false;
    LoadSettings();
    RecreateWidget();
}

void BoardComputer::RecreateWidget()
{
    if (!menuSZK) return;
    DestroyWidgetNodes();
    BuildWidget();
}

bool BoardComputer::IsOpen() { return s_open; }

void BoardComputer::Toggle()
{
    if (s_open) { Close(); return; }
    if (!menuSZK || !s_enabled) return;
    if (!CanShow()) return;
    BuildPanel();
    if (!s_root) return;
    s_open = true;
    s_detailId = -1;
    s_page = 0;
    s_chatOff = 0;
    s_qrOpen = false;
    // abrir = tudo visto
    for (auto& e : s_entries) e.unread = false;
    s_root->isVisible = true;
    if (s_handle) s_handle->isVisible = true;
    ApplyScale();
    ApplyBadge();
    s_dirty = true;
    Refresh();
}

void BoardComputer::Close()
{
    s_open = false;
    s_qrOpen = false;
    if (s_root) s_root->isVisible = false;
    if (s_handle) s_handle->isVisible = false;
    if (s_moveSavePending) { s_moveSavePending = false; SaveSettings(); }
}

void BoardComputer::OnCalloutBroadcast(const std::string& type, const std::string& location,
                                       const std::string& instruction, int kind, CalloutBase* callout)
{
    int id = AddEntry(type, location, instruction, kind);
    if (Entry* ne = FindEntry(id)) ne->callout = callout;
    ChatReactNewCall(id);   // as vezes outra unidade comenta o chamado no chat
    if (kind == 1) { s_stolenId = id; s_stolenAgeMs = 0; }
    else           { s_pendingId = id; }
}

void BoardComputer::OnCalloutAccepted()
{
    if (s_pendingId >= 0)
    {
        s_activeId = s_pendingId;
        s_pendingId = -1;
        SetStatus(s_activeId, ST_ACTIVE);
    }
}

void BoardComputer::OnCalloutCancelled()
{
    // Ocorrencia cancelada (pendente ou em andamento) volta a ficar ATIVA para voce aceitar de novo.
    // O tempo recomeca: depois de 3 minutos ela expira (ou e atendida por outra viatura).
    auto reopen = [](int& id) {
        if (id < 0) return;
        Entry* e = FindEntry(id);
        if (e && e->callout && e->kind == 0)
        {
            e->status = ST_NEW;
            e->reopened = true;
            e->ageMs = 0;
            e->unread = false;
            s_dirty = true;
            SaveHistory();
        }
        else SetStatus(id, ST_CANCEL);
        id = -1;
    };
    reopen(s_pendingId);
    reopen(s_activeId);
    if (s_stolenId >= 0)  { SetStatus(s_stolenId, ST_CANCEL);  s_stolenId = -1; }
}

// V130 - pedido de apoio do jogador pelo radio: as unidades respondem no chat do computador
void BoardComputer::OnPlayerBackupRequested(int kind)
{
    if (!s_enabled) return;
    ChatBackupRequest(kind);
}

// V130 - o reforco apareceu no mapa: a unidade avisa no chat que chegou
void BoardComputer::OnBackupUnitArrived(int kind)
{
    if (!s_enabled) return;
    ChatBackupArrived(kind);
}

void BoardComputer::OnCalloutExpired()
{
    // O chamado do radio some (nao da mais pra aceitar), mas a ocorrencia continua ATIVA na lista
    // ate completar 3 minutos (ver Update -> ResolveEntry).
    s_pendingId = -1;
}

void BoardComputer::Update(float dtMs)
{
    if (!menuSZK) return;

    // --- recarrega o settingscomputer.ini se voce editou o arquivo (a cada ~1,5 s) ---
    s_iniCheckMs += (int)dtMs;
    if (s_iniCheckMs > 1500)
    {
        s_iniCheckMs = 0;
        try {
            if (!WidgetUIGlobals::dragMode && std::filesystem::exists(IniPath()))
            {
                auto mt = std::filesystem::last_write_time(IniPath());
                if (!s_iniMtimeValid || mt != s_iniMtime)
                {
                    LoadSettings();            // atualiza posicao/tamanho/imagens
                    s_needBadgeRefresh = true; // reaplica o brasao (a pasta pode ter mudado)
                    s_needWidgetRebuild = true;
                    if (s_open) ApplyScale();
                }
            }
        } catch (...) {}
    }
    if (s_needWidgetRebuild)
    {
        s_needWidgetRebuild = false;
        if (s_enabled) RecreateWidget();
    }
    if (s_needBadgeRefresh && s_badge) ApplyBadge();

    // --- acompanha o estado das ocorrencias ---
    if (s_activeId >= 0 && !g_onACallout)
    {
        SetStatus(s_activeId, ST_DONE);   // terminou (sucesso ou fim normal)
        s_activeId = -1;
    }
    // ocorrencias que voce nao aceitou: depois de 3 min viram EXPIRADA ou ATENDIDO M-xxxxx
    for (auto& e : s_entries)
    {
        if (e.status != ST_NEW && e.status != ST_ACTIVE) continue;
        if (e.id == s_activeId) continue;          // a que voce esta atendendo segue o fluxo normal
        e.ageMs += (int)dtMs;
        if (e.ageMs >= kResolveMs) ResolveEntry(e);
    }

    // --- chat entre unidades (roda sempre, o historico fica pronto quando voce abrir) ---
    ChatUpdate((int)dtMs);

    // --- widget ---
    if (!s_widget && s_enabled)
        BuildWidget();

    bool changed = false;
    changed |= SyncDrag(s_widget, s_widgetX, s_widgetY);
    if (changed) SaveSettings();

    const bool show = CanShow();
    if (s_widget)
    {
        s_widget->isVisible = show;
        s_widget->canBeDragged = WidgetUIGlobals::dragMode;
        if (!WidgetUIGlobals::dragMode)
            s_widget->localOffset = CVector2D(s_widgetX, s_widgetY);
        s_widget->size = CVector2D(s_widgetSize, s_widgetSize);
    }

    // --- aviso de nova ocorrencia (bolinha vermelha piscando no widget) ---
    if (s_notif && s_widget)
    {
        int unread = s_open ? 0 : UnreadCount();
        s_blinkMs += (int)dtMs;
        if (s_blinkMs > 1000) s_blinkMs = 0;
        bool on = show && unread > 0 && (s_blinkMs < 650);
        s_notif->isVisible = on;
        if (on)
        {
            float sz = s_widgetSize * 0.34f;
            s_notif->size = CVector2D(sz, sz);
            s_notif->localOffset = CVector2D(s_widget->localOffset.x + s_widgetSize * 0.68f,
                                             s_widget->localOffset.y - s_widgetSize * 0.02f);
            s_notif->text = unread > 9 ? "9+" : std::to_string(unread);
            s_notif->textFont.fontSize = 1.0f * (s_widgetSize / 150.f);
        }
    }

    // --- painel ---
    if (s_open)
    {
        // saiu da viatura: fecha (a menos que "sempre visivel")
        if (!show) { Close(); return; }

        // ocorrencia nova chegou com o painel aberto: ja conta como vista
        for (auto& e : s_entries) e.unread = false;

        // vendo o fim do chat: mensagens novas ja contam como lidas
        if (ChatViewing() && s_chatOff == 0)
        {
            bool any = false;
            for (auto& m : s_chat) if (m.unread) { m.unread = false; any = true; }
            if (any) s_dirty = true;
        }

        // Arrastar: a alca (topo) e movida pelo MenuSZK; o painel segue a alca.
        if (s_handle && s_root)
        {
            const float sc = Sc();
            const float ex = s_panelX + 20.f * sc;
            const float ey = s_panelY + 20.f * sc;
            const float dx = s_handle->localOffset.x - ex;
            const float dy = s_handle->localOffset.y - ey;
            if (std::fabs(dx) > 0.5f || std::fabs(dy) > 0.5f)
            {
                s_panelX += dx;
                s_panelY += dy;
                if (s_panelX < -300.f) s_panelX = -300.f;
                if (s_panelY < -40.f)  s_panelY = -40.f;
                if (s_panelX > 2400.f) s_panelX = 2400.f;
                if (s_panelY > 1400.f) s_panelY = 1400.f;
                s_moveSavePending = true;
            }
            else if (s_moveSavePending)
            {
                s_moveSavePending = false;   // parou de arrastar: salva a posicao
                SaveSettings();
            }
            s_handle->size = CVector2D(720.f * sc, 74.f * sc);
            s_handle->localOffset = CVector2D(s_panelX + 20.f * sc, s_panelY + 20.f * sc);
            s_root->localOffset = CVector2D(s_panelX, s_panelY);
        }

        // botao ACEITAR aparece/some conforme existe ocorrencia pendente
        if (CanAcceptNow() != s_lastCanAccept) s_dirty = true;

        if (s_dirty)
        {
            s_dirty = false;
            Refresh();
        }
    }
}

// ----------------------------------------------------------------------
// Menu do mod > "Computador de bordo": ajustar posicao/tamanho dentro do jogo
// (mesmo padrao do menu do Motor: X / Y / Tamanho + Mover arrastando + Passo)
// ----------------------------------------------------------------------
void BoardComputer::OpenMenu()
{
    LoadSettings();
    s_menuOpen = true;                       // mostra o widget mesmo a pe, para poder posicionar
    if (s_enabled && !s_widget) BuildWidget();

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y,
                                        g_defaultMenuWidth, GetTranslatedText("t_board_computer"));

    // valores exibidos nas barras (int*) + ultimo valor, para aplicar o "passo"
    static int vWX, vWY, vWS, vPX, vPY, vPS;
    static int lWX, lWY, lWS, lPX, lPY, lPS;
    auto syncVars = []() {
        vWX = lWX = (int)s_widgetX;  vWY = lWY = (int)s_widgetY;  vWS = lWS = (int)s_widgetSize;
        vPX = lPX = (int)s_panelX;   vPY = lPY = (int)s_panelY;   vPS = lPS = s_panelSize;
    };
    syncVars();

    // aplica +-1 da barra como +-passo, partindo do valor REAL (que o arrastar pode ter mudado)
    static auto stepApply = [](int* shown, int* last, float cur, float lo, float hi) -> float {
        const int step = WidgetUIGlobals::ClampStep(WidgetUIGlobals::menuStep);
        int dir = 0;
        if (*shown > *last) dir = 1; else if (*shown < *last) dir = -1;
        float v = cur + (float)(dir * step);
        v = std::clamp(v, lo, hi);
        *shown = (int)v;
        *last = *shown;
        return v;
    };
    static auto onChanged = []() {
        if (s_open) ApplyScale();            // reposiciona a alca do painel (senao o arrastar desfaz)
        BoardComputer::SaveSettings();
    };

    // Ativar / desativar
    {
        auto o = window->AddOptions(GetTranslatedText("t_bc_enable"));
        o->AddOption(GetTranslatedText("t_off"), 0);
        o->AddOption(GetTranslatedText("t_on"), 1);
        o->SetOptionIndex(s_enabled ? 1 : 0);
        o->onOptionChange->Add([o]() {
            s_enabled = o->GetCurrentOptionValue() == 1;
            if (!s_enabled) { BoardComputer::Close(); DestroyWidgetNodes(); }
            else BoardComputer::RecreateWidget();
            BoardComputer::SaveSettings();
        });
    }
    // Widget tambem a pe
    {
        auto o = window->AddOptions(GetTranslatedText("t_bc_always_visible"));
        o->AddOption(GetTranslatedText("t_off"), 0);
        o->AddOption(GetTranslatedText("t_on"), 1);
        o->SetOptionIndex(s_alwaysVisible ? 1 : 0);
        o->onOptionChange->Add([o]() {
            s_alwaysVisible = o->GetCurrentOptionValue() == 1;
            BoardComputer::SaveSettings();
        });
    }

    // ---- WIDGET (icone redondo) ----
    {
        auto it = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_x"), &vWX, -2000, 4000);
        it->addBy = 1;
        it->onOptionChange->Add([]() { s_widgetX = stepApply(&vWX, &lWX, s_widgetX, -2000.f, 4000.f); onChanged(); });
    }
    {
        auto it = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_y"), &vWY, -2000, 4000);
        it->addBy = 1;
        it->onOptionChange->Add([]() { s_widgetY = stepApply(&vWY, &lWY, s_widgetY, -2000.f, 4000.f); onChanged(); });
    }
    {
        auto it = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_size"), &vWS, 40, 400);
        it->addBy = 1;
        it->onOptionChange->Add([]() { s_widgetSize = stepApply(&vWS, &lWS, s_widgetSize, 40.f, 400.f); onChanged(); });
    }

    // ---- PAINEL (tela do computador) ----
    {
        auto it = window->AddIntRange(GetTranslatedText("t_bc_panel_x"), &vPX, -300, 2400);
        it->addBy = 1;
        it->onOptionChange->Add([]() { s_panelX = stepApply(&vPX, &lPX, s_panelX, -300.f, 2400.f); onChanged(); });
    }
    {
        auto it = window->AddIntRange(GetTranslatedText("t_bc_panel_y"), &vPY, -40, 1400);
        it->addBy = 1;
        it->onOptionChange->Add([]() { s_panelY = stepApply(&vPY, &lPY, s_panelY, -40.f, 1400.f); onChanged(); });
    }
    {
        auto it = window->AddIntRange(GetTranslatedText("t_bc_panel_size"), &vPS, 30, 150);
        it->addBy = 1;
        it->onOptionChange->Add([]() {
            s_panelSize = (int)stepApply(&vPS, &lPS, (float)s_panelSize, 30.f, 150.f);
            onChanged();
        });
    }

    // Mover arrastando (compartilhado com os outros widgets do mod)
    {
        static int drag = 0;
        drag = WidgetUIGlobals::dragMode ? 1 : 0;
        auto o = window->AddOptions(GetTranslatedText("t_widget_drag_move"));
        o->AddOption(GetTranslatedText("t_off"), 0);
        o->AddOption(GetTranslatedText("t_on"), 1);
        o->SetOptionIndex(drag);
        o->onOptionChange->Add([o]() {
            WidgetUIGlobals::dragMode = o->GetCurrentOptionValue() == 1;
            BoardComputer::SaveSettings();
        });
    }

    // Passo (1/5/10/20/50/100)
    {
        const int vals[6] = { 1, 5, 10, 20, 50, 100 };
        WidgetUIGlobals::menuStep = WidgetUIGlobals::ClampStep(WidgetUIGlobals::menuStep);
        int idx = 0;
        for (int i = 0; i < 6; i++) if (vals[i] == WidgetUIGlobals::menuStep) idx = i;
        auto o = window->AddOptions(GetTranslatedText("t_vehicle_widgets_step"));
        o->AddOption("1", 0); o->AddOption("5", 1); o->AddOption("10", 2);
        o->AddOption("20", 3); o->AddOption("50", 4); o->AddOption("100", 5);
        o->SetOptionIndex(idx);
        o->onOptionChange->Add([o]() {
            const int v2[6] = { 1, 5, 10, 20, 50, 100 };
            int v = o->GetCurrentOptionValue();
            if (v >= 0 && v < 6) WidgetUIGlobals::menuStep = v2[v];
        });
    }

    // Pre-visualizar o painel (abre/fecha o computador mesmo a pe)
    {
        auto b = window->AddButton(GetTranslatedText("t_bc_preview_panel"));
        b->onClick->Add([]() { BoardComputer::Toggle(); });
    }

    // Restaurar posicao padrao
    {
        auto b = window->AddButton(GetTranslatedText("t_bc_reset_pos"));
        b->onClick->Add([syncVars]() {
            s_widgetX = 1700.f; s_widgetY = 250.f; s_widgetSize = 150.f;
            s_panelX = 560.f;   s_panelY = 150.f;  s_panelSize = 80;
            syncVars();
            onChanged();
        });
    }

    // Fechar: salva e volta ao menu principal do mod
    {
        auto b = window->AddButton("~y~" + GetTranslatedText("close"));
        b->onClick->Add([window]() {
            s_menuOpen = false;
            BoardComputer::SaveSettings();
            window->Close();
            TestWindow::OpenWindow();
        });
    }
}

// ----------------------------------------------------------------------
// Menu de testes: widget X / Y / Tamanho direto (sem abrir o submenu)
// ----------------------------------------------------------------------
namespace
{
    int s_testVal[3]  = { 0, 0, 0 };   // valor mostrado na barra
    int s_testLast[3] = { 0, 0, 0 };   // ultimo valor mostrado (para saber se foi + ou -)
}

int* BoardComputer::WidgetPosVar(int which)
{
    if (which < 0 || which > 2) which = 0;
    const float cur = (which == 0) ? s_widgetX : (which == 1) ? s_widgetY : s_widgetSize;
    s_testVal[which] = s_testLast[which] = (int)cur;
    return &s_testVal[which];
}

void BoardComputer::WidgetPosChanged(int which)
{
    if (which < 0 || which > 2) return;
    const float lo = (which == 2) ? 40.f : -2000.f;
    const float hi = (which == 2) ? 400.f : 4000.f;
    float* target = (which == 0) ? &s_widgetX : (which == 1) ? &s_widgetY : &s_widgetSize;

    const int step = WidgetUIGlobals::ClampStep(WidgetUIGlobals::menuStep);
    int dir = 0;
    if (s_testVal[which] > s_testLast[which]) dir = 1;
    else if (s_testVal[which] < s_testLast[which]) dir = -1;

    float v = std::clamp(*target + (float)(dir * step), lo, hi);   // parte do valor REAL (o arrastar pode ter mudado)
    *target = v;
    s_testVal[which] = s_testLast[which] = (int)v;
    SaveSettings();
}
