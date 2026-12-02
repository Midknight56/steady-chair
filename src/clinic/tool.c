#include "control.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double number(const char *text)
{
    char *end;
    errno = 0;
    double value = strtod(text, &end);
    return errno || end == text || *end || !isfinite(value) ? NAN : value;
}

static int fit(char **args)
{
    double kind = number(args[0]);
    if (kind != CHAIR_FILTER_NONE && kind != CHAIR_FILTER_LOW_PASS &&
        kind != CHAIR_FILTER_ADAPTIVE)
        return 1;
    chair_filter_settings_t settings = {
        .kind = (uint32_t)kind, .sample_hz = CHAIR_LOOP_HZ,
        .low_pass_hz = number(args[1]), .tremor_min_hz = number(args[2]),
        .tremor_max_hz = number(args[3]), .adaptation_gain = number(args[4]),
    };
    chair_filter_t *filter;
    if (chair_filter_init(&filter, &settings))
        return 1;

    int result = 1;
    for (uint32_t i = 0; i < 30 * CHAIR_LOOP_HZ; ++i) {
        chair_joy_t input = {
            .type = CHAIR_JOY_MSG, .seq = i, .capture_ns = i * CHAIR_STEP_NS,
            .source = CHAIR_SOURCE_RECORDED, .valid_ms = 100,
        };
        chair_axes_t output;
        if (scanf("%f%f", &input.x, &input.y) != 2 || fabsf(input.x) > 1 ||
            fabsf(input.y) > 1 || chair_filter_step(filter, &input, &output))
            goto done;
        if (printf("%.9g %.9g\n", (double)output.x, (double)output.y) < 0)
            goto done;
    }
    char extra;
    result = scanf(" %c", &extra) != EOF || ferror(stdin);
done:
    chair_filter_free(filter);
    return result;
}

int main(int argc, char **argv)
{
    if (argc == 6 && strcmp(argv[1], "stop") == 0) {
        double distance = stop_distance(number(argv[2]), number(argv[3]),
                                        number(argv[4]), number(argv[5]));
        if (!isfinite(distance))
            return 1;
        return printf("%.9f\n", distance) < 0;
    }
    if (argc == 7 && strcmp(argv[1], "fit") == 0)
        return fit(argv + 2);
    fputs("Usage: chair-clinic-tool stop speed reaction brake margin\n"
          "       chair-clinic-tool fit kind cutoff low high gain\n", stderr);
    return 2;
}
