#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

enum class TypeKind { Int, Bool, Str, Void, Error, Struct, Array };

// A Moss type: one of the builtins, or a struct identified by name.
struct Type {
  TypeKind kind = TypeKind::Error;
  std::string sname;  // struct name (Struct) or element name (Array)
  std::string display;  // source-level name used in diagnostics
  std::shared_ptr<Type> elem;  // element type when kind == Array

  Type() = default;
  Type(TypeKind k) : kind(k) {}  // NOLINT: implicit by design
  static Type ofStruct(std::string name) {
    Type t;
    t.kind = TypeKind::Struct;
    t.sname = std::move(name);
    t.display = t.sname;
    return t;
  }
  static Type ofArray(Type elem);
  bool isStruct() const { return kind == TypeKind::Struct; }
  bool isArray() const { return kind == TypeKind::Array; }
  bool operator==(const Type& o) const {
    if (kind != o.kind) return false;
    if (kind == TypeKind::Struct) return sname == o.sname;
    if (kind == TypeKind::Array)
      return elem && o.elem && *elem == *o.elem;
    return true;
  }
  bool operator!=(const Type& o) const { return !(*this == o); }
};

const char* typeName(const Type& t);

struct FuncDecl;
struct Expr;
struct Stmt;
struct StructDecl;
using ExprPtr = std::unique_ptr<Expr>;
using StmtPtr = std::unique_ptr<Stmt>;

// name -> overload set. Used for both module scopes and the main file scope.
using CapScope = std::unordered_map<std::string, std::vector<const FuncDecl*>>;

struct Expr {
  enum class Kind { IntLit, BoolLit, StrLit, ArrayLit, NullLit, Var, Unary, Binary, Call, Mention, Member, Index, MethodCall };

  Kind kind;
  Type type = TypeKind::Error;  // filled in by the type checker
  int line = 0;

  long long intVal = 0;
  bool boolVal = false;
  std::string strVal;
  std::string name;   // Var, Call
  std::string op;     // Unary, Binary
  ExprPtr lhs;
  ExprPtr rhs;
  std::vector<ExprPtr> args;   // Call; MethodCall uses lhs as the receiver

  const FuncDecl* resolved = nullptr;  // Call: the function it resolves to

  // For a variable of array type: the declared maximum length, or -1 when the
  // array is unbounded (or the maximum is not a constant). Used by __roll to
  // decide between growing and wrapping without a new runtime instruction.
  long long arrCap = -1;

  explicit Expr(Kind k) : kind(k) {}

  static ExprPtr intLit(long long v, int line);
  static ExprPtr boolLit(bool v, int line);
  static ExprPtr strLit(const std::string& s, int line);
  // An array literal `{a, b, c}`; elements are kept in `args`.
  static ExprPtr arrayLit(std::vector<ExprPtr> elems, int line);
  // `\null`: a hole in an array literal, meaning "do not write this slot".
  static ExprPtr nullLit(int line);
  static ExprPtr var(const std::string& name, int line);
  static ExprPtr unary(const std::string& op, ExprPtr operand, int line);
  static ExprPtr binary(const std::string& op, ExprPtr lhs, ExprPtr rhs,
                        int line);
  static ExprPtr call(const std::string& name, std::vector<ExprPtr> args,
                      int line);
  static ExprPtr mention(ExprPtr operand, int line);
  static ExprPtr member(ExprPtr base, const std::string& field, int line);
  static ExprPtr index(ExprPtr base, ExprPtr idx, int line);
  static ExprPtr methodCall(ExprPtr recv, const std::string& name,
                            std::vector<ExprPtr> args, int line);
};

struct DeclItem {
  std::string name;
  Type type;       // full type; for arrays this is Array(element)
  ExprPtr init;    // may be null
  bool isConst = false;  // declared with `const`
  ExprPtr size;    // array length expression, non-null only for arrays
  ExprPtr maxSize; // array capacity limit, non-null for [a~b] / [~b]
  bool growable = false;  // [a~...] forms; false means fixed length
  int line = 0;
};

struct Stmt {
  enum class Kind { Decl, Assign, Expr, Return, If, While, For, Go, ForEach, Block };

  Kind kind;
  int line = 0;

  std::vector<DeclItem> decls;  // Decl
  ExprPtr target;               // Assign: Var or Member
  ExprPtr expr;                 // Assign value, Expr, Return value,
                                // If/While condition
  std::string varName;          // ForEach: loop variable
  bool isRange = false;         // ForEach: `1~n` vs `array`
  ExprPtr from;                 // Go range start; ForEach range start
  ExprPtr to;                   // Go: range end
  ExprPtr filter;               // Go: optional `when` condition
  StmtPtr init;                 // For: initialization clause
  StmtPtr update;               // For: update clause
  StmtPtr body;                 // If then-branch, While/For body
  StmtPtr elseBody;             // If else-branch
  std::vector<StmtPtr> stmts;   // Block
  bool roll = false;            // Assign: written with a leading `__roll`

  explicit Stmt(Kind k) : kind(k) {}

  static StmtPtr declStmt(std::vector<DeclItem> items, int line);
  static StmtPtr assign(ExprPtr target, ExprPtr value, int line);
  static StmtPtr exprStmt(ExprPtr e, int line);
  static StmtPtr ret(ExprPtr e, int line);
  static StmtPtr ifStmt(ExprPtr cond, StmtPtr thenBody, StmtPtr elseBody,
                        int line);
  static StmtPtr whileStmt(ExprPtr cond, StmtPtr body, int line);
  static StmtPtr forStmt(StmtPtr init, ExprPtr cond, StmtPtr update,
                         StmtPtr body, int line);
  static StmtPtr goStmt(ExprPtr from, ExprPtr to, ExprPtr filter,
                        StmtPtr body, int line);
  static StmtPtr forEach(const std::string& var, bool isRange, ExprPtr from,
                         ExprPtr to, ExprPtr iterable, StmtPtr body,
                         int line);
  static StmtPtr block(std::vector<StmtPtr> body, int line);
};

struct Param {
  std::string name;
  Type type;
  bool mut = false;
};

struct FuncDecl {
  std::string name;
  std::vector<Param> params;
  Type returnType = TypeKind::Void;
  std::vector<StmtPtr> body;
  bool hasBody = true;
  int line = 0;

  std::string module;        // "" = main file
  std::string methodOf;      // struct name when this is a method
  bool isNative = false;
  int nativeId = -1;         // see NativeId in program.h
  int bcIndex = -1;          // assigned by codegen
  const CapScope* scope = nullptr;  // visible names while checking/codegen

  bool isMain = false;
};

struct PickEntry {
  std::string moduleName;
  std::string capName;
  std::string alias;
  int line = 0;
  bool isType = false;
};

struct ModuleAst {
  std::string name;
  std::vector<PickEntry> picks;
  std::vector<std::unique_ptr<StructDecl>> structs;
  std::vector<std::unique_ptr<FuncDecl>> caps;
  struct SyntaxRule {
    std::string name;
    std::string pattern;
    std::string expansion;
    int line = 0;
  };
  std::vector<SyntaxRule> syntaxRules;
};

struct StructField {
  std::string name;
  Type type;
  int line = 0;
  // Array fields: declared initial length and capacity limit (-1 = unbounded).
  // Fields without a range keep the original empty, unbounded array default.
  long long arrayLen = 0;
  long long arrayMax = -1;
  bool hasRange = false;
};

struct StructDecl {
  std::string name;
  std::string module;  // "" = main file
  std::vector<StructField> fields;
  std::vector<std::unique_ptr<FuncDecl>> methods;
  int line = 0;
};

struct FileAst {
  std::vector<PickEntry> picks;
  std::vector<std::unique_ptr<StructDecl>> structs;
  std::vector<std::unique_ptr<FuncDecl>> functions;
};

void dumpFunc(const FuncDecl& f);
void dumpStmt(const Stmt& s, int indent = 0);
void dumpExpr(const Expr& e, int indent = 0);
