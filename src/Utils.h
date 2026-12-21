#pragma once

#include <string>

// Versao do mod instalado com esse GUID, ou "" se ele nao estiver carregado
std::string GetModVersion(const char* targetGUID);
