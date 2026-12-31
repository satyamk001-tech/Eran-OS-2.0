#include "eran_native.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef M_E
#define M_E 2.71828182845904523536
#endif

typedef struct {
    const char *p;
    char *err;
    size_t err_cap;
    int depth;
} calc_parser_t;

static void set_err(calc_parser_t *ps, const char *msg) {
    if (ps->err && ps->err_cap > 0 && ps->err[0] == '\0') {
        snprintf(ps->err, ps->err_cap, "%s", msg);
    }
}

static void skip_ws(calc_parser_t *ps) {
    while (*ps->p && isspace((unsigned char)*ps->p)) {
        ps->p++;
    }
}

/* Match operator including UTF-8 × (\xC3\x97) and ÷ (\xC3\xB7). */
static char peek_op(calc_parser_t *ps, size_t *adv) {
    skip_ws(ps);
    const unsigned char *u = (const unsigned char *)ps->p;
    if (u[0] == 0xC3 && u[1] == 0x97) {
        *adv = 2;
        return '*';
    }
    if (u[0] == 0xC3 && u[1] == 0xB7) {
        *adv = 2;
        return '/';
    }
    if (u[0] == '*' && u[1] == '*') {
        *adv = 2;
        return '^';
    }
    *adv = 1;
    return (char)u[0];
}

static double parse_expr(calc_parser_t *ps);

static double parse_unary(calc_parser_t *ps);

static double parse_primary(calc_parser_t *ps) {
    skip_ws(ps);
    if (ps->depth > 128) {
        set_err(ps, "Expression nested too deeply");
        return 0.0;
    }
    if (*ps->p == '(') {
        ps->p++;
        ps->depth++;
        double v = parse_expr(ps);
        ps->depth--;
        skip_ws(ps);
        if (*ps->p != ')') {
            set_err(ps, "Missing closing parenthesis");
            return 0.0;
        }
        ps->p++;
        return v;
    }
    if (isdigit((unsigned char)*ps->p) || *ps->p == '.') {
        errno = 0;
        char *end = NULL;
        double v = strtod(ps->p, &end);
        if (end == ps->p || errno == ERANGE || !isfinite(v)) {
            set_err(ps, "Invalid number");
            return 0.0;
        }
        ps->p = end;
        return v;
    }
    if (isalpha((unsigned char)*ps->p) || *ps->p == '_') {
        const char *start = ps->p;
        while (isalnum((unsigned char)*ps->p) || *ps->p == '_') {
            ps->p++;
        }
        size_t len = (size_t)(ps->p - start);
        char name[32];
        if (len >= sizeof(name)) {
            set_err(ps, "Unsupported identifier");
            return 0.0;
        }
        memcpy(name, start, len);
        name[len] = '\0';

        skip_ws(ps);
        if (*ps->p == '(') {
            ps->p++;
            ps->depth++;
            double arg = parse_expr(ps);
            ps->depth--;
            skip_ws(ps);
            if (*ps->p != ')') {
                set_err(ps, "Missing closing parenthesis");
                return 0.0;
            }
            ps->p++;
            if (ps->err && ps->err[0] != '\0') return 0.0;

            if (strcmp(name, "sqrt") == 0) {
                if (arg < 0.0) { set_err(ps, "sqrt domain error"); return 0.0; }
                return sqrt(arg);
            }
            if (strcmp(name, "sin") == 0) return sin(arg * M_PI / 180.0);
            if (strcmp(name, "cos") == 0) return cos(arg * M_PI / 180.0);
            if (strcmp(name, "tan") == 0) return tan(arg * M_PI / 180.0);
            if (strcmp(name, "log") == 0) {
                if (arg <= 0.0) { set_err(ps, "log domain error"); return 0.0; }
                return log10(arg);
            }
            if (strcmp(name, "ln") == 0) {
                if (arg <= 0.0) { set_err(ps, "ln domain error"); return 0.0; }
                return log(arg);
            }
            if (strcmp(name, "abs") == 0) return fabs(arg);
            set_err(ps, "Unsupported function");
            return 0.0;
        }

        if (strcmp(name, "pi") == 0) return M_PI;
        if (strcmp(name, "e") == 0) return M_E;
        set_err(ps, "Unsupported symbol");
        return 0.0;
    }

    set_err(ps, "Unexpected token");
    return 0.0;
}

static double parse_power(calc_parser_t *ps) {
    double base = parse_primary(ps);
    if (ps->err && ps->err[0] != '\0') return 0.0;
    size_t adv = 0;
    if (peek_op(ps, &adv) == '^') {
        ps->p += adv;
        double exp_v = parse_unary(ps);
        if (ps->err && ps->err[0] != '\0') return 0.0;
        double res = pow(base, exp_v);
        if (!isfinite(res)) {
            set_err(ps, "Math overflow or domain error");
            return 0.0;
        }
        return res;
    }
    return base;
}

static double parse_unary(calc_parser_t *ps) {
    skip_ws(ps);
    if (*ps->p == '+') {
        ps->p++;
        return parse_unary(ps);
    }
    if (*ps->p == '-') {
        ps->p++;
        return -parse_unary(ps);
    }
    return parse_power(ps);
}

static double parse_term(calc_parser_t *ps) {
    double lhs = parse_unary(ps);
    if (ps->err && ps->err[0] != '\0') return 0.0;
    for (;;) {
        size_t adv = 0;
        char op = peek_op(ps, &adv);
        if (op != '*' && op != '/' && op != '%') break;
        ps->p += adv;
        double rhs = parse_unary(ps);
        if (ps->err && ps->err[0] != '\0') return 0.0;
        if (op == '*') {
            lhs *= rhs;
        } else if (op == '/') {
            if (rhs == 0.0) { set_err(ps, "Division by zero"); return 0.0; }
            lhs /= rhs;
        } else {
            if (rhs == 0.0) { set_err(ps, "Modulo by zero"); return 0.0; }
            lhs = fmod(lhs, rhs);
        }
        if (!isfinite(lhs)) {
            set_err(ps, "Math result out of range");
            return 0.0;
        }
    }
    return lhs;
}

static double parse_expr(calc_parser_t *ps) {
    double lhs = parse_term(ps);
    if (ps->err && ps->err[0] != '\0') return 0.0;
    for (;;) {
        size_t adv = 0;
        char op = peek_op(ps, &adv);
        if (op != '+' && op != '-') break;
        ps->p += adv;
        double rhs = parse_term(ps);
        if (ps->err && ps->err[0] != '\0') return 0.0;
        lhs = (op == '+') ? (lhs + rhs) : (lhs - rhs);
        if (!isfinite(lhs)) {
            set_err(ps, "Math result out of range");
            return 0.0;
        }
    }
    return lhs;
}

int eran_calc_eval(const char *expr, double *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!out) return -1;
    if (!expr) {
        *out = 0.0;
        return 0;
    }
    calc_parser_t ps = { expr, err, err_cap, 0 };
    skip_ws(&ps);
    if (*ps.p == '\0') {
        *out = 0.0;
        return 0;
    }
    double val = parse_expr(&ps);
    if (ps.err && ps.err[0] != '\0') return -1;
    skip_ws(&ps);
    if (*ps.p != '\0') {
        set_err(&ps, "Unexpected trailing input");
        return -1;
    }
    if (!isfinite(val)) {
        set_err(&ps, "Non-finite result");
        return -1;
    }
    *out = val;
    return 0;
}
