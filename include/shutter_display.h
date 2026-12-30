#pragma once

#include <math.h>

struct ShutterStep { float seconds; const char *label; };
// Common camera 1/3-stop markings, ordered from shortest to longest exposure.
static const ShutterStep shutterSteps[] = {
  {1.f/8000,"1/8000 s"},{1.f/6400,"1/6400 s"},{1.f/5000,"1/5000 s"},
  {1.f/4000,"1/4000 s"},{1.f/3200,"1/3200 s"},{1.f/2500,"1/2500 s"},
  {1.f/2000,"1/2000 s"},{1.f/1600,"1/1600 s"},{1.f/1250,"1/1250 s"},
  {1.f/1000,"1/1000 s"},{1.f/800,"1/800 s"},{1.f/640,"1/640 s"},
  {1.f/500,"1/500 s"},{1.f/400,"1/400 s"},{1.f/320,"1/320 s"},
  {1.f/250,"1/250 s"},{1.f/200,"1/200 s"},{1.f/160,"1/160 s"},
  {1.f/125,"1/125 s"},{1.f/100,"1/100 s"},{1.f/80,"1/80 s"},
  {1.f/60,"1/60 s"},{1.f/50,"1/50 s"},{1.f/40,"1/40 s"},
  {1.f/30,"1/30 s"},{1.f/25,"1/25 s"},{1.f/20,"1/20 s"},
  {1.f/15,"1/15 s"},{1.f/13,"1/13 s"},{1.f/10,"1/10 s"},
  {1.f/8,"1/8 s"},{1.f/6,"1/6 s"},{1.f/5,"1/5 s"},{1.f/4,"1/4 s"},
  {1.f/3,"1/3 s"},{1.f/2.5f,"1/2.5 s"},{1.f/2,"1/2 s"},{1.f/1.6f,"1/1.6 s"},{1.f/1.3f,"1/1.3 s"},
  {1,"1 s"},{1.3f,"1.3 s"},{1.6f,"1.6 s"},{2,"2 s"},{2.5f,"2.5 s"},
  {3,"3 s"},{4,"4 s"},{5,"5 s"},{6,"6 s"},{8,"8 s"},{10,"10 s"},
  {13,"13 s"},{15,"15 s"},{20,"20 s"},{25,"25 s"},{30,"30 s"}
};

class ShutterDisplay {
 public:
  void reset() { index = -1; }
  // Positive means the displayed shutter gives more exposure than the exact
  // metered time; negative means less. Use the retained hysteresis step.
  float offsetStops(float exactSeconds) const {
    return index >= 0 && isfinite(exactSeconds) && exactSeconds > 0 ?
      log2f(shutterSteps[index].seconds / exactSeconds) : NAN;
  }
  const char *update(float seconds) {
    constexpr int count = sizeof(shutterSteps) / sizeof(shutterSteps[0]);
    if (!isfinite(seconds) || seconds <= 0) { reset(); return "--"; }
    if (seconds < shutterSteps[0].seconds) { reset(); return "< 1/8000 s"; }
    if (seconds > shutterSteps[count-1].seconds) { reset(); return "> 30 s (Bulb)"; }
    float stops = log2f(seconds);
    // Hold the current step until 0.08 stop beyond the midpoint to its neighbour.
    // This adds stability without slowing a substantial lighting change.
    if (index >= 0) {
      float lower = index == 0 ? -INFINITY :
        (log2f(shutterSteps[index-1].seconds) + log2f(shutterSteps[index].seconds)) / 2 - .08f;
      float upper = index == count-1 ? INFINITY :
        (log2f(shutterSteps[index+1].seconds) + log2f(shutterSteps[index].seconds)) / 2 + .08f;
      if (stops >= lower && stops <= upper) return shutterSteps[index].label;
    }
    index = 0;
    float best = INFINITY;
    for (int i = 0; i < count; ++i) {
      float distance = fabsf(stops - log2f(shutterSteps[i].seconds));
      if (distance < best) { best = distance; index = i; }
    }
    return shutterSteps[index].label;
  }
 private:
  int index = -1;
};
