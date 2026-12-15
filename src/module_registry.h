#pragma once
#include "ast.h"
#include "program.h"
#include "type_scope.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

// The module subsystem: it answers `pick` requests, loads and parses modules
// on demand, keeps one capability scope per module, detects cycles, and owns
// everything it creates until the program takes it over.
//
// The built-in `core` module is installed into it like any other module, which
// keeps module resolution in one place.
class ModuleRegistry {
 public:
  ModuleRegistry(std::string sourceDir, std::string exeDir);

  // Installs the native `core` module. Safe to call more than once.
  void installCore();

  // A scope owned by the registry; `pick` results are resolved into it.
  CapScope& newScope();

  // Resolves the `module: @cap [as alias]` entries of `picks` into `dest`.
  void importInto(CapScope& dest, const std::vector<PickEntry>& picks,
                  const std::string& where);

  // Resolves the `module: @Type [as alias]` entries of `picks` into `dest`.
  void importTypesInto(TypeScope& dest, const std::vector<PickEntry>& picks,
                       const std::string& where);

  // Hands every loaded capability and scope over to the program. The registry
  // is empty afterwards.
  void transferTo(LoadedProgram& prog);

 private:
  std::string sourceDir;
  std::string exeDir;
  std::map<std::string, ModuleAst> modules;  // owned loaded modules
  std::map<std::string, const CapScope*> moduleScopes;
  std::map<std::string, TypeScope> moduleTypeScopes;
  std::set<std::string> loading;  // modules being loaded, for cycle detection
  std::vector<std::unique_ptr<CapScope>> scopes;

  void ensureLoaded(const std::string& name, int line);
  const CapScope* scopeFor(const std::string& name, int line);
  const TypeScope* typeScopeFor(const std::string& name, int line);
  // `builtin` is true only for the compiler's own `core` module, which is the
  // single module allowed to declare native capabilities.
  void installModule(ModuleAst mod, bool builtin = false);
};
