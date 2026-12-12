#include "module_paths.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

std::string readModuleSource(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot open '" + path + "'");
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::string resolveModulePath(const std::string& name,
                              const std::string& sourceDir,
                              const std::string& exeDir) {
  const fs::path file = name + ".msh";
  const fs::path candidates[] = {
      fs::path(sourceDir) / file,
      fs::path(sourceDir) / "lib" / file,
      fs::path(exeDir) / "lib" / file,
  };
  for (const fs::path& candidate : candidates) {
    std::error_code ec;
    if (fs::exists(candidate, ec) && !ec) return candidate.string();
  }
  return "";
}
