#include "module_registry.h"

#include "core_module.h"
#include "lexer.h"
#include "module_paths.h"
#include "parser.h"

#include <utility>

ModuleRegistry::ModuleRegistry(std::string src, std::string exe)
    : sourceDir(std::move(src)), exeDir(std::move(exe)) {}

void ModuleRegistry::installCore() {
  if (modules.count("core")) return;
  installModule(buildCoreModule(), /*builtin=*/true);
}

CapScope& ModuleRegistry::newScope() {
  scopes.push_back(std::make_unique<CapScope>());
  return *scopes.back();
}

const CapScope* ModuleRegistry::scopeFor(const std::string& name, int line) {
  auto loaded = moduleScopes.find(name);
  if (loaded != moduleScopes.end()) return loaded->second;

  if (name == "core") {
    installCore();
    return moduleScopes.at("core");
  }

  if (loading.count(name))
    throw LoadError("circular module dependency involving '" + name + "'", line);
  loading.insert(name);

  const std::string path = resolveModulePath(name, sourceDir, exeDir);
  if (path.empty()) {
    loading.erase(name);
    throw LoadError("cannot find module '" + name + ".msh'", line);
  }

  ModuleAst mod = parseModule(lex(readModuleSource(path)), name);
  installModule(std::move(mod));
  loading.erase(name);
  return moduleScopes.at(name);
}

void ModuleRegistry::installModule(ModuleAst mod, bool builtin) {
  const std::string name = mod.name;

  for (auto& cap : mod.caps) {
    if (cap->isNative && !builtin)
      throw LoadError("module '" + name +
                          "' cannot declare native capability '@" + cap->name +
                          "' (only 'core' is native)",
                      cap->line);
    cap->module = name;
  }

  // Build this module's own scope: its own caps plus what it picks. Same name
  // with different signatures is an overload; every declaration is kept.
  CapScope& scope = newScope();
  for (auto& cap : mod.caps) scope[cap->name].push_back(cap.get());
  importInto(scope, mod.picks, "module '" + name + "'");
  for (auto& cap : mod.caps) cap->scope = &scope;

  moduleScopes[name] = &scope;
  modules[name] = std::move(mod);
}

void ModuleRegistry::importInto(CapScope& scope,
                               const std::vector<PickEntry>& picks,
                               const std::string& where) {
  for (const PickEntry& p : picks) {
    const CapScope* src = scopeFor(p.moduleName, p.line);
    auto found = src->find(p.capName);
    if (found == src->end())
      throw LoadError("module '" + p.moduleName + "' has no capability '@" +
                          p.capName + "'",
                      p.line);
    auto& dest = scope[p.alias];
    if (!dest.empty())
      throw LoadError("duplicate capability name '" + p.alias + "' in " + where,
                      p.line);
    dest = found->second;
  }
}

void ModuleRegistry::transferTo(LoadedProgram& prog) {
  for (auto& entry : modules) {
    for (auto& cap : entry.second.caps) {
      if (cap->hasBody) prog.bodies.push_back(cap.get());
      prog.functions.push_back(std::move(cap));
    }
    entry.second.caps.clear();
  }
  for (auto& scope : scopes) prog.scopes.push_back(std::move(scope));
  scopes.clear();
  moduleScopes.clear();
}
