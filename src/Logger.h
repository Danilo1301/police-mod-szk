#pragma once

#include <string>
#include <mutex>
#include <fstream>

// Controles de log (carregados/salvos automaticamente em settings.ini)
// enable_log = 0 e enable_deeplog = 0 => nenhum log é gerado (melhor FPS)
inline bool g_enableLog = true;      // 1 = grava logs normais (INFO/WARN/ERROR/DEBUG)
inline bool g_enableDeepLog = false; // 1 = grava DeepLog (logs detalhados)

class SZKLogger {
public:
    bool debugEnabled = true;

    // Construtor: nome do mod será o nome do arquivo de log
    SZKLogger(const std::string& modName);

    // Métodos de log
    void Log(const std::string& message);   // INFO
    void Warn(const std::string& message);  // WARN
    void Error(const std::string& message); // ERROR
    void Debug(const std::string& message);

    void Clear();

private:
    std::string logFolder;   // pasta de logs
    std::string logFile;     // arquivo de log
    std::mutex mtx;          // para threads
    std::ofstream stream;    // arquivo mantido aberto (abrir/fechar a cada linha era o gargalo do DeepLog)
    unsigned long long lastFlushMs = 0;

    // Função auxiliar que escreve no arquivo
    void Write(const std::string& level, const std::string& message);
};

extern SZKLogger* localLogger;

#define fileLog localLogger

// DeepLog: checa as flags ANTES de construir qualquer std::string (sem alocacao quando desligado).
inline void DeepLog(const char* text)
{
    if (g_enableDeepLog && g_enableLog && fileLog)
    {
        fileLog->Log(std::string(text));
    }
}

inline void DeepLog(const std::string& text)
{
    if (g_enableDeepLog && g_enableLog && fileLog)
    {
        fileLog->Log(text);
    }
}
