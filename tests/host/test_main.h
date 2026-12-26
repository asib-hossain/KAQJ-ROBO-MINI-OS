// ============================================================
// test_main.h — shared declarations for host tests
// ============================================================
#pragma once

#include <stdio.h>
#include <string.h>

void report(const char* file, int line, const char* expr, bool ok);

#define CHECK(expr) report(__FILE__, __LINE__, #expr, (expr))
