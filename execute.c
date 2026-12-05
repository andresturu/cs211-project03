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

#include "programgraph.h"
#include "ram.h"
#include "execute.h"

//
// Private functions:
//
static bool execute_assignment_stmt(struct STMT* cur, struct RAM* memory)
{
  assert(cur != NULL);
  assert(memory != NULL);
  assert(cur->stmt_type == STMT_ASSIGNMENT);

  // just variables right now, no pointers:
  assert(!cur->types.assignment->isPtrDeref);

  //
  // grab variable name being assigned to:
  //
  char* var_name = cur->types.assignment->var_name;

  //
  // now work through RHS of assignment to 
  // obtain the literal value:
  //
  struct VALUE* rhs = cur->types.assignment->rhs;

  assert(rhs != NULL);
  assert(rhs->value_type == VALUE_EXPR);

  struct EXPR* expr = rhs->types.expr;

  assert(expr != NULL);
  assert(!expr->isBinaryExpr);

  struct UNARY_EXPR* unary = expr->lhs;

  assert(unary != NULL);
  assert(unary->expr_type == UNARY_ELEMENT);

  struct ELEMENT* element = unary->element;

  assert(element != NULL);
  
  
  char* element_value = element->element_value;

  //
  // perform the assignment by writing the literal
  // value defined by element_value to memory with
  // the variable name defined by var_name:
  //
  assert(var_name != NULL);
  assert(element_value != NULL);

  //
  // TODO:
  //
  // look at "ram.h" and read about the function
  // ram_write_cell_by_name(). You'll call this
  // function to write the element_value to 
  // var_name. You'll also need to declare a 
  // struct RAM_VALUE locally here to contain the
  // value to write to memory.
  //
  // NOTE that in the program graph, element_value
  // is defined as a string, e.g. "123" or "3.14"
  // or "a string" or "True" and so on. Convert
  // integer literals using atoi() and real literals
  // using atof(). Booleans are stored as integers,
  // 0 for False and 1 for True. 
  //
  if(element->element_type == ELEMENT_IDENTIFIER) {
    struct RAM_VALUE* set_value = ram_read_cell_by_name(memory, element->element_value);
    if(set_value == NULL) {
      printf("**SEMANTIC ERROR: name '%s' is not defined (line %d)\n", element->element_value, cur->line);
      return false;
    }
    else {
      ram_write_cell_by_name(memory, *set_value, var_name);
      ram_free_value(set_value);
    }
  } else {
    struct RAM_VALUE this_value;
    if((element->element_type == ELEMENT_INT_LITERAL)) {
      this_value.types.i = atoi(element_value);
      this_value.value_type = RAM_TYPE_INT;
    }
    else if (element->element_type == ELEMENT_FALSE) {
      this_value.types.i = 0;
      this_value.value_type = RAM_TYPE_BOOLEAN;
    }
    else if (element->element_type == ELEMENT_TRUE) {
      this_value.types.i = 1;
      this_value.value_type = RAM_TYPE_BOOLEAN;
    }
    else if (element->element_type == ELEMENT_REAL_LITERAL) {
      this_value.types.d = atof(element_value);
      this_value.value_type = RAM_TYPE_REAL;
    }
    else if(element->element_type == ELEMENT_STR_LITERAL) {
      this_value.types.s = element_value;
      this_value.value_type = RAM_TYPE_STR;
    }
    else {
      this_value.value_type = RAM_TYPE_NONE;
    }
    ram_write_cell_by_name(memory, this_value, var_name);
  }
  return true;
}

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
      result = execute_print_function(cur, memory);
      if(result)
        cur = cur->types.function_call->next_stmt;
      else {
        return;
      }
    }
  }

  printf("**done**\n");
  printf("\n");
  return;
}
