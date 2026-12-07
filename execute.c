/*execute.c*/

/**
  * @brief Executes nuPython program, given as a Program Graph.
  *
  * This version supports assignment statements of the form
  *    variable = literal
  *
  * @author ???
  *
  * @author Starter code: Prof. Joe Hummel
  * @note Northwestern University
  */

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>  // true, false
#include <string.h>
#include <assert.h>
#include <math.h>

#include "programgraph.h"
#include "ram.h"
#include "execute.h"

//
// Private functions:
//

//copies the string into its own memory so we don't have to point into programgraph
static char* copy_string(const char* s)
{
  char* copy = malloc(strlen(s) + 1);
  assert(copy != NULL);
  strcpy(copy, s);
  return copy;
}
/*
returns a RAM_VALUE* of either a identifier or literal, going back to execute_unary_expr
as such it either returns a value to store in ram or points to an already existing value
*/
static struct RAM_VALUE* execute_element(struct ELEMENT* element, struct RAM* memory, int line)
{
  //checks if it's a variable, returning its value
  if (element->element_type == ELEMENT_IDENTIFIER) {
    struct RAM_VALUE* value = ram_read_cell_by_name(memory, element->element_value);
    if (value == NULL) {
      printf("**SEMANTIC ERROR: name '%s' is not defined (line %d)\n", element->element_value, line);
    }
    return value;
  }

  //gives back ram_value pointer based on the element type, writing the value
  struct RAM_VALUE* result = malloc(sizeof(struct RAM_VALUE));
  switch (element->element_type) {
    case ELEMENT_INT_LITERAL:
      result->value_type = RAM_TYPE_INT;
      result->types.i = atoi(element->element_value);
      break;
    case ELEMENT_REAL_LITERAL:
      result->value_type = RAM_TYPE_REAL;
      result->types.d = atof(element->element_value);
      break;
    case ELEMENT_STR_LITERAL:
      result->value_type = RAM_TYPE_STR;
      result->types.s = copy_string(element->element_value);
      break;
    case ELEMENT_TRUE:
      result->value_type = RAM_TYPE_BOOLEAN;
      result->types.i = 1;
      break;
    case ELEMENT_FALSE:
      result->value_type = RAM_TYPE_BOOLEAN;
      result->types.i = 0;
      break;
    case ELEMENT_NONE:
      result->value_type = RAM_TYPE_NONE;
      result->types.i = 0;
      break;
  }
  return result;
}

/*
chooses which unary it is, writing in memory if not address/pointer (& or*) or giving the 
proper ram address and pointer_type if otherwise
*/
static struct RAM_VALUE* execute_unary_expr(struct UNARY_EXPR* expr, struct RAM* memory, int line)
{
  struct ELEMENT* element = expr->element;
  struct RAM_VALUE* result = NULL;

  switch (expr->expr_type) {
    case UNARY_ELEMENT:
    case UNARY_PLUS:
      return execute_element(element, memory, line);
    case UNARY_MINUS:
      result = execute_element(element, memory, line);
      if (result == NULL)
        return NULL;
      if (result->value_type == RAM_TYPE_INT)
        result->types.i = -result->types.i;
      else if (result->value_type == RAM_TYPE_REAL)
        result->types.d = -result->types.d;
      return result;
    case UNARY_ADDRESS_OF: {
      //gets address, checks if exists, returning null if not
      int addr = ram_get_addr(memory, element->element_value);
      if (addr < 0) {
        printf("**SEMANTIC ERROR: name '%s' is not defined (line %d)\n", element->element_value, line);
        return NULL;
      }

      //allocate ram, return the type and address
      result = malloc(sizeof(struct RAM_VALUE));
      result->value_type = RAM_TYPE_PTR;
      result->types.i = addr;
      return result;
    }
    case UNARY_PTR_DEREF: {
      //reads the pointer, checks if exists (returning null if doesn't)
      struct RAM_VALUE* ptr = ram_read_cell_by_name(memory, element->element_value);
      if (ptr == NULL) {
        printf("**SEMANTIC ERROR: name '%s' is not defined (line %d)\n", element->element_value, line);
        return NULL;
      }
      if (ptr->value_type != RAM_TYPE_PTR) {
        printf("**SEMANTIC ERROR: invalid type for pointer dereference (line %d)\n", line);
        ram_free_value(ptr);
        return NULL;
      }

      //gets the address of the pointer and frees memory (checks if exists)
      int addr = ptr->types.i;
      ram_free_value(ptr);
      if (addr < 0 || addr >= ram_size(memory)) {
        printf("**SEMANTIC ERROR: invalid address for pointer dereference (line %d)\n", line);
        return NULL;
      }

      //reads the address of the pointer in memory, returns the associated ram
      result = ram_read_cell_by_addr(memory, addr);
      if (result == NULL) {
        printf("**SEMANTIC ERROR: invalid address for pointer dereference (line %d)\n", line);
      }
      return result;
    }
  }
  return result;
}

//Checks the type of the value and allocate appropriate memory
static bool is_numeric(int t) { 
  return t == RAM_TYPE_INT || t == RAM_TYPE_REAL; 
}
static double as_double(struct RAM_VALUE* v) {
  return (v->value_type == RAM_TYPE_INT) ? v->types.i : v->types.d;
}
static struct RAM_VALUE* new_value(int type) {
  struct RAM_VALUE* v = malloc(sizeof(struct RAM_VALUE));
  assert(v != NULL);
  v->value_type = type;
  return v;
}
static struct RAM_VALUE* new_bool(bool b) {
  struct RAM_VALUE* v = new_value(RAM_TYPE_BOOLEAN);
  v->types.i = b;
  return v;
}
//Checks the opearation for relation/arithmetic
static bool is_arith_op(int op) {
  return op == OPERATOR_PLUS || op == OPERATOR_MINUS || op == OPERATOR_ASTERISK ||
         op == OPERATOR_POWER || op == OPERATOR_MOD || op == OPERATOR_DIV;
}
static bool is_rel_op(int op) {
  return op == OPERATOR_LT || op == OPERATOR_LTE || op == OPERATOR_GT || op == OPERATOR_GTE;
}

//Runs through each combination for all the operations based on the resulting value
static struct RAM_VALUE* int_arith(int op, int a, int b, int line) {
  if (op == OPERATOR_DIV && b == 0) {
    printf("**SEMANTIC ERROR: division by 0 (line %d)\n", line);
    return NULL;
  }
  else if (op == OPERATOR_MOD && b == 0) {
    printf("**SEMANTIC ERROR: modulus by 0 (line %d)\n", line);
    return NULL;
  }

  struct RAM_VALUE* r = new_value(RAM_TYPE_INT);
  switch (op) {
    case OPERATOR_PLUS: r->types.i = a + b; break;
    case OPERATOR_MINUS: r->types.i = a - b; break;
    case OPERATOR_ASTERISK: r->types.i = a * b; break;
    case OPERATOR_POWER: r->types.i = (int)pow(a, b); break;
    case OPERATOR_DIV: r->types.i = a / b; break;
    case OPERATOR_MOD: r->types.i = a % b; break;
  }
  return r;
}
static struct RAM_VALUE* real_arith(int op, double a, double b, int line) {
  if (op == OPERATOR_DIV && b == 0) {
    printf("**SEMANTIC ERROR: division by 0 (line %d)\n", line);
    return NULL;
  }
  else if (op == OPERATOR_MOD && b == 0) {
    printf("**SEMANTIC ERROR: modulus by 0 (line %d)\n", line);
    return NULL;
  }
  struct RAM_VALUE* r = new_value(RAM_TYPE_REAL);
  switch (op) {
    case OPERATOR_PLUS: r->types.d = a + b; break;
    case OPERATOR_MINUS: r->types.d = a - b; break;
    case OPERATOR_ASTERISK: r->types.d = a * b; break;
    case OPERATOR_POWER: r->types.d = pow(a, b); break;
    case OPERATOR_DIV: r->types.d = a / b; break;
    case OPERATOR_MOD: r->types.d = fmod(a, b); break;
  }
  return r;
}
static struct RAM_VALUE* numeric_arith(int op, struct RAM_VALUE* l, struct RAM_VALUE* r, int line) {
  if (l->value_type == RAM_TYPE_INT && r->value_type == RAM_TYPE_INT)
    return int_arith(op, l->types.i, r->types.i, line);
  return real_arith(op, as_double(l), as_double(r), line);
}
static struct RAM_VALUE* relational_op(int op, struct RAM_VALUE* l, struct RAM_VALUE* r) {
  int c;
  if (l->value_type == RAM_TYPE_STR)
    c = strcmp(l->types.s, r->types.s);
  else {
    double a = as_double(l), b = as_double(r);
    c = (a > b) - (a < b);
  }
  bool result = false;
  switch (op) {
    case OPERATOR_LT: result = (c < 0);  break;
    case OPERATOR_LTE: result = (c <= 0); break;
    case OPERATOR_GT: result = (c > 0);  break;
    case OPERATOR_GTE: result = (c >= 0); break;
  }
  return new_bool(result);
}
static bool values_equal(struct RAM_VALUE* l, struct RAM_VALUE* r) {
  int lt = l->value_type, rt = r->value_type;

  if (lt == RAM_TYPE_NONE || rt == RAM_TYPE_NONE)
    return lt == rt;
  if (is_numeric(lt) && is_numeric(rt))
    return as_double(l) == as_double(r);
  if (lt == RAM_TYPE_STR && rt == RAM_TYPE_STR)
    return strcmp(l->types.s, r->types.s) == 0;
  if ((lt == RAM_TYPE_PTR && rt == RAM_TYPE_INT) ||
      (lt == RAM_TYPE_BOOLEAN && rt == RAM_TYPE_BOOLEAN))
    return l->types.i == r->types.i;
  return false;
}

//STUFF HERE DOESN"T WORK
//!!!!!!!!!!!!!!!!!!!
//!!!!!!!!!!!!!!!!!!!!
//executes the binary operation and stores the result inside a ram_value, returning
static struct RAM_VALUE* execute_binary_op(int op, struct RAM_VALUE* left, struct RAM_VALUE* right, int line) {
  //checks the value type of both left and right expressions
  int lt = left->value_type, rt = right->value_type;
  bool numeric = is_numeric(lt) && is_numeric(rt);
  bool both_str = (lt == RAM_TYPE_STR && rt == RAM_TYPE_STR);

  //checks if equal operation, running appropriate functions if true
  if (op == OPERATOR_EQUAL || op == OPERATOR_NOT_EQUAL) {
    bool eq = values_equal(left, right);
    return new_bool(op == OPERATOR_EQUAL ? eq : !eq);
  }
  //checks if it's a arithmetic operation, running that function if true
  if (is_arith_op(op) && numeric)
    return numeric_arith(op, left, right, line);

  //checks if operations is a + and is both strings, appending the strings if true
  if (op == OPERATOR_PLUS && both_str) {
    struct RAM_VALUE* r = new_value(RAM_TYPE_STR);
    r->types.s = malloc(strlen(left->types.s) + strlen(right->types.s) + 1);
    strcpy(r->types.s, left->types.s);
    strcat(r->types.s, right->types.s);
    return r;
  }
  //checks if operation is + and left is pointer and right is int, adding them together
  if (op == OPERATOR_PLUS && lt == RAM_TYPE_PTR && rt == RAM_TYPE_INT) {
    struct RAM_VALUE* r = new_value(RAM_TYPE_PTR);
    r->types.i = left->types.i + right->types.i;
    return r;
  }
  //checks if relation operation, running that function if true
  if (is_rel_op(op) && (numeric || both_str))
    return relational_op(op, left, right);

  //if nothing above runs, is semantic error
  printf("**SEMANTIC ERROR: invalid operator types (line %d)\n", line);
  return NULL;
}

//returns either just the left (if alone) or the resulting binary expressions
static struct RAM_VALUE* execute_expr(struct EXPR* expr, struct RAM* memory, int line)
{
  //execute unary expression of left
  struct RAM_VALUE* left = execute_unary_expr(expr->lhs, memory, line);
  if (left == NULL)
    return NULL;

  //checks if it's a binary expression, returning just left if false
  if (!expr->isBinaryExpr)
    return left;

  //runs if is binary expression, getting unary of right
  struct RAM_VALUE* right = execute_unary_expr(expr->rhs, memory, line);
  if (right == NULL) {
    ram_free_value(left);
    return NULL;
  }

  //runs binary operation on left and right, return that result
  struct RAM_VALUE* final_expression = execute_binary_op(expr->operator_type, left, right, line);
  ram_free_value(left);
  ram_free_value(right);
  return final_expression;
}

//If null, kill the file early; otherwise keep running until end of python script
static bool execute_assignment_stmt(struct STMT* cur, struct RAM* memory)
{
  assert(cur != NULL);
  assert(memory != NULL);
  assert(cur->stmt_type == STMT_ASSIGNMENT);

  //Get variable name and assignment rhs
  char* var_name = cur->types.assignment->var_name;
  struct VALUE* rhs = cur->types.assignment->rhs;
  assert(rhs != NULL);

  //initalizations
  bool ptr_ref = false;
  int addr = 0;

  //if the assignment is a pointer dereference, get the pointer address
  if(cur->types.assignment->isPtrDeref) {
    struct RAM_VALUE* ptr = ram_read_cell_by_name(memory, var_name);
    if (ptr == NULL) {
      printf("**SEMANTIC ERROR: name '%s' is not defined (line %d)\n", var_name, cur->line);
      return false;
    }
    if (ptr->value_type != RAM_TYPE_PTR) {
      printf("**SEMANTIC ERROR: invalid type for pointer dereference (line %d)\n", cur->line);
      ram_free_value(ptr);
      return false;
    }
    //gets the address of the pointer and frees memory (checks if exists)
    addr = ptr->types.i;
    ram_free_value(ptr);
    if (addr < 0 || addr >= ram_size(memory)) {
      printf("**SEMANTIC ERROR: invalid address for pointer dereference (line %d)\n", cur->line);
      return false;
    }
    ptr_ref = true;
  }

  //checks if value expression or functions
  if(rhs->value_type == VALUE_EXPR) {
    //execute expression
    struct RAM_VALUE* value = execute_expr(rhs->types.expr, memory, cur->line);
    if(value == NULL)
      return false;
    
    //checks if pointer dereference, get the value at that address if exists
    if(ptr_ref) 
      ram_write_cell_by_addr(memory, *value, addr);
    else 
      ram_write_cell_by_name(memory, *value, var_name);

    ram_free_value(value);
    return true;
  }
  else if(rhs->value_type == VALUE_FUNCTION_CALL) {
    //allocates memory for ram_value when running the functions
    struct RAM_VALUE* value = malloc(sizeof(struct RAM_VALUE));

    char* func_name = rhs->types.function_call->function_name;
    char* param_value = rhs->types.function_call->parameter->element_value;

    //if input, run input function
    if(strcmp(func_name, "input") == 0) {
      //allocates memory and allows the user to write
      char line[256];
      printf("%s", param_value);
      if (fgets(line, sizeof(line), stdin) == NULL)
        line[0] = '\0';
      line[strcspn(line, "\r\n")] = '\0';
      
      //writes it as a value and allocate it for the variable name
      value->value_type = RAM_TYPE_STR;
      value->types.s = copy_string(line);

      if(ptr_ref) 
        ram_write_cell_by_addr(memory, *value, addr);
      else 
        ram_write_cell_by_name(memory, *value, var_name);
    }
    //if int, run int function
    else if(strcmp(func_name, "int") == 0) {
      //get the ram from param_value
      struct RAM_VALUE* arg = ram_read_cell_by_name(memory, param_value);
      if (arg == NULL) {
        printf("**SEMANTIC ERROR: name '%s' is not defined (line %d)\n", param_value, cur->line);
        ram_free_value(value);
        return false;
      }

      //checks if it's all 0s, if true letting the case pass
      char* zero_checker = arg->types.s;
      int inted = atoi(zero_checker);
      bool not_zero = false;
      while(*zero_checker != '\0') {
        if(*zero_checker != '0') { 
          not_zero = true;
          break;
        }
        zero_checker++;
      }
      ram_free_value(arg);

      if((inted == 0) && not_zero) {
        printf("**SEMANTIC ERROR: conversion failed (line %d)\n", cur->line);
        return false;
      }
      value->value_type = RAM_TYPE_INT;
      value->types.i = inted;

      //write the result in memory
      if(ptr_ref) 
        ram_write_cell_by_addr(memory, *value, addr);
      else 
        ram_write_cell_by_name(memory, *value, var_name);
    }
    //if float, run float function
    else if(strcmp(func_name, "float") == 0) {
      //get the ram from param_value
      struct RAM_VALUE* arg = ram_read_cell_by_name(memory, param_value);
      if (arg == NULL) {
        printf("**SEMANTIC ERROR: name '%s' is not defined (line %d)\n", param_value, cur->line);
        ram_free_value(value);
        return false;
      }

      //checks if it's all 0s, if true letting the case pass
      char* zero_checker = arg->types.s;
      double floated = atof(arg->types.s);
      bool not_zero = false;
      while(*zero_checker != '\0') {
        if(*zero_checker != '0' && *zero_checker != '.') {
          not_zero = true;
          break;
        }
        zero_checker++;
      }

      ram_free_value(arg);
      if((floated == 0.0) && not_zero) {
        printf("**SEMANTIC ERROR: conversion failed (line %d)\n", cur->line);
        return false;
      }
      value->value_type = RAM_TYPE_REAL;
      value->types.d = floated;

      //write the result in memory
      if(ptr_ref) 
        ram_write_cell_by_addr(memory, *value, addr);
      else 
        ram_write_cell_by_name(memory, *value, var_name);
    }
    else {
      printf("**SEMANTIC ERROR: unknown function (line %d)\n", cur->line);
      return false;
    }
    ram_free_value(value);
    return true;
  }
  printf("Somehow reached here? That's an issue...\n");
  return false;
}

//STUFF HERE DOESN"T WORK
//!!!!!!!!!!!!!!!!!!!
//!!!!!!!!!!!!!!!!!!!!
//executes the while statement
static int execute_while_stmt(struct STMT* cur, struct RAM* memory)
{
  struct STMT_WHILE_LOOP* while_loop = cur->types.while_loop;

  //check if condition expression containts a semantic error
  struct RAM_VALUE* ram_value = execute_expr(while_loop->condition, memory, cur->line);
  if (ram_value == NULL) {
    return -1;
  }
  
  //check if type is int or bool
  if (ram_value->value_type != RAM_TYPE_INT && ram_value->value_type != RAM_TYPE_BOOLEAN) {
    printf("**SEMANTIC ERROR: invalid condition type (line %d)\n", cur->line); 
    ram_free_value(ram_value);
    return -1;
  }
  
  if (ram_value->types.i) {
    ram_free_value(ram_value);
    return 0;
  }
  else {
    ram_free_value(ram_value);
    return 1;
  }
}

//STUFF HERE DOESN"T WORK
//!!!!!!!!!!!!!!!!!!!
//!!!!!!!!!!!!!!!!!!!!
//executes the if/then else statement
static int execute_if_then_else_stmt(struct STMT* cur, struct RAM* memory) 
{
  struct STMT_IF_THEN_ELSE* if_then_else = cur->types.if_then_else;
  
  //check if condition expression containts a semantic error
  struct RAM_VALUE* ram_value = execute_expr(if_then_else->condition, memory, cur->line);
  if (ram_value == NULL) {
    return -1;
  }

  //check if type is int or bool
  if (ram_value->value_type != RAM_TYPE_INT && ram_value->value_type != RAM_TYPE_BOOLEAN) {
    printf("**SEMANTIC ERROR: invalid condition type (line %d)\n", cur->line); 
    ram_free_value(ram_value);
    return -1;
  }

  if (ram_value->types.i) {
    ram_free_value(ram_value);
    return 0;
  }
  else {
    ram_free_value(ram_value);
    return 1;
  }
}

//prints based on the what's in the ram
static bool execute_print_function(struct STMT* cur, struct RAM* memory) {
  assert(cur != NULL);
  assert(memory != NULL);
  assert(cur->stmt_type == STMT_FUNCTION_CALL);
  assert(strcmp(cur->types.function_call->function_name, "print") == 0);

  struct ELEMENT* param = cur->types.function_call->parameter;
  
  if(param == NULL) {
    printf("\n");
  }
  else if(param->element_type == ELEMENT_IDENTIFIER){
    char* element_value = param->element_value;
    struct RAM_VALUE* this_value = ram_read_cell_by_name(memory, element_value);

    if (this_value == NULL) {
      printf("**SEMANTIC ERROR: name '%s' is not defined (line %d)\n", param->element_value, cur->line);
      return false;
    }

    int value_type = this_value->value_type;
    switch(value_type) {
      case RAM_TYPE_INT:
        printf("%d\n", this_value->types.i);
        break;
      case RAM_TYPE_REAL:
        printf("%f\n", this_value->types.d);
        break;
      case RAM_TYPE_STR:
        printf("%s\n", this_value->types.s);
        break;
      case RAM_TYPE_BOOLEAN:
        if(this_value->types.i != 0)
          printf("True\n");
        else
          printf("False\n");
        break;
      case RAM_TYPE_PTR:
        printf("%d\n", this_value->types.i);
        break;
      case RAM_TYPE_NONE:
        printf("None\n");
        break;
    }

    ram_free_value(this_value);
  } else {
    int element_type = param->element_type;

    switch(element_type) {
      case ELEMENT_INT_LITERAL:
        printf("%d\n", atoi(param->element_value));
        break;
      case ELEMENT_REAL_LITERAL:
        printf("%f\n", atof(param->element_value));
        break;
      case ELEMENT_STR_LITERAL:
        printf("%s\n", param->element_value);
        break;
      case ELEMENT_TRUE:
        printf("True\n");
        break;
      case ELEMENT_FALSE:
        printf("False\n");
        break;
      case ELEMENT_NONE:
        printf("None\n");
        break;
    }
  }
  return true;
}

//
// Public functions:
//

/**
  * @brief executes a nuPython program
  *
  * Given a nuPython program graph and a memory, 
  * executes the statements in the program graph.
  * If a semantic error occurs (e.g. type error),
  * an error message is output, execution stops,
  * and the function returns.
  *
  * @param program pointer to first stmt in program graph
  * @param memory pointer to memory unit
  * @return bool
  */
void execute(struct STMT* program, struct RAM* memory)
{
  printf("\n");
  printf("**executing**\n");

  struct STMT* cur = program;
  bool result;

  while (cur != NULL) {
    if(cur->stmt_type == STMT_ASSIGNMENT) {
      result = execute_assignment_stmt(cur, memory);
      if(result)
        cur = cur->types.assignment->next_stmt;
      else {
        return;
      }
    } 
    else if (cur->stmt_type == STMT_PASS) {
      cur = cur->types.pass->next_stmt;
    }
    else if (cur->stmt_type == STMT_FUNCTION_CALL) {
      if(strcmp(cur->types.function_call->function_name, "print") == 0) {
        result = execute_print_function(cur, memory);
        if(result)
          cur = cur->types.function_call->next_stmt;
        else 
          return;
      }
      else {
        printf( "**SEMANTIC ERROR: unknown function (line %d)\n", cur->line);
        return;
      }
    }
    else if (cur->stmt_type == STMT_IF_THEN_ELSE) {
      int status = execute_if_then_else_stmt(cur, memory);
      switch (status) {
        case -1: //error, stop executing
          return;
        case 0: //condition true, go true path
          cur = cur->types.if_then_else->true_path;
          break;
        case 1: //condition false, go false path
          cur = cur->types.if_then_else->false_path;
          break;
      }

    }
    else if (cur->stmt_type == STMT_WHILE_LOOP) {
      int status = execute_while_stmt(cur, memory);
      switch (status) {
        case -1: //error, stop executing
          return;
        case 0: //condition true, go to loop body
          cur = cur->types.while_loop->loop_body;
          break;
        case 1: //condition false, go to stmt after while loop
          cur = cur->types.while_loop->next_stmt;
          break;
      }

    }
  }

  printf("**done**\n");
  printf("\n");
  return;
}
