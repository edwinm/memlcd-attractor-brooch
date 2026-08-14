#include "fasttrig.h"

#include <math.h>

float TRIG_SIN[TRIG_LUT_N + 1];

void fasttrig_init() {
  for (int i = 0; i <= TRIG_LUT_N; i++) {
    TRIG_SIN[i] = sinf(i * (2.0f * (float)M_PI / (float)TRIG_LUT_N));
  }
}
