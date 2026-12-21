#include "Logger.h"

#include <mod/amlmod.h>
#include <aml/mod/logger.h>

#include <fstream>
#include <iostream>
#include <ctime>
#include <chrono>
#include <sys/stat.h>
#include <sys/types.h>

SZKLogger::SZKLogger(const std::string& modName)
{
    std::string dataRoot = aml->GetAndroidDataRootPath();
    logFolder = dataRoot + "/mods/data/logs/";

    // cria pasta de logs se não existir
    mkdir(logFolder.c_str(), 0777);

    logFile = logFolder + modName + ".log";
}

void SZKLogger::Log(const std::string& message)
{
    if (!g_enableLog) return;
    Write("INFO", message);
}

void SZKLogger::Warn(const std::string& message)
{
    if (!g_enableLog) return;
    Write("WARN", message);
}

void SZKLogger::Error(const std::string& message)
{
    if (!g_enableLog) return;
    Write("ERROR", message);
}

void SZKLogger::Debug(const std::string& message)
{
    if (!g_enableLog || !debugEnabled) return;
    Write("DEBUG", message);
}

void SZKLogger::Clear()
{
    if (!g_enableLog) return;

    std::lock_guard<std::mutex> lock(mtx);

    // Fecha o stream persistente e trunca o arquivo
    if (stream.is_open()) stream.close();
    std::ofstream ofs(logFile, std::ios::trunc);
    ofs.close();
}

void SZKLogger::Write(const std::string& level, const std::string& message)
{
    // Guard cedo: evita I/O e lock quando logs desativados (melhora FPS)
    if (!g_enableLog) return;

    std::lock_guard<std::mutex> lock(mtx);

    // Arquivo fica aberto: antes era aberto/fechado a CADA linha (DeepLog = varios por frame)
    if (!stream.is_open())
    {
        stream.open(logFile, std::ios::app);
        if (!stream.is_open()) return;
    }

    // hora atual
    std::time_t t = std::time(nullptr);
    std::tm tmv;
    localtime_r(&t, &tmv);
    char timeStr[32];
    std::strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &tmv);

    stream << "[" << timeStr << "] [" << level << "] " << message << "\n";

    logger->Info("[%s] %s", level.c_str(), message.c_str());

    // Log normal e esparso: descarrega sempre (seguro contra crash).
    // DeepLog (alta frequencia): descarrega no maximo a cada 250ms.
    const unsigned long long nowMs =
        (unsigned long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count();
    if (!g_enableDeepLog || level != "INFO" || nowMs - lastFlushMs >= 250ULL)
    {
        stream.flush();
        lastFlushMs = nowMs;
    }
}
