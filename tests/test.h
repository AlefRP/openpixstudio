/* Mini-framework de testes: sem dependências, só macros. */
#ifndef PX_TEST_H
#define PX_TEST_H

#include <math.h>
#include <stdio.h>

extern int g_checks;
extern int g_failures;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        g_checks++;                                                                    \
        if (!(cond)) {                                                                 \
            g_failures++;                                                              \
            fprintf(stderr, "  FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
        }                                                                              \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                          \
    do {                                                                               \
        double _a = (double)(a), _b = (double)(b);                                     \
        g_checks++;                                                                    \
        if (fabs(_a - _b) > (eps)) {                                                   \
            g_failures++;                                                              \
            fprintf(stderr, "  FALHOU %s:%d: %s = %g, esperado %g\n", __FILE__,        \
                    __LINE__, #a, _a, _b);                                             \
        }                                                                              \
    } while (0)

typedef void (*TestFn)(void);
typedef struct TestCase {
    const char *name;
    TestFn fn;
} TestCase;

void run_core_tests(void);
void run_io_tests(void);
void run_editor_tests(void);
void run_test(const char *name, TestFn fn);

#endif
