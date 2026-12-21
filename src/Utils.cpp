#include "Utils.h"

#include <cstring>
#include <mod/amlmod.h>
#include <mod/iaml.h>

std::string GetModVersion(const char* targetGUID)
{
    struct ModSearch
    {
        const char* guid;
        std::string version;
    };

    ModSearch search = { targetGUID, "" };
    if (!aml || !targetGUID) return search.version;

    aml->ListMods(
        [](const char* guid, const char* version, void* data)
        {
            ModSearch* search = static_cast<ModSearch*>(data);
            if (strcmp(guid, search->guid) == 0) search->version = version;
        },
        &search);

    return search.version;
}
