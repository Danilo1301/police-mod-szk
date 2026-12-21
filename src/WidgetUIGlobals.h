#pragma once

// Estado compartilhado entre widgets (motor, farol, porta, cinto, extra, fundo painel)
namespace WidgetUIGlobals
{
    // Arrastar: compartilhado — se ligar em um menu, vale para todos
    inline bool dragMode = false;

    // Passo compartilhado (1/5/10/20/50/100)
    inline int menuStep = 1;

    inline int ClampStep(int v)
    {
        const int vals[] = {1, 5, 10, 20, 50, 100};
        for (int x : vals) if (x == v) return v;
        return 1;
    }

    inline void StepApply(int* value, int* last)
    {
        int step = ClampStep(menuStep);
        const int cur = *value;
        if (cur == *last + 1) *value = *last + step;
        else if (cur == *last - 1) *value = *last - step;
        *last = *value;
    }

    // API de posicao/tamanho para mover em conjunto
    struct WidgetTarget
    {
        const char* id;
        float* x;
        float* y;
        float* size; // pode ser null
        void (*recreate)();
    };
}
