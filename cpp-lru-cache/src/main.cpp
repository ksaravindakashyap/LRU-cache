#include <iostream>
#include <chrono>
#include <random>
#include <vector>
#include <thread>
#include <atomic>
#include <string>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include "lru_cache.hpp"
#include "ts_lru_cache.hpp"
#include "zipf.hpp"

// Simple POD value type for benchmarking
struct Value {
    int a, b;
    Value() = default;
    Value(int a, int b) : a(a), b(b) {}
    bool operator==(const Value& other) const {
        return a == other.a && b == other.b;
    }
};

// RAII Timer utility
class Timer {
public:
    Timer() : start_(std::chrono::high_resolution_clock::now()) {}
    
    ~Timer() {
        auto end = std::chrono::high_resolution_clock::now();
        duration_ = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start_);
    }
    
    std::chrono::nanoseconds duration() const { return duration_; }
    
private:
    std::chrono::high_resolution_clock::time_point start_;
    std::chrono::nanoseconds duration_{0};
};

// ZipfGenerator is now replaced by zipf::ZipfSampler

// Operation type
enum class OpType { GET, PUT };

// Workload operation
struct Operation {
    OpType type;
    int key;
    Value value;
};

// Benchmark configuration
struct Config {
    int cap = 1000;
    int ops = 100000;
    double read_ratio = 0.8;
    int keys = 10000;
    int ttl_ms = 0;
    double zipf_s = 0.0; // 0 = uniform, >0 = zipf
};

// Benchmark results
struct Results {
    std::string scenario;
    int cap;
    int keys;
    int ops;
    double read_ratio;
    double zipf_s;
    int ttl_ms;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
    uint64_t ttl_expired;
    double ns_per_op;
};

// Parse command line arguments
Config parse_args(int argc, char* argv[]) {
    Config config;
    
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg.find("--cap=") == 0) {
            config.cap = std::stoi(arg.substr(6));
        } else if (arg.find("--ops=") == 0) {
            config.ops = std::stoi(arg.substr(6));
        } else if (arg.find("--read-ratio=") == 0) {
            config.read_ratio = std::stod(arg.substr(13));
        } else if (arg.find("--keys=") == 0) {
            config.keys = std::stoi(arg.substr(7));
        } else if (arg.find("--ttl-ms=") == 0) {
            config.ttl_ms = std::stoi(arg.substr(9));
        } else if (arg.find("--zipf=") == 0) {
            config.zipf_s = std::stod(arg.substr(7));
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "LRU Cache Benchmark\n";
            std::cout << "Usage: lru_bench [options]\n";
            std::cout << "Options:\n";
            std::cout << "  --cap=<int>        Cache capacity (default: 1000)\n";
            std::cout << "  --ops=<int>        Number of operations (default: 100000)\n";
            std::cout << "  --read-ratio=<0..1> Read ratio (default: 0.8)\n";
            std::cout << "  --keys=<int>       Number of unique keys (default: 10000)\n";
            std::cout << "  --ttl-ms=<int>      TTL in milliseconds, 0=no TTL (default: 0)\n";
            std::cout << "  --zipf=<s>          Zipf skew parameter, 0=uniform (default: 0.0)\n";
            std::cout << "  --help, -h          Show this help\n";
            exit(0);
        }
    }
    
    return config;
}

// Generate workload
std::vector<Operation> generate_workload(const Config& config, std::mt19937& gen) {
    std::vector<Operation> operations;
    operations.reserve(config.ops);
    
    std::uniform_real_distribution<double> op_dist(0.0, 1.0);
    std::uniform_int_distribution<int> value_dist(1, 1000);
    
    // Use the new ZipfSampler
    zipf::ZipfSampler zipf_sampler(config.keys, config.zipf_s);
    std::uniform_int_distribution<int> uniform_gen(0, config.keys - 1);
    
    for (int i = 0; i < config.ops; ++i) {
        Operation op;
        
        // Choose operation type based on read ratio
        if (op_dist(gen) < config.read_ratio) {
            op.type = OpType::GET;
        } else {
            op.type = OpType::PUT;
        }
        
        // Choose key using ZipfSampler or uniform
        if (config.zipf_s > 0.0 && !zipf_sampler.is_uniform()) {
            op.key = static_cast<int>(zipf_sampler.sample());
        } else {
            op.key = uniform_gen(gen);
        }
        
        // Generate value for PUT operations
        if (op.type == OpType::PUT) {
            op.value = Value(value_dist(gen), value_dist(gen));
        }
        
        operations.push_back(op);
    }
    
    return operations;
}

// Run single-threaded benchmark
Results run_single_threaded(const Config& config, const std::vector<Operation>& operations) {
    std::optional<std::chrono::milliseconds> ttl;
    if (config.ttl_ms > 0) {
        ttl = std::chrono::milliseconds(config.ttl_ms);
    }
    
    lru::LRUCache<int, Value> cache(config.cap, ttl);
    
    Timer timer;
    
    for (const auto& op : operations) {
        if (op.type == OpType::GET) {
            cache.get(op.key);
        } else {
            cache.put(op.key, op.value);
        }
    }
    
    auto metrics = cache.metrics();
    auto duration = timer.duration();
    
    return {
        "LRUCache",
        config.cap,
        config.keys,
        config.ops,
        config.read_ratio,
        config.zipf_s,
        config.ttl_ms,
        metrics.hits,
        metrics.misses,
        metrics.evictions,
        metrics.ttl_expired,
        static_cast<double>(duration.count()) / config.ops
    };
}

// Run multi-threaded benchmark
Results run_multi_threaded(const Config& config, const std::vector<Operation>& operations) {
    std::optional<std::chrono::milliseconds> ttl;
    if (config.ttl_ms > 0) {
        ttl = std::chrono::milliseconds(config.ttl_ms);
    }
    
    lru::ThreadSafeLRUCache<int, Value> cache(config.cap, ttl);
    
    const int num_reader_threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) / 2);
    const int num_writer_threads = 1;
    // const int total_threads = num_reader_threads + num_writer_threads;
    
    // Split operations between readers and writers
    std::vector<Operation> reader_ops, writer_ops;
    for (const auto& op : operations) {
        if (op.type == OpType::GET) {
            reader_ops.push_back(op);
        } else {
            writer_ops.push_back(op);
        }
    }
    
    // Distribute reader operations among reader threads
    std::vector<std::vector<Operation>> reader_workloads(num_reader_threads);
    for (size_t i = 0; i < reader_ops.size(); ++i) {
        reader_workloads[i % num_reader_threads].push_back(reader_ops[i]);
    }
    
    // Distribute writer operations among writer threads
    std::vector<std::vector<Operation>> writer_workloads(num_writer_threads);
    for (size_t i = 0; i < writer_ops.size(); ++i) {
        writer_workloads[i % num_writer_threads].push_back(writer_ops[i]);
    }
    
    std::atomic<int> operations_completed{0};
    std::vector<std::thread> threads;
    
    Timer timer;
    
    // Launch reader threads
    for (int t = 0; t < num_reader_threads; ++t) {
        threads.emplace_back([&, t]() {
            for (const auto& op : reader_workloads[t]) {
                cache.get(op.key);
                operations_completed++;
            }
        });
    }
    
    // Launch writer threads
    for (int t = 0; t < num_writer_threads; ++t) {
        threads.emplace_back([&, t]() {
            for (const auto& op : writer_workloads[t]) {
                cache.put(op.key, op.value);
                operations_completed++;
            }
        });
    }
    
    // Wait for all threads
    for (auto& thread : threads) {
        thread.join();
    }
    
    auto metrics = cache.metrics();
    auto duration = timer.duration();
    
    return {
        "ThreadSafeLRUCache",
        config.cap,
        config.keys,
        config.ops,
        config.read_ratio,
        config.zipf_s,
        config.ttl_ms,
        metrics.hits,
        metrics.misses,
        metrics.evictions,
        metrics.ttl_expired,
        static_cast<double>(duration.count()) / operations_completed.load()
    };
}

// Print results table
void print_results(const std::vector<Results>& results) {
    std::cout << std::left;
    std::cout << std::setw(20) << "scenario" 
              << std::setw(6) << "cap"
              << std::setw(8) << "keys"
              << std::setw(8) << "ops"
              << std::setw(12) << "read_ratio"
              << std::setw(8) << "zipf_s"
              << std::setw(8) << "ttl_ms"
              << std::setw(8) << "hits"
              << std::setw(8) << "misses"
              << std::setw(10) << "evictions"
              << std::setw(12) << "ttl_expired"
              << std::setw(10) << "ns/op"
              << "\n";
    
    std::cout << std::string(120, '-') << "\n";
    
    for (const auto& r : results) {
        std::cout << std::setw(20) << r.scenario
                  << std::setw(6) << r.cap
                  << std::setw(8) << r.keys
                  << std::setw(8) << r.ops
                  << std::setw(12) << std::fixed << std::setprecision(2) << r.read_ratio
                  << std::setw(8) << std::fixed << std::setprecision(1) << r.zipf_s
                  << std::setw(8) << r.ttl_ms
                  << std::setw(8) << r.hits
                  << std::setw(8) << r.misses
                  << std::setw(10) << r.evictions
                  << std::setw(12) << r.ttl_expired
                  << std::setw(10) << std::fixed << std::setprecision(1) << r.ns_per_op
                  << "\n";
    }
}

int main(int argc, char* argv[]) {
    try {
        Config config = parse_args(argc, argv);
        
        std::cout << "LRU Cache Benchmark\n";
        std::cout << "===================\n";
        std::cout << "Configuration:\n";
        std::cout << "  Capacity: " << config.cap << "\n";
        std::cout << "  Operations: " << config.ops << "\n";
        std::cout << "  Read ratio: " << config.read_ratio << "\n";
        std::cout << "  Keys: " << config.keys << "\n";
        std::cout << "  TTL: " << config.ttl_ms << "ms\n";
        std::cout << "  Zipf skew: " << config.zipf_s << "\n\n";
        
        // Generate workload
        std::random_device rd;
        std::mt19937 gen(rd());
        auto operations = generate_workload(config, gen);
        
        std::vector<Results> results;
        
        // Run single-threaded benchmark
        std::cout << "Running single-threaded benchmark...\n";
        results.push_back(run_single_threaded(config, operations));
        
        // Run multi-threaded benchmark
        std::cout << "Running multi-threaded benchmark...\n";
        results.push_back(run_multi_threaded(config, operations));
        
        // Print results
        std::cout << "\nResults:\n";
        print_results(results);
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    
    return 0;
}
