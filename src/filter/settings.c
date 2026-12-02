#include "loop.h"

#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The clinic writes a flat object with these literal keys and numeric values. */
typedef struct {
    const char *name;
    size_t offset;
    double min, max;
    int integer;
} setting_field_t;

#define FIELD(name, min, max, integer) {#name, offsetof(chair_filter_settings_t, name), min, max, integer}
static const setting_field_t fields[] = {
    FIELD(kind, CHAIR_FILTER_LOW_PASS, CHAIR_FILTER_ADAPTIVE, 1),
    FIELD(sample_hz, CHAIR_LOOP_HZ, CHAIR_LOOP_HZ, 1),
    FIELD(low_pass_hz, 2, 5, 0),
    FIELD(tremor_min_hz, 3, 12, 0),
    FIELD(tremor_max_hz, 3, 12, 0),
    FIELD(adaptation_gain, 0.08, 0.8, 0),
    FIELD(dead_band, 0.05, 0.05, 0),
    FIELD(shaping_exponent, 1, 1, 0),
    FIELD(max_speed_mps, 0.4, 0.8, 0),
    FIELD(max_turn_radps, 0.6, 1.0, 0),
    FIELD(max_accel_mps2, 0.3, 0.6, 0),
    FIELD(max_turn_accel_radps2, 2, 4, 0),
    FIELD(valid_ms, CHAIR_DRIVE_VALID_MS, CHAIR_DRIVE_VALID_MS, 1),
};
#undef FIELD
enum { FIELD_COUNT = sizeof(fields) / sizeof(fields[0]), MAX_FILE_BYTES = 1024 };

static int take(const char **cursor, char token)
{
    *cursor += strspn(*cursor, " \t\r\n");
    if (**cursor != token)
        return 0;
    ++*cursor;
    return 1;
}

static int number(const char **cursor, const setting_field_t *field, double *out)
{
    const char *start = *cursor + strspn(*cursor, " \t\r\n");
    const char *end = start;
    const char digits[] = "0123456789";
    /* Every supported field is positive. Leave the delimiter for the object parser. */
    size_t whole = strspn(end, digits);
    if (!whole || (*end == '0' && whole > 1))
        return EINVAL;
    end += whole;
    if (!field->integer && *end == '.') {
        size_t fraction = strspn(++end, digits);
        if (!fraction)
            return EINVAL;
        end += fraction;
    }
    if (!field->integer && (*end == 'e' || *end == 'E')) {
        ++end;
        if (*end == '+' || *end == '-')
            ++end;
        size_t exponent = strspn(end, digits);
        if (!exponent)
            return EINVAL;
        end += exponent;
    }
    char *converted;
    double value = strtod(start, &converted);
    if (converted != end || !isfinite(value) || value > FLT_MAX)
        return EINVAL;
    /* Round once to the precision the controller stores. */
    if (!field->integer && ((float)value < (float)field->min || (float)value > (float)field->max))
        return EINVAL;
    if (field->integer && (value < field->min || value > field->max))
        return EINVAL;
    *out = value;
    *cursor = end;
    return 0;
}

static int parse_settings(const char *cursor, chair_filter_settings_t *settings)
{
    unsigned seen = 0;
    if (!take(&cursor, '{'))
        return EINVAL;
    for (unsigned i = 0; i < FIELD_COUNT; ++i) {
        if ((i && !take(&cursor, ',')) || !take(&cursor, '"'))
            return EINVAL;
        const char *quote = strchr(cursor, '"');
        if (!quote)
            return EINVAL;
        size_t length = quote - cursor;
        unsigned id = 0;
        while (id < FIELD_COUNT &&
               (strlen(fields[id].name) != length || strncmp(fields[id].name, cursor, length)))
            ++id;
        cursor = quote + 1;
        if (id == FIELD_COUNT || (seen & (1u << id)) || !take(&cursor, ':'))
            return EINVAL;
        seen |= 1u << id;
        double value;
        const setting_field_t *field = &fields[id];
        if (number(&cursor, field, &value))
            return EINVAL;
        char *target = (char *)settings + field->offset;
        if (field->integer)
            *(uint32_t *)target = (uint32_t)value;
        else
            *(float *)target = (float)value;
    }
    if (!take(&cursor, '}') || cursor[strspn(cursor, " \t\r\n")] ||
        settings->tremor_min_hz > settings->tremor_max_hz)
        return EINVAL;
    /* The clinic approves these limits as a single Room or Travel profile. */
    int room = settings->max_speed_mps == .4f && settings->max_turn_radps == .6f &&
               settings->max_accel_mps2 == .3f && settings->max_turn_accel_radps2 == 2;
    int travel = settings->max_speed_mps == .8f && settings->max_turn_radps == 1 &&
                 settings->max_accel_mps2 == .6f && settings->max_turn_accel_radps2 == 4;
    return room || travel ? 0 : EINVAL;
}

int chair_settings_read(const char *path, chair_filter_settings_t *settings)
{
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
    if (fd < 0)
        return errno == ELOOP || errno == EPERM ? EACCES : errno;

    struct stat info;
    char data[MAX_FILE_BYTES + 1];
    size_t used = 0;
    int err = 0;
    if (fstat(fd, &info) < 0)
        err = errno;
    else if (!S_ISREG(info.st_mode) || info.st_uid != geteuid() ||
             (info.st_mode & 07777) != (S_IRUSR | S_IWUSR))
        err = EACCES;

    while (!err && used < sizeof(data)) {
        ssize_t bytes = read(fd, data + used, sizeof(data) - used);
        if (bytes == 0)
            break;
        if (bytes < 0) {
            if (errno != EINTR)
                err = errno;
        } else {
            used += (size_t)bytes;
        }
    }
    close(fd);
    if (err)
        return err;
    if (used > MAX_FILE_BYTES || memchr(data, '\0', used))
        return EINVAL;
    data[used] = '\0';
    chair_filter_settings_t candidate = {0};
    err = parse_settings(data, &candidate);
    if (!err)
        *settings = candidate;
    return err;
}
