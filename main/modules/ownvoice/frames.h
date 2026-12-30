/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "voice.h"
/* 1 = group header, 2 = termination, 0 = voice. Air-order dibits. */
void voice_dmr(uint8_t out[132],const struct voice_config *cfg,unsigned kind,unsigned part,const uint8_t audio[27]);
/* FI 0 = header, 1 = V/D2, 2 = termination. */
void voice_ysf(uint8_t out[480],const struct voice_config *cfg,unsigned fi,unsigned fn,const uint8_t audio[245]);
