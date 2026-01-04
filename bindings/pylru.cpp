/**
 * @file pylru.cpp
 * @brief Python bindings for LRU cache using pybind11
 * @author cpp-lru-cache project
 * @version 1.0.0
 */

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/chrono.h>
#include <chrono>
#include "../include/lru_cache.hpp"

namespace py = pybind11;

PYBIND11_MODULE(pylru, m) {
    m.doc() = "High-performance LRU cache with TTL support and comprehensive metrics";

    // Bind the Metrics struct
    py::class_<lru::LRUCache<int, int>::Metrics>(m, "Metrics")
        .def_readonly("capacity", &lru::LRUCache<int, int>::Metrics::capacity)
        .def_readonly("size", &lru::LRUCache<int, int>::Metrics::size)
        .def_readonly("hits", &lru::LRUCache<int, int>::Metrics::hits)
        .def_readonly("misses", &lru::LRUCache<int, int>::Metrics::misses)
        .def_readonly("evictions", &lru::LRUCache<int, int>::Metrics::evictions)
        .def_readonly("ttl_expired", &lru::LRUCache<int, int>::Metrics::ttl_expired)
        .def("__repr__", [](const lru::LRUCache<int, int>::Metrics& m) {
            return "Metrics(capacity=" + std::to_string(m.capacity) + 
                   ", size=" + std::to_string(m.size) + 
                   ", hits=" + std::to_string(m.hits) + 
                   ", misses=" + std::to_string(m.misses) + 
                   ", evictions=" + std::to_string(m.evictions) + 
                   ", ttl_expired=" + std::to_string(m.ttl_expired) + ")";
        });

    // Bind the LRUCache class
    py::class_<lru::LRUCache<int, int>>(m, "LRUCache")
        .def(py::init<size_t, std::optional<std::chrono::milliseconds>>(),
             py::arg("capacity"),
             py::arg("ttl") = py::none(),
             "Create an LRU cache with the specified capacity and optional TTL")
        
        // Core operations
        .def("get", &lru::LRUCache<int, int>::get,
             py::arg("key"),
             "Get a value from the cache. Returns None if not found or expired.")
        
        .def("put", &lru::LRUCache<int, int>::put,
             py::arg("key"), py::arg("value"),
             "Insert or update a key-value pair in the cache.")
        
        .def("erase", &lru::LRUCache<int, int>::erase,
             py::arg("key"),
             "Remove a key from the cache. Returns True if key was found and removed.")
        
        .def("contains", &lru::LRUCache<int, int>::contains,
             py::arg("key"),
             "Check if the cache contains a key. Returns False if expired.")
        
        // Capacity and size
        .def("size", &lru::LRUCache<int, int>::size,
             "Get the current number of items in the cache.")
        
        .def("capacity", &lru::LRUCache<int, int>::capacity,
             "Get the maximum capacity of the cache.")
        
        .def("clear", &lru::LRUCache<int, int>::clear,
             "Remove all items from the cache.")
        
        // Metrics
        .def("metrics", &lru::LRUCache<int, int>::metrics,
             "Get current cache performance metrics.")
        
        .def("reset_metrics", &lru::LRUCache<int, int>::reset_metrics,
             "Reset all performance metrics counters.")
        
        // String representation
        .def("__repr__", [](const lru::LRUCache<int, int>& cache) {
            auto metrics = cache.metrics();
            return "LRUCache(capacity=" + std::to_string(metrics.capacity) + 
                   ", size=" + std::to_string(metrics.size) + 
                   ", hit_rate=" + std::to_string(100.0 * metrics.hits / 
                   std::max(1UL, metrics.hits + metrics.misses)) + "%)";
        })
        
        .def("__len__", &lru::LRUCache<int, int>::size)
        .def("__contains__", &lru::LRUCache<int, int>::contains);

    // Module-level functions
    m.def("create_cache", [](size_t capacity, std::optional<std::chrono::milliseconds> ttl = std::nullopt) {
        return lru::LRUCache<int, int>(capacity, ttl);
    }, py::arg("capacity"), py::arg("ttl") = py::none(),
       "Create a new LRU cache with the specified capacity and optional TTL");

    // Version info
    m.attr("__version__") = "1.0.0";
    m.attr("__author__") = "cpp-lru-cache";
}
