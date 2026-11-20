#pragma once
// Arena linear: aloca e só solta em bloco (reset ou rewind até um marcador).
// Não é malloc: OOM devolve nullptr e quem chamou decide.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>

#include "core/fatal.h"

namespace eng {

class Arena {
public:
    explicit Arena(std::size_t capacity)
        : buffer_(std::make_unique<std::byte[]>(capacity)), capacity_(capacity) {}
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    void* alloc(std::size_t bytes, std::size_t align = alignof(std::max_align_t)) {
        const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(buffer_.get()) + offset_;
        const std::uintptr_t aligned = (base + (align - 1)) & ~static_cast<std::uintptr_t>(align - 1);
        const std::size_t pad = aligned - base;
        if (offset_ + pad + bytes > capacity_) return nullptr;
        void* p = buffer_.get() + offset_ + pad;
        offset_ += pad + bytes;
#ifdef ENGINE_DEBUG_FILL
        std::memset(p, 0xCD, bytes);
#endif
        return p;
    }

    std::size_t marker() const { return offset_; }

    // Rewind só para trás e só do próprio arena: marcador inválido aborta (pega double-rewind).
    void rewind(std::size_t marker_) {
        ENG_ASSERT(marker_ <= offset_);
        offset_ = marker_;
    }

    void reset() { offset_ = 0; }
    std::size_t used() const { return offset_; }
    std::size_t capacity() const { return capacity_; }
    std::size_t remaining() const { return capacity_ - offset_; }

private:
    std::unique_ptr<std::byte[]> buffer_;
    std::size_t capacity_;
    std::size_t offset_ = 0;
};

}  // namespace eng
