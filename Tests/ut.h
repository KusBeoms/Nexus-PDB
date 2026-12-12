#ifndef UT_H
#define UT_H

#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond);    \
      exit(1);                                                      \
    }                                                               \
  } while (0)

#endif
