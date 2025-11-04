/**
 * @file parser.cpp
 * @brief Parsing implementation for Scheme syntax tree to expression tree conversion
 * 
 * This file implements the parsing logic that converts syntax trees into
 * expression trees that can be evaluated.
 * primitive operations, and function applications.
 */

#include "RE.hpp"
#include "Def.hpp"
#include "syntax.hpp"
#include "value.hpp"
#include "expr.hpp"
#include <map>
#include <string>
#include <iostream>
#include <utility>

using std::string;
using std::vector;
using std::pair;
using std::make_pair;

extern std::map<std::string, ExprType> primitives;
extern std::map<std::string, ExprType> reserved_words;

/**
 * @brief Default parse method (should be overridden by subclasses)
 */
Expr Syntax::parse(Assoc &env) {
    throw RuntimeError("Unimplemented parse method");
}

Expr Number::parse(Assoc &env) {
    return Expr(new Fixnum(n));
}

Expr RationalSyntax::parse(Assoc &env) {
    return Expr(new RationalNum(numerator, denominator));
}

Expr SymbolSyntax::parse(Assoc &env) {
    return Expr(new Var(s));
}

Expr StringSyntax::parse(Assoc &env) {
    return Expr(new StringExpr(s));
}

Expr TrueSyntax::parse(Assoc &env) {
    return Expr(new True());
}

Expr FalseSyntax::parse(Assoc &env) {
    return Expr(new False());
}

Expr List::parse(Assoc &env) {
    if (stxs.empty()) {
        return Expr(new Quote(Syntax(new List())));
    }

    SymbolSyntax *id = dynamic_cast<SymbolSyntax*>(stxs[0].get());
    if (id == nullptr) {
        // First element is not a symbol, treat as function application
        Expr rator = stxs[0]->parse(env);
        vector<Expr> rands;
        for (size_t i = 1; i < stxs.size(); i++) {
            rands.push_back(stxs[i]->parse(env));
        }
        return Expr(new Apply(rator, rands));
    }
    
    string op = id->s;
    
    // Check if it's in reserved_words first (higher priority)
    if (reserved_words.count(op) != 0) {
        switch (reserved_words[op]) {
            case E_QUOTE: {
                if (stxs.size() != 2) {
                    throw RuntimeError("quote requires exactly one argument");
                }
                return Expr(new Quote(stxs[1]));
            }
            case E_IF: {
                if (stxs.size() != 4) {
                    throw RuntimeError("if requires exactly 3 arguments");
                }
                return Expr(new If(stxs[1]->parse(env), stxs[2]->parse(env), stxs[3]->parse(env)));
            }
            case E_BEGIN: {
                vector<Expr> body;
                for (size_t i = 1; i < stxs.size(); i++) {
                    body.push_back(stxs[i]->parse(env));
                }
                return Expr(new Begin(body));
            }
            case E_LAMBDA: {
                if (stxs.size() < 3) {
                    throw RuntimeError("lambda requires at least 2 arguments");
                }
                List *params_list = dynamic_cast<List*>(stxs[1].get());
                if (!params_list) {
                    throw RuntimeError("lambda parameters must be a list");
                }
                vector<string> params;
                for (auto &p : params_list->stxs) {
                    SymbolSyntax *param = dynamic_cast<SymbolSyntax*>(p.get());
                    if (!param) {
                        throw RuntimeError("lambda parameter must be a symbol");
                    }
                    params.push_back(param->s);
                }
                vector<Expr> body;
                for (size_t i = 2; i < stxs.size(); i++) {
                    body.push_back(stxs[i]->parse(env));
                }
                Expr body_expr = body.size() == 1 ? body[0] : Expr(new Begin(body));
                return Expr(new Lambda(params, body_expr));
            }
            case E_DEFINE: {
                if (stxs.size() < 3) {
                    throw RuntimeError("define requires at least 2 arguments");
                }
                // Check if it's function definition syntax: (define (name params...) body...)
                List *name_and_params = dynamic_cast<List*>(stxs[1].get());
                if (name_and_params) {
                    // Function definition shorthand
                    if (name_and_params->stxs.empty()) {
                        throw RuntimeError("define function name cannot be empty");
                    }
                    SymbolSyntax *name = dynamic_cast<SymbolSyntax*>(name_and_params->stxs[0].get());
                    if (!name) {
                        throw RuntimeError("define function name must be a symbol");
                    }
                    vector<string> params;
                    for (size_t i = 1; i < name_and_params->stxs.size(); i++) {
                        SymbolSyntax *param = dynamic_cast<SymbolSyntax*>(name_and_params->stxs[i].get());
                        if (!param) {
                            throw RuntimeError("define parameter must be a symbol");
                        }
                        params.push_back(param->s);
                    }
                    vector<Expr> body;
                    for (size_t i = 2; i < stxs.size(); i++) {
                        body.push_back(stxs[i]->parse(env));
                    }
                    Expr body_expr = body.size() == 1 ? body[0] : Expr(new Begin(body));
                    return Expr(new Define(name->s, Expr(new Lambda(params, body_expr))));
                } else {
                    // Variable definition: (define var value)
                    SymbolSyntax *var_name = dynamic_cast<SymbolSyntax*>(stxs[1].get());
                    if (!var_name) {
                        throw RuntimeError("define variable name must be a symbol");
                    }
                    if (primitives.count(var_name->s) || reserved_words.count(var_name->s)) {
                        throw RuntimeError("Cannot redefine reserved word or primitive: " + var_name->s);
                    }
                    vector<Expr> body;
                    for (size_t i = 2; i < stxs.size(); i++) {
                        body.push_back(stxs[i]->parse(env));
                    }
                    Expr value_expr = body.size() == 1 ? body[0] : Expr(new Begin(body));
                    return Expr(new Define(var_name->s, value_expr));
                }
            }
            case E_LET: {
                if (stxs.size() < 3) {
                    throw RuntimeError("let requires at least 2 arguments");
                }
                List *bindings_list = dynamic_cast<List*>(stxs[1].get());
                if (!bindings_list) {
                    throw RuntimeError("let bindings must be a list");
                }
                vector<pair<string, Expr>> bindings;
                for (auto &binding_stx : bindings_list->stxs) {
                    List *binding = dynamic_cast<List*>(binding_stx.get());
                    if (!binding || binding->stxs.size() != 2) {
                        throw RuntimeError("let binding must be a list of 2 elements");
                    }
                    SymbolSyntax *var = dynamic_cast<SymbolSyntax*>(binding->stxs[0].get());
                    if (!var) {
                        throw RuntimeError("let binding variable must be a symbol");
                    }
                    bindings.push_back(make_pair(var->s, binding->stxs[1]->parse(env)));
                }
                vector<Expr> body;
                for (size_t i = 2; i < stxs.size(); i++) {
                    body.push_back(stxs[i]->parse(env));
                }
                Expr body_expr = body.size() == 1 ? body[0] : Expr(new Begin(body));
                return Expr(new Let(bindings, body_expr));
            }
            case E_LETREC: {
                if (stxs.size() < 3) {
                    throw RuntimeError("letrec requires at least 2 arguments");
                }
                List *bindings_list = dynamic_cast<List*>(stxs[1].get());
                if (!bindings_list) {
                    throw RuntimeError("letrec bindings must be a list");
                }
                vector<pair<string, Expr>> bindings;
                for (auto &binding_stx : bindings_list->stxs) {
                    List *binding = dynamic_cast<List*>(binding_stx.get());
                    if (!binding || binding->stxs.size() != 2) {
                        throw RuntimeError("letrec binding must be a list of 2 elements");
                    }
                    SymbolSyntax *var = dynamic_cast<SymbolSyntax*>(binding->stxs[0].get());
                    if (!var) {
                        throw RuntimeError("letrec binding variable must be a symbol");
                    }
                    bindings.push_back(make_pair(var->s, binding->stxs[1]->parse(env)));
                }
                vector<Expr> body;
                for (size_t i = 2; i < stxs.size(); i++) {
                    body.push_back(stxs[i]->parse(env));
                }
                Expr body_expr = body.size() == 1 ? body[0] : Expr(new Begin(body));
                return Expr(new Letrec(bindings, body_expr));
            }
            case E_SET: {
                if (stxs.size() != 3) {
                    throw RuntimeError("set! requires exactly 2 arguments");
                }
                SymbolSyntax *var = dynamic_cast<SymbolSyntax*>(stxs[1].get());
                if (!var) {
                    throw RuntimeError("set! variable must be a symbol");
                }
                return Expr(new Set(var->s, stxs[2]->parse(env)));
            }
            case E_COND: {
                vector<vector<Expr>> clauses;
                for (size_t i = 1; i < stxs.size(); i++) {
                    List *clause = dynamic_cast<List*>(stxs[i].get());
                    if (!clause || clause->stxs.empty()) {
                        throw RuntimeError("cond clause must be a non-empty list");
                    }
                    vector<Expr> clause_exprs;
                    SymbolSyntax *else_sym = dynamic_cast<SymbolSyntax*>(clause->stxs[0].get());
                    if (else_sym && else_sym->s == "else") {
                        if (i != stxs.size() - 1) {
                            throw RuntimeError("else must be the last clause in cond");
                        }
                        clause_exprs.push_back(Expr(new True()));
                        for (size_t j = 1; j < clause->stxs.size(); j++) {
                            clause_exprs.push_back(clause->stxs[j]->parse(env));
                        }
                    } else {
                        for (auto &s : clause->stxs) {
                            clause_exprs.push_back(s->parse(env));
                        }
                    }
                    clauses.push_back(clause_exprs);
                }
                return Expr(new Cond(clauses));
            }
            default:
                throw RuntimeError("Unknown reserved word: " + op);
        }
    }
    
    if (primitives.count(op) != 0) {
        vector<Expr> parameters;
        for (size_t i = 1; i < stxs.size(); i++) {
            parameters.push_back(stxs[i]->parse(env));
        }
        
        ExprType op_type = primitives[op];
        if (op_type == E_PLUS) {
            if (parameters.size() == 2) {
                return Expr(new Plus(parameters[0], parameters[1])); 
            } else {
                return Expr(new PlusVar(parameters));
            }
        } else if (op_type == E_MINUS) {
            if (parameters.size() == 2) {
                return Expr(new Minus(parameters[0], parameters[1]));
            } else {
                return Expr(new MinusVar(parameters));
            }
        } else if (op_type == E_MUL) {
            if (parameters.size() == 2) {
                return Expr(new Mult(parameters[0], parameters[1]));
            } else {
                return Expr(new MultVar(parameters));
            }
        } else if (op_type == E_DIV) {
            if (parameters.size() == 2) {
                return Expr(new Div(parameters[0], parameters[1]));
            } else {
                return Expr(new DivVar(parameters));
            }
        } else if (op_type == E_MODULO) {
            if (parameters.size() != 2) {
                throw RuntimeError("Wrong number of arguments for modulo");
            }
            return Expr(new Modulo(parameters[0], parameters[1]));
        } else if (op_type == E_EXPT) {
            if (parameters.size() != 2) {
                throw RuntimeError("Wrong number of arguments for expt");
            }
            return Expr(new Expt(parameters[0], parameters[1]));
        } else if (op_type == E_LT) {
            if (parameters.size() == 2) {
                return Expr(new Less(parameters[0], parameters[1]));
            } else {
                return Expr(new LessVar(parameters));
            }
        } else if (op_type == E_LE) {
            if (parameters.size() == 2) {
                return Expr(new LessEq(parameters[0], parameters[1]));
            } else {
                return Expr(new LessEqVar(parameters));
            }
        } else if (op_type == E_EQ) {
            if (parameters.size() == 2) {
                return Expr(new Equal(parameters[0], parameters[1]));
            } else {
                return Expr(new EqualVar(parameters));
            }
        } else if (op_type == E_GE) {
            if (parameters.size() == 2) {
                return Expr(new GreaterEq(parameters[0], parameters[1]));
            } else {
                return Expr(new GreaterEqVar(parameters));
            }
        } else if (op_type == E_GT) {
            if (parameters.size() == 2) {
                return Expr(new Greater(parameters[0], parameters[1]));
            } else {
                return Expr(new GreaterVar(parameters));
            }
        } else if (op_type == E_CONS) {
            if (parameters.size() != 2) {
                throw RuntimeError("cons requires exactly 2 arguments");
            }
            return Expr(new Cons(parameters[0], parameters[1]));
        } else if (op_type == E_CAR) {
            if (parameters.size() != 1) {
                throw RuntimeError("car requires exactly 1 argument");
            }
            return Expr(new Car(parameters[0]));
        } else if (op_type == E_CDR) {
            if (parameters.size() != 1) {
                throw RuntimeError("cdr requires exactly 1 argument");
            }
            return Expr(new Cdr(parameters[0]));
        } else if (op_type == E_LIST) {
            return Expr(new ListFunc(parameters));
        } else if (op_type == E_LISTQ) {
            if (parameters.size() != 1) {
                throw RuntimeError("list? requires exactly 1 argument");
            }
            return Expr(new IsList(parameters[0]));
        } else if (op_type == E_SETCAR) {
            if (parameters.size() != 2) {
                throw RuntimeError("set-car! requires exactly 2 arguments");
            }
            return Expr(new SetCar(parameters[0], parameters[1]));
        } else if (op_type == E_SETCDR) {
            if (parameters.size() != 2) {
                throw RuntimeError("set-cdr! requires exactly 2 arguments");
            }
            return Expr(new SetCdr(parameters[0], parameters[1]));
        } else if (op_type == E_NOT) {
            if (parameters.size() != 1) {
                throw RuntimeError("not requires exactly 1 argument");
            }
            return Expr(new Not(parameters[0]));
        } else if (op_type == E_AND) {
            return Expr(new AndVar(parameters));
        } else if (op_type == E_OR) {
            return Expr(new OrVar(parameters));
        } else if (op_type == E_EQQ) {
            if (parameters.size() != 2) {
                throw RuntimeError("eq? requires exactly 2 arguments");
            }
            return Expr(new IsEq(parameters[0], parameters[1]));
        } else if (op_type == E_BOOLQ) {
            if (parameters.size() != 1) {
                throw RuntimeError("boolean? requires exactly 1 argument");
            }
            return Expr(new IsBoolean(parameters[0]));
        } else if (op_type == E_INTQ) {
            if (parameters.size() != 1) {
                throw RuntimeError("number? requires exactly 1 argument");
            }
            return Expr(new IsFixnum(parameters[0]));
        } else if (op_type == E_NULLQ) {
            if (parameters.size() != 1) {
                throw RuntimeError("null? requires exactly 1 argument");
            }
            return Expr(new IsNull(parameters[0]));
        } else if (op_type == E_PAIRQ) {
            if (parameters.size() != 1) {
                throw RuntimeError("pair? requires exactly 1 argument");
            }
            return Expr(new IsPair(parameters[0]));
        } else if (op_type == E_PROCQ) {
            if (parameters.size() != 1) {
                throw RuntimeError("procedure? requires exactly 1 argument");
            }
            return Expr(new IsProcedure(parameters[0]));
        } else if (op_type == E_SYMBOLQ) {
            if (parameters.size() != 1) {
                throw RuntimeError("symbol? requires exactly 1 argument");
            }
            return Expr(new IsSymbol(parameters[0]));
        } else if (op_type == E_STRINGQ) {
            if (parameters.size() != 1) {
                throw RuntimeError("string? requires exactly 1 argument");
            }
            return Expr(new IsString(parameters[0]));
        } else if (op_type == E_DISPLAY) {
            if (parameters.size() != 1) {
                throw RuntimeError("display requires exactly 1 argument");
            }
            return Expr(new Display(parameters[0]));
        } else if (op_type == E_VOID) {
            if (parameters.size() != 0) {
                throw RuntimeError("void requires exactly 0 arguments");
            }
            return Expr(new MakeVoid());
        } else if (op_type == E_EXIT) {
            if (parameters.size() != 0) {
                throw RuntimeError("exit requires exactly 0 arguments");
            }
            return Expr(new Exit());
        }
    }

    // Default: treat as function application (variables or anything else)
    Expr rator = stxs[0]->parse(env);
    vector<Expr> rands;
    for (size_t i = 1; i < stxs.size(); i++) {
        rands.push_back(stxs[i]->parse(env));
    }
    return Expr(new Apply(rator, rands));
}
