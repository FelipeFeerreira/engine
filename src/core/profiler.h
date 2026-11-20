#pragma once
// Instrumentação do P3: uma linha por frame em CSV (frame, tick_ms, render_ms,
// frame_ms, mem_kb, draw_calls, entities). É a fonte de número do README.
#include <cstdio>

namespace eng {

class Profiler {
public:
    // out == nullptr: só conta, não grava.
    explicit Profiler(std::FILE* out);
    ~Profiler();

    void begin_frame();
    void set_tick_ms(double ms);
    void set_render_ms(double ms);
    void set_memory_kb(long kb) { memory_kb_ = kb; }
    void set_counters(int draw_calls, int entities);
    void end_frame();  // calcula frame_ms e grava a linha

    double last_frame_ms() const { return last_frame_ms_; }
    double min_frame_ms() const { return min_frame_ms_; }
    double max_frame_ms() const { return max_frame_ms_; }
    double avg_frame_ms() const { return frames_ ? sum_frame_ms_ / static_cast<double>(frames_) : 0.0; }
    long long frames() const { return frames_; }

private:
    std::FILE* out_;
    long long frames_ = 0;
    double frame_start_ms_ = 0.0;
    double tick_ms_ = 0.0;
    double render_ms_ = 0.0;
    double last_frame_ms_ = 0.0;
    double min_frame_ms_ = 1e9;
    double max_frame_ms_ = 0.0;
    double sum_frame_ms_ = 0.0;
    long memory_kb_ = 0;
    int draw_calls_ = 0;
    int entities_ = 0;
};

double now_ms();  // relógio monotônico em milissegundos

}  // namespace eng
