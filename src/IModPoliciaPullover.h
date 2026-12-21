#pragma once

// Interface opcional: ordem de parada pelo controlador do Giroflex.
// Registrada como "ModPoliciaPullover". Se o Giroflex nao achar, o botao nao faz nada (sem crash).

class IModPoliciaPullover {
public:
    // true se existe ped ou veiculo proximo para abordar
    virtual bool HasPulloverTarget(float maxDistance, bool requireInFront) = 0;

    // Executa ordem de parada (NAO abre menu). Sem alvo = no-op.
    virtual void TryPulloverFromController(float maxDistance, bool requireInFront) = 0;
};
