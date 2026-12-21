// Textos traduzidos pelo menuSZK_v2 (32 e 64 bits).
// Este arquivo NAO inclui pch.h de proposito: o header do menuSZK_v2 usa os tipos do aml-psdk,
// que em 32 bits colidem com os do simpleGta.h.
#include <mod/amlmod.h>
#include <cfloat>
#include <string>

// mesmos nomes da API antiga do MenuSZK; renomeia so dentro deste arquivo
#define IEventListener M64_IEventListener
#define HorizontalAlign M64_HorizontalAlign
#define VerticalAlign M64_VerticalAlign
#define IContainer M64_IContainer
#define IWindow M64_IWindow
#define IWidget M64_IWidget
#define IAudio M64_IAudio
#define IMenuSZK M64_IMenuSZK
#include "menuSZK64/imenuSZK.h"

std::string GetTranslatedText(const std::string& key)
{
    static M64_IMenuSZK* menu = nullptr;
    if (!menu) menu = (M64_IMenuSZK*)GetInterface("menuSZK_v2");
    if (!menu) return key; // sem o menuSZK_v2: mostra a propria key
    return menu->GetLocalizationText(key);
}
