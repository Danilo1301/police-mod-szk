#include "AIPed.h"

AIPed::~AIPed()
{
    if (alive) *alive = false;
}

void AIPed::Start() {}
void AIPed::Update() {}