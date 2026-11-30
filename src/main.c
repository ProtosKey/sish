#include "system/path.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
  path_init();
  for (size_t i = 0; i < path_get()->count; i++)
    printf("%s\n", path_get()->paths[i]);
  path_free();
  return 0;
}
