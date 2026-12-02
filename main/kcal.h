// Energy calculations (plain C, unit tested on the PC: tools/test_kcal.c). Same formulas as the web app.
#pragma once
#include <stdint.h>

// kcal*10 of a meal: grams*10 eaten per bowl, food energy in kcal per 100 g * 10 per bowl (0 = unknown)
int32_t kcal_meal10(int32_t l10, int32_t r10, uint16_t kl10, uint16_t kr10);
// Daily energy need in kcal: resting energy 70 * kg^0.75 (NRC 2006) times factor_pct / 100; 0 if the weight is unknown
uint32_t kcal_goal(uint16_t weight_g, uint8_t factor_pct);
