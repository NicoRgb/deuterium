#include "hlir/printer.h"
#include "hlir/hlir.h"

#include "ansi.h"

#include <inttypes.h>

void print_hlir_type(ir_type_t *type)
{
    switch (type->kind)
    {
    case IR_TYPE_INTEGER:
        printf("i%d", type->integer.bits);
        break;

    case IR_TYPE_POINTER:
        printf("ptr<");
        print_hlir_type(type->pointer.dest);
        printf(">");
        break;

    default:
        ASSERT(0);
    }
}

void print_hlir_value(ir_value_t *value)
{
    switch (value->kind)
    {
    case IR_VALUE_CONSTANT:
    {
        ir_constant_t *constant = (ir_constant_t *)value;
        printf("$%ld", constant->value);
        break;
    }

    default:
        printf("%%%ld: " ANSI_GRAY, value->id);
        print_hlir_type(value->type);
        printf(ANSI_RESET);
        break;
    }
}

void print_hlir_parameters(array_t(ir_parameter_t *) parameters)
{
    for (size_t i = 0; i < array_size(parameters); i++)
    {
        if (i > 0)
            printf(", ");

        print_hlir_value(&parameters[i]->value);
    }
}

void print_hlir_instruction(ir_inst_t *instruction)
{
    switch (instruction->opcode)
    {
    case IR_ADD:
    case IR_SUB:
    case IR_MUL:
    case IR_DIV:
    case IR_REM:
    case IR_CMP_EQ:
    case IR_CMP_NE:
    case IR_CMP_LT:
    case IR_CMP_LE:
    case IR_CMP_GT:
    case IR_CMP_GE:
    {
        print_hlir_value(&instruction->value);
        printf(" = " ANSI_CYAN);
        switch (instruction->opcode)
        {
        case IR_ADD:
            printf("add");
            break;
        case IR_SUB:
            printf("sub");
            break;
        case IR_MUL:
            printf("mul");
            break;
        case IR_DIV:
            printf("div");
            break;
        case IR_REM:
            printf("rem");
            break;
        case IR_CMP_EQ:
            printf("cmp eq");
            break;
        case IR_CMP_NE:
            printf("cmp ne");
            break;
        case IR_CMP_LT:
            printf("cmp lt");
            break;
        case IR_CMP_LE:
            printf("cmp le");
            break;
        case IR_CMP_GT:
            printf("cmp gt");
            break;
        case IR_CMP_GE:
            printf("cmp ge");
            break;
        default:
            ASSERT(0);
        }
        printf(ANSI_RESET " ");
        print_hlir_value(instruction->binary.lhs);
        printf(", ");
        print_hlir_value(instruction->binary.rhs);
        printf("\n");
        break;
    }

    case IR_LOAD:
    {
        print_hlir_value(&instruction->value);
        printf(" = " ANSI_CYAN "load " ANSI_RESET);
        print_hlir_value(instruction->load.address);
        printf("\n");
        break;
    }

    case IR_STORE:
    {
        printf(ANSI_CYAN "store " ANSI_RESET);
        print_hlir_value(instruction->store.address);
        printf(", ");
        print_hlir_value(instruction->store.value);
        printf("\n");
        break;
    }

    case IR_WRITE:
    {
        printf(ANSI_CYAN "write " ANSI_RESET);
        print_hlir_value(instruction->write.target);
        printf(", ");
        print_hlir_value(instruction->write.value);
        printf("\n");
        break;
    }

    case IR_ALLOCA:
    {
        print_hlir_value(&instruction->value);
        printf(" = alloca ");
        ASSERT(instruction->value.type->kind == IR_TYPE_POINTER);
        print_hlir_type(instruction->value.type->pointer.dest);
        printf("\n");
        break;
    }

    case IR_RET:
    {
        printf(ANSI_CYAN "ret " ANSI_RESET);
        if (instruction->ret.value != NULL)
            print_hlir_value(instruction->ret.value);
        printf("\n");
        break;
    }

    case IR_COND_BR:
    {
        printf(ANSI_CYAN "cond_br " ANSI_RESET);
        print_hlir_value(instruction->cond_br.condition);
        printf(", %ld: " ANSI_GRAY "label" ANSI_RESET ", %ld: " ANSI_GRAY "label" ANSI_RESET "\n",
               instruction->cond_br.true_block->id, instruction->cond_br.false_block->id);
        break;
    }

    case IR_BR:
    {
        printf(ANSI_CYAN "br" ANSI_RESET " %ld: " ANSI_GRAY "label" ANSI_RESET "\n", instruction->br.target->id);
        break;
    }

    case IR_CALL:
    {
        print_hlir_value(&instruction->value);
        printf(" = " ANSI_CYAN "call " ANSI_RESET);
        printf("%s(", ((ir_function_t *)instruction->call.callee)->name);
        for (size_t i = 0; i < array_size(instruction->call.arguments); i++)
        {
            if (i > 0)
                printf(", ");
            print_hlir_value(instruction->call.arguments[i]);
        }
        printf(")\n");
        break;
    }

    case IR_PHI:
    {
        print_hlir_value(&instruction->value);
        printf(" = " ANSI_CYAN "phi " ANSI_RESET);
        for (size_t i = 0; i < array_size(instruction->phi.incomings); i++)
        {
            if (i > 0)
                printf(", ");
            printf("[%" PRIu64 ": ", instruction->phi.incomings[i]->predecessor->id);
            print_hlir_value(instruction->phi.incomings[i]->value);
            printf("]");
        }
        printf("\n");
        break;
    }

    default:
        ASSERT(0);
    }
}

static void print_simple_indent(size_t depth)
{
    for (size_t i = 0; i < depth; i++)
        printf(" ");
}

void print_hlir_block(ir_block_t *block)
{
    printf("%ld:\n", block->id);
    for (size_t i = 0; i < array_size(block->instructions); i++)
    {
        print_simple_indent(4);
        print_hlir_instruction(block->instructions[i]);
    }

    if (block->terminator)
    {
        print_simple_indent(4);
        print_hlir_instruction(block->terminator);
    }
    else
    {
        log_warn("block without terminator");
    }
}

void print_hlir(ir_module_t *module)
{
    ir_global_t *global;
    foreach (module->globals, global)
    {
        print_hlir_type(global->value.type);
        printf(" %%%ld", global->value.id);
        switch (global->value.type->kind)
        {
        case IR_TYPE_INTEGER:
            printf(" = %ld", global->initial_value);
            break;

        default:
            break;
        }

        printf("\n");
    }

    if (array_size(module->globals) > 0)
        printf("\n");

    ir_function_t *func;
    foreach (module->functions, func)
    {
        printf("define ");
        print_hlir_type(func->function_type->function.return_type);
        printf(" @%s(", func->name);
        print_hlir_parameters(func->parameters);
        printf(") {\n");

        for (size_t i = 0; i < array_size(func->blocks); i++)
        {
            print_hlir_block(func->blocks[i]);
        }

        printf("}\n");
    }
}
