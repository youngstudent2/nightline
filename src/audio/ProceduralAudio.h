#pragma once
#include <memory>

namespace ww {
class NeonFlight;
struct WeatherState;
class ProceduralAudio {
public:
    enum class Status { Muted, Starting, Playing, Unavailable };

    explicit ProceduralAudio(bool mute);
    ~ProceduralAudio();
    ProceduralAudio(const ProceduralAudio&) = delete;
    ProceduralAudio& operator=(const ProceduralAudio&) = delete;

    void SetMuted(bool mute);
    void Update(const NeonFlight& pilot, bool paused = false, const WeatherState* weather = nullptr,
                float worldTime = 0, float paradeTime = 0);
    [[nodiscard]] Status GetStatus() const;

private:
    struct Engine;
    std::unique_ptr<Engine> engine_;
    bool muted_ = true;
};
}
