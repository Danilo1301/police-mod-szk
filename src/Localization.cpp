// Textos traduzidos pelo menuSZK_v2 (32 e 64 bits).
#include "pch.h"

std::string GetTranslatedText(const std::string& key)
{
    // pode ser chamado antes do OnModLoad preencher o menuSZK
    if (!menuSZK) menuSZK = (mszk::IMenuSZK*)GetInterface("menuSZK_v2");
    if (!menuSZK) return key; // sem o menuSZK_v2: mostra a propria key
    return menuSZK->GetLocalizationText(key);
}
