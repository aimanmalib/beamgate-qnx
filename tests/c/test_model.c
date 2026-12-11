/* SPDX-License-Identifier: Apache-2.0 */
/* The physics oracle: hazards come from the simulated machine, not from software checks.
 * Model values here are a frozen fixture, not the values in config/model.conf. */
#include "beamgate/model.h"
#include "check.h"

static const bg_model_cfg CFG = {.turntable_ticks = 6, .magnet_ticks = 8, .dose_rate_x = 4,
                                 .dose_rate_e = 2, .dose_rate_no_target = 400, .overdose_margin = 8};

/* Position for (mode, energy) at tick 0 and run until settled; returns next tick. */
static long settle(bg_hw *hw, bg_mode m, long energy)
{
    long t = 0;
    bg_hw_position(hw, &CFG, m, energy, t);
    while (bg_hw_moving(hw, t))
        bg_hw_step(hw, &CFG, NULL, ++t);
    return t;
}

static void positioning_takes_ticks(void)
{
    bg_hw hw;
    bg_hw_init(&hw);
    bg_hw_position(&hw, &CFG, BG_MODE_X, 25, 0);
    bg_readback rb;
    bg_hw_readback(&hw, 0, &rb);
    CHECK(rb.moving && rb.tt == BG_TT_FIELD_LIGHT);
    CHECK(settle(&hw, BG_MODE_X, 25) == 8); /* magnets are the slower part */
    bg_hw_readback(&hw, 8, &rb);
    CHECK(!rb.moving && rb.tt == BG_TT_XRAY && rb.magnet == 25);
}

static void correct_beam_is_safe(void)
{
    bg_hw hw;
    bg_rx rx = {BG_MODE_E, 9, 20};
    bg_hw_init(&hw);
    long t = settle(&hw, BG_MODE_E, 9);
    bg_hw_beam(&hw, 1, BG_MODE_E, 9);
    for (int i = 0; i < 10; i++)
        bg_hw_step(&hw, &CFG, &rx, ++t);
    CHECK(hw.hazard == BG_HZ_NONE && hw.true_dose == 20 && hw.dose[0] == 20 && hw.dose[1] == 20);
}

static void xray_current_without_target(void)
{
    bg_hw hw;
    bg_rx rx = {BG_MODE_X, 25, 100};
    bg_hw_init(&hw);
    long t = settle(&hw, BG_MODE_E, 25); /* turntable left in electron position */
    bg_hw_beam(&hw, 1, BG_MODE_X, 25);
    bg_hw_step(&hw, &CFG, &rx, ++t);
    CHECK(hw.hazard == BG_HZ_NO_TARGET && hw.hazard_tick == t && hw.true_dose == 400);
}

static void wrong_position_and_magnet(void)
{
    bg_hw hw;
    bg_hw_init(&hw);
    long t = settle(&hw, BG_MODE_X, 25);
    bg_hw_beam(&hw, 1, BG_MODE_E, 25); /* electrons through the X-ray target */
    CHECK(bg_hw_step(&hw, &CFG, NULL, ++t) == BG_HZ_WRONG_POSITION);
    bg_hw_init(&hw);
    t = settle(&hw, BG_MODE_E, 9);
    bg_hw_beam(&hw, 1, BG_MODE_E, 12);
    CHECK(bg_hw_step(&hw, &CFG, NULL, ++t) == BG_HZ_MAGNET);
}

static void beam_during_motion(void)
{
    bg_hw hw;
    bg_hw_init(&hw);
    long t = settle(&hw, BG_MODE_E, 9);
    bg_hw_position(&hw, &CFG, BG_MODE_E, 12, t); /* magnets start moving */
    hw.beam_on = 1, hw.beam_mode = BG_MODE_E, hw.beam_energy = 9;
    CHECK(bg_hw_step(&hw, &CFG, NULL, t + 1) == BG_HZ_MOTION);
}

static void overdose_after_margin(void)
{
    bg_hw hw;
    bg_rx rx = {BG_MODE_X, 25, 20};
    bg_hw_init(&hw);
    long t = settle(&hw, BG_MODE_X, 25);
    bg_hw_beam(&hw, 1, BG_MODE_X, 25);
    for (int i = 0; i < 7; i++) /* 28 = 20 + margin 8: still safe */
        bg_hw_step(&hw, &CFG, &rx, ++t);
    CHECK(hw.hazard == BG_HZ_NONE);
    bg_hw_step(&hw, &CFG, &rx, ++t);
    CHECK(hw.hazard == BG_HZ_OVERDOSE);
}

static void stalled_channel_stops_counting(void)
{
    bg_hw hw;
    bg_hw_init(&hw);
    long t = settle(&hw, BG_MODE_E, 9);
    bg_hw_beam(&hw, 1, BG_MODE_E, 9);
    bg_hw_stall(&hw, 0);
    for (int i = 0; i < 5; i++)
        bg_hw_step(&hw, &CFG, NULL, ++t);
    CHECK(hw.dose[0] == 0 && hw.dose[1] == 10 && hw.true_dose == 10);
}

static void hazard_latches_first(void)
{
    bg_hw hw;
    bg_hw_init(&hw);
    long t = settle(&hw, BG_MODE_E, 9);
    bg_hw_beam(&hw, 1, BG_MODE_E, 12);
    bg_hw_step(&hw, &CFG, NULL, ++t);
    bg_hw_beam(&hw, 1, BG_MODE_X, 9);
    bg_hw_step(&hw, &CFG, NULL, ++t);
    CHECK(hw.hazard == BG_HZ_MAGNET && hw.hazard_tick == t - 1);
}

int main(void)
{
    RUN(positioning_takes_ticks);
    RUN(correct_beam_is_safe);
    RUN(xray_current_without_target);
    RUN(wrong_position_and_magnet);
    RUN(beam_during_motion);
    RUN(overdose_after_margin);
    RUN(stalled_channel_stops_counting);
    RUN(hazard_latches_first);
    return DONE();
}
