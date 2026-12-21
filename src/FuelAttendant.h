#pragma once
// V233: pedestre (frentista) abastecendo o veiculo, parado no dummy "petrolcap" (GAS_CAP, indice 8 de CVehicleStructure::m_positions).
// Tudo configuravel em settings.ini > [settings_extras]. Padrao DESATIVADO.
#include "pch.h"

// settings.ini [settings_extras]
inline int FUELNPC_ENABLED = 0;        // abastecer_npc_ativo (0/1)
inline int FUELNPC_MODEL = 7;          // abastecer_npc_modelo (ID do skin do pedestre)
inline int FUELNPC_X_CM = 60;          // abastecer_npc_x_cm: para FORA do veiculo, a partir do petrolcap (negativo = para dentro)
inline int FUELNPC_Y_CM = 0;           // abastecer_npc_y_cm: frente/tras
inline int FUELNPC_Z_CM = 0;           // abastecer_npc_z_cm: altura
inline int FUELNPC_ROT_DEG = 0;        // abastecer_npc_rotacao: soma ao angulo que faz o pedestre olhar para o veiculo (-180..180)
inline int FUELNPC_HAND_OUT = 1;       // abastecer_npc_mao_esticada (0/1): braco um pouco para frente (direto nos ossos, SEM animacao)
inline int FUELNPC_ARM_LIFT = 20;      // abastecer_npc_braco_altura (0..100): 0 = braco para baixo, 50 = para frente na horizontal
inline int FUELNPC_ARM_SIDE = 0;       // abastecer_npc_braco (0 = direito, 1 = esquerdo)
inline int FUELNPC_GROUND = 0;         // V235 abastecer_npc_solo (0/1): 1 = altura vem do chao (leitura de solo), nao do Z do petrolcap
inline int FUELNPC_STEP_IDX = 0;       // abastecer_npc_passo: indice em {1,5,10,20,50,100}; vale para todos os ajustes do menu
inline int FUELNPC_WEAPON_ENABLED = 0; // abastecer_npc_arma_ativa (0/1)
inline int FUELNPC_WEAPON_ID = 22;     // abastecer_npc_arma_id (ID do equipamento, ex.: 22 = 9mm)

class IniReaderWriter;
class IWindow;

class FuelAttendant
{
public:
    static void LoadSettings(const IniReaderWriter& ini);
    static void SaveSettings(IniReaderWriter& ini);

    // Chamado todo frame pelo GasolineSystem. active = jogador esta abastecendo um carro (posto ou teste), nao aeronave.
    static void Tick(int vehicleRef, bool active);
    static void Remove();                 // some com o pedestre (se existir)
    static void Reposition();             // reaplica posicao/rotacao (preview ao mexer no menu)
    static void SetPreview(bool on);      // "Mostrar NPC": mostra o pedestre mesmo sem abastecer (NUNCA salvo: sempre volta desligado)
    static bool IsPreview();
    static void ReapplyLoadout();         // reaplica arma
    static void OpenConfigMenu(void (*onBack)());
    static void OpenFuelTestMenu();       // menu de testes > Abastecer (submenu)
};
