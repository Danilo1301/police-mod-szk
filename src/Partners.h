#pragma once

#include "pch.h"
#include "Ped.h"

// Persistido em settings.ini [partners] auto_mira
inline bool g_partnerAutoAimEnabled = false;

// Postura militar dos parceiros (IDLE_armed) quando parados. Liga/desliga no menu de parceiros.
// Persistido em settings.ini [partners] idle_armado (padrao: ligado)
inline bool g_partnerIdleArmedEnabled = true;

// Skin do parceiro escolhida no menu (salva em settings.ini [partners] skin_ped_id / skin_index).
// Ao abrir o jogo o menu volta no parceiro que ficou da ultima vez.
inline int g_partnerSavedSkinId = -1;
inline int g_partnerSavedSkinIndex = 0;

// Atribuir funcao: P2 (passageiro da frente), P3 (atras do motorista), P4 (atras do passageiro da direita).
// Persistido em settings.ini [partners] atribuir_funcao (padrao: LIGADO desde a V85)
inline bool g_partnerAssignRolesEnabled = true;

// V134: "Atribuir motorista". 0 = desligado; 2/3/4 = o parceiro com essa funcao (P2/P3/P4) vira o MOTORISTA da viatura.
// Com isso ligado, ao chegar perto da viatura o parceiro assume o volante, o jogador entra como PASSAGEIRO e o parceiro
// patrulha a cidade sozinho, vai ao GPS da ocorrencia aceita e persegue o fugitivo.
// Persistido em settings.ini [partners] motorista_funcao (padrao: 0 = desligado)
inline int g_partnerDriverRole = 0;
// V162: "Selecionar motorista" (menu Parceiros > Extras): QUAL parceiro dirige = P2, P3 ou P4 (funcao dada na ordem de criacao).
// g_partnerDriverRole vale 0 (motorista desligado) ou este valor. Eu sento no banco da funcao do motorista (P2 = banco da frente,
// P3 = atras do motorista, P4 = atras do passageiro) e os outros parceiros vao para o banco da funcao deles.
// Persistido em settings.ini [partners] motorista_selecao (padrao: 2)
inline int g_partnerDriverPick = 2;

// V164: "Banco do jogador" (menu Parceiros > Extras): 0 = Off (eu sento no banco da funcao do motorista, como na V162) ou 2/3/4 = sempre
// entro como passageiro no banco P2 / P3 / P4 do veiculo onde o meu motorista esta (P2 = frente, P3 = atras do motorista, P4 = atras do
// passageiro). Vale para o botao padrao de entrar no carro, o widget volante e a entrada automatica. Se um parceiro estiver nesse banco,
// ele desce e vai para outro banco livre.
// Persistido em settings.ini [partners] banco_jogador (padrao: 0 = Off)
inline int g_partnerPlayerSeat = 0;

// V163: "Motorista nao mexer no motor" (menu Parceiros > Extras, padrao OFF). Ligado: o parceiro-motorista nunca liga/desliga o motor da
// viatura: carro desligado continua desligado depois de ele entrar; carro ligado continua ligado mesmo depois de ele sair. So 64 bits
// consegue ler o estado do motor para restaurar; em 32 bits so deixa de forcar o motor ligado.
// Persistido em settings.ini [partners] motorista_nao_mexer_motor
inline bool g_partnerDriverNoEngine = false;

// V135: "Modo do motorista" (menu Parceiros, logo abaixo de "Atribuir motorista").
// 0 = AUTOMATICO: o parceiro-motorista pilota sozinho (patrulha / GPS da ocorrencia / destino marcado no mapa / perseguicao).
// 1 = MANUAL: o parceiro continua sentado no volante, mas quem controla a viatura sou EU, sentado no banco de passageiro
//     (os controles de direcao do jogador passam a valer para a viatura). Sem ordens de direcao da IA.
// Persistido em settings.ini [partners] motorista_modo (padrao: 0 = automatico)
inline int g_partnerDriverMode = 0;
// V176: "Metodo do manual" (menu Parceiros): COMO eu controlo a viatura quando o modo do motorista e Jogador/Ambos.
// 0 = PARADO: sem controle nenhum, o parceiro fica no volante e a viatura fica parada (nenhuma ordem, nenhum status forcado).
// 1 = PADRAO: o de sempre (V172): status STATUS_PLAYER + botoes/pad aplicados na viatura.
// 2 = IA GUIADA: a IA continua dirigindo (STATUS_PHYSICS, som normal de carro de NPC) e meus botoes viram ordens para ela
//     (acelerar/frear = velocidade alvo, esquerda/direita = ponto de destino a frente). Nao escreve pedal nem status.
// 3 = DOIS MOTORISTAS (experimental): igual ao 1, e alem disso o ponteiro de motorista da viatura (CVehicle::pDriver) aponta para mim
//     enquanto o parceiro continua sentado no volante. So 64 bits.
// Persistido em settings.ini [partners] manual_metodo (padrao 1 = como era)
inline int g_partnerManualMethod = 1;
// V139: modo 2 = AMBOS (IA quando ha destino marcado/ocorrencia/perseguicao; senao eu dirijo). A funcao do motorista e sempre a do
// primeiro parceiro spawnado (g_partnerDriverRole fica 0 = desligado ou 2).

// V139: "Botao de entrar = eu dirijo" (menu Parceiros > Extras, padrao OFF). Ligado: o parceiro-motorista NAO assume o volante sozinho
// quando chego perto da viatura. Clicar no botao de entrar do jogo = eu dirijo e os parceiros vao de passageiros; clicar no
// volante do mod = o motorista vai para o volante e eu vou de passageiro. Persistido em settings.ini [partners] entrar_btn_dirige
inline bool g_partnerEnterBtnDrives = false;

// V137: "Experimentais parceiro" (menu Parceiros). Ligado: quando EU desco da viatura o parceiro-motorista continua sentado no volante
// (parado) e so desce e passa a me seguir quando eu dou 2 cliques no widget de seguir, fora da viatura.
// Persistido em settings.ini [partners] motorista_fica_viatura (padrao: 0 = desligado)
inline bool g_partnerStayInCar = true;   // V165: padrao ON

// V220: "Parceiro agressivo" (menu Parceiros > Extras, padrao OFF). Ligado: quem atirar no JOGADOR (ou em um parceiro) recebe tiros dos
// parceiros que estao A PE e PARA ME SEGUIR, em qualquer ocorrencia (parada de transito, abordagem, fuga...), e nao so na favela. Eles so
// atiram em quem atirou primeiro e nao correm atras de outros. Se eu mandar esperar (parar de seguir) eles param de atirar; mandar seguir
// de novo volta a atirar. Persistido em settings.ini [partners] parceiro_agressivo
inline bool g_partnerAggressive = false;
// V230: "On task" (3a opcao do Parceiro agressivo: Off / On / On task). Quando alguem causa dano de pelo menos 1.1% no JOGADOR (vida ou colete)
// ou em um PARCEIRO (tiro, soco, atropelamento), todos os parceiros a pe recebem a task de matar essa pessoa (KILL_ACTOR) e so param quando ela
// morrer / ficar inconsciente / se render / ser algemada. Dano so no carro e ignorado. Nao depende de estar seguindo/parado.
// g_partnerAggressive (modo "On") fica false quando este esta ligado. Persistido em settings.ini [partners] parceiro_agressivo_modo (0/1/2)
inline bool g_partnerAggressiveTask = false;
// V230: arma do parceiro escolhida por ultimo no menu Parceiros (weaponId, 22 = 9mm). Persistido em settings.ini [partners] arma_parceiro_id
inline int g_partnerSavedWeaponId = 22;

// V138: "Desativar entrada automatica" (menu Parceiros, padrao OFF). Ligado: os parceiros NAO entram no carro sozinhos (nem o grupo, nem por
// funcao, nem o motorista ao eu chegar perto). So o widget volante manda o motorista entrar.
// Persistido em settings.ini [partners] desativar_entrada_auto
inline bool g_partnerNoAutoEnter = false;

// V159: "2 cliques no seguir = motorista entra na viatura" (menu Parceiros > Extras, padrao OFF).
// Com o motorista a pe: 2 cliques rapidos no widget de seguir mandam o motorista para a viatura do radio (g_lastPlayerVehicle) ou,
// se ainda nao ha, para a mais perto (ate 10 m). V161: mais 2 cliques (motorista ja indo/na viatura) fazem o MOTORISTA SAIR e voltar ao
// grupo (nao faz mais o jogador entrar).
// Persistido em settings.ini [partners] duplo_clique_motorista_entra
inline bool g_partnerDoubleClickDriverEnter = false;

// V213: "Tempo do duplo clique (ms)" (menu Parceiros > Extras). Tempo maximo ENTRE os 2 cliques no widget de seguir para valer como
// duplo clique (motorista entra na viatura / motorista sai). Passou desse tempo, o 2o clique conta como um 1o clique novo e nada acontece.
// Valores: 250 / 500 / 750 / 1000 / 1200 / 1500 / 2000. Padrao 500. Persistido em settings.ini [partners] duplo_clique_ms
inline int g_partnerDoubleClickMs = 500;

// V161: "Widget volante" (menu Parceiros > Extras). Desligado: o widget volante some e deixa de ser usado (clicar nao faz nada, o
// motorista nunca e mandado pelo volante). Persistido em settings.ini [partners] widget_volante_ativo (padrao: 1 = ativo)
inline bool g_partnerWheelWidgetEnabled = true;

// V161: o botao padrao de entrar no carro do jogo, com o veiculo que tem parceiro no volante, SEMPRE faz EU entrar como PASSAGEIRO
// (igual ao widget volante do mod). Nao e mais opcao do menu (antes: g_partnerDefaultEnterAsPassenger).

// V99: "Auto abordagem" (menu de testes > parceiros > Auto abordagem). Ao clicar em "Mandar aproximar" o parceiro chega e
// executa as etapas abaixo, cada uma com a sua ORDEM (0 = desligada, 1..5) e o seu TEMPO (segundos contados do INICIO da
// etapa ate comecar a proxima). Tudo com o menu fechado.
// Persistido em settings.ini [partners] auto_abordagem (liga/desliga geral, padrao DESLIGADO) e [auto_abordagem] <etapa>_ordem / <etapa>_tempo
inline bool g_partnerAutoApproachEnabled = false;
enum AutoApproachStepId { AA_FRISK = 0, AA_RG = 1, AA_CNH = 2, AA_TALK = 3, AA_COUNT = 4 };
inline int g_autoApproachOrder[AA_COUNT]    = { 1, 2, 0, 3 };      // revista, RG, CNH (desligada), conversa
inline int g_autoApproachDelaySec[AA_COUNT] = { 10, 10, 10, 10 };  // tempo ate a proxima etapa

// Aplica o remap escolhido no PED do parceiro via IMultiRemap::SetPedRemap. So ligue (settings.ini [partners] remap_ped_api = 1)
// se o seu MultiRemap exporta SetPedRemap/GetPedRemap logo depois de GetVehicleRemap. Padrao: DESLIGADO (nao quebra o jogo).
inline bool g_partnerRemapPedApi = true;

// V230: lista clicavel (parceiro / viatura de comboio / farda / helicoptero). V231: SEM paginas, todos os itens na mesma janela (como o Menu de Teste); o item atual em verde. Clicar chama onPick(indice) (a janela ja foi fechada); Voltar chama onBack().
void OpenListPicker(const std::string& title, const std::vector<std::string>& names, int current,
                    std::function<void(int)> onPick, std::function<void()> onBack, int page = -1);

class Partners {
public:
    static void CreateSpawnPartnerMenu();
    static void OpenExtrasMenu();
    static void SpawnPartner(CVector position);
    // Menu de inicio: farda e arma escolhidas, remap da farda aleatorio
    static void SpawnPartnerWith(int skinId, int weaponIndex, CVector position);
    static void RecruitPed(int pedRef);
    static bool IsRecruitMode();
    static void SetRecruitMode(bool on);
    static int GetRecruitWeaponIndex();
    static void SetRecruitWeaponIndex(int idx);
    static void CreateRecruitMenu();
    static void OpenRecruitPedMenu(Ped* ped);
    static void UpdateRecruitWidgets();
    static void DestroyPartners();
    static std::vector<Ped*>& GetPartners();
    static bool IsPartner(int pedRef);
    static Ped* GetClosestPartnerOnFoot(CVector nearPos);

    static void Update();
    // Ordem de parada cumprida (rendido / parado)
    static void OnTargetStopped(int pedRef);
    // Revista iniciada (partnerRef=0 se for o jogador)
    static void OnFriskStarted(int partnerRef, int targetRef);
    static void OnFriskEnded();
    static void StopAim();
    static void MakePartnersWait();
    static void ApproachPed(int targetRef);
    static void MakePartnersFollow();
    // V99: a aproximacao (Mandar aproximar) ainda esta andando? (a auto abordagem so revista depois que acabou)
    static bool IsApproachRunning();
    // V99: menu "Auto abordagem" (ordem + tempo de cada etapa)
    static void OpenAutoApproachMenu();
    // V98: o parceiro fica parado onde esta (depois de revistar) e NAO volta a seguir ate o jogador mandar seguir
    static void HoldPartnerStill(int partnerRef);
    // V98: tem algum parceiro a pe a menos de "dist" metros de pos?
    static bool AnyPartnerNear(CVector pos, float dist);
    // Parceiros que estao NA MINHA viatura descem (cliques no widget de parceiro). Retorna false se nao havia ninguem.
    // Fora do carro ficam parados esperando (como se eu tivesse mandado esperar). approachTarget: vao ate ~1 m do abordado.
    static bool ExitPlayerVehicle(bool approachTarget);
    // V137: widget volante / motorista parado na viatura (ver Partners.cpp)
    static bool SendDriverToVehicle();
    static bool HasParkedDriver();
    static bool EngineGuardHolding(int car, bool& want);   // V221: guarda do motor segurando essa viatura? (want = estado mantido)
    static void ReleaseParkedDriver();
    static bool HasDriverPartner();
    // V159: 2 cliques no seguir (ver g_partnerDoubleClickDriverEnter)
    static bool HasDriverOnFoot();            // tem motorista atribuido, vivo e FORA de qualquer veiculo
    static bool SendDriverToRadioVehicle();   // motorista vai para a viatura do radio (ou a mais perto, ate 10 m)
        // Chamar quando outro codigo tira o parceiro do grupo de proposito (revista, RCP, vistoria): o seguir automatico espera
    static void SuspendAutoFollow(int partnerRef, int ms);
    // Parceiro dirige veiculo e segue ate a delegacia
    static void RequestPartnerDriveVehicle(int vehicleRef);
    static void RequestPartnerExitDriveVehicle(int vehicleRef);
    static void OnCustodyDelivered();
    static bool IsPartnerDrivingVehicle(int vehicleRef);
};

