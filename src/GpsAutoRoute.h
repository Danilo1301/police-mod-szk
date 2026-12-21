#pragma once

// GPS automatico de ocorrencia.
// O mod GPS (net.dk22pac.rusjj.gps) desenha a rota ate o marcador de destino do mapa do jogo
// (gMobileMenu->m_nTargetBlipIndex). Aqui, quando uma ocorrencia e aceita (blip criado por CreateMarker), o mod policia cria
// um blip de coordenada escondido no mesmo ponto e o define como esse destino. Nao mexe no GPS.
// Sem o GPS instalado (ou sem o simbolo do jogo) tudo vira no-op: nada e criado, nada e escrito, sem crash.
namespace GpsAutoRoute
{
    // Chamado uma vez em DoHooks (resolve gMobileMenu; pode ficar nulo sem problema)
    void Init(void* hGTASA);
    // Chamado por CreateMarker toda vez que um blip de ocorrencia e criado
    void OnCalloutMarkerCreated(float x, float y, float z, int markerHandle);
    // Chamado todo frame (so trabalha a cada ~500 ms)
    void Update(int dtMs);
    // Remove o destino criado por este modulo (se ainda for o destino atual)
    void Clear();
    bool IsGpsPresent();
    // V134d: posicao do destino que o JOGADOR marcou no mapa (ignora o destino criado pelo proprio mod para a ocorrencia).
    // Retorna false se nao ha destino marcado pelo jogador (ou se o simbolo do jogo nao foi achado).
    bool GetMapTargetPos(float& x, float& y, float& z);
    // V135: limpa o destino que o JOGADOR marcou no mapa (usado quando o parceiro motorista chega nele e o GPS/jogo ainda nao limpou).
    // Nunca mexe no destino criado pelo mod para a ocorrencia. No-op se o destino nao existir / simbolo ausente.
    void ClearMapTarget();
}
