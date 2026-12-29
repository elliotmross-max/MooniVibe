/* Behaviour tests for the plugin, run on the build machine: scripts/test.sh
 *
 * Includes the wrapper so it can look at the engine behind an instance, and
 * links the engine. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "../src/schwung_moonivibe.c"

#define FS 44100.0
#define BLOCK 128

static audio_fx_api_v2_t *api;
static int checks, failures;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; \
        printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *fresh(void) { return api->create_instance(".", NULL); }
static moonivibe_t *engine(void *w) { return &((mv_instance_t *)w)->engine; }
static void set(void *w, const char *k, const char *v) { api->set_param(w, k, v); }

static const char *get(void *w, const char *k)
{
    static char buf[4096];
    int n = api->get_param(w, k, buf, sizeof(buf));
    if (n < 0) return "(none)";
    return buf;
}

static void run_silence(void *w, int blocks)
{
    int16_t buf[BLOCK * 2];
    for (int b = 0; b < blocks; b++) {
        memset(buf, 0, sizeof(buf));
        api->process_block(w, buf, BLOCK);
    }
}

/* --------------------------------------------------------------- parameters */

static const struct { const char *key; int count; const char *names[4]; } ENUMS[] = {
    { "mode",      2, { "Vibrato", "Chorus" } },
    { "cap",       4, { "Stock 220n", "Dark 100n", "Mid 47n", "Bright 22n" } },
    { "lamp",      4, { "Matched", "Stock", "Wide", "Drift" } },
    { "drive",     4, { "Clean 100k", "Stock 47k", "Hot 22k", "Slam 10k" } },
    { "diode",     4, { "None", "Silicon", "Germanium", "LED" } },
    { "lfo_shape", 3, { "Sine", "Triangle", "Soft Square" } },
};

static const struct { const char *key; const char *def; double lo, hi; } FLOATS[] = {
    { "speed", "0.6000", 0.02, 12 },   { "intensity", "0.6500", 0, 1 },
    { "mix", "0.7500", 0, 1 },         { "output", "0.7000", 0, 1 },
    { "lamp_lfo", "0.1700", 0, 8 },    { "lamp_bias", "0.5000", 0, 1 },
    { "spread", "0.2500", 0, 1 },      { "mismatch", "1.0000", 0, 1 },
};

static void test_parameters(void)
{
    void *w = fresh();
    CHECK(!strcmp(get(w, "name"), "MooniVibe"), "name is %s", get(w, "name"));
    CHECK(!strcmp(get(w, "mode"), "Chorus"), "default mode %s", get(w, "mode"));
    CHECK(!strcmp(get(w, "lamp"), "Stock"), "default lamp %s", get(w, "lamp"));
    CHECK(!strcmp(get(w, "drive"), "Stock 47k"), "default drive %s", get(w, "drive"));
    CHECK(!strcmp(get(w, "stages"), "0"), "default stages %s", get(w, "stages"));
    CHECK(!strcmp(get(w, "no_such_key"), "(none)"), "unknown key answered");

    for (unsigned e = 0; e < sizeof(ENUMS) / sizeof(ENUMS[0]); e++) {
        const char *key = ENUMS[e].key;
        for (int i = 0; i < ENUMS[e].count; i++) {
            char num[16];
            snprintf(num, sizeof(num), "%d", i);
            set(w, key, ENUMS[e].names[i]);
            CHECK(!strcmp(get(w, key), ENUMS[e].names[i]), "%s by name: %s", key, get(w, key));
            set(w, key, ENUMS[e].names[0]);
            /* A mapped knob, an LFO or a scene writes the index. */
            set(w, key, num);
            CHECK(!strcmp(get(w, key), ENUMS[e].names[i]),
                  "%s index %d gave %s", key, i, get(w, key));
        }
        set(w, key, ENUMS[e].names[1]);
        const char *junk[] = { "", "Purple", "nan", "inf", "1x" };
        for (int j = 0; j < 5; j++) {
            set(w, key, junk[j]);
            CHECK(!strcmp(get(w, key), ENUMS[e].names[1]),
                  "%s changed by \"%s\" to %s", key, junk[j], get(w, key));
        }
        set(w, key, "99");
        CHECK(!strcmp(get(w, key), ENUMS[e].names[ENUMS[e].count - 1]),
              "%s index 99 gave %s", key, get(w, key));
    }

    /* Stages answers with the option index: the host reads "4 stages" back as
     * the number 4 and would start a knob or LFO from the wrong option. */
    const struct { const char *in, *out; } st[] = {
        { "6 stages", "1" }, { "4 stages", "0" }, { "1", "1" }, { "0", "0" },
        { "6", "1" }, { "4", "0" }, { "1", "1" }, { "junk", "1" }, { "nan", "1" },
    };
    for (unsigned i = 0; i < sizeof(st) / sizeof(st[0]); i++) {
        set(w, "stages", st[i].in);
        CHECK(!strcmp(get(w, "stages"), st[i].out),
              "stages \"%s\" gave %s", st[i].in, get(w, "stages"));
    }

    for (unsigned f = 0; f < sizeof(FLOATS) / sizeof(FLOATS[0]); f++) {
        const char *key = FLOATS[f].key;
        void *d = fresh();
        CHECK(!strcmp(get(d, key), FLOATS[f].def), "%s default %s", key, get(d, key));
        set(d, key, "1000");
        CHECK(atof(get(d, key)) == FLOATS[f].hi, "%s high clamp %s", key, get(d, key));
        set(d, key, "-1000");
        CHECK(fabs(atof(get(d, key)) - FLOATS[f].lo) < 1e-9, "%s low clamp %s", key, get(d, key));
        set(d, key, "0.5");
        const char *junk[] = { "", "abc", "nan", "-inf", "0.1abc", "1e999" };
        for (int j = 0; j < 6; j++) {
            set(d, key, junk[j]);
            CHECK(!strcmp(get(d, key), "0.5000"),
                  "%s changed by \"%s\" to %s", key, junk[j], get(d, key));
        }
        api->destroy_instance(d);
    }
    api->destroy_instance(w);
}

static void test_state(void)
{
    void *a = fresh(), *b = fresh();
    set(a, "speed", "3.25");  set(a, "mode", "Vibrato"); set(a, "cap", "Mid 47n");
    set(a, "lamp", "Drift");  set(a, "drive", "Hot 22k"); set(a, "diode", "LED");
    set(a, "stages", "1");    set(a, "lfo_shape", "Triangle");
    set(a, "lamp_bias", "0.2"); set(a, "output", "0.9");

    char sa[1024], sb[1024], tiny[16];
    int na = api->get_param(a, "state", sa, sizeof(sa));
    CHECK(na > 0 && na == (int)strlen(sa), "state length %d", na);
    CHECK(api->get_param(a, "state", tiny, sizeof(tiny)) < 0, "a truncated state was offered");
    set(b, "state", sa);
    api->get_param(b, "state", sb, sizeof(sb));
    CHECK(!strcmp(sa, sb), "state round trip:\n  %s\n  %s", sa, sb);

    /* The web page reads switches out of the state, so they are option
     * indices there too. Saves made before that hold the stage count. */
    CHECK(strstr(sa, "\"stages\":1,") != NULL, "state stages: %s", sa);
    const struct { const char *in, *out; } old[] = {
        { "{\"stages\":6}", "1" }, { "{\"stages\":4}", "0" },
        { "{\"stages\":1}", "1" }, { "{\"stages\":0}", "0" },
    };
    for (unsigned i = 0; i < sizeof(old) / sizeof(old[0]); i++) {
        set(b, "state", old[i].in);
        CHECK(!strcmp(get(b, "stages"), old[i].out),
              "%s restored as %s", old[i].in, get(b, "stages"));
    }
    api->destroy_instance(a);
    api->destroy_instance(b);
}

/* --------------------------------------------------------------------- tone */

/* Where a stage with coefficient g turns the phase by 90 degrees. */
static double g_to_hz(double g)
{
    return atan((1.0 - g) / (1.0 + g)) * FS / M_PI;
}

static void test_stage_frequencies(void)
{
    /* With the sweep off, every stage of every part must sit where the parts
     * put it, up to Nyquist. */
    static const double STOCK[6] = { 220, 600, 1200, 3000, 6800, 14000 };
    static const double CAPS[4] = { 220, 100, 47, 22 };
    for (int cap = 0; cap < 4; cap++)
    for (int lamp = 0; lamp < 4; lamp++)
    for (int b = 0; b <= 2; b++) {
        void *w = fresh();
        char num[16];
        snprintf(num, sizeof(num), "%d", cap);  set(w, "cap", num);
        snprintf(num, sizeof(num), "%d", lamp); set(w, "lamp", num);
        snprintf(num, sizeof(num), "%g", b / 2.0); set(w, "lamp_bias", num);
        set(w, "intensity", "0");
        set(w, "lamp_lfo", "0");
        set(w, "stages", "1");
        run_silence(w, 400);
        moonivibe_t *e = engine(w);
        for (int ch = 0; ch < 2; ch++)
        for (int s = 0; s < 6; s++) {
            double want = STOCK[s] * (1.0 + 3.0 * b / 2.0) * e->pole_mul[s]
                        * CAPS[0] / CAPS[cap];
            if (want > 0.49 * FS) want = 0.49 * FS;
            double got = g_to_hz(e->g[ch][s]);
            CHECK(fabs(got - want) < 0.005 * want,
                  "cap %d lamp %d bias %g stage %d: %.0f Hz, want %.0f Hz",
                  cap, lamp, b / 2.0, s + 1, got, want);
        }
        api->destroy_instance(w);
    }
}

/* --------------------------------------------------------------------- lamp */

/* Fraction of the way the first cell has travelled one block after the lamp
 * is moved from one end of its range to the other. */
static double lamp_travel(const char *from, const char *to)
{
    void *w = fresh();
    set(w, "lamp", "Matched");
    set(w, "intensity", "0");
    set(w, "lamp_lfo", "0");
    set(w, "lamp_bias", from);
    run_silence(w, 400);
    double g0 = engine(w)->g[0][0];
    set(w, "lamp_bias", to);
    run_silence(w, 1);
    double g1 = engine(w)->g[0][0];
    run_silence(w, 400);
    double g2 = engine(w)->g[0][0];
    api->destroy_instance(w);
    return (g1 - g0) / (g2 - g0);
}

static void test_lamp_lag(void)
{
    /* The table gives Matched a rise of 0.22 and a fall of 0.11 per block. */
    double rise = lamp_travel("0", "1"), fall = lamp_travel("1", "0");
    CHECK(fabs(rise - 0.22) < 0.02, "lamp rose %.3f of the way in a block", rise);
    CHECK(fabs(fall - 0.11) < 0.02, "lamp fell %.3f of the way in a block", fall);
}

/* ------------------------------------------------------------------- audio */

static void test_bad_write_cannot_mute(void)
{
    void *w = fresh();
    set(w, "speed", "nan");
    set(w, "output", "nan");
    set(w, "lamp_bias", "nan");
    int16_t buf[BLOCK * 2];
    long long energy = 0;
    for (int b = 0; b < 20; b++) {
        for (int i = 0; i < BLOCK * 2; i++) buf[i] = (int16_t)(8000 * sin(0.03 * (b * BLOCK + i / 2)));
        api->process_block(w, buf, BLOCK);
        for (int i = 0; i < BLOCK * 2; i++) energy += (long long)buf[i] * buf[i];
    }
    CHECK(energy > 0, "silent after a bad write");
    api->destroy_instance(w);
}

static void test_noise_everywhere(void)
{
    int16_t buf[BLOCK * 2];
    unsigned r = 1;
    for (int n = 0; n < 4 * 4 * 2 * 2 * 3; n++) {
        void *w = fresh();
        char num[16];
        snprintf(num, sizeof(num), "%d", n % 4);          set(w, "diode", num);
        snprintf(num, sizeof(num), "%d", n / 4 % 4);      set(w, "drive", num);
        snprintf(num, sizeof(num), "%d", n / 16 % 2);     set(w, "stages", num);
        snprintf(num, sizeof(num), "%d", n / 32 % 2);     set(w, "mode", num);
        snprintf(num, sizeof(num), "%d", n / 64 % 3);     set(w, "cap", num);
        set(w, "speed", "12");
        set(w, "intensity", "1");
        for (int b = 0; b < 60; b++) {
            for (int i = 0; i < BLOCK * 2; i++) {
                r = r * 1103515245u + 12345u;
                buf[i] = (int16_t)(r >> 16);
            }
            api->process_block(w, buf, BLOCK);
        }
        moonivibe_t *e = engine(w);
        int ok = 1;
        for (int ch = 0; ch < 2; ch++)
            for (int s = 0; s < 6; s++)
                ok &= fabs(e->ap[ch][s].y1) < 100.0 && fabs(e->g[ch][s]) < 1.0;
        CHECK(ok, "the network blew up in case %d", n);
        api->destroy_instance(w);
    }
}

static void test_no_denormal_tail(void)
{
    void *w = fresh();
    set(w, "stages", "1");
    int16_t buf[BLOCK * 2];
    for (int b = 0; b < 100; b++) {
        for (int i = 0; i < BLOCK * 2; i++) buf[i] = (int16_t)(10000 * sin(0.07 * (b * BLOCK + i / 2)));
        api->process_block(w, buf, BLOCK);
    }
    run_silence(w, 4000);
    moonivibe_t *e = engine(w);
    int tiny = 0;
    for (int ch = 0; ch < 2; ch++)
        for (int s = 0; s < 6; s++) {
            double x = fabs(e->ap[ch][s].x1), y = fabs(e->ap[ch][s].y1);
            tiny += (x != 0.0 && x < 1e-20) + (y != 0.0 && y < 1e-20);
        }
    CHECK(tiny == 0, "%d states left decaying toward denormals", tiny);
    api->destroy_instance(w);
}

/* A click is a jump the signal did not have: measure the second difference.
 * The input is a quiet 100 Hz sine, which has almost none of its own. */
static int biggest_jump(const char *key, const char *from, const char *to, double level)
{
    void *w = fresh();
    set(w, "intensity", "0");
    set(w, "lamp_lfo", "0");
    set(w, key, from);
    int16_t buf[BLOCK * 2];
    int y1 = 0, y2 = 0, worst = 0, n = 0;
    for (int b = 0; b < 200; b++) {
        for (int i = 0; i < BLOCK; i++, n++)
            buf[2 * i] = buf[2 * i + 1] = (int16_t)(level * 32767 * sin(2 * M_PI * 100 * n / FS + 1.0));
        if (to && b >= 60 && b % 20 == 0) set(w, key, (b / 20) % 2 ? to : from);
        api->process_block(w, buf, BLOCK);
        for (int i = 0; i < BLOCK; i++) {
            int y = buf[2 * i];
            if (b >= 40 && abs(y - 2 * y1 + y2) > worst) worst = abs(y - 2 * y1 + y2);
            y2 = y1;
            y1 = y;
        }
    }
    api->destroy_instance(w);
    return worst;
}

static void test_no_clicks(void)
{
    const struct { const char *key, *a, *b; double level; } sw[] = {
        { "mode", "Chorus", "Vibrato", 0.1 },
        { "stages", "4 stages", "6 stages", 0.1 },
        { "output", "0.1", "1.0", 0.1 },
        { "mix", "0", "1", 0.1 },
        { "drive", "Clean 100k", "Slam 10k", 0.1 },
        { "diode", "None", "Germanium", 0.6 },
        { "cap", "Stock 220n", "Bright 22n", 0.1 },
    };
    for (unsigned i = 0; i < sizeof(sw) / sizeof(sw[0]); i++) {
        int a = biggest_jump(sw[i].key, sw[i].a, NULL, sw[i].level);
        int b = biggest_jump(sw[i].key, sw[i].b, NULL, sw[i].level);
        int moving = biggest_jump(sw[i].key, sw[i].a, sw[i].b, sw[i].level);
        int allow = 2 * (a > b ? a : b) + 40;
        CHECK(moving <= allow, "switching %s clicks: jump %d, steady %d and %d",
              sw[i].key, moving, a, b);
    }
}

int main(void)
{
    api = move_audio_fx_init_v2(NULL);
    CHECK(api && api->api_version == 2, "no API");
    test_parameters();
    test_state();
    test_stage_frequencies();
    test_lamp_lag();
    test_bad_write_cannot_mute();
    test_noise_everywhere();
    test_no_denormal_tail();
    test_no_clicks();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
