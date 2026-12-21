#include <mod/amlmod.h>
#include <mod/config.h>
#include <mod/logger.h>

MYMODCFG(com.daniloszk.policemod, PoliceMod, 1.0.1, DaniloSZK)

#include "pch.h"

#include "PoliceMod.h"
#include "ModPolicia.h"
#include "IModPoliciaPullover.h"
#include "IModPoliciaDualPatrol.h"
#include "IModPoliciaFuel.h"
#include "IMultiRemap.h"
#include <mod/interface.h>

#ifdef AML64
#include "menucompat/MenuCompat.h"
#endif

#ifdef AML32
cleo_ifs_t* cleo = NULL;
#endif
ISAUtils* sautils = NULL;
IMenuSZK* menuSZK = NULL;
IMultiRemap* multiRemap = NULL;

ModData* modData = new ModData("policeModSZK");
SZKLogger* localLogger = new SZKLogger("policeModSZK");

extern "C" void OnModPreLoad()
{
    logger->SetTag("PoliceModSZK-TW-PSDK");
    logger->Info("OnModPreLoad");

    fileLog->Clear();
    fileLog->Log("Log initialized");
    fileLog->Log("OnModPreLoad");

    // Interface para o GiroflexVSL sincronizar luzes nas viaturas DualPatrol
    // (chamado so no clique do botao de luz — nao por frame)
    RegisterInterface("ModPolicia", modPolicia);
    // Abordagem do controlador Giroflex (interface separada = sem crash em versoes antigas)
    RegisterInterface("ModPoliciaPullover", static_cast<IModPoliciaPullover*>(static_cast<ModPolicia*>(modPolicia)));
    // DualPatrol para o LightsFuncs (farol/LED das viaturas de apoio). Interface separada = sem crash em versoes antigas
    RegisterInterface("ModPoliciaDualPatrol", static_cast<IModPoliciaDualPatrol*>(static_cast<ModPolicia*>(modPolicia)));
    // Gasolina para o VitalsSurvivalTW (nivel do tanque + esconder a barra do mod Policia). Interface separada = sem crash se faltar um dos mods
    RegisterInterface("ModPoliciaFuel", static_cast<IModPoliciaFuel*>(static_cast<ModPolicia*>(modPolicia)));
    fileLog->Log("Registered interface ModPolicia (DualPatrol giroflex sync)");
    fileLog->Log("Registered interface ModPoliciaDualPatrol (LightsFuncs)");
    fileLog->Log("Registered interface ModPoliciaFuel (VitalsSurvivalTW)");

    modData->LoadSettings();

    policeMod->OnModPreLoad();
}

extern "C" void OnModLoad()
{
    fileLog->Log("OnModLoad");

#ifdef AML32
    loadInterface(&cleo, "CLEO", true);
    if (!cleo) return;

    loadInterface(&menuSZK, "MenuSZK");
    if (!menuSZK) return;

    loadInterface(&sautils, "SAUtils");
    if (!sautils) return;
#else
    // 64 bits: sem CLEO/SAUtils. O MenuSZK 2.x e acessado por uma camada de
    // compatibilidade que expoe a mesma API usada pelo codigo do 32 bits.
    fileLog->Log("MenuCompat_Init: begin");
    if (!MenuCompat_Init())
    {
        fileLog->Error("MenuSZK (menuSZK_v2) was not found");
        return;
    }
    fileLog->Log("MenuCompat_Init: ok");
#endif

    // MultiRemap opcional — se nao estiver instalado, remap e ignorado
    loadInterface(&multiRemap, "MultiRemap");
    if (multiRemap)
        fileLog->Log("MultiRemap interface loaded");
    else
        fileLog->Log("MultiRemap not found (optional)");

    fileLog->Log("Finding addresses...");

    DoHooks();

    fileLog->Log("Initializing policeMod...");

    policeMod->OnModLoad();

    fileLog->Log("Mod loaded!");
}