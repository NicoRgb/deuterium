#pragma once

#include "hlir.h"

#include <stdio.h>

void x86_64_assembly_print_to(FILE *stream, ir_module_t *module);
void x86_64_assembly_print(ir_module_t *module);
