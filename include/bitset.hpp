#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  bitset.hpp — Dynamic bitset with fast bitwise operations
//  HYB CSP Solver — Oualia, Bezoui, Amroun (2025)
//
//  Design: Uses std::vector<uint64_t> for arbitrary-size bitsets.
//  popcount via __builtin_popcountll (GCC/Clang) or _mm_popcnt_u64.
// ═══════════════════════════════════════════════════════════════════════════════

#include <vector>
#include <cstdint>
#include <algorithm>
#include <cassert>
#include <string>

namespace hyb {

class DynBitset {
public:
    static constexpr int WORD_BITS = 64;

    DynBitset() : num_bits_(0) {}

    explicit DynBitset(size_t n, bool fill = false)
        : num_bits_(n),
          words_(num_words(n), fill ? ~uint64_t(0) : uint64_t(0))
    {
        if (fill && n > 0) sanitize();
    }

    // ── Capacity ──────────────────────────────────────────────────────────────
    size_t size() const { return num_bits_; }
    size_t word_count() const { return words_.size(); }
    bool empty() const { return num_bits_ == 0; }

    // ── Element access ────────────────────────────────────────────────────────
    bool test(size_t pos) const {
        assert(pos < num_bits_);
        return (words_[pos / WORD_BITS] >> (pos % WORD_BITS)) & 1ULL;
    }

    void set(size_t pos) {
        assert(pos < num_bits_);
        words_[pos / WORD_BITS] |= (1ULL << (pos % WORD_BITS));
    }

    void clear(size_t pos) {
        assert(pos < num_bits_);
        words_[pos / WORD_BITS] &= ~(1ULL << (pos % WORD_BITS));
    }

    void set_all() {
        std::fill(words_.begin(), words_.end(), ~uint64_t(0));
        sanitize();
    }

    void clear_all() {
        std::fill(words_.begin(), words_.end(), uint64_t(0));
    }

    // ── Bitwise operations (in-place) ─────────────────────────────────────────
    DynBitset& operator&=(const DynBitset& rhs) {
        size_t n = std::min(words_.size(), rhs.words_.size());
        for (size_t i = 0; i < n; ++i)
            words_[i] &= rhs.words_[i];
        for (size_t i = n; i < words_.size(); ++i)
            words_[i] = 0;
        return *this;
    }

    DynBitset& operator|=(const DynBitset& rhs) {
        size_t n = std::min(words_.size(), rhs.words_.size());
        for (size_t i = 0; i < n; ++i)
            words_[i] |= rhs.words_[i];
        return *this;
    }

    DynBitset operator&(const DynBitset& rhs) const {
        DynBitset result = *this;
        result &= rhs;
        return result;
    }

    DynBitset operator|(const DynBitset& rhs) const {
        DynBitset result = *this;
        result |= rhs;
        return result;
    }

    // ── Queries ───────────────────────────────────────────────────────────────
    bool is_zero() const {
        for (auto w : words_)
            if (w != 0) return false;
        return true;
    }

    bool intersects(const DynBitset& rhs) const {
        size_t n = std::min(words_.size(), rhs.words_.size());
        for (size_t i = 0; i < n; ++i)
            if (words_[i] & rhs.words_[i]) return true;
        return false;
    }

    size_t popcount() const {
        size_t count = 0;
        for (auto w : words_)
            count += __builtin_popcountll(w);
        return count;
    }

    // ── Intersection popcount (without creating temp) ─────────────────────────
    size_t and_popcount(const DynBitset& rhs) const {
        size_t count = 0;
        size_t n = std::min(words_.size(), rhs.words_.size());
        for (size_t i = 0; i < n; ++i)
            count += __builtin_popcountll(words_[i] & rhs.words_[i]);
        return count;
    }

    // ── Raw access (for SIMD or manual loops) ─────────────────────────────────
    uint64_t* data() { return words_.data(); }
    const uint64_t* data() const { return words_.data(); }
    uint64_t word(size_t i) const { return words_[i]; }
    uint64_t& word(size_t i) { return words_[i]; }

    // ── Copy / Snapshot ───────────────────────────────────────────────────────
    DynBitset snapshot() const { return *this; }

    bool operator==(const DynBitset& rhs) const {
        return num_bits_ == rhs.num_bits_ && words_ == rhs.words_;
    }
    bool operator!=(const DynBitset& rhs) const { return !(*this == rhs); }

private:
    static size_t num_words(size_t bits) {
        return (bits + WORD_BITS - 1) / WORD_BITS;
    }

    void sanitize() {
        if (num_bits_ > 0 && (num_bits_ % WORD_BITS) != 0) {
            size_t tail = num_bits_ % WORD_BITS;
            words_.back() &= (1ULL << tail) - 1;
        }
    }

    size_t num_bits_;
    std::vector<uint64_t> words_;
};

} // namespace hyb
