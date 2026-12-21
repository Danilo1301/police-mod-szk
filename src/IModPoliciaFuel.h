#pragma once

// Interface opcional: gasolina do mod Policia para outros mods (ex.: VitalsSurvivalTW).
// Registrada como "ModPoliciaFuel". Quem nao achar a interface simplesmente nao mostra nada (sem crash).
// ATENCAO: a ORDEM dos metodos virtuais precisa ser identica nos dois mods. So adicione novos metodos no FINAL.

class IModPoliciaFuel {
public:
    // Versao da interface (1 = primeira). Quem le confere antes de usar.
    virtual int GetFuelInterfaceVersion() = 0;

    // true = o mod Policia esta mostrando o medidor de gasolina agora (jogador num veiculo e sistema ligado).
    // outPercent recebe o nivel do tanque de 0.0 a 1.0. Barato: so le valores ja calculados no quadro.
    virtual bool GetFuelHudInfo(float* outPercent) = 0;

    // true = outro mod esta desenhando a gasolina: o mod Policia esconde a barra, o fundo, o icone e o icone de reserva.
    // Precisa ser chamado de novo a cada quadro (batimento): se parar de chegar por ~2 s, o mod Policia volta a mostrar o dele.
    virtual void SetExternalFuelHud(bool external) = 0;
};
