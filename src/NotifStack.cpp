#include "NotifStack.h"
#include "pch.h"

static bool s_active[NotifStack::SLOT_COUNT] = {};
static float s_height[NotifStack::SLOT_COUNT] = {};

void NotifStack::SetActive(int slot, bool active, float height)
{
    if (slot < 0 || slot >= SLOT_COUNT) return;
    s_active[slot] = active;
    if (height > 40.0f)
        s_height[slot] = height;
}

float NotifStack::GetGap()
{
    int g = FRISK_UI_POPUP_GAP;
    if (g < 0) g = 0;
    if (g > 50) g = 50;
    return (float)g;
}

float NotifStack::GetOffsetY(int slot)
{
    if (slot < 0 || slot >= SLOT_COUNT || !s_active[slot])
        return 0.0f;

    // Empilha com ui::VerticalAlign::Top (Y cresce pra baixo):
    // - dispatch no topo, na posicao configurada (offset 0)
    // - extras abaixo dele; EXTRA_BASE = mais novo = base
    // Nenhum painel sobe acima de CALLOUT_UI_POS_Y.
    // Gap borda-a-borda = FRISK_UI_POPUP_GAP

    // Monta ordem de baixo pra cima
    int order[SLOT_COUNT];
    int n = 0;

    // extras do mais novo (base) ao mais antigo
    for (int i = SLOT_EXTRA_BASE; i < SLOT_COUNT; ++i)
    {
        if (s_active[i])
            order[n++] = i;
    }
    // dispatch no topo
    if (s_active[SLOT_DISPATCH])
        order[n++] = SLOT_DISPATCH;

    if (n == 0) return 0.0f;

    float gap = GetGap();
    float offset = 0.0f;
    // percorre de cima pra baixo, somando a altura de quem esta acima
    for (int i = n - 1; i >= 0; --i)
    {
        if (order[i] == slot)
            return offset;

        offset += s_height[order[i]] + gap;
    }
    return 0.0f;
}
