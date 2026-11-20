#pragma once
// Loop de passo fixo com teto de passos por frame: se o jogo travar 3 s, o loop
// roda no máximo N passos e descarta o atraso (sem espiral de morte).
namespace eng {

struct StepPlan {
    int steps = 0;      // passos lógicos a executar neste frame
    double alpha = 0.0; // 0..1 para interpolar o render
    int dropped = 0;    // passos descartados por causa do teto
};

class FixedStepLoop {
public:
    FixedStepLoop(double tick_hz, int max_steps_per_frame)
        : dt_(tick_hz > 0.0 ? 1.0 / tick_hz : 1.0 / 60.0),
          max_steps_(max_steps_per_frame > 0 ? max_steps_per_frame : 1) {}

    StepPlan advance(double real_seconds) {
        if (real_seconds < 0.0) real_seconds = 0.0;
        accumulate_ += real_seconds;
        int steps = 0;
        while (accumulate_ >= dt_ && steps < max_steps_) {
            accumulate_ -= dt_;
            ++steps;
        }
        int dropped = 0;
        if (accumulate_ >= dt_) {
            dropped = static_cast<int>(accumulate_ / dt_);
            accumulate_ = 0.0;
            dropped_total_ += dropped;
        }
        return StepPlan{steps, accumulate_ / dt_, dropped};
    }

    double tick_seconds() const { return dt_; }
    long long dropped_total() const { return dropped_total_; }

private:
    double dt_;
    int max_steps_;
    double accumulate_ = 0.0;
    long long dropped_total_ = 0;
};

}  // namespace eng
