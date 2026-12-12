#pragma once

#include "token.h"

#include <string>
#include <vector>

// Expands explicitly imported `.msh` statement templates before the main
// parser runs. The feature is unavailable unless enabled by the caller.
std::vector<Token> expandSyntaxTemplates(const std::vector<Token>& source,
                                        const std::string& sourceDir,
                                        const std::string& exeDir,
                                        bool enabled);
