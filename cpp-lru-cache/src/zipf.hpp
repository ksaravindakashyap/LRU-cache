/**
 * @file zipf.hpp
 * @brief Lightweight Zipf distribution sampler for integer keys [0, n)
 * @author cpp-lru-cache project
 * @version 1.0.0
 */

#pragma once

#include <vector>
#include <random>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace zipf {

/**
 * @brief Efficient Zipf distribution sampler using precomputed harmonic CDF
 * 
 * A lightweight implementation of the Zipf distribution for sampling integer keys
 * in the range [0, n). Uses precomputed harmonic cumulative distribution function
 * for O(1) sampling performance.
 * 
 * @note s parameter is clamped to range [0.5, 2.0] for numerical stability
 * @note Falls back to uniform distribution when s <= 0
 * 
 * @complexity Constructor: O(n), sample(): O(1)
 */
class ZipfSampler {
public:
    /**
     * @brief Construct a new ZipfSampler
     * @param n Number of keys (range [0, n))
     * @param s Zipf skew parameter (clamped to [0.5, 2.0])
     * @param seed Random number generator seed
     * 
     * @throws std::invalid_argument if n is 0
     * 
     * @complexity O(n)
     */
    explicit ZipfSampler(std::size_t n, double s, uint64_t seed = 123) 
        : n_(n), s_(clamp_s(s)), uniform_gen_(seed) {
        
        if (n == 0) {
            throw std::invalid_argument("ZipfSampler: n must be greater than 0");
        }
        
        if (s_ <= 0.0) {
            // Fall back to uniform distribution
            use_uniform_ = true;
            uniform_dist_ = std::uniform_int_distribution<std::size_t>(0, n_ - 1);
        } else {
            use_uniform_ = false;
            build_cdf();
        }
    }
    
    /**
     * @brief Sample a key from the Zipf distribution
     * @return std::size_t Key in range [0, n)
     * 
     * @complexity O(1)
     */
    std::size_t sample() {
        if (use_uniform_) {
            return uniform_dist_(uniform_gen_);
        }
        
        // Binary search in precomputed CDF
        double u = uniform_real_(uniform_gen_);
        auto it = std::lower_bound(cdf_.begin(), cdf_.end(), u);
        std::size_t index = std::distance(cdf_.begin(), it);
        
        // Clamp to valid range
        return std::min(index, n_ - 1);
    }
    
    /**
     * @brief Get the number of keys
     * @return std::size_t Number of keys (range [0, n))
     */
    std::size_t size() const noexcept {
        return n_;
    }
    
    /**
     * @brief Get the skew parameter
     * @return double Clamped skew parameter
     */
    double skew() const noexcept {
        return s_;
    }
    
    /**
     * @brief Check if using uniform distribution
     * @return true if using uniform distribution, false if using Zipf
     */
    bool is_uniform() const noexcept {
        return use_uniform_;
    }

private:
    std::size_t n_;                                    ///< Number of keys
    double s_;                                         ///< Clamped skew parameter
    bool use_uniform_;                                 ///< Whether to use uniform distribution
    std::vector<double> cdf_;                          ///< Precomputed cumulative distribution
    std::mt19937_64 uniform_gen_;                      ///< Random number generator
    std::uniform_real_distribution<double> uniform_real_{0.0, 1.0}; ///< Real uniform distribution
    std::uniform_int_distribution<std::size_t> uniform_dist_; ///< Integer uniform distribution
    
    /**
     * @brief Clamp skew parameter to valid range
     * @param s Input skew parameter
     * @return double Clamped skew parameter in [0.5, 2.0]
     */
    static double clamp_s(double s) {
        if (s <= 0.0) {
            return 0.0; // Will trigger uniform fallback
        }
        return std::clamp(s, 0.5, 2.0);
    }
    
    /**
     * @brief Build the cumulative distribution function
     * 
     * Precomputes the harmonic series and builds a CDF for O(1) sampling.
     * Uses the generalized harmonic series: H(n,s) = sum(k=1 to n) 1/k^s
     * 
     * @complexity O(n)
     */
    void build_cdf() {
        // Compute harmonic number H(n, s)
        double harmonic_n = 0.0;
        for (std::size_t k = 1; k <= n_; ++k) {
            harmonic_n += 1.0 / std::pow(k, s_);
        }
        
        // Build cumulative distribution function
        cdf_.reserve(n_);
        double cumulative = 0.0;
        
        for (std::size_t k = 1; k <= n_; ++k) {
            double prob = (1.0 / std::pow(k, s_)) / harmonic_n;
            cumulative += prob;
            cdf_.push_back(cumulative);
        }
        
        // Ensure the last value is exactly 1.0 to avoid floating point issues
        if (!cdf_.empty()) {
            cdf_.back() = 1.0;
        }
    }
};

/**
 * @brief Create a ZipfSampler with default parameters
 * @param n Number of keys
 * @param s Skew parameter
 * @return ZipfSampler Configured sampler
 */
inline ZipfSampler make_zipf(std::size_t n, double s) {
    return ZipfSampler(n, s);
}

/**
 * @brief Create a uniform sampler (equivalent to ZipfSampler with s <= 0)
 * @param n Number of keys
 * @return ZipfSampler Uniform sampler
 */
inline ZipfSampler make_uniform(std::size_t n) {
    return ZipfSampler(n, 0.0);
}

} // namespace zipf
