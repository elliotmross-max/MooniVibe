/* moonivibe.c -- MooniVibe DSP engine.
 *
 * A stereo phase shifter in the UniVibe tradition: four cascaded first-order
 * all-pass sections whose poles are swept by a lamp shining on photoresistors,
 * with the notches produced by summing the phase-shifted path with dry.
 *
 * ===========================================================================
 * THE ALL-PASS COEFFICIENT. GET THIS RIGHT OR NOTHING WORKS.
 *
 * For   H(z) = (-g + z^-1) / (1 - g*z^-1)
 * the phase shift is -90 degrees at the frequency given by
 *
 *     g = (1 - tan(w/2)) / (1 + tan(w/2)),      w = 2*pi*f/fs
 *
 * This equals (1 - sin(w)) / cos(w), but use the tan form: the other one is
 * 0/0 at fs/4, and a guard against dividing by its negative cosine sent every
 * pole above about 11 kHz down to a few Hz.
 *
 * Earlier revisions used g = tan(pi*f/fs), which is the bilinear mapping for
 * a first-order LOWPASS. That gives about 9 degrees at f instead of 90, so a
 * four-stage cascade rotated ~19 degrees in total where a phase shifter needs
 * several hundred. With that little rotation NO NOTCHES FORM, the effect has
 * nothing to do, and every control that acts through the cascade -- mix,
 * stages, LFO shape, vibrato, lamp, intensity, spread, mismatch, capacitor --
 * is inaudible. Only the drive knob (which scales the signal outside the
 * cascade) and the diode stage (after the sum) could be heard.
 *
 * Verified: g = 0.8668 at 1 kHz gives exactly -90.0 degrees.
 * ===========================================================================
 *
 * WHY THE STAGES DO NOT MOVE TOGETHER
 *   A real UniVibe has one lamp and four photocells that are NOT matched to
 *   each other. Each cell has its own dark resistance and its own response
 *   time, so the four stages drift RELATIVE to one another as the lamp
 *   pulses. That mismatch, accumulated through the cascade, is the wonky
 *   double-pulse character that separates a UniVibe from a clean phaser.
 *
 *   So each stage carries its own lag state, its own rise/fall constants and
 *   its own resting pole offset, all fixed at init from a seed so a patch is
 *   reproducible.
 *
 * THE STAGE POLES ARE STAGGERED
 *   The schematic's four phase capacitors are 470p, 4n7, 15n and 220n -- a
 *   ~470x spread in deliberately uneven steps. The DAFx2019 grey-box paper
 *   calls this out: "staggered or spread notches unlike other phasers which
 *   tend to use matched pairs". The stagger is preserved here as a set of
 *   pole frequencies spread unevenly across the band.
 */

#define _GNU_SOURCE 1

#include "moonivibe.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---------------------------------------------------------------------------
 * Component tables
 * ------------------------------------------------------------------------ */

/* Capacitor selector. Each entry scales the whole set of stage poles, so
 * turning the knob moves all four notches together -- the three variants are
 * plausible part substitutions around the schematic's stock value. */
const double MV_CAP_FARADS[MV_CAP_COUNT] = {
    220.0e-9,   /* Stock  -- the schematic's largest phase cap */
    100.0e-9,   /* Dark   -- larger caps, notches lower        */
    47.0e-9,    /* Mid    -- smaller caps, notches higher      */
    22.0e-9     /* Bright -- smallest set, notches well up     */
};

const char *MV_CAP_LABELS[MV_CAP_COUNT] = {
    "Stock 220n", "Dark 100n", "Mid 47n", "Bright 22n"
};

/* Lamp matching grades. `spread` is how far the four cells differ from each
 * other; `shape` bends the response curve away from linear.
 *
 * Matched is deliberately the boring one -- it is what a modern clone does,
 * and having it available makes the other three legible by comparison. */
const mv_lamp_t MV_LAMPS[MV_LAMP_COUNT] = {
    { 0.22, 0.11, 0.00, 0.0, "Matched" },
    { 0.22, 0.11, 0.18, 0.8, "Stock  " },
    { 0.24, 0.09, 0.40, 1.6, "Wide   " },
    { 0.16, 0.06, 0.62, 2.2, "Drift  " }
};

/* Input resistor feeding the phase network. Smaller == hotter. */
const double MV_DRIVE_OHMS[MV_DRIVE_COUNT] = {
    100.0e3, 47.0e3, 22.0e3, 10.0e3
};

const char *MV_DRIVE_LABELS[MV_DRIVE_COUNT] = {
    "Clean 100k", "Stock 47k ", "Hot 22k   ", "Slam 10k  "
};

/* Output diodes. asym != 0 gives a different curve per polarity, which is
 * what puts even-order harmonics in the germanium setting. */
const mv_diode_t MV_DIODES[MV_DIODE_COUNT] = {
    { 4.0, 4.0, 0.00, "None      " },   /* transparent down to full scale */
    { 0.7, 1.6, 0.00, "Silicon   " },
    { 0.5, 3.2, 0.35, "Germanium " },   /* soft, asymmetric -> even harmonics */
    { 0.9, 0.5, 0.00, "LED       " }
};

/* ---------------------------------------------------------------------------
 * Stage poles.
 *
 * These are the frequencies at which each stage rotates 90 degrees. They are
 * staggered unevenly, mirroring the schematic's 470p/4n7/15n/220n capacitor
 * spread -- a tidy progression would give the tidy pair of notches a normal
 * phaser has, which is not the sound this is meant to make.
 *
 * STOCK_POLES is the resting set; the lamp sweeps each one across LAMP_SWEEP
 * times its resting frequency.
 * ------------------------------------------------------------------------ */

static const double STOCK_POLES[MV_STAGES_MAX] = {
    220.0, 600.0, 1200.0, 3000.0,    /* uneven on purpose */
    6800.0, 14000.0                  /* 6-stage option continues the spread */
};

#define MV_LAMP_SWEEP 4.0    /* pole travels over this ratio as the lamp moves */

/* ---------------------------------------------------------------------------
 * The all-pass coefficient. THIS IS THE FUNCTION THAT MATTERS.
 *
 * -90 degrees of phase shift at f_pole, for every f_pole below Nyquist. A pole
 * pushed above Nyquist (a small capacitor with a bright lamp) is held just
 * under it, where the stage barely turns the audible band at all.
 * ------------------------------------------------------------------------ */

static double pole_to_g(double f_pole, double fs)
{
    double w = 2.0 * M_PI * f_pole / fs;

    if (w > 0.98 * M_PI) w = 0.98 * M_PI;
    if (w < 1.0e-6) w = 1.0e-6;

    double t = tan(0.5 * w);
    return (1.0 - t) / (1.0 + t);
}

/* Pole frequency for one stage, given the lamp position 0..1. */
static double stage_pole(int stage, double lamp_pos)
{
    int i = stage < 0 ? 0 : (stage >= MV_STAGES_MAX ? MV_STAGES_MAX - 1 : stage);
    /* lamp_pos 0 = dark (low pole), 1 = bright (high pole) */
    double ratio = 1.0 + (MV_LAMP_SWEEP - 1.0) * lamp_pos;
    return STOCK_POLES[i] * ratio;
}

double moonivibe_pole_hz(const moonivibe_t *uv, int stage)
{
    if (!uv || stage < 0 || stage >= uv->stages) return 0.0;
    return STOCK_POLES[stage < MV_STAGES_MAX ? stage : MV_STAGES_MAX - 1];
}

/* ---------------------------------------------------------------------------
 * Photocell mismatch -- deterministic, so a patch sounds the same every load
 * but irregular enough to break the grid.
 * ------------------------------------------------------------------------ */

/* Integer hash. No libc rand(), so the sequence is identical on every platform
 * and cannot be perturbed by anything else seeding the C RNG. */
static unsigned mv_hash(unsigned x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

/* Stage 0 is the reference cell (multiplier 1.0); the others deviate around
 * it, which is how a real unit behaves -- you match three cells to one, and
 * the reference is whatever it is. */
static void rebuild_mismatch(moonivibe_t *uv)
{
    const double spread = MV_LAMPS[uv->lamp_sel].spread * uv->mismatch;

    uv->rise_mul[0] = 1.0;
    uv->fall_mul[0] = 1.0;
    uv->pole_mul[0] = 1.0;

    /* All six cells, whatever Stages says: the last two keep running so the
     * switch can cross-fade to them. */
    for (int s = 1; s < MV_STAGES_MAX; s++) {
        unsigned h1 = mv_hash(uv->seed + (unsigned)s * 2654435761u);
        unsigned h2 = mv_hash(uv->seed + (unsigned)s * 40503u + 12345u);
        unsigned h3 = mv_hash(uv->seed + (unsigned)s * 2246822519u + 777u);

        /* Map to -1..1, then scale by spread. The three properties deviate
         * INDEPENDENTLY: a cell slow to darken is not necessarily slow to
         * light, nor off-centre in its resting resistance. */
        double d1 = ((double)(h1 & 0xffffu) / 32767.5) - 1.0;
        double d2 = ((double)(h2 & 0xffffu) / 32767.5) - 1.0;
        double d3 = ((double)(h3 & 0xffffu) / 32767.5) - 1.0;

        uv->rise_mul[s] = 1.0 + d1 * spread;
        uv->fall_mul[s] = 1.0 + d2 * spread * 1.35;    /* fall deviates more */
        uv->pole_mul[s] = 1.0 + d3 * spread * 0.55;    /* resting resistance */

        if (uv->rise_mul[s] < 0.05) uv->rise_mul[s] = 0.05;
        if (uv->fall_mul[s] < 0.05) uv->fall_mul[s] = 0.05;
        if (uv->pole_mul[s] < 0.50) uv->pole_mul[s] = 0.50;
        if (uv->pole_mul[s] > 1.60) uv->pole_mul[s] = 1.60;
    }
}

double moonivibe_stage_rise_mul(const moonivibe_t *uv, int stage)
{
    if (!uv || stage < 0 || stage >= MV_STAGES_MAX) return 1.0;
    return uv->rise_mul[stage];
}

void moonivibe_set_seed(moonivibe_t *uv, unsigned seed)
{
    if (!uv) return;
    uv->seed = seed;
    rebuild_mismatch(uv);
    uv->dirty = 1;
}

/* ---------------------------------------------------------------------------
 * Init and component setters
 * ------------------------------------------------------------------------ */

int moonivibe_init(moonivibe_t *uv, double sample_rate)
{
    if (!uv || sample_rate < 8000.0) return -1;

    memset(uv, 0, sizeof(*uv));
    uv->sample_rate = sample_rate;

    /* Defaults: the classic voicing, with a real unit's mismatch. */
    uv->cap_sel   = 0;      /* Stock      */
    uv->lamp_sel  = 1;      /* Stock      */
    uv->drive_sel = 1;      /* Stock 47k  */
    uv->diode_sel = 0;      /* None       */
    uv->mode      = MV_MODE_CHORUS;
    uv->stages    = 4;
    uv->lfo_shape = MV_SHAPE_SINE;
    uv->speed     = 0.6;
    uv->lamp_lfo  = 0.17;   /* slow, and deliberately NOT a multiple of speed */
    uv->lamp_bias = 0.5;    /* centred resting brightness */
    uv->intensity = 0.65;
    uv->spread    = 0.25;
    uv->mismatch  = 1.0;
    uv->mix       = 0.75;   /* matches the manifest default */
    uv->output    = 0.7;
    uv->seed      = 0x5eed1234u;

    uv->lfo_phase[0] = 0.0;
    uv->lfo_phase[1] = 0.0;
    uv->lamp_phase  = 0.0;

    /* Must run first: pole_mul feeds the coefficient seeding below. */
    rebuild_mismatch(uv);

    /* SEED EVERY STAGE COEFFICIENT. memset() left them at zero, and the render
     * loop only walks g TOWARD a target -- so a fresh instance ran with g = 0,
     * which turns the all-pass into a one-sample delay and makes wet*x + dry*in
     * collapse to in for every value of mix.
     *
     * Start each stage at its own resting pole, which is where the lamp would
     * have it sitting with the lamp at its midpoint. */
    for (int ch = 0; ch < MV_CHANNELS; ch++) {
        for (int s = 0; s < MV_STAGES_MAX; s++) {
            double pole = stage_pole(s, 0.5) * uv->pole_mul[s];
            uv->g[ch][s] = pole_to_g(pole, uv->sample_rate);
        }
    }

    uv->dirty = 1;
    return 0;
}

static int clamp_index(int v, int n)
{
    if (v < 0) return 0;
    if (v >= n) return n - 1;
    return v;
}

void moonivibe_set_cap(moonivibe_t *uv, int sel)
{
    if (!uv) return;
    uv->cap_sel = clamp_index(sel, MV_CAP_COUNT);
    uv->dirty = 1;
}

void moonivibe_set_lamp(moonivibe_t *uv, int sel)
{
    if (!uv) return;
    uv->lamp_sel = clamp_index(sel, MV_LAMP_COUNT);
    rebuild_mismatch(uv);        /* the grade changes the cell mismatch */
    uv->dirty = 1;
}

void moonivibe_set_drive(moonivibe_t *uv, int sel)
{
    if (!uv) return;
    uv->drive_sel = clamp_index(sel, MV_DRIVE_COUNT);
    uv->dirty = 1;
}

void moonivibe_set_diode(moonivibe_t *uv, int sel)
{
    if (!uv) return;
    uv->diode_sel = clamp_index(sel, MV_DIODE_COUNT);
    uv->dirty = 1;
}

/* ---------------------------------------------------------------------------
 * Parameters
 * ------------------------------------------------------------------------ */

/* The build uses -Ofast, which lets the compiler assume isfinite() is always
 * true, so look at the bits. One NaN in the all-pass states never leaves. */
static int mv_is_number(double v)
{
    uint64_t bits;
    memcpy(&bits, &v, sizeof(bits));
    return ((bits >> 52) & 0x7ffu) != 0x7ffu;
}

int moonivibe_set_param(moonivibe_t *uv, const char *key, double value)
{
    if (!uv || !key || !mv_is_number(value)) return -1;
    if (value < -1.0e6 || value > 1.0e6) return -1;   /* before any int cast */

    if (!strcmp(key, "speed"))          uv->speed = value < 0.02 ? 0.02 : (value > 12.0 ? 12.0 : value);
    else if (!strcmp(key, "intensity")) uv->intensity = value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value);
    else if (!strcmp(key, "lamp_lfo"))  uv->lamp_lfo = value < 0.0 ? 0.0 : (value > 8.0 ? 8.0 : value);
    else if (!strcmp(key, "lamp_bias")) uv->lamp_bias = value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value);
    else if (!strcmp(key, "spread"))    uv->spread = value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value);
    else if (!strcmp(key, "mix"))       uv->mix = value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value);
    else if (!strcmp(key, "output"))    uv->output = value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value);
    else if (!strcmp(key, "mode"))      uv->mode = value > 0.5 ? MV_MODE_CHORUS : MV_MODE_VIBRATO;
    else if (!strcmp(key, "stages")) {
        /* The wrapper normalises every encoding to a stage COUNT. */
        uv->stages = (value > 4.5) ? 6 : 4;
    }
    else if (!strcmp(key, "lfo_shape")) uv->lfo_shape = clamp_index((int)(value + 0.5), 3);
    else if (!strcmp(key, "mismatch")) {
        uv->mismatch = value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value);
        rebuild_mismatch(uv);
    }
    else if (!strcmp(key, "cap"))       moonivibe_set_cap(uv, (int)(value + 0.5));
    else if (!strcmp(key, "lamp"))      moonivibe_set_lamp(uv, (int)(value + 0.5));
    else if (!strcmp(key, "drive"))     moonivibe_set_drive(uv, (int)(value + 0.5));
    else if (!strcmp(key, "diode"))     moonivibe_set_diode(uv, (int)(value + 0.5));
    else return -1;

    uv->dirty = 1;
    return 0;
}

int moonivibe_get_param(const moonivibe_t *uv, const char *key, double *out)
{
    if (!uv || !key || !out) return -1;

    if (!strcmp(key, "speed"))          *out = uv->speed;
    else if (!strcmp(key, "intensity")) *out = uv->intensity;
    else if (!strcmp(key, "lamp_lfo"))  *out = uv->lamp_lfo;
    else if (!strcmp(key, "lamp_bias")) *out = uv->lamp_bias;
    else if (!strcmp(key, "spread"))    *out = uv->spread;
    else if (!strcmp(key, "mix"))       *out = uv->mix;
    else if (!strcmp(key, "output"))    *out = uv->output;
    else if (!strcmp(key, "mismatch"))  *out = uv->mismatch;
    else if (!strcmp(key, "mode"))      *out = (double)uv->mode;
    else if (!strcmp(key, "stages"))    *out = (double)uv->stages;
    else if (!strcmp(key, "lfo_shape")) *out = (double)uv->lfo_shape;
    else if (!strcmp(key, "cap"))       *out = (double)uv->cap_sel;
    else if (!strcmp(key, "lamp"))      *out = (double)uv->lamp_sel;
    else if (!strcmp(key, "drive"))     *out = (double)uv->drive_sel;
    else if (!strcmp(key, "diode"))     *out = (double)uv->diode_sel;
    else return -1;

    return 0;
}

/* ---------------------------------------------------------------------------
 * The render loop
 * ------------------------------------------------------------------------ */

/* Shapes the raw LFO phase into -1..1. */
static double lfo_value(int shape, double phase)
{
    switch (shape) {
    case MV_SHAPE_TRIANGLE: {
        double t = phase / (2.0 * M_PI);
        t = t - floor(t);
        return 4.0 * fabs(t - 0.5) - 1.0;
    }
    case MV_SHAPE_SQUARE:
        return tanh(3.0 * sin(phase));
    default:
        return sin(phase);
    }
}

/* One clipping stage, with the knee and asymmetry from the diode table. */
static double diode_shape(double x, const mv_diode_t *d)
{
    if (d->threshold >= 3.9) return x;          /* "None" passes through */

    const double k = d->knee;
    double lim = d->threshold * (1.0 + d->asym * (x > 0.0 ? 1.0 : -1.0));

    return lim * tanh(k * x / lim) / k;
}

/* How far a cell moves toward its target over `frames` samples. The table
 * rates apply once per MV_LAG_REF_FRAMES samples: Stock takes about 12 ms to
 * brighten and 25 ms to darken, which is what makes the sweep hang like a
 * lamp. */
static double lag_coeff(double rate, int frames)
{
    if (rate > 0.999) rate = 0.999;
    return 1.0 - exp(log(1.0 - rate) * ((double)frames / MV_LAG_REF_FRAMES));
}

static double wrap_phase(double p)
{
    while (p >= 2.0 * M_PI) p -= 2.0 * M_PI;
    return p;
}

/* A decaying tail otherwise ends up in denormal numbers and stays there, at
 * several times the CPU cost, for as long as the input is silent. */
static void flush_tiny_states(moonivibe_t *uv)
{
    for (int ch = 0; ch < MV_CHANNELS; ch++) {
        for (int s = 0; s < MV_STAGES_MAX; s++) {
            mv_ap_stage_t *st = &uv->ap[ch][s];
            if (fabs(st->x1) < 1.0e-20) st->x1 = 0.0;
            if (fabs(st->y1) < 1.0e-20) st->y1 = 0.0;
        }
    }
}

void moonivibe_render(moonivibe_t *uv, short *lr, int frames)
{
    if (!uv || !lr || frames <= 0) return;

    const double fs = uv->sample_rate;
    const mv_lamp_t *lamp = &MV_LAMPS[uv->lamp_sel];

    /* The capacitor selector shifts the whole pole set. Larger caps = lower
     * poles, so scale by the ratio against the stock value. */
    const double capScale = MV_CAP_FARADS[0] / MV_CAP_FARADS[uv->cap_sel];

    /* Output stage. Drive is the input resistor against the stock value, and
     * feeds both paths. Mix runs from dry only (0) to equal parts (1), where
     * the comb is deepest. Vibrato is the phase-shifted path alone, so it
     * ignores Mix. All of it is ramped across the block, so turning a knob or
     * flipping a switch cannot click. */
    const double drive_to = MV_DRIVE_OHMS[1] / MV_DRIVE_OHMS[uv->drive_sel];
    const double wet_to   = (uv->mode == MV_MODE_VIBRATO) ? 1.0 : 0.5 * uv->mix;
    const double gain_to  = uv->output * 0.9;          /* headroom below the clip */
    const double six_to   = (uv->stages == 6) ? 1.0 : 0.0;

    if (!uv->primed) {
        uv->diode_now = uv->diode_sel;
        uv->drive_now = drive_to;
        uv->wet_now   = wet_to;
        uv->gain_now  = gain_to;
        uv->six_now   = six_to;
        uv->primed    = 1;
    }
    const double drive_step = (drive_to - uv->drive_now) / frames;
    const double wet_step   = (wet_to   - uv->wet_now)   / frames;
    const double gain_step  = (gain_to  - uv->gain_now)  / frames;
    const double six_step   = (six_to   - uv->six_now)   / frames;

    /* A diode swap cross-fades from the old part to the new one. */
    const mv_diode_t *diode      = &MV_DIODES[uv->diode_sel];
    const mv_diode_t *diode_from = &MV_DIODES[uv->diode_now];
    const int diode_swap = diode != diode_from;

    const double lfo_inc  = 2.0 * M_PI * uv->speed / fs;
    /* The second lamp rate. Deliberately not a multiple of the first, so the
     * two beat against each other instead of locking -- that wandering is the
     * character a single LFO cannot produce. */
    const double lamp_inc = 2.0 * M_PI * uv->lamp_lfo / fs;

    int done = 0;
    while (done < frames) {
        /* The LFO and lamp move slowly, so they are worked out every few
         * samples and the coefficients are interpolated in between. */
        const int n = (frames - done < MV_CONTROL_FRAMES) ? frames - done
                                                          : MV_CONTROL_FRAMES;
        double step[MV_CHANNELS][MV_STAGES_MAX];

        /* Channel 1 sits at a fixed offset, so the two sides keep their
         * relationship. */
        uv->lfo_phase[0] = wrap_phase(uv->lfo_phase[0] + lfo_inc * n);
        uv->lfo_phase[1] = wrap_phase(uv->lfo_phase[0] + uv->spread * M_PI);

        /* The second lamp LFO scales the SWEEP DEPTH (0.35 .. 0.95). An added
         * offset was swallowed by the 0..1 clamp below. */
        double wander = 1.0;
        if (uv->lamp_lfo > 0.0) {
            uv->lamp_phase = wrap_phase(uv->lamp_phase + lamp_inc * n);
            wander = 0.65 + 0.30 * sin(uv->lamp_phase);
        }

        for (int ch = 0; ch < MV_CHANNELS; ch++) {
            const double lfo = lfo_value(uv->lfo_shape, uv->lfo_phase[ch]);

            /* Lamp brightness, 0 dark .. 1 bright: the bias sets where it
             * rests, intensity how far it travels around that. */
            double lampPos = uv->lamp_bias + 0.5 * lfo * uv->intensity * wander;
            if (lampPos < 0.0) lampPos = 0.0;
            if (lampPos > 1.0) lampPos = 1.0;

            /* The lamp's curve bends the response rather than shrinking it:
             * full travel at the extremes, less around the middle. */
            const double bend = 1.0 - 0.25 * lamp->shape * (1.0 - fabs(lfo));

            for (int s = 0; s < MV_STAGES_MAX; s++) {
                /* Each stage's pole: its own resting frequency (with its own
                 * photocell offset) swept by the lamp. */
                const double scale  = uv->pole_mul[s] * capScale;
                const double rest   = pole_to_g(stage_pole(s, uv->lamp_bias) * scale, fs);
                double target       = pole_to_g(stage_pole(s, lampPos) * scale, fs);
                target = rest + (target - rest) * bend;

                /* Each cell chases the target with its OWN rates, so the
                 * stages drift apart as the lamp pulses. g falls as the pole
                 * rises, so a brightening lamp is the fast direction. */
                const double g0 = uv->g[ch][s];
                const double rate = (target < g0) ? lamp->rise * uv->rise_mul[s]
                                                  : lamp->fall * uv->fall_mul[s];
                step[ch][s] = (target - g0) * lag_coeff(rate, n) / n;
            }
        }

        for (int i = 0; i < n; i++, done++) {
            uv->drive_now += drive_step;
            uv->wet_now   += wet_step;
            uv->gain_now  += gain_step;
            uv->six_now   += six_step;

            for (int ch = 0; ch < MV_CHANNELS; ch++) {
                const double driven = (double)lr[done * 2 + ch] / 32768.0 * uv->drive_now;
                double x = driven;
                double after_four = 0.0;

                for (int s = 0; s < MV_STAGES_MAX; s++) {
                    if (s == 4) after_four = x;
                    const double g = (uv->g[ch][s] += step[ch][s]);
                    mv_ap_stage_t *st = &uv->ap[ch][s];
                    const double y = -g * x + st->x1 + g * st->y1;
                    st->x1 = x;
                    st->y1 = y;
                    x = y;
                }

                /* THE MIX IS LAST. The wet path is finished and coloured
                 * first, then summed with dry -- the pedal's output mixer is
                 * the final node, with nothing after it. */
                x = after_four + (x - after_four) * uv->six_now;
                if (diode_swap) {
                    const double t = (double)(done + 1) / frames;
                    x = diode_shape(x, diode_from) * (1.0 - t)
                      + diode_shape(x, diode) * t;
                } else {
                    x = diode_shape(x, diode);
                }

                double out = x * uv->wet_now + driven * (1.0 - uv->wet_now);
                out *= uv->gain_now;

                if (out > 1.0) out = 1.0;
                if (out < -1.0) out = -1.0;

                lr[done * 2 + ch] = (short)(out * 32767.0);
            }
        }
    }

    uv->drive_now = drive_to;
    uv->wet_now   = wet_to;
    uv->gain_now  = gain_to;
    uv->six_now   = six_to;
    uv->diode_now = uv->diode_sel;
    flush_tiny_states(uv);
    uv->dirty = 0;
}
