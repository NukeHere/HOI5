#pragma once
#include <filesystem>
namespace hoi5::visual {
// OS per-application choice: 0 system, 1 power saving, 2 high performance.
// A changed choice takes effect after starting a new process.
bool applyGpuPreference(const std::filesystem::path& executable,int preference);
}
