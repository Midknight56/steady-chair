#include "control.h"

#include <math.h>

double stop_distance(double speed_mps, double reaction_s, double brake_mps2, double margin_m)
{
    if (!isfinite(speed_mps) || !isfinite(reaction_s) || reaction_s < 0 ||
        !isfinite(brake_mps2) || brake_mps2 <= 0 ||
        !isfinite(margin_m) || margin_m < 0)
        return INFINITY;

    double speed = fabs(speed_mps);
    return speed * reaction_s + speed * ((speed * 0.5) / brake_mps2) + margin_m;
}
