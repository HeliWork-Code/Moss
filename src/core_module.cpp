//READY FOR MOUDLE

#include "core_module.h"
#include "program.h"

#include <memory>
#include <vector>

ModuleAst buildCoreModule() {
  ModuleAst core;
  core.name = "core";

  auto add = [&](const std::string& name, std::vector<Param> params, Type ret,
                 NativeId id) {
    auto f = std::make_unique<FuncDecl>();
    f->name = name;
    f->params = std::move(params);
    f->returnType = ret;
    f->hasBody = false;
    f->isNative = true;
    f->nativeId = id;
    f->module = "core";
    core.caps.push_back(std::move(f));
  };

  // print / read, one overload set per type.
  for (Type t : {Type(TypeKind::Int), Type(TypeKind::Bool), Type(TypeKind::Str)}) {
    add(t.kind == TypeKind::Int     ? "print_int"
        : t.kind == TypeKind::Bool  ? "print_bool"
                                    : "print_str",
        {Param{"x", t, false}}, TypeKind::Void, NativePrint);
  }
  for (Type t : {Type(TypeKind::Int), Type(TypeKind::Bool), Type(TypeKind::Str)}) {
    add(t.kind == TypeKind::Int     ? "read_int"
        : t.kind == TypeKind::Bool  ? "read_bool"
                                    : "read_str",
        {Param{"x", t, true}}, TypeKind::Void,
        t.kind == TypeKind::Int    ? NativeReadInt
        : t.kind == TypeKind::Bool ? NativeReadBool
                                   : NativeReadStr);
  }

  // read_int_sep(@a, ",", @b): read an int, consume the separator, read
  // another int. This is the primitive behind the `@`-chain style.
  add("read_int_sep",
      {Param{"a", TypeKind::Int, true}, Param{"sep", TypeKind::Str, false},
       Param{"b", TypeKind::Int, true}},
      TypeKind::Void, NativeReadIntSep);

  // ask("prompt", @x) / ask(@x): print an optional prompt, then read.
  auto askCap = [&](Type t, bool withPrompt, NativeId id) {
    std::vector<Param> params;
    if (withPrompt) params.push_back(Param{"prompt", TypeKind::Str, false});
    params.push_back(Param{"x", t, true});
    add("ask", std::move(params), TypeKind::Void, id);
  };

  // len / grow / shrink, one overload set per element type. `grow` and
  // `shrink` mutate the array object, so their parameter is `mut` and a
  // constant array is rejected at the call site instead of at run time.
  auto arrCap = [&](const char* name, Type elem, NativeId id, bool withN,
                    bool arrMut) {
    std::vector<Param> params{Param{"a", Type::ofArray(elem), arrMut}};
    if (withN) params.push_back(Param{"n", TypeKind::Int, false});
    add(name, std::move(params),
        id == NativeLen ? Type(TypeKind::Int) : Type(TypeKind::Void), id);
  };
  for (Type elem : {Type(TypeKind::Int), Type(TypeKind::Bool),
                    Type(TypeKind::Str)}) {
    arrCap("len", elem, NativeLen, false, false);
    arrCap("grow", elem, NativeGrow, true, true);
    arrCap("shrink", elem, NativeShrink, true, true);
  }

  askCap(TypeKind::Int, false, NativeAskInt);
  askCap(TypeKind::Int, true, NativeAskInt);
  askCap(TypeKind::Str, false, NativeAskStr);
  askCap(TypeKind::Str, true, NativeAskStr);
  askCap(TypeKind::Bool, false, NativeAskBool);
  askCap(TypeKind::Bool, true, NativeAskBool);

  return core;
}
