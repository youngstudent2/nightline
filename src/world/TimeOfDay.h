#pragma once
#include "../core/Types.h"

namespace ww {
class TimeOfDay {
public:
    explicit TimeOfDay(float hours);
    void Update(float dt, float scrub, bool togglePause);
    void Apply(FrameConstants& frame) const;
    void SetHours(float hours);
    float Hours() const { return hours_; }
    bool Paused() const { return paused_; }
    void SetPaused(bool paused) { paused_ = paused; }

private:
    float hours_;
    bool paused_ = false;
};
}
