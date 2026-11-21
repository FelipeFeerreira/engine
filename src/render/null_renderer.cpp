// Backend nulo: existe para o headless e para os testes. Faz exatamente o mesmo
// trabalho de batch do backend GL (mesma classe SpriteBatch), só não chama o driver.
// É o que permite medir "quantas chamadas este frame pediu" em qualquer máquina, sem GPU.
#include "render/IRenderer.h"

#include "render/sprite_batch.h"

namespace eng {
namespace {

class NullRenderer final : public IRenderer {
public:
    explicit NullRenderer(std::size_t max_sprites_per_batch) : batch_(max_sprites_per_batch) {}

    bool init(int width, int height) override {
        width_ = width;
        height_ = height;
        return true;
    }

    void shutdown() override {}

    void begin_frame() override {
        batch_.begin();
        stats_ = DrawStats{};
    }

    void set_camera(const Camera2D& cam) override { camera_ = cam; }

    void clear(Color c) override { clear_ = c; }

    void draw_sprite(const Sprite& s) override {
        if (batch_enabled_) {
            batch_.submit(s);
            return;
        }
        batch_.begin();
        batch_.submit(s);
        batch_.end();
        const DrawStats st = batch_.stats();
        stats_.draw_calls += st.draw_calls;
        stats_.sprites += st.sprites;
        stats_.vertices += st.vertices;
        stats_.indices += st.indices;
    }

    void end_frame() override {
        if (batch_enabled_) {
            batch_.end();
            stats_ = batch_.stats();
        }
    }

    void set_batch_enabled(bool on) override { batch_enabled_ = on; }

    TextureId create_texture(int w, int h, const std::uint8_t* rgba) override {
        if (!rgba || w <= 0 || h <= 0) return kTextureDefault;
        return next_texture_++;
    }

    const DrawStats& stats() const override { return stats_; }
    const char* name() const override { return "null"; }

private:
    SpriteBatch batch_;
    Camera2D camera_;
    Color clear_{};
    DrawStats stats_{};
    int width_ = 0;
    int height_ = 0;
    bool batch_enabled_ = true;
    TextureId next_texture_ = 1;
};

}  // namespace

IRenderer* create_null_renderer() { return new NullRenderer(16384); }

}  // namespace eng
