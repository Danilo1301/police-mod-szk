#pragma once

#include <mod/amlmod.h>

#include "simpleGta.h"

// Variáveis globais
inline bool* m_UserPause = nullptr;
inline bool* m_CodePause = nullptr;
// V222: CCamera TheCamera (libGTASA) - so leitura; usado para saber se a camera esta em 1a pessoa (volume do radio)
inline unsigned char* g_TheCamera = nullptr;
inline float flMenuMapScaling = 0.0f;
#ifdef AML32
//inline RsGlobalType* RsGlobal = nullptr;
#endif

void DoHooks();