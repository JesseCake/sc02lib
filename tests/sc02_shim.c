/* Test shim: sc02.c with a tick-driven run loop, so a test can replay another chip's writes on exactly the
   filter-clock ticks they landed on.  Same loop body as render() in sc02.c. */
#include "../src/sc02.c"

#define SC02T_NOTSET 0xFFFFFFFFu

/* Run whole ticks until the tick count is T.  *first_req is set to the tick at which A/R was first seen asserted
   (at a tick boundary, after any due held writes landed), if it is still SC02T_NOTSET.  Returns outputs written. */
size_t sc02t_run_to_tick(sc02_t *cc, uint32_t T, float *out, uint32_t *first_req)
{
    chip_t *c = CHIP(cc);
    size_t nout = 0;
    while (c->tick < T) {
        if (c->apply_due)
            apply_pending(c);
        if (*first_req == SC02T_NOTSET && sc02_request(cc))
            *first_req = c->tick;
        tick_and_sample(c, out, (size_t)-1, &nout);
    }
    if (c->apply_due)
        apply_pending(c);
    if (*first_req == SC02T_NOTSET && sc02_request(cc))
        *first_req = c->tick;
    return nout;
}

/* the reference's ssi263_state() order (see its comment in ssi263.c): elapsed duration trans trans_target amp_cur clo
   g2 g5 phase pending_pulse noise_phase lfsr timer_done mode time, cur[6], latch[6], released early_req apply_due
   npending onto_silence, hold_ok hold_open last_real.  noise_phase and time are not kept here (NaN: skipped). */
int sc02t_state(const sc02_t *cc, double *o)
{
    const chip_t *c = CCHIP(cc);
    int n = 0, i;
    o[n++] = c->elapsed;  o[n++] = c->duration; o[n++] = c->trans; o[n++] = c->trans_target;
    o[n++] = c->amp_cur;  o[n++] = c->clo;      o[n++] = c->g2;    o[n++] = c->g5;
    o[n++] = c->phase;    o[n++] = c->pending_pulse; o[n++] = NAN; o[n++] = c->lfsr;
    o[n++] = c->timer_done; o[n++] = c->mode; o[n++] = NAN;
    for (i = 0; i < NFIELDS; i++) o[n++] = c->cur[i];
    for (i = 0; i < NFIELDS; i++) o[n++] = c->latch[i];
    o[n++] = c->released; o[n++] = c->early_req; o[n++] = c->apply_due; o[n++] = c->npending;
    o[n++] = c->onto_silence; o[n++] = c->hold_ok; o[n++] = c->hold_open; o[n++] = c->last_real;
    return n;
}

/* the pitch phase is the one accumulator whose float rounding drifts (about 1e-5 of a cycle in 0.3 s: inaudible,
   but it decorrelates a sample-for-sample comparison); the test resyncs it from the reference at each write */
void sc02t_set_phase(sc02_t *cc, double phase, double pending_pulse, double trans)
{
    chip_t *c = CHIP(cc);
    c->phase = (float)phase;
    c->pending_pulse = (float)pending_pulse;
    c->trans = (float)trans;     /* the pitch glide counter sits near 1000-4000: float steps of ~1e-4, ~0.1 cent */
}
