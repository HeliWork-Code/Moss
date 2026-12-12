#pragma once
#include "ast.h"

// The built-in `core` module: the native capabilities that the VM and the C
// runtime implement directly. It is the only module a user cannot write,
// because every other capability is expressed in Moss on top of it.
ModuleAst buildCoreModule();
