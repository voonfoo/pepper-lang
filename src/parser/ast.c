#include "parser/ast.h"
#include "common/strings.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ================================================================
 *  Helper: append token text to buffer
 * ================================================================ */

static void append_token_text(StringBuffer* buf, Token tok) {
    string_buffer_append(buf, tok.start, tok.length);
}

/* ================================================================
 *  AST debug printer -- S-expression format
 * ================================================================ */

void ast_print(ASTNode* node, StringBuffer* buf) {
    if (node == NULL) {
        string_buffer_append(buf, "(null)", 6);
        return;
    }

    switch (node->type) {

    case NODE_LITERAL: {
        string_buffer_append(buf, "(literal ", 9);
        Token v = node->literal.value;
        if (v.type == TOKEN_STRING || v.type == TOKEN_RAW_STRING ||
            v.type == TOKEN_MULTILINE_STRING) {
            /* Print string with quotes */
            string_buffer_append_char(buf, '"');
            /* Token includes the quotes in source; print just the content */
            if (v.length >= 2) {
                string_buffer_append(buf, v.start + 1, v.length - 2);
            }
            string_buffer_append_char(buf, '"');
        } else {
            append_token_text(buf, v);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_IDENTIFIER:
        string_buffer_append(buf, "(ident ", 7);
        append_token_text(buf, node->identifier.name);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_UNARY: {
        string_buffer_append(buf, "(unary ", 7);
        const char* op = token_type_name(node->unary.op);
        string_buffer_append(buf, op, (int)strlen(op));
        string_buffer_append_char(buf, ' ');
        ast_print(node->unary.operand, buf);
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_BINARY: {
        string_buffer_append(buf, "(binary ", 8);
        const char* op = token_type_name(node->binary.op);
        string_buffer_append(buf, op, (int)strlen(op));
        string_buffer_append_char(buf, ' ');
        ast_print(node->binary.left, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->binary.right, buf);
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_CALL: {
        string_buffer_append(buf, "(call ", 6);
        ast_print(node->call.callee, buf);
        for (int i = 0; i < node->call.arg_count; i++) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->call.args[i], buf);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_INDEX:
        string_buffer_append(buf, "(index ", 7);
        ast_print(node->index_expr.object, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->index_expr.index, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_MEMBER:
        string_buffer_append(buf, "(member ", 8);
        ast_print(node->member.object, buf);
        string_buffer_append_char(buf, ' ');
        append_token_text(buf, node->member.name);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_GROUPING:
        string_buffer_append(buf, "(group ", 7);
        ast_print(node->grouping.expr, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_FSTRING: {
        string_buffer_append(buf, "(fstring", 8);
        for (int i = 0; i < node->fstring.part_count; i++) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->fstring.parts[i], buf);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_ARRAY_LITERAL: {
        string_buffer_append(buf, "(array", 6);
        for (int i = 0; i < node->array_literal.element_count; i++) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->array_literal.elements[i], buf);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_DICT_LITERAL:
        string_buffer_append(buf, "(dict-literal", 13);
        for (int i = 0; i < node->dict_literal.count; i++) {
            string_buffer_append(buf, " ", 1);
            ast_print(node->dict_literal.keys[i], buf);
            string_buffer_append(buf, ":", 1);
            ast_print(node->dict_literal.values[i], buf);
        }
        string_buffer_append_char(buf, ')');
        break;

    case NODE_SET_LITERAL:
        string_buffer_append(buf, "(set-literal", 12);
        for (int i = 0; i < node->set_literal.element_count; i++) {
            string_buffer_append(buf, " ", 1);
            ast_print(node->set_literal.elements[i], buf);
        }
        string_buffer_append_char(buf, ')');
        break;

    case NODE_TUPLE_LITERAL:
        string_buffer_append(buf, "(tuple-literal", 14);
        for (int i = 0; i < node->tuple_literal.element_count; i++) {
            string_buffer_append(buf, " ", 1);
            ast_print(node->tuple_literal.elements[i], buf);
        }
        string_buffer_append_char(buf, ')');
        break;

    case NODE_TUPLE_DESTRUCTURE:
        string_buffer_append(buf, "(tuple-destructure (", 20);
        for (int i = 0; i < node->tuple_destructure.name_count; i++) {
            if (i > 0) string_buffer_append(buf, " ", 1);
            string_buffer_append(buf, node->tuple_destructure.names[i].start,
                                 node->tuple_destructure.names[i].length);
        }
        string_buffer_append(buf, ") ", 2);
        ast_print(node->tuple_destructure.initializer, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_LOOP_EACH:
        string_buffer_append(buf, "(loop-each ", 11);
        if (node->loop_each.is_destructured) {
            string_buffer_append(buf, "(", 1);
            string_buffer_append(buf, node->loop_each.var.start, node->loop_each.var.length);
            string_buffer_append(buf, ", ", 2);
            string_buffer_append(buf, node->loop_each.var2.start, node->loop_each.var2.length);
            string_buffer_append(buf, ")", 1);
        } else {
            string_buffer_append(buf, node->loop_each.var.start, node->loop_each.var.length);
        }
        string_buffer_append(buf, " in ", 4);
        ast_print(node->loop_each.iterable, buf);
        string_buffer_append(buf, " ", 1);
        ast_print(node->loop_each.body, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_EXPRESSION_STMT:
        string_buffer_append(buf, "(expr-stmt ", 11);
        ast_print(node->expr_stmt.expr, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_LET_DECL:
    case NODE_MUT_DECL: {
        if (node->type == NODE_LET_DECL) {
            string_buffer_append(buf, "(let ", 5);
        } else {
            string_buffer_append(buf, "(mut ", 5);
        }
        append_token_text(buf, node->var_decl.name);
        if (node->var_decl.type_ann != NULL) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->var_decl.type_ann, buf);
        }
        if (node->var_decl.initializer != NULL) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->var_decl.initializer, buf);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_ASSIGN:
        string_buffer_append(buf, "(assign ", 8);
        ast_print(node->assign.target, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->assign.value, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_BLOCK: {
        string_buffer_append(buf, "(block", 6);
        for (int i = 0; i < node->block.stmt_count; i++) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->block.stmts[i], buf);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_DIG: {
        string_buffer_append(buf, "(dig ", 5);
        ast_print(node->dig_stmt.subject, buf);
        for (int i = 0; i < node->dig_stmt.bone_count; i++) {
            string_buffer_append(buf, " (bone ", 7);
            switch (node->dig_stmt.bone_kinds[i]) {
                case BONE_VALUE:
                    for (int v = 0; v < node->dig_stmt.bone_value_counts[i]; v++) {
                        if (v > 0) string_buffer_append(buf, ", ", 2);
                        ast_print(node->dig_stmt.bone_values[i][v], buf);
                    }
                    break;
                case BONE_TYPE:
                    string_buffer_append(buf, "is ", 3);
                    append_token_text(buf, node->dig_stmt.bone_type_names[i]);
                    if (node->dig_stmt.bone_binding_names[i].length > 0) {
                        string_buffer_append(buf, " as ", 4);
                        append_token_text(buf, node->dig_stmt.bone_binding_names[i]);
                    }
                    break;
                case BONE_BINDING:
                    append_token_text(buf, node->dig_stmt.bone_binding_names[i]);
                    if (node->dig_stmt.bone_guards[i] != NULL) {
                        string_buffer_append(buf, " when ", 6);
                        ast_print(node->dig_stmt.bone_guards[i], buf);
                    }
                    break;
                case BONE_WILDCARD:
                    string_buffer_append(buf, "_", 1);
                    break;
                case BONE_RESULT_OK:
                    string_buffer_append(buf, "ok(", 3);
                    append_token_text(buf, node->dig_stmt.bone_binding_names[i]);
                    string_buffer_append_char(buf, ')');
                    break;
                case BONE_RESULT_ERR:
                    string_buffer_append(buf, "err(", 4);
                    append_token_text(buf, node->dig_stmt.bone_binding_names[i]);
                    string_buffer_append_char(buf, ')');
                    break;
                case BONE_MAYBE_SOMETHING:
                    string_buffer_append(buf, "something(", 10);
                    append_token_text(buf, node->dig_stmt.bone_binding_names[i]);
                    string_buffer_append_char(buf, ')');
                    break;
                case BONE_MAYBE_NOTHING:
                    string_buffer_append(buf, "nothing", 7);
                    break;
            }
            string_buffer_append(buf, " ", 1);
            ast_print(node->dig_stmt.bone_bodies[i], buf);
            string_buffer_append_char(buf, ')');
        }
        string_buffer_append(buf, " (else ", 7);
        ast_print(node->dig_stmt.else_body, buf);
        string_buffer_append(buf, "))", 2);
        break;
    }

    case NODE_IF: {
        string_buffer_append(buf, "(if ", 4);
        ast_print(node->if_stmt.condition, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->if_stmt.then_block, buf);
        for (int i = 0; i < node->if_stmt.esniff_count; i++) {
            string_buffer_append(buf, " (esniff ", 9);
            ast_print(node->if_stmt.esniff_conditions[i], buf);
            string_buffer_append_char(buf, ' ');
            ast_print(node->if_stmt.esniff_blocks[i], buf);
            string_buffer_append_char(buf, ')');
        }
        if (node->if_stmt.else_block != NULL) {
            string_buffer_append(buf, " (else ", 7);
            ast_print(node->if_stmt.else_block, buf);
            string_buffer_append_char(buf, ')');
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_LOOP_RANGE:
        string_buffer_append(buf, "(loop-range ", 12);
        append_token_text(buf, node->loop_range.var);
        string_buffer_append_char(buf, ' ');
        ast_print(node->loop_range.start, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->loop_range.end, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->loop_range.body, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_LOOP_WHILE:
        string_buffer_append(buf, "(loop-while ", 12);
        ast_print(node->loop_while.condition, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->loop_while.body, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_BREAK:
        string_buffer_append(buf, "(break)", 7);
        break;

    case NODE_CONTINUE:
        string_buffer_append(buf, "(continue)", 10);
        break;

    case NODE_RETURN:
        if (node->return_stmt.value != NULL) {
            string_buffer_append(buf, "(return ", 8);
            ast_print(node->return_stmt.value, buf);
            string_buffer_append_char(buf, ')');
        } else {
            string_buffer_append(buf, "(return)", 8);
        }
        break;

    case NODE_FN_DEF: {
        if (node->fn_def.is_override) {
            string_buffer_append(buf, "(override fn ", 13);
        } else {
            string_buffer_append(buf, "(fn ", 4);
        }
        append_token_text(buf, node->fn_def.name);
        string_buffer_append(buf, " (", 2);
        for (int i = 0; i < node->fn_def.param_count; i++) {
            if (i > 0) string_buffer_append_char(buf, ' ');
            ast_print(node->fn_def.params[i], buf);
        }
        string_buffer_append_char(buf, ')');
        if (node->fn_def.return_type != NULL) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->fn_def.return_type, buf);
        }
        string_buffer_append_char(buf, ' ');
        ast_print(node->fn_def.body, buf);
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_BREED_DEF: {
        string_buffer_append(buf, "(breed ", 7);
        append_token_text(buf, node->breed_def.name);
        if (node->breed_def.has_parent) {
            string_buffer_append(buf, " extends ", 9);
            append_token_text(buf, node->breed_def.parent_name);
        }
        string_buffer_append(buf, " (", 2);
        for (int i = 0; i < node->breed_def.member_count; i++) {
            if (i > 0) string_buffer_append_char(buf, ' ');
            ast_print(node->breed_def.members[i], buf);
        }
        string_buffer_append(buf, "))", 2);
        break;

    case NODE_ENUM_DEF:
        string_buffer_append(buf, "(enum-def)", 11);
        break;
    }

    case NODE_PARAM: {
        string_buffer_append(buf, "(param ", 7);
        append_token_text(buf, node->param.name);
        if (node->param.type_ann != NULL) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->param.type_ann, buf);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_TYPE_ANNOTATION:
        string_buffer_append_char(buf, ':');
        append_token_text(buf, node->type_ann.name);
        break;

    case NODE_PROGRAM: {
        string_buffer_append(buf, "(program", 8);
        for (int i = 0; i < node->program.stmt_count; i++) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->program.stmts[i], buf);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_RETRIEVE: {
        string_buffer_append(buf, "(retrieve [", 11);
        for (int i = 0; i < node->retrieve.name_count; i++) {
            if (i > 0) string_buffer_append(buf, ", ", 2);
            append_token_text(buf, node->retrieve.names[i]);
        }
        string_buffer_append(buf, "] from ", 7);
        append_token_text(buf, node->retrieve.path);
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_CONSTRUCTOR_EXPR: {
        const char* kw = token_type_name(node->constructor_expr.variant_token);
        string_buffer_append_char(buf, '(');
        string_buffer_append(buf, kw, (int)strlen(kw));
        if (node->constructor_expr.payload != NULL) {
            string_buffer_append_char(buf, ' ');
            ast_print(node->constructor_expr.payload, buf);
        }
        string_buffer_append_char(buf, ')');
        break;
    }

    case NODE_SNAG_EXPR:
        string_buffer_append(buf, "(snag ", 6);
        ast_print(node->snag_expr.operand, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_OR_ELSE:
        string_buffer_append(buf, "(or-else ", 9);
        ast_print(node->or_else.maybe_expr, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->or_else.default_expr, buf);
        string_buffer_append_char(buf, ')');
        break;

    case NODE_TERNARY:
        string_buffer_append(buf, "(ternary ", 9);
        ast_print(node->ternary.condition, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->ternary.then_expr, buf);
        string_buffer_append_char(buf, ' ');
        ast_print(node->ternary.else_expr, buf);
        string_buffer_append_char(buf, ')');
        break;

    } /* end switch */
}

char* ast_to_string(ASTNode* node) {
    StringBuffer buf;
    string_buffer_init(&buf);
    ast_print(node, &buf);
    /* Get the C string content */
    const char* cstr = string_buffer_to_cstr(&buf);
    int len = buf.count;
    /* Allocate a copy so caller can free it independently */
    char* result = (char*)malloc((size_t)len + 1);
    memcpy(result, cstr, (size_t)len + 1);
    string_buffer_free(&buf);
    return result;
}
