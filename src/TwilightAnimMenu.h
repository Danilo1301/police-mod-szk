#pragma once
#include "pch.h"

// Menu: Radio -> Testes -> Animacao Twilight
// Configura captwilight007.ini (sem crash se o mod anim nao estiver instalado)
class TwilightAnimMenu
{
public:
    static void OpenFromTestMenu();
    static bool IsAnimModInstalled();
    static void ProcessOpenRequest();
};
