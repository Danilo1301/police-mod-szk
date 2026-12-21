#include "hooks.h"
#include "pch.h"
#include "GpsAutoRoute.h"
#include "PassengerTouch.h"

#include <dlfcn.h>
#include <mod/amlmod.h>

void DoHooks()
{
    void* hGTASA = dlopen("libGTASA.so", RTLD_LAZY);
    [[maybe_unused]] uintptr_t pGTASA = aml->GetLib("libGTASA.so");

    // Necessario para saber se o mapa/pausa esta aberto (tamanho e distancia dos blips)
    SET_TO(m_UserPause, aml->GetSym(hGTASA, "_ZN6CTimer11m_UserPauseE"));
    SET_TO(m_CodePause, aml->GetSym(hGTASA, "_ZN6CTimer11m_CodePauseE"));
    SET_TO(g_TheCamera, aml->GetSym(hGTASA, "TheCamera"));   // V222: camera em 1a pessoa (reduzir radio)

    // V224: pools do jogo (so para validar handle antes de DOES_CHAR_EXIST / DOES_CAR_EXIST)
    // V238: os nomes estavam com o tamanho errado (10 / 14). Conferido com nm -D nas libGTASA 32 e 64 bits:
    // _ZN6CPools11ms_pPedPoolE (11 letras) e _ZN6CPools15ms_pVehiclePoolE (15 letras).
    g_ppPedPool = (void**)aml->GetSym(hGTASA, "_ZN6CPools11ms_pPedPoolE");
    g_ppVehiclePool = (void**)aml->GetSym(hGTASA, "_ZN6CPools15ms_pVehiclePoolE");

    GpsAutoRoute::Init(hGTASA);
    PassengerTouch::Init(hGTASA);   // V139: botoes de dirigir na tela para o passageiro

    if (fileLog)
    {
        fileLog->Log(m_UserPause ? "hooks: CTimer::m_UserPause OK" : "hooks: CTimer::m_UserPause MISSING");
        fileLog->Log(m_CodePause ? "hooks: CTimer::m_CodePause OK" : "hooks: CTimer::m_CodePause MISSING");
        fileLog->Log(g_ppPedPool ? "hooks: CPools::ms_pPedPool OK" : "hooks: CPools::ms_pPedPool MISSING (usando limite fixo de handle)");
        fileLog->Log(g_ppVehiclePool ? "hooks: CPools::ms_pVehiclePool OK" : "hooks: CPools::ms_pVehiclePool MISSING (usando limite fixo de handle)");
        fileLog->Log(g_TheCamera ? "hooks: TheCamera OK" : "hooks: TheCamera MISSING (reduzir em 1a pessoa nao funciona)");
    }
}
