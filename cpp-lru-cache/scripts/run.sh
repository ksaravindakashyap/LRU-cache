#!/bin/bash
set -e

echo "Building and running cpp-lru-cache project..."

# Configure with Release build type
echo "Configuring CMake..."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

# Build the project
echo "Building project..."
cmake --build build --config Release

# Run tests
echo "Running tests..."
cd build
ctest --output-on-failure
cd ..

# Run comprehensive benchmarks
echo "Running comprehensive benchmarks..."

echo ""
echo "=== Benchmark 1: High-performance cache (no TTL) ==="
./build/lru_bench --cap=100000 --ops=2000000 --read-ratio=0.8 --keys=1000000 --zipf=1.2 --ttl-ms=0

echo ""
echo "=== Benchmark 2: High-performance cache with TTL ==="
./build/lru_bench --cap=100000 --ops=2000000 --read-ratio=0.8 --keys=1000000 --zipf=1.2 --ttl-ms=50

echo ""
echo "All benchmarks completed!"
