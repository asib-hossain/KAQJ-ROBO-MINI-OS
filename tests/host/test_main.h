// ============================================================
// test_main.h — shared declarations for host tests
// ============================================================
#pragma once

#include <math.h>
#include <stdio.h>
#include <string.h>

void report(const char* file, int line, const char* expr, bool ok);

#define CHECK(expr) report(__FILE__, __LINE__, #expr, (expr))

// Float comparison with an absolute tolerance (e.g. angle math tests).
#define CHECK_NEAR(actual, expected, eps)                            \
  report(__FILE__, __LINE__, #actual " ~ " #expected,                \
         fabsf((float)((actual) - (expected))) <= (float)(eps))
