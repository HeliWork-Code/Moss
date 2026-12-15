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

void ModuleRegistry::ensureLoaded(const std::string& name, int line) {
  if (moduleScopes.count(name)) return;
  if (name == "core") {
    installCore();
    return;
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
}

const CapScope* ModuleRegistry::scopeFor(const std::string& name, int line) {
  ensureLoaded(name, line);
  return moduleScopes.at(name);
}

const TypeScope* ModuleRegistry::typeScopeFor(const std::string& name,
                                              int line) {
  ensureLoaded(name, line);
  return &moduleTypeScopes.at(name);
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

  // Own structs are visible by their source names inside the module; picked
  // types are added before any type reference is resolved.
  TypeScope typeScope;
  for (auto& sd : mod.structs) {
    sd->module = name;
    if (!typeScope.emplace(sd->name, sd.get()).second)
      throw LoadError("duplicate struct '" + sd->name + "' in module '" +
                          name + "'",
                      sd->line);
  }
  importTypesInto(typeScope, mod.picks, "module '" + name + "'");
  for (auto& sd : mod.structs) resolveStructTypes(*sd, typeScope);
  for (auto& cap : mod.caps) resolveFunctionTypes(*cap, typeScope);

  // Build this module's own scope: its own caps plus what it picks. Same name
  // with different signatures is an overload; every declaration is kept.
  CapScope& scope = newScope();
  for (auto& cap : mod.caps) scope[cap->name].push_back(cap.get());
  importInto(scope, mod.picks, "module '" + name + "'");
  for (auto& cap : mod.caps) cap->scope = &scope;
  for (auto& sd : mod.structs) {
    for (auto& method : sd->methods) {
      method->module = name;
      method->scope = &scope;
    }
  }

  moduleScopes[name] = &scope;
  moduleTypeScopes[name] = std::move(typeScope);
  modules[name] = std::move(mod);
}

void ModuleRegistry::importInto(CapScope& scope,
                               const std::vector<PickEntry>& picks,
                               const std::string& where) {
  for (const PickEntry& p : picks) {
    if (p.isType) continue;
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

void ModuleRegistry::importTypesInto(TypeScope& scope,
                                     const std::vector<PickEntry>& picks,
                                     const std::string& where) {
  for (const PickEntry& p : picks) {
    if (!p.isType) continue;
    const TypeScope* src = typeScopeFor(p.moduleName, p.line);
    auto found = src->find(p.capName);
    if (found == src->end())
      throw LoadError("module '" + p.moduleName + "' has no type '@" +
                          p.capName + "'",
                      p.line);
    auto dest = scope.find(p.alias);
    if (dest != scope.end())
      throw LoadError("duplicate type name '" + p.alias + "' in " + where,
                      p.line);
    scope.emplace(p.alias, found->second);
  }
}

void ModuleRegistry::transferTo(LoadedProgram& prog) {
  for (auto& entry : modules) {
    for (auto& sd : entry.second.structs) {
      const std::string canonical = canonicalStructName(*sd);
      if (prog.structMap.count(canonical))
        throw LoadError("duplicate struct '" + canonical + "'", sd->line);
      prog.structMap[canonical] = sd.get();
      prog.structs.push_back(std::move(sd));
    }
    entry.second.structs.clear();
    for (auto& cap : entry.second.caps) {
      if (cap->hasBody) prog.bodies.push_back(cap.get());
      prog.functions.push_back(std::move(cap));
    }
    entry.second.caps.clear();
  }
  for (auto& scope : scopes) prog.scopes.push_back(std::move(scope));
  scopes.clear();
  moduleScopes.clear();
  moduleTypeScopes.clear();
}
