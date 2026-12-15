#pragma once

#include "ast.h"

#include <string>
#include <unordered_map>

// A type-name scope: source spellings (local declarations and picked aliases)
// mapped to their declarations. Resolution rewrites every struct type in the
// AST to its canonical `module::Name` form (plain `Name` for the main file).
using TypeScope = std::unordered_map<std::string, const StructDecl*>;

std::string canonicalStructName(const StructDecl& sd);
Type resolveTypeName(const Type& t, const TypeScope& scope, int line);
void resolveStructTypes(StructDecl& sd, const TypeScope& scope);
void resolveFunctionTypes(FuncDecl& f, const TypeScope& scope);
