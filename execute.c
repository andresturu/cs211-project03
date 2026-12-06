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
      result->types.s = strdup(element->element_value);  //creates a copy so doesn't point into the graph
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

static bool valid_operand(int op, int left_type, int right_type) {
  if(op == OPERATOR_EQUAL || op == OPERATOR_NOT_EQUAL)
    return true;
  
  if(right_type == RAM_TYPE_NONE)
    return false;
  if(left_type == RAM_TYPE_BOOLEAN && right_type == RAM_TYPE_BOOLEAN)
    return false;
  if(op == OPERATOR_NO_OP)
    return false;

  bool ptr_int_banned = (op == OPERATOR_MINUS || op == OPERATOR_ASTERISK ||
                         op == OPERATOR_POWER || op == OPERATOR_MOD ||
                         op == OPERATOR_DIV || op == OPERATOR_LT || 
                         op == OPERATOR_LTE || op == OPERATOR_GT || op == OPERATOR_GTE);
  if(ptr_int_banned && (left_type == RAM_TYPE_PTR) && (right_type == RAM_TYPE_INT))
    return false;

  bool str_str_banned = (op == OPERATOR_MINUS || op == OPERATOR_ASTERISK ||
                         op == OPERATOR_POWER || op == OPERATOR_MOD ||op == OPERATOR_DIV);
  if(str_str_banned && (left_type == RAM_TYPE_STR) && (right_type == RAM_TYPE_STR))
    return false;

  return true;
}

static struct RAM_VALUE* execute_binary_op(int op, struct RAM_VALUE* left, struct RAM_VALUE* right, int line) 
{
  struct RAM_VALUE* final_RAM = malloc(sizeof(struct RAM_VALUE));
  int left_type = left->value_type;
  int right_type = right->value_type;

  if(!valid_operand(op, left_type, right_type)) {
    printf("**SEMANTIC ERROR: invalid operator types (line %d)\n", line);
    return NULL;
  }

  switch(op) {
    case OPERATOR_PLUS:
      if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT) {
        final_RAM->types.i = left->types.i + right->types.i;
        final_RAM->value_type = RAM_TYPE_INT;
      }
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL) {
        final_RAM->types.d = left->types.i + right->types.d;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) {
        final_RAM->types.d = left->types.d + right->types.i;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) {
        final_RAM->types.d = left->types.d + right->types.d;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_STR && right_type == RAM_TYPE_STR) {
        size_t newsize = strlen(left->types.s) + strlen(right->types.s) + 1;
        char* temp = realloc(final_RAM->types.s, newsize);
        if(temp == NULL) {
          free(temp);
          return NULL;
        }
        final_RAM->types.s = temp;
        
        final_RAM->types.s = strcat(left->types.s, right->types.s);
        final_RAM->value_type = RAM_TYPE_STR;
      }
      else if(left_type == RAM_TYPE_PTR && right_type == RAM_TYPE_INT) {
        final_RAM->types.i = left->types.i + right->types.i;
        final_RAM->value_type = RAM_TYPE_PTR;
      }
      break;
    
    //minus
    case OPERATOR_MINUS:
       if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT) {
        final_RAM->types.i = left->types.i - right->types.i;
        final_RAM->value_type = RAM_TYPE_INT;
      }
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL) {
        final_RAM->types.d = left->types.i - right->types.d;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) {
        final_RAM->types.d = left->types.d - right->types.i;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) {
        final_RAM->types.d = left->types.d - right->types.d;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      break;

    //multiplication
    case OPERATOR_ASTERISK:
       if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT) {
        final_RAM->types.i = left->types.i * right->types.i;
        final_RAM->value_type = RAM_TYPE_INT;
      }
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL) {
        final_RAM->types.d = left->types.i * right->types.d;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) {
        final_RAM->types.d = left->types.d * right->types.i;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) {
        final_RAM->types.d = left->types.d * right->types.d;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      break;

    //power
    case OPERATOR_POWER:
       if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT) {
        final_RAM->types.i = pow(left->types.i, right->types.i);
        final_RAM->value_type = RAM_TYPE_INT;
      }
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL) {
        final_RAM->types.d = pow(left->types.i, right->types.d);
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) {
        final_RAM->types.d = pow(left->types.d, right->types.i);
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) {
        final_RAM->types.d = pow(left->types.d, right->types.d);
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      break;

    //Division
    case OPERATOR_DIV:
       if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT) {
        if(right->types.i == 0) {
          printf("**SEMANTIC ERROR: division by 0 (line %d)\n", line);
          return NULL;
        }
        final_RAM->types.i = left->types.i / right->types.i;
        final_RAM->value_type = RAM_TYPE_INT;
      }
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL) {
        if(right->types.d == 0.0) {
          printf("**SEMANTIC ERROR: division by 0 (line %d)\n", line);
          return NULL;
        }
        final_RAM->types.d = left->types.i / right->types.d;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) {
        if(right->types.i == 0) {
          printf("**SEMANTIC ERROR: division by 0 (line %d)\n", line);
          return NULL;
        }
        final_RAM->types.d = left->types.d / right->types.i;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) {
        if(right->types.d == 0.0) {
          printf("**SEMANTIC ERROR: division by 0 (line %d)\n", line);
          return NULL;
        }
        final_RAM->types.d = left->types.d / right->types.d;
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      break;

    //Modulus
    case OPERATOR_MOD:
       if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT) {
        if(right->types.i == 0) {
          printf("**SEMANTIC ERROR: modulus by 0 (line %d)\n", line);
          return NULL;
        }
        final_RAM->types.i = fmod(left->types.i, right->types.i);
        final_RAM->value_type = RAM_TYPE_INT;
      }
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL) {
        if(right->types.d == 0.0) {
          printf("**SEMANTIC ERROR: modulus by 0 (line %d)\n", line);
          return NULL;
        }
        final_RAM->types.d = fmod(left->types.i, right->types.d);
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) {
        if(right->types.i == 0.0) {
          printf("**SEMANTIC ERROR: modulus by 0 (line %d)\n", line);
          return NULL;
        }
        final_RAM->types.d = fmod(left->types.d, right->types.i);
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) {
        if(right->types.d == 0.0) {
          printf("**SEMANTIC ERROR: modulus by 0 (line %d)\n", line);
          return NULL;
        }
        final_RAM->types.d = fmod(left->types.d, right->types.d);
        final_RAM->value_type = RAM_TYPE_REAL;
      }
      break;

    //Equals
    case OPERATOR_EQUAL:
      if((left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT) ||
          (left_type == RAM_TYPE_PTR && right_type == RAM_TYPE_INT) ||
          (left_type == RAM_TYPE_BOOLEAN && right_type == RAM_TYPE_BOOLEAN))
        final_RAM->types.i = left->types.i == right->types.i;
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL)
        final_RAM->types.i = left->types.i == right->types.d;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) 
        final_RAM->types.i = left->types.d == right->types.i;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) 
        final_RAM->types.i = left->types.d == right->types.d;
      else if(left_type == RAM_TYPE_STR && right_type == RAM_TYPE_STR) 
        final_RAM->types.i = left->types.s == right->types.s;
      if(left_type == RAM_TYPE_NONE && right_type == RAM_TYPE_NONE)
        final_RAM->types.i = 1;
      else if(right_type == RAM_TYPE_NONE)
        final_RAM->types.i = 0;
      
      final_RAM->value_type = RAM_TYPE_BOOLEAN;
      break;

    //Not Equals
    case OPERATOR_NOT_EQUAL:
       if((left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT) ||
          (left_type == RAM_TYPE_PTR && right_type == RAM_TYPE_INT) ||
          (left_type == RAM_TYPE_BOOLEAN && right_type == RAM_TYPE_BOOLEAN))
        final_RAM->types.i = left->types.i != right->types.i;
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL)
        final_RAM->types.i = left->types.i != right->types.d;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) 
        final_RAM->types.i = left->types.d != right->types.i;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) 
        final_RAM->types.i = left->types.d != right->types.d;
      else if(left_type == RAM_TYPE_STR && right_type == RAM_TYPE_STR) 
        final_RAM->types.i = left->types.s != right->types.s;
      if(left_type == RAM_TYPE_NONE && right_type == RAM_TYPE_NONE)
        final_RAM->types.i = 0;
      else if(right_type == RAM_TYPE_NONE)
        final_RAM->types.i = 1;
      
      final_RAM->value_type = RAM_TYPE_BOOLEAN;
      break;

    //Less than
    case OPERATOR_LT:
      if((left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT))
        final_RAM->types.i = left->types.i < right->types.i;
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL)
        final_RAM->types.i = left->types.i < right->types.d;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) 
        final_RAM->types.i = left->types.d < right->types.i;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) 
        final_RAM->types.i = left->types.d < right->types.d;
      else if(left_type == RAM_TYPE_STR && right_type == RAM_TYPE_STR) 
        final_RAM->types.i = left->types.s < right->types.s;
      
      final_RAM->value_type = RAM_TYPE_BOOLEAN;
      break;

    //Less than Equal
    case OPERATOR_LTE:
      if((left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT))
        final_RAM->types.i = left->types.i <= right->types.i;
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL)
        final_RAM->types.i = left->types.i <= right->types.d;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) 
        final_RAM->types.i = left->types.d <= right->types.i;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) 
        final_RAM->types.i = left->types.d <= right->types.d;
      else if(left_type == RAM_TYPE_STR && right_type == RAM_TYPE_STR) 
        final_RAM->types.i = left->types.s <= right->types.s;
      
      final_RAM->value_type = RAM_TYPE_BOOLEAN;
      break;

    //Greater than
    case OPERATOR_GT:
      if((left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT))
        final_RAM->types.i = left->types.i > right->types.i;
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL)
        final_RAM->types.i = left->types.i > right->types.d;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) 
        final_RAM->types.i = left->types.d > right->types.i;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) 
        final_RAM->types.i = left->types.d > right->types.d;
      else if(left_type == RAM_TYPE_STR && right_type == RAM_TYPE_STR) 
        final_RAM->types.i = left->types.s > right->types.s;
      
      final_RAM->value_type = RAM_TYPE_BOOLEAN;
      break;

    //Greater than Equal
    case OPERATOR_GTE:
      if((left_type == RAM_TYPE_INT && right_type == RAM_TYPE_INT))
        final_RAM->types.i = left->types.i >= right->types.i;
      else if(left_type == RAM_TYPE_INT && right_type == RAM_TYPE_REAL)
        final_RAM->types.i = left->types.i >= right->types.d;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_INT) 
        final_RAM->types.i = left->types.d >= right->types.i;
      else if(left_type == RAM_TYPE_REAL && right_type == RAM_TYPE_REAL) 
        final_RAM->types.i = left->types.d >= right->types.d;
      else if(left_type == RAM_TYPE_STR && right_type == RAM_TYPE_STR) 
        final_RAM->types.i = left->types.s >= right->types.s;
      
      final_RAM->value_type = RAM_TYPE_BOOLEAN;
      break;
  }
  return final_RAM;
}

//returns either just the left (if alone)
static struct RAM_VALUE* execute_expr(struct EXPR* expr, struct RAM* memory, int line)
{
  struct RAM_VALUE* left = execute_unary_expr(expr->lhs, memory, line);
  if (left == NULL)
    return NULL;

  if (!expr->isBinaryExpr)
    return left;

  struct RAM_VALUE* right = execute_unary_expr(expr->rhs, memory, line);
  if (right == NULL) {
    ram_free_value(left);
    return NULL;
  }

  // TODO: switch on expr->operator_type, combine left and right into a new
  // RAM_VALUE, free left and right, and return the new one.
  struct RAM_VALUE* final_expression = execute_binary_op(expr->operator_type, left, right, line);
  ram_free_value(right);
  return final_expression;  // placeholder until operators are implemented
}

//If null, kill the file early; otherwise keep running until end of python script
static bool execute_assignment_stmt(struct STMT* cur, struct RAM* memory)
{

  assert(cur != NULL);
  assert(memory != NULL);
  assert(cur->stmt_type == STMT_ASSIGNMENT);

  //
  // grab variable name being assigned to:
  //
  char* var_name = cur->types.assignment->var_name;

  //walk through rhs
  struct VALUE* rhs = cur->types.assignment->rhs;
  assert(rhs != NULL);
  assert(rhs->value_type == VALUE_EXPR);

  struct RAM_VALUE* value = execute_expr(rhs->types.expr, memory, cur->line);
  if (value == NULL)
    return false;

  ram_write_cell_by_name(memory, *value, var_name);
  ram_free_value(value);
  return true;
}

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
        else {
          return;
        }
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
