#include "core/profiler.h"

#include <chrono>

namespace eng {

double now_ms() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

Profiler::Profiler(std::FILE* out) : out_(out) {
    if (out_) {
        std::fprintf(out_, "frame,tick_ms,render_ms,frame_ms,mem_kb,draw_calls,entities\n");
        std::fflush(out_);
    }
}

Profiler::~Profiler() {
    if (out_) std::fflush(out_);
}

void Profiler::begin_frame() { frame_start_ms_ = now_ms(); }

void Profiler::set_tick_ms(double ms) { tick_ms_ = ms; }

void Profiler::set_render_ms(double ms) { render_ms_ = ms; }

void Profiler::set_counters(int draw_calls, int entities) {
    draw_calls_ = draw_calls;
    entities_ = entities;
}

void Profiler::end_frame() {
    last_frame_ms_ = now_ms() - frame_start_ms_;
    if (last_frame_ms_ < min_frame_ms_) min_frame_ms_ = last_frame_ms_;
    if (last_frame_ms_ > max_frame_ms_) max_frame_ms_ = last_frame_ms_;
    sum_frame_ms_ += last_frame_ms_;
    ++frames_;
    if (out_) {
        std::fprintf(out_, "%lld,%.3f,%.3f,%.3f,%ld,%d,%d\n", frames_, tick_ms_, render_ms_,
                     last_frame_ms_, memory_kb_, draw_calls_, entities_);
        if (frames_ % 60 == 0) std::fflush(out_);
    }
}
}  // namespace eng
