#pragma once

#include <vector>
#include <string>

class IMultiRemap {
public:

    /*1.1.1*/
    
    virtual std::vector<std::string> GetModelInfoRemaps(int modelId) = 0;

    /*
    * Use remap 'random' to randomize
    */
    virtual void SetVehicleRemap(int hVehicle, std::string remap) = 0;

    virtual std::string GetVehicleRemap(int hVehicle) = 0;

    /*
    * OPCIONAL (so chamado se settings.ini [partners] remap_ped_api = 1; ligue so se o seu MultiRemap exportar estas funcoes de ped,
    * NA MESMA ORDEM, logo depois de GetVehicleRemap). Sem isso o remap do parceiro nao e aplicado.
    * Use remap 'random' para sortear.
    */
    virtual void SetPedRemap(int hPed, std::string remap) = 0;
    virtual std::string GetPedRemap(int hPed) = 0;
};