#include "gpu_preference.hpp"
#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement=1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance=1;
}
#endif
namespace hoi5::visual {
bool applyGpuPreference(const std::filesystem::path& executable,int preference) {
#ifdef _WIN32
    HKEY key{};
    if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\DirectX\\UserGpuPreferences",0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return false;
    const auto value=L"GpuPreference="+std::to_wstring(std::clamp(preference,0,2))+L";";
    const auto path=std::filesystem::absolute(executable).wstring();
    const bool success=RegSetValueExW(key,path.c_str(),0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),DWORD((value.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
    RegCloseKey(key);return success;
#else
    return preference==0;
#endif
}
}
