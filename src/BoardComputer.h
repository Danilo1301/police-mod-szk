#pragma once
#include "pch.h"

class CalloutBase;

// Computador de bordo da viatura (estilo MDT da policia).
// - Widget preto na tela abre/fecha o computador (igual aos outros widgets).
// - Lista ocorrencias novas, em andamento e o historico das que ja aconteceram.
// - Texturas: assets/computer/ e assets/widgets/widget_computer.png
class BoardComputer
{
public:
    static void Initialize();      // le settings + historico salvo
    static void OnPlayerReady();   // cria o widget
    static void Update(float dtMs);
    static void RecreateWidget();

    static void LoadSettings();
    static void SaveSettings();

    // Menu do mod: Computador de bordo (posicao/tamanho do widget e do painel, ajustaveis no jogo)
    static void OpenMenu();

    // Controles diretos no menu de testes: widget X / Y / Tamanho (which: 0 = X, 1 = Y, 2 = Tamanho)
    // WidgetPosVar devolve o valor exibido na barra (ja sincronizado com a posicao real);
    // WidgetPosChanged aplica +-passo a partir da posicao real, limita e salva no settingscomputer.ini.
    static int* WidgetPosVar(int which);
    static void WidgetPosChanged(int which);

    // Abrir / fechar o computador
    static void Toggle();
    static void Close();
    static bool IsOpen();

    // ---- Eventos (chamados pelo sistema de ocorrencias) ----
    // kind: 0 = ocorrencia normal | 1 = veiculo roubado na regiao
    static void OnCalloutBroadcast(const std::string& type, const std::string& location,
                                   const std::string& instruction, int kind = 0,
                                   CalloutBase* callout = nullptr);
    static void OnCalloutAccepted();
    static void OnCalloutCancelled();
    static void OnCalloutExpired();

    // ---- Pedido de apoio do jogador pelo radio (V130) ----
    // As unidades respondem no chat do computador: "deslocando", ETA e, quando o reforco aparece, "no local".
    // kind: 0 = viatura | 1 = helicoptero (Aguia) | 2 = QTH enviado | 3 = SAMU | 4 = IML | 5 = bombeiros
    static void OnPlayerBackupRequested(int kind);
    // Chamado quando o reforco (viatura ou helicoptero) acaba de aparecer no mapa
    static void OnBackupUnitArrived(int kind);
};
