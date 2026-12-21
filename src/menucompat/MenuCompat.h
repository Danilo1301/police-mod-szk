#pragma once
#include <string>
#include <functional>
// Camada de compatibilidade (somente 64 bits):
// o codigo do PoliceMod usa a API do MenuSZK antigo (IMenuSZK/IContainer/IWindow...).
// O MenuSZK 64 bits (2.x, interface "menuSZK_v2") tem outra API. Esta camada implementa
// a API antiga por cima da nova, para o resto do codigo nao precisar mudar.
//
// Chame MenuCompat_Init() no OnModLoad; ela preenche o global "menuSZK".
bool MenuCompat_Init();

class IWidget;
// Muda o tamanho de um widget criado por esta camada (usado p/ reduzir os blips 3D com a distancia).
void MenuCompat_SetWidgetSize(IWidget* widget, float size);

// V131: teclado da tela (MenuSZK 2.x). Abre o teclado com o texto inicial; quando o jogador confirma,
// chama cb com o texto digitado. Retorna false se o menu nao tiver teclado.
bool MenuCompat_OpenKeyboard(const std::string& initial, std::function<void(const std::string&)> cb);
