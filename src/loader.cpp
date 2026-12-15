#include "program.h"

#include "module_registry.h"
#include "type_scope.h"

#include <set>
#include <utility>

// Program assembly: takes the parsed main file, resolves its picks through the
// module subsystem, flattens struct methods into ordinary functions, and hands
// back a program the type checker and the backends can walk.
namespace {

class Loader {
 public:
  Loader(std::string sourceDir, std::string exeDir)
      : registry(std::move(sourceDir), std::move(exeDir)) {}

  LoadedProgram load(FileAst mainFile) {
    registry.installCore();
    installStructs(mainFile);

    // Resolve main-file type spellings before functions are moved into the
    // program. Main-file structs keep their plain names; module structs are
    // imported under an explicit alias with a canonical module::Name identity.
    TypeScope mainTypes;
    for (const auto& sd : prog.structs) mainTypes[sd->name] = sd.get();
    registry.importTypesInto(mainTypes, mainFile.picks, "the main file");
    for (auto& sd : prog.structs) resolveStructTypes(*sd, mainTypes);
    for (auto& fn : mainFile.functions) resolveFunctionTypes(*fn, mainTypes);

    std::vector<const FuncDecl*> mainFns;
    for (auto& up : mainFile.functions) {
      up->module = "";
      mainFns.push_back(up.get());
      prog.functions.push_back(std::move(up));
    }

    CapScope& mainScope = registry.newScope();
    for (const FuncDecl* f : mainFns) {
      if (mainScope.count(f->name))
        throw LoadError("duplicate function '" + f->name + "'", f->line);
      mainScope[f->name].push_back(f);
    }
    registry.importInto(mainScope, mainFile.picks, "the main file");
    for (const FuncDecl* f : mainFns) const_cast<FuncDecl*>(f)->scope = &mainScope;

    auto it = mainScope.find("main");
    if (it == mainScope.end() || it->second.size() != 1)
      throw LoadError("no 'main' function defined", 1);
    FuncDecl* mainFn = const_cast<FuncDecl*>(it->second[0]);
    if (!mainFn->module.empty())
      throw LoadError("'main' must be defined in the main file", mainFn->line);
    if (mainFn->params.size() > 1 ||
        (mainFn->params.size() == 1 && mainFn->params[0].type != TypeKind::Str))
      throw LoadError("'main' takes at most one string parameter", mainFn->line);
    mainFn->isMain = true;
    prog.mainFn = mainFn;

    // Module capabilities, structs, and scopes join the program before the
    // shared method-flattening pass below.
    registry.transferTo(prog);

    // Methods become ordinary functions whose first parameter is `self`.
    for (auto& sd : prog.structs) {
      const std::string canonical = canonicalStructName(*sd);
      for (auto& m : sd->methods) {
        m->module = sd->module;
        m->methodOf = canonical;
        if (sd->module.empty()) m->scope = &mainScope;
        m->params.insert(m->params.begin(),
                         Param{"self", Type::ofStruct(canonical), false});
        if (prog.methods[canonical].count(m->name))
          throw LoadError("duplicate method '" + m->name + "' in struct '" +
                              canonical + "'",
                          m->line);
        prog.methods[canonical][m->name] = m.get();
        prog.bodies.push_back(m.get());
        prog.functions.push_back(std::move(m));
      }
      sd->methods.clear();
    }
    for (const FuncDecl* f : mainFns) prog.bodies.push_back(f);

    return std::move(prog);
  }

 private:
  ModuleRegistry registry;
  LoadedProgram prog;

  void installStructs(FileAst& file) {
    for (auto& sd : file.structs) {
      if (prog.structMap.count(sd->name))
        throw LoadError("duplicate struct '" + sd->name + "'", sd->line);
      std::set<std::string> fieldNames;
      for (const StructField& f : sd->fields) {
        if (!fieldNames.insert(f.name).second)
          throw LoadError("duplicate field '" + f.name + "' in struct '" +
                              sd->name + "'",
                          f.line);
      }
      if (sd->fields.empty())
        throw LoadError("struct '" + sd->name + "' has no fields", sd->line);
      prog.structMap[sd->name] = sd.get();
      prog.structs.push_back(std::move(sd));
    }
  }
};

}  // namespace

LoadedProgram loadProgram(FileAst mainFile, const std::string& sourceDir,
                          const std::string& exeDir) {
  Loader loader(sourceDir, exeDir);
  return loader.load(std::move(mainFile));
}
