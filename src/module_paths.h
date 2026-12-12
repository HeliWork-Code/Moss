#pragma once
#include <string>

// The module subsystem's view of the filesystem: where a module may live, and
// how to read it. Split out from the loader so that the search order can grow
// (a --stdlib flag, an environment variable, a package directory) without
// touching module loading itself.

// Reads a whole file as bytes; throws std::runtime_error when it cannot be
// opened.
std::string readModuleSource(const std::string& path);

// Finds `<name>.msh` next to the source file, in the source directory's lib/,
// then in the executable's lib/. Returns an empty string when it is nowhere.
std::string resolveModulePath(const std::string& name,
                              const std::string& sourceDir,
                              const std::string& exeDir);
