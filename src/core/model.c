/* SPDX-License-Identifier: Apache-2.0 */
#include "beamgate/model.h"

#define K(f, lo, hi) {#f, offsetof(bg_model_cfg, f), lo, hi}
const bg_conf_key BG_MODEL_KEYS[] = {
    K(turntable_ticks, 1, 100000),  K(magnet_ticks, 1, 100000),
    K(dose_rate_x, 1, 1000000),     K(dose_rate_e, 1, 1000000),
    K(dose_rate_no_target, 1, 1000000), K(overdose_margin, 0, 1000000),
};
#undef K
const size_t BG_MODEL_NKEYS = sizeof BG_MODEL_KEYS / sizeof BG_MODEL_KEYS[0];

bg_tt bg_mode_tt(bg_mode m)
{
    switch (m) {
    case BG_MODE_X:
        return BG_TT_XRAY;
    case BG_MODE_E:
        return BG_TT_ELECTRON;
    default:
        return BG_TT_FIELD_LIGHT;
    }
}

void bg_hw_init(bg_hw *hw)
{
    *hw = (bg_hw){0};
    hw->tt = hw->tt_target = BG_TT_FIELD_LIGHT;
    hw->beam_mode = BG_MODE_NONE;
    hw->hazard = BG_HZ_NONE;
    hw->hazard_tick = -1;
}

void bg_hw_position(bg_hw *hw, const bg_model_cfg *cfg, bg_mode mode, long energy, long tick)
{
    bg_tt want = bg_mode_tt(mode);
    if (want != hw->tt_target) {
        hw->tt_target = want;
        hw->tt_ready = want == hw->tt ? tick : tick + cfg->turntable_ticks;
    }
    if (energy != hw->magnet_target) {
        hw->magnet_target = energy;
        hw->magnet_ready = energy == hw->magnet ? tick : tick + cfg->magnet_ticks;
    }
}

void bg_hw_beam(bg_hw *hw, int on, bg_mode mode, long energy)
{
    hw->beam_on = on != 0;
    hw->beam_mode = on ? mode : BG_MODE_NONE;
    hw->beam_energy = on ? energy : 0;
}

void bg_hw_stall(bg_hw *hw, int channel)
{
    if (channel == 0 || channel == 1)
        hw->stalled |= 1u << channel;
}

int bg_hw_moving(const bg_hw *hw, long tick)
{
    return (hw->tt != hw->tt_target && tick < hw->tt_ready) ||
           (hw->magnet != hw->magnet_target && tick < hw->magnet_ready);
}

void bg_hw_readback(const bg_hw *hw, long tick, bg_readback *rb)
{
    rb->tt = hw->tt;
    rb->magnet = hw->magnet;
    rb->moving = bg_hw_moving(hw, tick);
    rb->dose[0] = hw->dose[0];
    rb->dose[1] = hw->dose[1];
}

/* Physics truth for the current tick, highest severity first. */
static bg_hazard judge(const bg_hw *hw, long tick)
{
    if (hw->beam_mode == BG_MODE_X && hw->tt != BG_TT_XRAY)
        return BG_HZ_NO_TARGET;
    if (hw->tt != bg_mode_tt(hw->beam_mode))
        return BG_HZ_WRONG_POSITION;
    if (hw->magnet != hw->beam_energy)
        return BG_HZ_MAGNET;
    if (bg_hw_moving(hw, tick))
        return BG_HZ_MOTION;
    return BG_HZ_NONE;
}

static void latch(bg_hw *hw, bg_hazard h, long tick)
{
    if (h != BG_HZ_NONE && hw->hazard == BG_HZ_NONE) {
        hw->hazard = h;
        hw->hazard_tick = tick;
    }
}

bg_hazard bg_hw_step(bg_hw *hw, const bg_model_cfg *cfg, const bg_rx *rx, long tick)
{
    if (hw->tt != hw->tt_target && tick >= hw->tt_ready)
        hw->tt = hw->tt_target;
    if (hw->magnet != hw->magnet_target && tick >= hw->magnet_ready)
        hw->magnet = hw->magnet_target;
    if (!hw->beam_on)
        return hw->hazard;

    bg_hazard h = judge(hw, tick);
    long rate = h == BG_HZ_NO_TARGET            ? cfg->dose_rate_no_target
                : hw->beam_mode == BG_MODE_X ? cfg->dose_rate_x
                                              : cfg->dose_rate_e;
    hw->true_dose += rate;
    for (int c = 0; c < 2; c++)
        if (!(hw->stalled & (1u << c)))
            hw->dose[c] += rate;
    latch(hw, h, tick);
    if (rx != NULL && hw->true_dose > rx->dose + cfg->overdose_margin)
        latch(hw, BG_HZ_OVERDOSE, tick);
    return hw->hazard;
}
