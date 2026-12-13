#include "syntax_templates.h"

#include "ast.h"
#include "lexer.h"
#include "module_paths.h"
#include "parser.h"

#include <algorithm>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

struct Capture {
  enum class Kind { Expr, Stmt, Ident };
  std::string name;
  Kind kind;
};

struct PatternPart {
  bool capture = false;
  Token token;
  Capture hole;
};

struct CompiledRule {
  std::string name;
  std::vector<PatternPart> pattern;
  std::vector<Token> expansion;
  int line = 1;
};

struct SyntaxImport {
  std::string module;
  std::string name;
  int line = 1;
};

[[noreturn]] void syntaxError(const Token& token, const std::string& message) {
  throw std::runtime_error("line " + std::to_string(token.line) + ":" +
                           std::to_string(token.col) + ": " + message);
}

bool sameToken(const Token& a, const Token& b) {
  if (a.kind != b.kind) return false;
  switch (a.kind) {
    case Tok::Ident:
    case Tok::StrLit:
      return a.text == b.text;
    case Tok::IntLit:
      return a.intVal == b.intVal;
    case Tok::KwTrue:
    case Tok::KwFalse:
      return a.boolVal == b.boolVal;
    default:
      return true;
  }
}

std::vector<PatternPart> compilePattern(const std::string& source, int line) {
  const std::vector<Token> tokens = lex(source);
  std::vector<PatternPart> result;
  std::set<std::string> names;
  for (size_t i = 0; i + 1 < tokens.size();) {
    if (tokens[i].kind == Tok::Dollar) {
      if (i + 3 >= tokens.size() || tokens[i + 1].kind != Tok::Ident ||
          tokens[i + 2].kind != Tok::Colon ||
          tokens[i + 3].kind != Tok::Ident) {
        syntaxError(tokens[i], "expected capture in the form '$name:expr' "
                               "or '$name:stmt'");
      }
      PatternPart part;
      part.capture = true;
      part.hole.name = tokens[i + 1].text;
      if (tokens[i + 3].text == "expr") {
        part.hole.kind = Capture::Kind::Expr;
      } else if (tokens[i + 3].text == "stmt") {
        part.hole.kind = Capture::Kind::Stmt;
      } else if (tokens[i + 3].text == "ident") {
        part.hole.kind = Capture::Kind::Ident;
      } else {
        syntaxError(tokens[i + 3],
                    "capture kind must be 'expr', 'stmt' or 'ident'");
      }
      if (!names.insert(part.hole.name).second)
        syntaxError(tokens[i + 1], "duplicate template capture '" +
                                       part.hole.name + "'");
      result.push_back(std::move(part));
      i += 4;
      continue;
    }
    PatternPart part;
    part.token = tokens[i++];
    result.push_back(std::move(part));
  }
  if (result.empty())
    throw std::runtime_error("line " + std::to_string(line) +
                             ": syntax template pattern is empty");
  return result;
}

bool matchingClose(const std::vector<Token>& tokens, size_t start, size_t end,
                   size_t& close) {
  Tok stack[256];
  size_t depth = 0;
  for (size_t i = start; i < end; ++i) {
    Tok k = tokens[i].kind;
    if (k == Tok::LBrace || k == Tok::LParen || k == Tok::LBracket) {
      if (depth == sizeof(stack) / sizeof(stack[0])) return false;
      stack[depth++] = k == Tok::LBrace ? Tok::RBrace
                      : k == Tok::LParen ? Tok::RParen
                                         : Tok::RBracket;
    } else if (k == Tok::RBrace || k == Tok::RParen || k == Tok::RBracket) {
      if (depth == 0 || stack[depth - 1] != k) return false;
      --depth;
      if (depth == 0) {
        close = i;
        return true;
      }
    }
  }
  return false;
}

std::vector<size_t> captureEnds(const std::vector<Token>& input, size_t pos,
                                size_t end, Capture::Kind kind) {
  std::vector<size_t> ends;
  if (pos >= end) return ends;
  if (kind == Capture::Kind::Ident) {
    if (input[pos].kind == Tok::Ident) ends.push_back(pos + 1);
    return ends;
  }
  if (kind == Capture::Kind::Stmt) {
    if (input[pos].kind != Tok::LBrace) return ends;
    size_t close = 0;
    if (matchingClose(input, pos, end, close)) ends.push_back(close + 1);
    return ends;
  }

  int parens = 0, braces = 0, brackets = 0;
  for (size_t i = pos; i < end; ++i) {
    Tok k = input[i].kind;
    if (k == Tok::Tilde && parens == 0 && braces == 0 && brackets == 0)
      break;
    if (k == Tok::Semi && parens == 0 && braces == 0 && brackets == 0)
      break;
    if (k == Tok::LBrace && i > pos && parens == 0 && braces == 0 &&
        brackets == 0)
      break;
    if (k == Tok::LParen) ++parens;
    else if (k == Tok::RParen) {
      if (parens == 0) break;
      --parens;
    } else if (k == Tok::LBrace) ++braces;
    else if (k == Tok::RBrace) {
      if (braces == 0) break;
      --braces;
    } else if (k == Tok::LBracket) ++brackets;
    else if (k == Tok::RBracket) {
      if (brackets == 0) break;
      --brackets;
    }
    if (parens == 0 && braces == 0 && brackets == 0) ends.push_back(i + 1);
  }
  std::reverse(ends.begin(), ends.end());
  return ends;
}

using Captures = std::map<std::string, std::vector<Token>>;

bool matchParts(const CompiledRule& rule, size_t partIndex,
               const std::vector<Token>& input, size_t inputIndex,
               size_t inputEnd, Captures& captures, size_t& matchedEnd) {
  if (partIndex == rule.pattern.size()) {
    matchedEnd = inputIndex;
    return true;
  }
  const PatternPart& part = rule.pattern[partIndex];
  if (!part.capture) {
    if (inputIndex >= inputEnd ||
        !sameToken(part.token, input[inputIndex]))
      return false;
    return matchParts(rule, partIndex + 1, input, inputIndex + 1, inputEnd,
                      captures, matchedEnd);
  }

  for (size_t captureEnd :
       captureEnds(input, inputIndex, inputEnd, part.hole.kind)) {
    std::vector<Token> value(input.begin() + inputIndex,
                             input.begin() + captureEnd);
    captures[part.hole.name] = std::move(value);
    if (matchParts(rule, partIndex + 1, input, captureEnd, inputEnd, captures,
                   matchedEnd))
      return true;
  }
  captures.erase(part.hole.name);
  return false;
}

bool matchRule(const CompiledRule& rule, const std::vector<Token>& input,
               size_t start, size_t inputEnd, Captures& captures,
               size_t& matchedEnd) {
  captures.clear();
  return matchParts(rule, 0, input, start, inputEnd, captures, matchedEnd);
}

void parseSyntaxPick(const std::vector<Token>& tokens, size_t start,
                     size_t& after, std::vector<SyntaxImport>& imports) {
  size_t i = start;
  auto require = [&](Tok kind, const char* text) -> const Token& {
    if (i >= tokens.size() || tokens[i].kind != kind)
      syntaxError(i < tokens.size() ? tokens[i] : tokens.back(),
                  std::string("expected ") + text + " in syntax pick");
    return tokens[i++];
  };
  require(Tok::KwPick, "'pick'");
  require(Tok::KwSyntax, "'syntax'");
  require(Tok::LBrace, "'{'");
  while (i < tokens.size() && tokens[i].kind != Tok::RBrace) {
    const Token& module = require(Tok::Ident, "module name");
    require(Tok::Colon, "':'");
    for (;;) {
      require(Tok::At, "'@'");
      const Token& name = require(Tok::Ident, "syntax template name");
      SyntaxImport item{module.text, name.text, name.line};
      imports.push_back(std::move(item));
      if (i < tokens.size() && tokens[i].kind == Tok::KwAs) {
        syntaxError(tokens[i], "syntax template aliases are not supported in "
                               "the experimental pilot");
      }
      if (i >= tokens.size() || tokens[i].kind != Tok::Comma) break;
      ++i;
    }
    require(Tok::Semi, "';'");
  }
  require(Tok::RBrace, "'}'");
  after = i;
}

std::vector<Token> stripSyntaxPicks(const std::vector<Token>& source,
                                    std::vector<SyntaxImport>& imports) {
  size_t end = source.size();
  if (end && source.back().kind == Tok::Eof) --end;
  size_t pos = 0;

  std::vector<bool> remove(end, false);
  while (pos < end && source[pos].kind == Tok::KwPick) {
    size_t start = pos;
    if (pos + 1 < end && source[pos + 1].kind == Tok::KwSyntax) {
      size_t after = pos;
      parseSyntaxPick(source, pos, after, imports);
      std::fill(remove.begin() + start, remove.begin() + after, true);
      pos = after;
      continue;
    }
    size_t brace = pos + 1;
    while (brace < end && source[brace].kind != Tok::LBrace) ++brace;
    if (brace == end) break;
    size_t close = 0;
    if (!matchingClose(source, brace, end, close)) break;
    pos = close + 1;
  }

  std::vector<Token> result;
  result.reserve(source.size());
  for (size_t i = 0; i < end; ++i)
    if (!remove[i]) result.push_back(source[i]);
  if (source.size() > end) result.push_back(source.back());
  return result;
}

CompiledRule compileRule(const ModuleAst::SyntaxRule& source) {
  CompiledRule rule;
  rule.name = source.name;
  rule.pattern = compilePattern(source.pattern, source.line);
  rule.expansion = lex(source.expansion);
  if (!rule.expansion.empty() && rule.expansion.back().kind == Tok::Eof)
    rule.expansion.pop_back();
  rule.line = source.line;

  std::set<std::string> captures;
  for (const PatternPart& part : rule.pattern)
    if (part.capture) captures.insert(part.hole.name);
  for (size_t i = 0; i < rule.expansion.size(); ++i) {
    if (rule.expansion[i].kind == Tok::Dollar) {
      if (i + 1 >= rule.expansion.size() ||
          rule.expansion[i + 1].kind != Tok::Ident)
        syntaxError(rule.expansion[i], "expected '$name' in expansion");
      if (!captures.count(rule.expansion[i + 1].text))
        syntaxError(rule.expansion[i + 1],
                    "unknown capture '$" + rule.expansion[i + 1].text + "'");
      ++i;
    } else if (rule.expansion[i].kind == Tok::Hash &&
               (i + 1 >= rule.expansion.size() ||
                rule.expansion[i + 1].kind != Tok::Ident)) {
      syntaxError(rule.expansion[i],
                  "expected generated identifier after '#'");
    } else if (rule.expansion[i].kind == Tok::Hash) {
      ++i;
    }
  }
  return rule;
}

std::vector<CompiledRule> loadRules(const std::vector<SyntaxImport>& imports,
                                    const std::string& sourceDir,
                                    const std::string& exeDir) {
  std::map<std::string, ModuleAst> modules;
  std::vector<CompiledRule> result;
  std::set<std::string> importedNames;
  for (const SyntaxImport& imported : imports) {
    const std::string importKey = imported.module + ":" + imported.name;
    if (!importedNames.insert(importKey).second)
      throw std::runtime_error("line " + std::to_string(imported.line) +
                               ": duplicate syntax template import '" +
                               imported.name + "'");
    auto module = modules.find(imported.module);
    if (module == modules.end()) {
      const std::string path =
          resolveModulePath(imported.module, sourceDir, exeDir);
      if (path.empty())
        throw std::runtime_error("line " + std::to_string(imported.line) +
                                 ": cannot find syntax module '" +
                                 imported.module + ".msh'");
      ModuleAst parsed = parseModule(lex(readModuleSource(path)),
                                     imported.module);
      module = modules.emplace(imported.module, std::move(parsed)).first;
    }
    bool found = false;
    for (const ModuleAst::SyntaxRule& rule : module->second.syntaxRules) {
      if (rule.name != imported.name) continue;
      found = true;
      result.push_back(compileRule(rule));
    }
    if (!found)
      throw std::runtime_error("line " + std::to_string(imported.line) +
                               ": module '" + imported.module +
                               "' has no syntax template '@" + imported.name +
                               "'");
  }
  return result;
}

std::vector<Token> expandOne(const CompiledRule& rule,
                             const std::vector<Token>& input, size_t start,
                             size_t end, const Captures& captures,
                             unsigned long long& serial,
                             std::set<std::string>& usedNames) {
  std::vector<Token> output;
  const Token& origin = input[start];
  std::map<std::string, std::string> generatedNames;
  for (size_t i = 0; i < rule.expansion.size(); ++i) {
    const Token& token = rule.expansion[i];
    if (token.kind == Tok::Dollar) {
      const auto capture = captures.find(rule.expansion[++i].text);
      if (capture == captures.end())
        syntaxError(token, "missing expansion capture");
      output.insert(output.end(), capture->second.begin(), capture->second.end());
      continue;
    }
    if (token.kind == Tok::Hash) {
      Token generated = rule.expansion[++i];
      auto existing = generatedNames.find(generated.text);
      if (existing == generatedNames.end()) {
        std::string name;
        do {
          name = "__moss_syntax_" + std::to_string(serial++) + "_" +
                 generated.text;
        } while (usedNames.count(name));
        usedNames.insert(name);
        existing = generatedNames.emplace(generated.text, std::move(name)).first;
      }
      generated.text = existing->second;
      generated.line = origin.line;
      generated.col = origin.col;
      output.push_back(std::move(generated));
      continue;
    }
    Token emitted = token;
    emitted.line = origin.line;
    emitted.col = origin.col;
    output.push_back(std::move(emitted));
  }
  (void)end;
  return output;
}

}  // namespace

std::vector<Token> expandSyntaxTemplates(const std::vector<Token>& source,
                                        const std::string& sourceDir,
                                        const std::string& exeDir,
                                        bool enabled) {
  std::vector<SyntaxImport> imports;
  std::vector<Token> tokens = stripSyntaxPicks(source, imports);
  if (!imports.empty() && !enabled)
    throw std::runtime_error(
        "syntax templates require the --experimental-syntax option");
  if (!enabled) return tokens;

  std::vector<CompiledRule> rules = loadRules(imports, sourceDir, exeDir);
  std::set<std::string> usedNames;
  for (const Token& token : tokens)
    if (token.kind == Tok::Ident) usedNames.insert(token.text);

  size_t end = tokens.size();
  if (end && tokens.back().kind == Tok::Eof) --end;
  unsigned long long serial = 0;
  size_t expansions = 0;
  for (;;) {
    bool changed = false;
    for (size_t i = 0; i < end && !changed; ++i) {
      const CompiledRule* selected = nullptr;
      Captures selectedCaptures;
      size_t selectedEnd = i;
      for (const CompiledRule& rule : rules) {
        Captures captures;
        size_t matchedEnd = i;
        if (!matchRule(rule, tokens, i, end, captures, matchedEnd)) continue;
        if (selected)
          syntaxError(tokens[i], "ambiguous syntax template invocation");
        selected = &rule;
        selectedCaptures = std::move(captures);
        selectedEnd = matchedEnd;
      }
      if (!selected) continue;
      if (++expansions > 1024)
        syntaxError(tokens[i], "syntax template expansion limit exceeded");
      std::vector<Token> replacement =
          expandOne(*selected, tokens, i, selectedEnd, selectedCaptures, serial,
                    usedNames);
      tokens.erase(tokens.begin() + i, tokens.begin() + selectedEnd);
      tokens.insert(tokens.begin() + i, replacement.begin(), replacement.end());
      end = tokens.size();
      if (end && tokens.back().kind == Tok::Eof) --end;
      changed = true;
    }
    if (!changed) break;
  }

  for (size_t i = 0; i < end; ++i) {
    if (tokens[i].kind == Tok::Ident && tokens[i].text == "__go")
      syntaxError(tokens[i],
                  "no imported syntax template matches '__go'");
  }
  return tokens;
}
