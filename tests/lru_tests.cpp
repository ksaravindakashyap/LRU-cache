#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "lru_cache.hpp"
#include "ts_lru_cache.hpp"
#include <string>
#include <chrono>
#include <thread>
#include <vector>
#include <atomic>
#include <future>
#include <random>

TEST_CASE("LRU Cache - Basic Put/Get and LRU Eviction") {
    lru::LRUCache<int, std::string> cache(3);
    
    SUBCASE("Insert up to capacity") {
        cache.put(1, "one");
        cache.put(2, "two");
        cache.put(3, "three");
        
        CHECK(cache.size() == 3);
        CHECK(cache.get(1).value() == "one");
        CHECK(cache.get(2).value() == "two");
        CHECK(cache.get(3).value() == "three");
    }
    
    SUBCASE("LRU eviction on N+1 insert") {
        cache.put(1, "one");
        cache.put(2, "two");
        cache.put(3, "three");
        cache.put(4, "four"); // Should evict key 1 (LRU)
        
        CHECK(cache.size() == 3);
        CHECK(cache.get(1) == std::nullopt); // Evicted
        CHECK(cache.get(2).value() == "two");
        CHECK(cache.get(3).value() == "three");
        CHECK(cache.get(4).value() == "four");
    }
    
    SUBCASE("MRU moves on access") {
        cache.put(1, "one");
        cache.put(2, "two");
        cache.put(3, "three");
        
        // Access key 1 to make it MRU
        cache.get(1);
        
        // Insert new item - should evict key 2 (now LRU)
        cache.put(4, "four");
        
        CHECK(cache.size() == 3);
        CHECK(cache.get(1).value() == "one"); // Still there (was MRU)
        CHECK(cache.get(2) == std::nullopt); // Evicted
        CHECK(cache.get(3).value() == "three");
        CHECK(cache.get(4).value() == "four");
    }
}

TEST_CASE("LRU Cache - Update Existing Key") {
    lru::LRUCache<int, std::string> cache(3);
    
    SUBCASE("Update value and MRU position") {
        cache.put(1, "one");
        cache.put(2, "two");
        cache.put(3, "three");
        
        // Update key 1 - should move to MRU position
        cache.put(1, "updated_one");
        
        CHECK(cache.size() == 3);
        CHECK(cache.get(1).value() == "updated_one");
        
        // Insert new item - should evict key 2 (now LRU)
        cache.put(4, "four");
        
        CHECK(cache.size() == 3);
        CHECK(cache.get(1).value() == "updated_one"); // Still there (was MRU)
        CHECK(cache.get(2) == std::nullopt); // Evicted
        CHECK(cache.get(3).value() == "three");
        CHECK(cache.get(4).value() == "four");
    }
    
    SUBCASE("Update with same value") {
        cache.put(1, "one");
        cache.put(2, "two");
        cache.put(3, "three"); // Fill the cache
        
        // Update with same value - should still move to MRU
        cache.put(1, "one");
        
        cache.put(4, "four"); // Should evict key 2 (now LRU)
        
        CHECK(cache.get(1).value() == "one"); // Still there
        CHECK(cache.get(2) == std::nullopt); // Evicted
        CHECK(cache.get(3).value() == "three");
        CHECK(cache.get(4).value() == "four");
    }
}

TEST_CASE("LRU Cache - TTL Behavior") {
    using namespace std::chrono_literals;
    
    SUBCASE("TTL expiration") {
        lru::LRUCache<int, std::string> cache(3, 20ms);
        
        cache.put(1, "one");
        cache.put(2, "two");
        
        // Wait for TTL to expire
        std::this_thread::sleep_for(25ms);
        
        // Access should trigger expiration
        CHECK(!cache.contains(1));
        CHECK(!cache.contains(2));
        CHECK(cache.get(1) == std::nullopt);
        CHECK(cache.get(2) == std::nullopt);
        
        auto metrics = cache.metrics();
        CHECK(metrics.ttl_expired == 2);
    }
    
    SUBCASE("Reinsert refreshes timestamp") {
        lru::LRUCache<int, std::string> cache(3, 50ms);
        
        cache.put(1, "one");
        std::this_thread::sleep_for(20ms);
        
        // Reinsert before expiration - should refresh timestamp
        cache.put(1, "updated_one");
        std::this_thread::sleep_for(30ms);
        
        // Should still be there (timestamp refreshed to 20ms, so now at 20+30=50ms total, but only 30ms since refresh)
        CHECK(cache.contains(1));
        CHECK(cache.get(1).value() == "updated_one");
        
        auto metrics = cache.metrics();
        CHECK(metrics.ttl_expired == 0);
    }
    
    SUBCASE("No TTL - items don't expire") {
        lru::LRUCache<int, std::string> cache(3); // No TTL
        
        cache.put(1, "one");
        std::this_thread::sleep_for(50ms);
        
        // Should still be there
        CHECK(cache.contains(1));
        CHECK(cache.get(1).value() == "one");
        
        auto metrics = cache.metrics();
        CHECK(metrics.ttl_expired == 0);
    }
}

TEST_CASE("LRU Cache - Edge Cases") {
    SUBCASE("Zero capacity throws") {
        CHECK_THROWS_AS((lru::LRUCache<int, std::string>(0)), std::invalid_argument);
    }
    
    SUBCASE("Capacity 1 - flip-flop behavior") {
        lru::LRUCache<int, std::string> cache(1);
        
        cache.put(1, "one");
        CHECK(cache.size() == 1);
        CHECK(cache.get(1).value() == "one");
        
        cache.put(2, "two"); // Should evict 1
        CHECK(cache.size() == 1);
        CHECK(cache.get(1) == std::nullopt);
        CHECK(cache.get(2).value() == "two");
        
        cache.put(1, "one_again"); // Should evict 2
        CHECK(cache.size() == 1);
        CHECK(cache.get(2) == std::nullopt);
        CHECK(cache.get(1).value() == "one_again");
    }
    
    SUBCASE("Erase returns correct bool") {
        lru::LRUCache<int, std::string> cache(3);
        
        cache.put(1, "one");
        cache.put(2, "two");
        
        CHECK(cache.erase(1) == true);  // Existing key
        CHECK(cache.erase(3) == false); // Non-existing key
        CHECK(cache.size() == 1);
        CHECK(!cache.contains(1));
        CHECK(cache.contains(2));
    }
    
    SUBCASE("Clear empties cache") {
        lru::LRUCache<int, std::string> cache(3);
        
        cache.put(1, "one");
        cache.put(2, "two");
        cache.put(3, "three");
        
        CHECK(cache.size() == 3);
        cache.clear();
        CHECK(cache.size() == 0);
        CHECK(!cache.contains(1));
        CHECK(!cache.contains(2));
        CHECK(!cache.contains(3));
    }
}

TEST_CASE("ThreadSafe LRU Cache - Basic Smoke Test") {
    lru::ThreadSafeLRUCache<int, std::string> cache(3);
    
    SUBCASE("Basic operations") {
        cache.put(1, "one");
        cache.put(2, "two");
        
        CHECK(cache.size() == 2);
        CHECK(cache.contains(1));
        CHECK(cache.get(1).value() == "one");
        
        cache.erase(1);
        CHECK(cache.size() == 1);
        CHECK(!cache.contains(1));
    }
    
    SUBCASE("Concurrent readers/writers smoke test") {
        const int num_threads = 4;
        const int operations_per_thread = 50;
        std::atomic<int> operations_completed{0};
        
        std::vector<std::thread> threads;
        
        for (int t = 0; t < num_threads; ++t) {
            threads.emplace_back([&, t]() {
                for (int i = 0; i < operations_per_thread; ++i) {
                    int key = t * operations_per_thread + i;
                    
                    // Mix of operations
                    if (i % 3 == 0) {
                        cache.put(key, "value_" + std::to_string(key));
                    } else if (i % 3 == 1) {
                        cache.get(key);
                    } else {
                        cache.contains(key);
                    }
                    
                    ++operations_completed;
                }
            });
        }
        
        for (auto& thread : threads) {
            thread.join();
        }
        
        // All operations should complete without crashes
        CHECK(operations_completed.load() == num_threads * operations_per_thread);
        CHECK(cache.size() <= 3); // Should not exceed capacity
    }
}

TEST_CASE("LRU Cache - Metrics") {
    lru::LRUCache<int, std::string> cache(3);
    
    SUBCASE("Metrics tracking") {
        cache.put(1, "one");
        cache.put(2, "two");
        cache.put(3, "three");
        cache.put(4, "four"); // Should evict 1
        
        cache.get(2); // Hit
        cache.get(5); // Miss
        
        auto metrics = cache.metrics();
        CHECK(metrics.capacity == 3);
        CHECK(metrics.size == 3);
        CHECK(metrics.hits == 1);
        CHECK(metrics.misses == 1);
        CHECK(metrics.evictions == 1);
    }
}
