#pragma once

// V139: botoes de dirigir NA TELA (touch) para quem dirige do banco de PASSAGEIRO (modo "Jogador" do motorista).
// O jogo so liga/mostra os widgets de dirigir (acelerar, freio, freio de mao, direcao, buzina...) quando o jogador e o motorista.
// Este modulo acha a tabela de widgets do jogo (CTouchInterface::m_pWidgets), localiza os widgets de dirigir pelo HIDMapping
// e os mantem ligados enquanto o modo Jogador estiver ativo. Toda leitura de memoria do jogo e feita com sonda segura
// (nao derruba o jogo se o simbolo/layout for diferente). Escreve log com a tabela de widgets para diagnostico.
namespace PassengerTouch
{
    void Init(void* hGTASA);         // resolve o simbolo (chamar em DoHooks)
    void Update(bool active, int dtMs); // chamar todo frame; active = modo Jogador ativo e eu sentado de passageiro
    // V142: aplica os botoes da tela DIRETO na viatura (chamar todo frame no modo Jogador, depois de manter STATUS_PLAYER).
    // veh = CVehicle* da viatura; fwdSpeed = velocidade da viatura (m/s, so para decidir freio x re).
    void DriveVehicle(void* veh, float fwdSpeed);
    // V195: modo manual metodo 0 (parado): zera o pedal do acelerador da viatura (so 64 bits; em 32 bits nao faz nada). Zera sempre o
    // pedal negativo (re) e o positivo quando a viatura esta quase parada (fwdSpeed < 3 m/s). Nao mexe no freio nem na direcao.
    void HoldNoGas(void* veh, float fwdSpeed);
    // V161: devolve o CVehicle* alvo se o ped (CPed*) esta com a tarefa nativa ENTRAR COMO MOTORISTA (CTaskComplexEnterCarAsDriver,
    // tipo 701) ativa; senao nullptr. So 64 bits (em 32 bits devolve sempre nullptr). Leitura com sonda segura.
    void* GetEnterAsDriverTarget(void* cped);
    // V163: le o estado do motor (CVehicle::m_nVehicleFlags +0x568, bit 4 = bEngineOn). 64 e 32 bits (V165); false = nao deu para ler.
    bool ReadVehicleEngineOn(void* veh, bool& on);
    // V165: escreve bEngineOn direto no CVehicle (silencioso, sem opcode). 64 e 32 bits.
    bool WriteVehicleEngineOn(void* veh, bool on);

    // V175: SO LEITURA. Grava no log o estado do audio/fisica da viatura do modo manual (offsets do libGTASA_64_imodisa.h) para achar o que
    // muda quando o motor some. Nao escreve nada na viatura. Chamar todo frame no modo manual; AudioDiagReset ao sair.
    void AudioDiagTick(void* veh, float fwdSpeed);
    void AudioDiagReset();

    // V176: le o que eu estou mandando (botoes da tela + controle fisico). accel/brake 0..1, steer -1 (esquerda) .. +1 (direita), hand = freio de mao.
    // So tem efeito util com PassengerTouch::Update(true, ..) ativo (liga os widgets de dirigir). Nao escreve nada.
    void ReadManualInput(float& accel, float& brake, float& steer, bool& hand);

    // V176 (metodo 3 "dois motoristas", so 64 bits): faz CVehicle::pDriver apontar para o ped do jogador enquanto o parceiro continua no
    // volante. Apply: chamar todo frame (devolve false se nao deu/abandonou); Restore: devolve o ponteiro original (seguro: so escreve
    // se a viatura e o ponteiro ainda conferem).
    bool TwoDriversApply(void* veh, void* partnerPed, void* playerPed);
    void TwoDriversRestore(void* veh);
}
