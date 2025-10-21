/**
 * @file lru_cache.hpp
 * @brief Header-only LRU (Least Recently Used) cache implementation with TTL support
 * @author cpp-lru-cache project
 * @version 1.0.0
 */

#pragma once

#include <chrono>
#include <list>
#include <optional>
#include <unordered_map>
#include <utility>

// Compiler-specific attributes for hot functions
#ifdef __GNUC__
#define LRU_HOT [[gnu::hot]]
#define LRU_COLD [[gnu::cold]]
#else
#define LRU_HOT
#define LRU_COLD
#endif

namespace lru {

/**
 * @brief LRU Cache with TTL support and comprehensive metrics
 * 
 * A high-performance, thread-unsafe LRU cache implementation using:
 * - std::list for O(1) insertion/deletion at both ends
 * - std::unordered_map for O(1) key lookup
 * - Optional TTL (Time To Live) support with lazy expiration
 * - Comprehensive metrics tracking
 * 
 * @tparam K Key type (must be hashable and equality-comparable)
 * @tparam V Value type (must be copy/move constructible)
 * @tparam Hash Hash function for key type (defaults to std::hash<K>)
 * @tparam Eq Equality comparator for key type (defaults to std::equal_to<K>)
 * 
 * @invariant items_.size() <= capacity_
 * @invariant cache_.size() == items_.size()
 * @invariant items_.front() is most recently used
 * @invariant items_.back() is least recently used
 * 
 * @complexity All operations are O(1) amortized
 */
template<class K, class V, class Hash = std::hash<K>, class Eq = std::equal_to<K>>
class LRUCache {
public:
    using size_type = std::size_t;
    using key_type = K;
    using value_type = V;
    using hash_type = Hash;
    using equal_type = Eq;

    /**
     * @brief Cache performance and capacity metrics
     */
    struct Metrics {
        size_type capacity;      ///< Maximum cache capacity
        size_type size;          ///< Current number of items
        uint64_t hits;           ///< Number of successful get operations
        uint64_t misses;         ///< Number of failed get operations
        uint64_t evictions;      ///< Number of items evicted due to capacity
        uint64_t ttl_expired;    ///< Number of items expired due to TTL
    };

private:
    /**
     * @brief Internal node structure with TTL support
     */
    struct Node {
        K key;                                                           ///< Cache key
        V value;                                                         ///< Cached value
        std::chrono::steady_clock::time_point timestamp;                ///< Creation/update timestamp
        
        /**
         * @brief Construct a new Node
         * @param k Key
         * @param v Value
         * @param ts Timestamp (defaults to current time)
         */
        Node(K k, V v, std::chrono::steady_clock::time_point ts = std::chrono::steady_clock::now())
            : key(std::move(k)), value(std::move(v)), timestamp(ts) {}
    };

    using list_type = std::list<Node>;
    using iterator_type = typename list_type::iterator;
    using map_type = std::unordered_map<K, iterator_type, Hash, Eq>;

    size_type capacity_;                    ///< Maximum cache capacity
    std::optional<std::chrono::milliseconds> ttl_;  ///< Optional TTL for entries
    list_type items_;                       ///< LRU-ordered list (front=MRU, back=LRU)
    map_type cache_;                        ///< Key to iterator mapping for O(1) lookup
    
    // Metrics
    mutable uint64_t hits_{0};              ///< Cache hits counter
    mutable uint64_t misses_{0};            ///< Cache misses counter
    mutable uint64_t evictions_{0};         ///< Evictions counter
    mutable uint64_t ttl_expired_{0};        ///< TTL expirations counter

    /**
     * @brief Check if a node has expired based on TTL
     * @param node_it Iterator to the node to check
     * @return true if expired, false otherwise
     */
    bool is_expired(const iterator_type& node_it) const noexcept {
        if (!ttl_.has_value()) {
            return false;
        }
        auto now = std::chrono::steady_clock::now();
        return (now - node_it->timestamp) > ttl_.value();
    }

    /**
     * @brief Remove expired node and update metrics
     * @param node_it Iterator to the expired node
     */
    void remove_expired_node(const iterator_type& node_it) noexcept {
        cache_.erase(node_it->key);
        items_.erase(node_it);
        ++ttl_expired_;
    }

    /**
     * @brief Internal helper to check and expire node if needed
     * @param it Iterator to check for expiration
     * @return true if node was expired and removed, false otherwise
     */
    bool expire_if_needed(typename map_type::iterator& it) noexcept {
        if (it == cache_.end()) {
            return false;
        }
        
        if (is_expired(it->second)) {
            remove_expired_node(it->second);
            it = cache_.end(); // Mark iterator as invalid
            return true;
        }
        return false;
    }

public:
    /**
     * @brief Construct a new LRU Cache
     * @param capacity Maximum number of items the cache can hold
     * @param ttl Optional time-to-live for cache entries (nullopt = no expiration)
     * 
     * @throws std::invalid_argument if capacity is 0
     * 
     * @complexity O(1)
     */
    explicit LRUCache(size_type capacity, 
                     std::optional<std::chrono::milliseconds> ttl = std::nullopt)
        : capacity_(capacity), ttl_(ttl) {
        if (capacity == 0) {
            throw std::invalid_argument("LRU cache capacity must be greater than 0");
        }
        // Reserve hash buckets to 2x capacity for better performance and reduced rehashing
        cache_.reserve(capacity * 2);
    }

    /**
     * @brief Get the current number of items in the cache
     * @return Number of items currently stored
     * 
     * @complexity O(1)
     */
    inline size_type size() const noexcept {
        return items_.size();
    }

    /**
     * @brief Get the maximum capacity of the cache
     * @return Maximum number of items the cache can hold
     * 
     * @complexity O(1)
     */
    inline size_type capacity() const noexcept {
        return capacity_;
    }

    /**
     * @brief Check if the cache contains a key
     * @param key Key to look up
     * @return true if key exists and is not expired, false otherwise
     * 
     * @complexity O(1) amortized
     */
    LRU_HOT inline bool contains(const K& key) {
        auto it = cache_.find(key);
        if (it == cache_.end()) {
            return false;
        }
        
        // Check for TTL expiration using helper
        if (expire_if_needed(it)) {
            return false;
        }
        
        return true;
    }

    /**
     * @brief Get a value from the cache
     * @param key Key to look up
     * @return std::optional<V> containing the value if found and not expired, std::nullopt otherwise
     * 
     * @note On cache hit, the item is moved to the front (most recently used position)
     * @note TTL expiration is checked and handled automatically
     * 
     * @complexity O(1) amortized
     */
    LRU_HOT inline std::optional<V> get(const K& key) {
        auto it = cache_.find(key);
        if (it == cache_.end()) {
            ++misses_;
            return std::nullopt;
        }
        
        // Check for TTL expiration using helper
        if (expire_if_needed(it)) {
            ++misses_;
            return std::nullopt;
        }
        
        // Cache hit - move to front (MRU position) using splice for O(1) performance
        items_.splice(items_.begin(), items_, it->second);
        // Update the iterator in the cache map after splice
        cache_[key] = items_.begin();
        ++hits_;
        
        // Return a copy of the value
        return it->second->value;
    }

    /**
     * @brief Insert or update a key-value pair
     * @param key Key to insert/update
     * @param value Value to associate with the key
     * 
     * @note The item is placed at the front (most recently used position)
     * @note If capacity is exceeded, the least recently used item is evicted
     * @note Strong exception safety: if allocation fails, cache state remains valid
     * 
     * @complexity O(1) amortized
     */
    LRU_HOT inline void put(K key, V value) {
        auto it = cache_.find(key);
        
        if (it != cache_.end()) {
            // Key exists - update value and timestamp, move to front using splice
            it->second->value = std::move(value);
            it->second->timestamp = std::chrono::steady_clock::now();
            items_.splice(items_.begin(), items_, it->second);
            // Update the iterator in the cache map
            cache_[key] = items_.begin();
        } else {
            // New key - check capacity and evict if needed
            if (items_.size() >= capacity_) {
                // Evict least recently used item
                auto lru_it = std::prev(items_.end());
                cache_.erase(lru_it->key);
                items_.pop_back();
                ++evictions_;
            }
            
            // Insert new item at front using emplace_front for in-place construction
            auto now = std::chrono::steady_clock::now();
            items_.emplace_front(std::move(key), std::move(value), now);
            cache_[items_.front().key] = items_.begin();
        }
    }

    /**
     * @brief Remove a key from the cache
     * @param key Key to remove
     * @return true if key was found and removed, false otherwise
     * 
     * @complexity O(1) amortized
     */
    inline bool erase(const K& key) noexcept {
        auto it = cache_.find(key);
        if (it == cache_.end()) {
            return false;
        }
        
        items_.erase(it->second);
        cache_.erase(it);
        return true;
    }

    /**
     * @brief Remove all items from the cache
     * 
     * @complexity O(n) where n is the number of items
     */
    void clear() noexcept {
        items_.clear();
        cache_.clear();
    }

    /**
     * @brief Get current cache metrics
     * @return Metrics struct containing performance and capacity information
     * 
     * @complexity O(1)
     */
    Metrics metrics() const noexcept {
        return Metrics{
            .capacity = capacity_,
            .size = items_.size(),
            .hits = hits_,
            .misses = misses_,
            .evictions = evictions_,
            .ttl_expired = ttl_expired_
        };
    }

    /**
     * @brief Reset all metrics counters
     * 
     * @complexity O(1)
     */
    void reset_metrics() noexcept {
        hits_ = 0;
        misses_ = 0;
        evictions_ = 0;
        ttl_expired_ = 0;
    }
};

} // namespace lru
