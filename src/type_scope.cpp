#include "type_scope.h"

#include "program.h"

std::string canonicalStructName(const StructDecl& sd) {
  return sd.module.empty() ? sd.name : sd.module + "::" + sd.name;
}

Type resolveTypeName(const Type& t, const TypeScope& scope, int line) {
  if (t.kind == TypeKind::Struct) {
    auto it = scope.find(t.sname);
    if (it == scope.end())
      throw LoadError("unknown type '" + t.sname + "'", line);
    Type resolved = Type::ofStruct(canonicalStructName(*it->second));
    resolved.display = t.display.empty() ? t.sname : t.display;
    return resolved;
  }
  if (t.kind == TypeKind::Array) {
    if (!t.elem) return t;
    return Type::ofArray(resolveTypeName(*t.elem, scope, line));
  }
  return t;
}

namespace {

void resolveStmtTypes(Stmt& s, const TypeScope& scope) {
  for (DeclItem& d : s.decls)
    d.type = resolveTypeName(d.type, scope, d.line);
  if (s.init) resolveStmtTypes(*s.init, scope);
  if (s.update) resolveStmtTypes(*s.update, scope);
  if (s.body) resolveStmtTypes(*s.body, scope);
  if (s.elseBody) resolveStmtTypes(*s.elseBody, scope);
  for (StmtPtr& nested : s.stmts) resolveStmtTypes(*nested, scope);
}

}  // namespace

void resolveFunctionTypes(FuncDecl& f, const TypeScope& scope) {
  f.returnType = resolveTypeName(f.returnType, scope, f.line);
  for (Param& p : f.params) p.type = resolveTypeName(p.type, scope, f.line);
  for (StmtPtr& s : f.body) resolveStmtTypes(*s, scope);
}

void resolveStructTypes(StructDecl& sd, const TypeScope& scope) {
  for (StructField& f : sd.fields)
    f.type = resolveTypeName(f.type, scope, f.line);
  for (auto& method : sd.methods) resolveFunctionTypes(*method, scope);
}
