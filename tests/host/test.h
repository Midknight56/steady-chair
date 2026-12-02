#ifndef CHAIR_TEST_H
#define CHAIR_TEST_H
#include <stdio.h>

static unsigned checks, failures;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
        ++failures; \
    } \
} while (0)

static int result(void)
{
    printf("%u checks, %u failures\n", checks, failures);
    return failures != 0;
}
#endif
