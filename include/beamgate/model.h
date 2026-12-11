/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_MODEL_H
#define BEAMGATE_MODEL_H

#include <stddef.h>

#include "beamgate/conf.h"
#include "beamgate/types.h"

/* Simulated machine hardware. Two subsystems are commanded separately, as on
 * the real machines the lesson comes from: the slow positioning system
 * (turntable + bending magnets, takes ticks to move) and the fast beam
 * electronics (mode + energy set at beam-on). The physics oracle
 * (bg_hw_step) decides whether a beam was hazardous, independent of any
 * software check. Values come from config/model.conf. */

typedef struct {
    long turntable_ticks;     /* ticks for the turntable to reach a new position */
    long magnet_ticks;        /* ticks for the bending magnets to settle */
    long dose_rate_x;         /* dose units per tick, X mode, target in place */
    long dose_rate_e;         /* dose units per tick, electron mode */
    long dose_rate_no_target; /* dose units per tick, X-ray current without target */
    long overdose_margin;     /* dose above prescription the oracle tolerates */
} bg_model_cfg;

extern const bg_conf_key BG_MODEL_KEYS[];
extern const size_t BG_MODEL_NKEYS;

typedef struct {
    bg_tt tt, tt_target;
    long tt_ready; /* tick the turntable reaches tt_target */
    long magnet, magnet_target;
    long magnet_ready;
    int beam_on;
    bg_mode beam_mode;
    long beam_energy;
    long true_dose;   /* what the patient really received */
    long dose[2];     /* what the two dosimeter channels count */
    unsigned stalled; /* bit n set = channel n stopped counting */
    bg_hazard hazard; /* first hazard seen, latched */
    long hazard_tick;
} bg_hw;

typedef struct {
    bg_tt tt;
    long magnet;
    int moving;
    long dose[2];
} bg_readback;

bg_tt bg_mode_tt(bg_mode m);
void bg_hw_init(bg_hw *hw);
void bg_hw_position(bg_hw *hw, const bg_model_cfg *cfg, bg_mode mode, long energy, long tick);
void bg_hw_beam(bg_hw *hw, int on, bg_mode mode, long energy);
void bg_hw_stall(bg_hw *hw, int channel);
int bg_hw_moving(const bg_hw *hw, long tick);
void bg_hw_readback(const bg_hw *hw, long tick, bg_readback *rb);
/* Advance to `tick`: finish arrivals, deliver one tick of dose if the beam is
 * on, latch the first hazard. rx may be NULL (no overdose check). Returns the
 * latched hazard. */
bg_hazard bg_hw_step(bg_hw *hw, const bg_model_cfg *cfg, const bg_rx *rx, long tick);

#endif
