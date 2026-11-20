#include "platform/platform.h"

namespace eng {
namespace {
class HeadlessPlatform final : public IPlatform {
public:
    explicit HeadlessPlatform(int frames_until_quit)
        : frames_until_quit_(frames_until_quit) {}

    bool init(const char*, int, int) override { return true; }

    void pump(InputState& in) override {
        for (int i = 0; i < kActionCount; ++i) in.just_pressed[i] = false;
        ++frames_;
        in.quit = frames_until_quit_ > 0 && frames_ >= frames_until_quit_;
    }

    void present() override {}
    void shutdown() override {}
    const char* name() const override { return "headless"; }

private:
    int frames_until_quit_ = 0;
    int frames_ = 0;
};
}  // namespace

IPlatform* create_headless_platform(int frames_until_quit) {
    return new HeadlessPlatform(frames_until_quit);
}
}  // namespace eng
