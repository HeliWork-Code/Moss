#include "parser.h"
#include <set>

ParseError::ParseError(const std::string& msg, int line, int col)
    : std::runtime_error("line " + std::to_string(line) + ":" +
                         std::to_string(col) + ": " + msg),
      line(line), col(col) {}

namespace {

class Parser {
 public:
  Parser(const std::vector<Token>& toks, bool moduleMode)
      : toks(toks), moduleMode(moduleMode) {}

  FileAst parseFile() {
    FileAst file;
    while (check(Tok::KwPick)) parsePickBlock(file.picks, isTypePick());
    if (moduleMode)
      throw ParseError("capability module must use 'cap', not 'fn'",
                       peek().line, peek().col);
    while (check(Tok::KwStruct)) file.structs.push_back(parseStruct());
    while (!check(Tok::Eof)) {
      if (!check(Tok::KwFn)) break;  // parseFn reports a good error
      file.functions.push_back(parseFn());
    }
    if (!check(Tok::Eof))
      throw ParseError(std::string("unexpected ") + tokName(peek().kind),
                       peek().line, peek().col);
    return file;
  }

  ModuleAst parseModuleFile(const std::string& name) {
    ModuleAst mod;
    mod.name = name;
    while (check(Tok::KwPick)) parsePickBlock(mod.picks, isTypePick());
    while (!check(Tok::Eof)) {
      if (check(Tok::KwStruct)) {
        mod.structs.push_back(parseStruct());
      } else if (check(Tok::KwCap)) {
        mod.caps.push_back(parseCap());
      } else if (check(Tok::KwSyntax)) {
        parseSyntax(mod);
      } else {
        throw ParseError(std::string("unexpected ") + tokName(peek().kind) +
                             " (modules contain only 'pick', 'struct', 'cap', "
                             "and 'syntax')",
                         peek().line, peek().col);
      }
    }
    return mod;
  }

 private:
  const std::vector<Token>& toks;
  bool moduleMode = false;
  size_t pos = 0;
  std::set<std::string> imports;  // capability aliases, for `verb arg;`

  void parseSyntax(ModuleAst& mod) {
    expect(Tok::KwSyntax, "'syntax'");
    const Token& name = expect(Tok::Ident, "syntax template name");
    expect(Tok::LBrace, "'{' after syntax template name");
    while (!check(Tok::RBrace)) {
      if (check(Tok::Eof)) error("unterminated syntax template");
      const Token& matchToken = expect(Tok::KwMatch, "'match'");
      const Token& pattern = expect(Tok::StrLit, "triple-quoted match pattern");
      if (!pattern.rawString)
        throw ParseError("syntax patterns must use triple-quoted strings",
                         pattern.line, pattern.col);
      expect(Tok::Semi, "';' after match pattern");
      expect(Tok::KwExpand, "'expand'");
      const Token& expansion =
          expect(Tok::StrLit, "triple-quoted expansion template");
      if (!expansion.rawString)
        throw ParseError("syntax expansions must use triple-quoted strings",
                         expansion.line, expansion.col);
      expect(Tok::Semi, "';' after expansion template");

      ModuleAst::SyntaxRule rule;
      rule.name = name.text;
      rule.pattern = pattern.text;
      rule.expansion = expansion.text;
      rule.line = matchToken.line;
      mod.syntaxRules.push_back(std::move(rule));
    }
    expect(Tok::RBrace, "'}' after syntax template");
  }

  const Token& peek(int n = 0) const {
    size_t i = pos + (size_t)n;
    return i < toks.size() ? toks[i] : toks.back();
  }
  bool check(Tok k) const { return peek().kind == k; }
  bool match(Tok k) {
    if (!check(k)) return false;
    ++pos;
    return true;
  }
  const Token& advance() { return toks[pos++]; }

  const Token& expect(Tok k, const char* what) {
    if (!check(k)) {
      const Token& t = peek();
      throw ParseError(std::string("expected ") + what + " but found " +
                           tokName(t.kind),
                       t.line, t.col);
    }
    return advance();
  }

  [[noreturn]] void error(const std::string& msg) const {
    const Token& t = peek();
    throw ParseError(msg, t.line, t.col);
  }

  Type parseType() {
    const Token& t = peek();
    // `array T` names an array type; the length is given at the declaration.
    if (t.kind == Tok::KwArray) {
      advance();
      return Type::ofArray(parseType());
    }
    if (t.kind == Tok::Ident) {
      advance();
      return Type::ofStruct(t.text);
    }
    switch (t.kind) {
      case Tok::KwIntType: advance(); return TypeKind::Int;
      case Tok::KwBoolType: advance(); return TypeKind::Bool;
      case Tok::KwStringType: advance(); return TypeKind::Str;
      case Tok::KwVoidType: advance(); return TypeKind::Void;
      default:
        throw ParseError(std::string("expected a type but found ") +
                             tokName(t.kind),
                         t.line, t.col);
    }
  }

  bool isTypePick() const {
    return peek(1).kind == Tok::Ident && peek(1).text == "types";
  }

  void parsePickBlock(std::vector<PickEntry>& out, bool typeBlock) {
    expect(Tok::KwPick, "'pick'");
    if (typeBlock) {
      if (!(check(Tok::Ident) && peek().text == "types"))
        error("expected 'types' after 'pick'");
      advance();
    } else {
      expect(Tok::KwHead, "'head' after 'pick'");
    }
    expect(Tok::LBrace, "'{'");
    while (!check(Tok::RBrace)) {
      if (check(Tok::Eof)) error("unterminated pick block");
      const Token& mod = expect(Tok::Ident, "module name");
      expect(Tok::Colon, "':' after module name");
      for (;;) {
        const Token& at = expect(Tok::At, "'@' before a capability name");
        const Token& cap = expect(Tok::Ident, "capability name");
        PickEntry e;
        e.moduleName = mod.text;
        e.capName = cap.text;
        e.alias = cap.text;
        e.line = at.line;
        e.isType = typeBlock;
        if (match(Tok::KwAs)) e.alias = expect(Tok::Ident, "alias name").text;
        if (!typeBlock) imports.insert(e.alias);
        out.push_back(std::move(e));
        if (!match(Tok::Comma)) break;
      }
      expect(Tok::Semi, "';' after a module's capability list");
    }
    expect(Tok::RBrace, "'}'");
  }

  std::vector<Param> parseParams(bool allowMut) {
    std::vector<Param> params;
    expect(Tok::LParen, "'('");
    if (match(Tok::KwArgs)) {
      // `args` just marks that the runtime supplies the program arguments.
    }
    if (!check(Tok::RParen)) {
      for (;;) {
        Param p;
        if (match(Tok::KwMut)) {
          if (!allowMut) error("'mut' is only allowed on capability parameters");
          p.mut = true;
        }
        p.type = parseType();
        p.name = expect(Tok::Ident, "parameter name").text;
        params.push_back(std::move(p));
        if (!match(Tok::Comma)) break;
      }
    }
    expect(Tok::RParen, "')'");
    return params;
  }

  StmtPtr parseBlock() {
    const Token& brace = expect(Tok::LBrace, "'{'");
    std::vector<StmtPtr> stmts;
    while (!check(Tok::RBrace)) {
      if (check(Tok::Eof)) error("unexpected end of file inside a block");
      stmts.push_back(parseStmt());
    }
    expect(Tok::RBrace, "'}'");
    return Stmt::block(std::move(stmts), brace.line);
  }

  std::unique_ptr<FuncDecl> parseFn() {
    const Token& start = expect(Tok::KwFn, "'fn'");
    auto fn = std::make_unique<FuncDecl>();
    fn->line = start.line;
    fn->returnType = parseType();  // return type comes before the name
    fn->name = expect(Tok::Ident, "function name").text;
    fn->params = parseParams(false);
    StmtPtr body = parseBlock();
    fn->body = std::move(body->stmts);
    fn->hasBody = true;
    fn->module = "";
    return fn;
  }

  std::unique_ptr<FuncDecl> parseCap() {
    const Token& start = expect(Tok::KwCap, "'cap'");
    auto cap = std::make_unique<FuncDecl>();
    cap->line = start.line;
    cap->name = expect(Tok::Ident, "capability name").text;
    cap->params = parseParams(true);
    expect(Tok::Colon, "':' and return type after capability parameters");
    cap->returnType = parseType();
    cap->module = "";  // filled in by the loader
    if (check(Tok::LBrace)) {
      StmtPtr body = parseBlock();
      cap->body = std::move(body->stmts);
      cap->hasBody = true;
    } else {
      expect(Tok::Semi, "';' (native declaration) or '{' (body)");
      cap->hasBody = false;
      cap->isNative = true;
    }
    return cap;
  }

  // Parses `T name[length] [= init], ...` declarators; the leading `array`
  // keyword has already been consumed. A constant array must have an
  // initializer.
  std::vector<DeclItem> parseArrayItems(bool isConstDecl, bool requireInit) {
    const Type elem = parseType();
    std::vector<DeclItem> items;
    for (;;) {
      DeclItem d;
      d.line = peek().line;
      d.name = expect(Tok::Ident, "array name").text;
      d.type = Type::ofArray(elem);
      expect(Tok::LBracket, "'[' with the array length");
      if (check(Tok::Tilde)) {
        advance();
        d.size = Expr::intLit(0, d.line);
        d.growable = true;
        if (!check(Tok::RBracket)) d.maxSize = parseExpr();
      } else {
        d.size = parseExpr();
        if (match(Tok::Tilde)) {
          d.growable = true;
          if (!check(Tok::RBracket)) d.maxSize = parseExpr();
        }
      }
      expect(Tok::RBracket, "']'");
      d.isConst = isConstDecl;
      if (requireInit) {
        expect(Tok::Assign, "'=': constant arrays need an initializer");
        d.init = parseExpr();
      } else if (match(Tok::Assign)) {
        d.init = parseExpr();
      }
      items.push_back(std::move(d));
      if (!match(Tok::Comma)) break;
    }
    return items;
  }

  StmtPtr parseStmt() {
    const Token& t = peek();

    if (check(Tok::LBrace)) return parseBlock();

    // __go (a ~ b) [when (cond)] stmt
    if (check(Tok::Ident) && peek().text == "__go") {
      const Token& start = advance();
      expect(Tok::LParen, "'(' after __go");
      ExprPtr from = parseExpr();
      expect(Tok::Tilde, "'~' in the __go range");
      ExprPtr to = parseExpr();
      expect(Tok::RParen, "')'");
      ExprPtr filter;
      if (match(Tok::KwWhen)) {
        expect(Tok::LParen, "'(' after when");
        filter = parseExpr();
        expect(Tok::RParen, "')'");
      }
      StmtPtr body = parseStmt();
      return Stmt::goStmt(std::move(from), std::move(to), std::move(filter),
                          std::move(body), start.line);
    }

    // __roll target = {...};   -- grow when possible, otherwise wrap around.
    if (check(Tok::Ident) && peek().text == "__roll") {
      const Token& start = advance();
      ExprPtr target = parseExpr();
      expect(Tok::Assign, "'=' after the __roll target");
      ExprPtr value = parseExpr();
      expect(Tok::Semi, "';'");
      StmtPtr s = Stmt::assign(std::move(target), std::move(value), start.line);
      s->roll = true;
      return s;
    }

    if (check(Tok::KwConst)) {
      advance();
      if (check(Tok::KwArray)) {
        advance();
        std::vector<DeclItem> items = parseArrayItems(true, true);
        expect(Tok::Semi, "';'");
        return Stmt::declStmt(std::move(items), t.line);
      }
      Type ty = parseType();
      std::vector<DeclItem> items;
      for (;;) {
        DeclItem d;
        d.type = ty;
        d.line = t.line;
        d.isConst = true;
        d.name = expect(Tok::Ident, "constant name").text;
        expect(Tok::Assign, "'=': constants need an initializer");
        d.init = parseExpr();
        items.push_back(std::move(d));
        if (!match(Tok::Comma)) break;
      }
      expect(Tok::Semi, "';'");
      return Stmt::declStmt(std::move(items), t.line);
    }

    if (check(Tok::KwArray)) {
      advance();
      std::vector<DeclItem> items = parseArrayItems(false, false);
      expect(Tok::Semi, "';'");
      return Stmt::declStmt(std::move(items), t.line);
    }

    if (check(Tok::KwIntType) || check(Tok::KwBoolType) ||
        check(Tok::KwStringType) ||
        (check(Tok::Ident) && peek(1).kind == Tok::Ident)) {
      Type ty = parseType();
      std::vector<DeclItem> items;
      for (;;) {
        DeclItem d;
        d.type = ty;
        d.line = t.line;
        d.name = expect(Tok::Ident, "variable name").text;
        if (match(Tok::Assign)) d.init = parseExpr();
        items.push_back(std::move(d));
        if (!match(Tok::Comma)) break;
      }
      expect(Tok::Semi, "';'");
      return Stmt::declStmt(std::move(items), t.line);
    }

    if (match(Tok::KwIf)) {
      expect(Tok::LParen, "'(' after 'if'");
      ExprPtr cond = parseExpr();
      expect(Tok::RParen, "')'");
      StmtPtr thenBody = parseStmt();
      StmtPtr elseBody;
      if (match(Tok::KwElse)) elseBody = parseStmt();
      return Stmt::ifStmt(std::move(cond), std::move(thenBody),
                          std::move(elseBody), t.line);
    }

    if (match(Tok::KwWhile)) {
      expect(Tok::LParen, "'(' after 'while'");
      ExprPtr cond = parseExpr();
      expect(Tok::RParen, "')'");
      StmtPtr body = parseStmt();
      return Stmt::whileStmt(std::move(cond), std::move(body), t.line);
    }

    if (match(Tok::KwFor)) {
      if (!check(Tok::LParen)) {
        const Token& var = expect(Tok::Ident, "loop variable");
        expect(Tok::KwIn, "'in' after the loop variable");
        ExprPtr first = parseExpr();
        if (match(Tok::Tilde)) {
          ExprPtr to = parseExpr();
          StmtPtr body = parseStmt();
          return Stmt::forEach(var.text, true, std::move(first), std::move(to),
                               nullptr, std::move(body), var.line);
        }
        StmtPtr body = parseStmt();
        return Stmt::forEach(var.text, false, nullptr, nullptr,
                             std::move(first), std::move(body), var.line);
      }
      expect(Tok::LParen, "'(' after 'for'");
      StmtPtr init;
      if (!check(Tok::Semi)) init = parseSimpleStmt();
      expect(Tok::Semi, "';' after the for-initializer");
      ExprPtr cond;
      if (!check(Tok::Semi)) cond = parseExpr();
      expect(Tok::Semi, "';' after the for-condition");
      StmtPtr update;
      if (!check(Tok::RParen)) update = parseSimpleStmt();
      expect(Tok::RParen, "')'");
      StmtPtr body = parseStmt();
      return Stmt::forStmt(std::move(init), std::move(cond), std::move(update),
                           std::move(body), t.line);
    }

    if (match(Tok::KwReturn)) {
      ExprPtr value;
      if (!check(Tok::Semi)) value = parseExpr();
      expect(Tok::Semi, "';'");
      return Stmt::ret(std::move(value), t.line);
    }

    // Verb call: a picked capability name followed by its arguments.
    //   input @a;                 one mention
    //   ask "Age? " @a;           a prompt followed by a mention
    //   pair_up @x @2;            a mention list
    //   show add(a, b, c);        a single expression argument
    if (check(Tok::Ident) && imports.count(peek().text) &&
        peek(1).kind != Tok::LParen && peek(1).kind != Tok::Semi) {
      const Token& nameTok = advance();
      std::vector<ExprPtr> args;
      while (!check(Tok::Semi) && !check(Tok::Eof))
        args.push_back(parseExpr());
      expect(Tok::Semi, "';'");
      return Stmt::exprStmt(
          Expr::call(nameTok.text, std::move(args), nameTok.line), nameTok.line);
    }

    ExprPtr e = parseExpr();
    if (match(Tok::Assign)) {
      ExprPtr value = parseExpr();
      expect(Tok::Semi, "';'");
      return Stmt::assign(std::move(e), std::move(value), t.line);
    }
    expect(Tok::Semi, "';'");
    return Stmt::exprStmt(std::move(e), t.line);
  }

  ExprPtr parseExpr() { return parseOr(); }

  ExprPtr parseOr() {
    ExprPtr lhs = parseAnd();
    while (match(Tok::PipePipe)) {
      int line = peek().line;
      lhs = Expr::binary("||", std::move(lhs), parseAnd(), line);
    }
    return lhs;
  }
  ExprPtr parseAnd() {
    ExprPtr lhs = parseEquality();
    while (match(Tok::AmpAmp)) {
      int line = peek().line;
      lhs = Expr::binary("&&", std::move(lhs), parseEquality(), line);
    }
    return lhs;
  }
  ExprPtr parseEquality() {
    ExprPtr lhs = parseRelational();
    for (;;) {
      std::string op;
      int line = peek().line;
      if (match(Tok::Eq)) op = "==";
      else if (match(Tok::Ne)) op = "!=";
      else break;
      lhs = Expr::binary(op, std::move(lhs), parseRelational(), line);
    }
    return lhs;
  }
  ExprPtr parseRelational() {
    ExprPtr lhs = parseAdditive();
    for (;;) {
      std::string op;
      int line = peek().line;
      if (match(Tok::Lt)) op = "<";
      else if (match(Tok::Le)) op = "<=";
      else if (match(Tok::Gt)) op = ">";
      else if (match(Tok::Ge)) op = ">=";
      else break;
      lhs = Expr::binary(op, std::move(lhs), parseAdditive(), line);
    }
    return lhs;
  }
  ExprPtr parseAdditive() {
    ExprPtr lhs = parseMul();
    for (;;) {
      std::string op;
      int line = peek().line;
      if (match(Tok::Plus)) op = "+";
      else if (match(Tok::Minus)) op = "-";
      else break;
      lhs = Expr::binary(op, std::move(lhs), parseMul(), line);
    }
    return lhs;
  }
  ExprPtr parseMul() {
    ExprPtr lhs = parseUnary();
    for (;;) {
      std::string op;
      int line = peek().line;
      if (match(Tok::Star)) op = "*";
      else if (match(Tok::Slash)) op = "/";
      else if (match(Tok::Percent)) op = "%";
      else break;
      lhs = Expr::binary(op, std::move(lhs), parseUnary(), line);
    }
    return lhs;
  }
  ExprPtr parseUnary() {
    const Token& t = peek();
    if (match(Tok::Minus)) return Expr::unary("-", parseUnary(), t.line);
    if (match(Tok::Bang)) return Expr::unary("!", parseUnary(), t.line);
    // '@' marks a by-reference argument (like C's '&'): ask @a;
    if (match(Tok::At)) return Expr::mention(parseUnary(), t.line);
    return parsePrimary();
  }
  // A statement without its terminating ';' -- used by for(init;cond;update).
  StmtPtr parseSimpleStmt() {
    const Token& t = peek();
    if (check(Tok::KwArray)) {
      advance();
      std::vector<DeclItem> items = parseArrayItems(false, false);
      // An initializer list cannot be lowered inside a for clause.
      for (const DeclItem& d : items)
        if (d.init)
          error("an array cannot be initialized in a for-init clause");
      return Stmt::declStmt(std::move(items), t.line);
    }
    if (check(Tok::KwIntType) || check(Tok::KwBoolType) ||
        check(Tok::KwStringType) ||
        (check(Tok::Ident) && peek(1).kind == Tok::Ident)) {
      Type ty = parseType();
      std::vector<DeclItem> items;
      for (;;) {
        DeclItem d;
        d.type = ty;
        d.line = t.line;
        d.name = expect(Tok::Ident, "variable name").text;
        if (match(Tok::Assign)) d.init = parseExpr();
        items.push_back(std::move(d));
        if (!match(Tok::Comma)) break;
      }
      return Stmt::declStmt(std::move(items), t.line);
    }
    ExprPtr e = parseExpr();
    if (match(Tok::Assign)) {
      ExprPtr value = parseExpr();
      return Stmt::assign(std::move(e), std::move(value), t.line);
    }
    return Stmt::exprStmt(std::move(e), t.line);
  }

  ExprPtr parsePostfix(ExprPtr e) {
    for (;;) {
      if (match(Tok::Dot)) {
        const Token& f = expect(Tok::Ident, "field or method name");
        if (match(Tok::LParen)) {
          std::vector<ExprPtr> args;
          if (!check(Tok::RParen)) {
            for (;;) {
              args.push_back(parseExpr());
              if (!match(Tok::Comma)) break;
            }
          }
          expect(Tok::RParen, "')'");
          e = Expr::methodCall(std::move(e), f.text, std::move(args), f.line);
          continue;
        }
        e = Expr::member(std::move(e), f.text, f.line);
        continue;
      }
      if (match(Tok::LBracket)) {
        const Token& open = toks[pos - 1];
        ExprPtr idx = parseExpr();
        expect(Tok::RBracket, "']'");
        e = Expr::index(std::move(e), std::move(idx), open.line);
        continue;
      }
      break;
    }
    return e;
  }

  std::unique_ptr<StructDecl> parseStruct() {
    const Token& start = expect(Tok::KwStruct, "'struct'");
    auto sd = std::make_unique<StructDecl>();
    sd->name = expect(Tok::Ident, "struct name").text;
    sd->line = start.line;
    expect(Tok::LBrace, "'{'");
    while (!check(Tok::RBrace)) {
      if (check(Tok::Eof)) error("unterminated struct declaration");
      if (check(Tok::KwFn)) {
        sd->methods.push_back(parseFn());
        continue;
      }
      StructField f;
      f.type = parseType();
      f.line = peek().line;
      f.name = expect(Tok::Ident, "field name").text;
      if (check(Tok::LBracket)) {
        const Token& open = advance();
        if (!f.type.isArray())
          throw ParseError(
              "only array fields may declare a length or capacity range",
              open.line, open.col);
        f.hasRange = true;
        auto parseBound = [&](const char* what) -> long long {
          bool negative = false;
          if (match(Tok::Minus)) negative = true;
          if (!check(Tok::IntLit))
            error(std::string("array field ") + what +
                  " must be an integer literal");
          long long value = advance().intVal;
          return negative ? -value : value;
        };
        long long initial = 0;
        long long maximum = 0;
        bool hasMaximum = false;
        if (match(Tok::Tilde)) {
          if (!check(Tok::RBracket)) {
            maximum = parseBound("capacity");
            hasMaximum = true;
          }
        } else {
          initial = parseBound("length");
          if (match(Tok::Tilde)) {
            if (!check(Tok::RBracket)) {
              maximum = parseBound("capacity");
              hasMaximum = true;
            }
          } else {
            maximum = initial;
            hasMaximum = true;
          }
        }
        expect(Tok::RBracket, "']'");
        if (initial < 0)
          throw ParseError("array field length must not be negative",
                           open.line, open.col);
        if (hasMaximum && maximum < 0)
          throw ParseError("array field capacity must not be negative",
                           open.line, open.col);
        if (hasMaximum && maximum < initial)
          throw ParseError(
              "array field capacity must not be smaller than its initial length",
              open.line, open.col);
        f.arrayLen = initial;
        f.arrayMax = hasMaximum ? maximum : -1;
      }
      expect(Tok::Semi, "';' after a field");
      sd->fields.push_back(std::move(f));
    }
    expect(Tok::RBrace, "'}'");
    match(Tok::Semi);  // optional ';' after '}' (C++ style)
    return sd;
  }

  ExprPtr parsePrimary() {
    const Token& t = peek();
    if (match(Tok::IntLit)) return Expr::intLit(t.intVal, t.line);
    if (match(Tok::KwTrue)) return Expr::boolLit(true, t.line);
    if (match(Tok::KwFalse)) return Expr::boolLit(false, t.line);
    if (match(Tok::StrLit)) return Expr::strLit(t.text, t.line);
    if (match(Tok::KwNull)) return Expr::nullLit(t.line);
    if (match(Tok::LBrace)) {
      std::vector<ExprPtr> elems;
      if (!check(Tok::RBrace)) {
        for (;;) {
          elems.push_back(parseExpr());
          if (!match(Tok::Comma)) break;
        }
      }
      expect(Tok::RBrace, "'}' closing the array literal");
      return parsePostfix(Expr::arrayLit(std::move(elems), t.line));
    }
    if (match(Tok::LParen)) {
      ExprPtr e = parseExpr();
      expect(Tok::RParen, "')'");
      return e;
    }
    if (match(Tok::Ident)) {
      std::string name = t.text;
      if (!match(Tok::LParen)) return parsePostfix(Expr::var(name, t.line));
      std::vector<ExprPtr> args;
      if (!check(Tok::RParen)) {
        for (;;) {
          args.push_back(parseExpr());
          if (!match(Tok::Comma)) break;
        }
      }
      expect(Tok::RParen, "')'");
      return parsePostfix(Expr::call(name, std::move(args), t.line));
    }
    error(std::string("unexpected ") + tokName(t.kind) + " in expression");
  }
};

}  // namespace

FileAst parseMainFile(const std::vector<Token>& toks) {
  Parser p(toks, false);
  return p.parseFile();
}

ModuleAst parseModule(const std::vector<Token>& toks, const std::string& name) {
  Parser p(toks, true);
  return p.parseModuleFile(name);
}
