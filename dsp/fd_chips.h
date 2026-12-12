/* Block runners for the 909 voice models (fd_chips.c). */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include "nh/bd909.h"
#include "nh/cb909.h"
#include "nh/clap909.h"
#include "nh/cym909.h"
#include "nh/hh909.h"
#include "nh/metal909.h"
#include "nh/rs909.h"
#include "nh/sd909.h"
#include "nh/tom909.h"

#ifdef __cplusplus
#define FD_RESTRICT __restrict
#else
#define FD_RESTRICT restrict
#endif

void chip_bd_run(BD909 *FD_RESTRICT v, float *FD_RESTRICT out, int n, float gain);
void chip_sd_run(SD909 *FD_RESTRICT v, float *FD_RESTRICT out, int n, float gain);
void chip_hh_run(MetalBank *FD_RESTRICT m, HH909 *FD_RESTRICT v, float *FD_RESTRICT out, int n, float gain);
void chip_cym_run(MetalBank *FD_RESTRICT m, CYM909 *FD_RESTRICT v, float *FD_RESTRICT out, int n, float gain);
void chip_cb_run(MetalBank *FD_RESTRICT m, CB909 *FD_RESTRICT v, float *FD_RESTRICT out, int n, float gain);
void chip_clap_run(CLAP909 *FD_RESTRICT v, float *FD_RESTRICT out, int n, float gain);
void chip_rim_run(RS909 *FD_RESTRICT v, float *FD_RESTRICT out, int n, float gain);
void chip_tom_run(TOM909 *FD_RESTRICT v, float *FD_RESTRICT out, int n, float gain);

#ifdef __cplusplus
}
#endif
