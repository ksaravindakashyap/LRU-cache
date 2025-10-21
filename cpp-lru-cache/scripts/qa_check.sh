#!/bin/bash

# QA Check Script for cpp-lru-cache
# Performs comprehensive automated QA pass and fails fast on any issue

set -euo pipefail

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Helper function to print error and exit
die() {
    echo -e "${RED}ERROR: $1${NC}" >&2
    exit 1
}

# Helper function to print section headers
section() {
    echo -e "\n${BLUE}=== $1 ===${NC}"
}

# Helper function to print warnings
warn() {
    echo -e "${YELLOW}WARNING: $1${NC}"
}

# Helper function to print success
success() {
    echo -e "${GREEN}✓ $1${NC}"
}

# Change to project root directory
cd "$(dirname "$0")/.." || die "Failed to change to project root directory"

echo -e "${BLUE}Starting QA Check for cpp-lru-cache${NC}"
echo "Project root: $(pwd)"

# =============================================================================
# Tool Presence Checks
# =============================================================================
section "Tool Presence Checks"

check_tool() {
    local tool="$1"
    local version_flag="${2:---version}"
    
    if command -v "$tool" >/dev/null 2>&1; then
        local version_output
        if version_output=$("$tool" $version_flag 2>&1); then
            echo "✓ $tool: $(echo "$version_output" | head -n1)"
        else
            echo "✓ $tool: found but version check failed"
        fi
    else
        echo "⚠ $tool: not found (skipping)"
    fi
}

check_tool "cmake" "--version"
check_tool "ctest" "--version"
check_tool "gcc" "--version"
check_tool "clang" "--version"
check_tool "clang-tidy" "--version"
check_tool "clang-format" "--version"
check_tool "ccache" "--version"

# =============================================================================
# Clean Build Trees
# =============================================================================
section "Clean Build Trees"

if [ -d "build" ]; then
    echo "Removing existing build directory..."
    rm -rf build
    success "Build directory cleaned"
else
    success "No existing build directory found"
fi

# =============================================================================
# Configure & Build (Release)
# =============================================================================
section "Configure & Build (Release)"

echo "Configuring with CMake..."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release || die "CMake configuration failed"

echo "Building project..."
cmake --build build -j || die "Build failed"

# =============================================================================
# Verify Build Output
# =============================================================================
section "Verify Build Output"

if [ ! -f "build/lru_bench" ]; then
    die "lru_bench binary not found in build directory"
fi
success "lru_bench binary found"

if [ ! -f "build/lru_tests" ]; then
    die "lru_tests binary not found in build directory"
fi
success "lru_tests binary found"

# =============================================================================
# Run Unit Tests (Release)
# =============================================================================
section "Run Unit Tests (Release)"

echo "Running unit tests..."
ctest --test-dir build --output-on-failure || die "Unit tests failed"
success "All unit tests passed"

# =============================================================================
# Sanitizer Pass (RelWithDebInfo)
# =============================================================================
section "Sanitizer Pass (RelWithDebInfo)"

echo "Reconfiguring with RelWithDebInfo and sanitizers..."
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo || die "CMake reconfiguration failed"

echo "Rebuilding with sanitizers..."
cmake --build build -j || die "Sanitizer build failed"

# Verify sanitizer flags are present
echo "Verifying sanitizer flags..."
if grep -q "fsanitize=address,undefined" build/CMakeCache.txt 2>/dev/null; then
    success "Address and undefined behavior sanitizers enabled"
else
    warn "Could not verify sanitizer flags in CMakeCache.txt"
fi

echo "Running tests with sanitizers..."
export ASAN_OPTIONS="detect_leaks=1:strict_init_order=1"
export UBSAN_OPTIONS="print_stacktrace=1"
ctest --test-dir build --output-on-failure || die "Sanitizer tests failed"
success "All sanitizer tests passed"

# =============================================================================
# clang-tidy Check
# =============================================================================
section "clang-tidy Check"

if command -v clang-tidy >/dev/null 2>&1; then
    echo "Running clang-tidy analysis..."
    
    # Find all C++ source files
    local cpp_files=()
    while IFS= read -r -d '' file; do
        cpp_files+=("$file")
    done < <(find include src tests -name "*.cpp" -o -name "*.hpp" -print0 2>/dev/null)
    
    if [ ${#cpp_files[@]} -eq 0 ]; then
        warn "No C++ files found for clang-tidy analysis"
    else
        local tidy_output
        local tidy_errors=0
        
        for file in "${cpp_files[@]}"; do
            echo "Analyzing $file..."
            if tidy_output=$(clang-tidy "$file" -p build 2>&1); then
                    # Check for warnings or errors (not just notes)
                    if echo "$tidy_output" | grep -E "(warning|error):" >/dev/null; then
                        echo "clang-tidy issues found in $file:"
                        echo "$tidy_output"
                        tidy_errors=1
                    fi
            else
                echo "clang-tidy failed on $file:"
                echo "$tidy_output"
                tidy_errors=1
            fi
        done
        
        if [ $tidy_errors -eq 0 ]; then
            success "clang-tidy analysis passed"
        else
            die "clang-tidy found issues"
        fi
    fi
else
    warn "clang-tidy not available - skipping"
fi

# =============================================================================
# clang-format Check
# =============================================================================
section "clang-format Check"

if command -v clang-format >/dev/null 2>&1; then
    echo "Running clang-format check..."
    
    # Find all C++ source files
    local format_files=()
    while IFS= read -r -d '' file; do
        format_files+=("$file")
    done < <(find include src tests -name "*.cpp" -o -name "*.hpp" -print0 2>/dev/null)
    
    if [ ${#format_files[@]} -eq 0 ]; then
        warn "No C++ files found for clang-format check"
    else
        local format_errors=0
        
        for file in "${format_files[@]}"; do
            echo "Checking format of $file..."
            if ! clang-format -n --Werror "$file" >/dev/null 2>&1; then
                echo "Formatting issues found in $file"
                echo "Run 'clang-format -i $file' to fix"
                format_errors=1
            fi
        done
        
        if [ $format_errors -eq 0 ]; then
            success "clang-format check passed"
        else
            die "clang-format found formatting issues"
        fi
    fi
else
    warn "clang-format not available - skipping"
fi

# =============================================================================
# Benchmark Sanity Check
# =============================================================================
section "Benchmark Sanity Check"

# Rebuild Release for benchmarking
echo "Rebuilding Release for benchmarking..."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

echo "Running benchmark tests..."

# Test 1: No TTL
echo "Test 1: No TTL benchmark"
bench_output_1=$(./build/lru_bench --cap=100000 --ops=200000 --read-ratio=0.8 --keys=100000 --zipf=1.1 --ttl-ms=0 2>&1)
echo "$bench_output_1"

# Verify benchmark output contains expected fields
if ! echo "$bench_output_1" | grep -q "hits\|misses\|evictions"; then
    die "Benchmark output missing expected fields (hits, misses, evictions)"
fi

# Test 2: With TTL
echo "Test 2: TTL benchmark"
bench_output_2=$(./build/lru_bench --cap=100000 --ops=200000 --read-ratio=0.8 --keys=100000 --zipf=1.1 --ttl-ms=25 2>&1)
echo "$bench_output_2"

# Verify TTL benchmark output
if ! echo "$bench_output_2" | grep -q "hits\|misses\|evictions"; then
    die "TTL benchmark output missing expected fields"
fi

# Extract metrics for validation
extract_metric() {
    local output="$1"
    local metric="$2"
    echo "$output" | grep -o "${metric}[[:space:]]*[0-9]*" | grep -o "[0-9]*" | head -1
}

# Validate basic invariants for Test 1
hits_1=$(extract_metric "$bench_output_1" "hits")
misses_1=$(extract_metric "$bench_output_1" "misses")
ops_1=200000

if [ -n "$hits_1" ] && [ -n "$misses_1" ]; then
    total_ops=$((hits_1 + misses_1))
    if [ $total_ops -lt $((ops_1 * 9 / 10)) ]; then
        die "Test 1: hits + misses ($total_ops) < 90% of ops ($ops_1)"
    fi
    success "Test 1: Basic invariants satisfied"
else
    die "Test 1: Could not extract hits/misses metrics"
fi

# Validate basic invariants for Test 2
hits_2=$(extract_metric "$bench_output_2" "hits")
misses_2=$(extract_metric "$bench_output_2" "misses")
ttl_expired_2=$(extract_metric "$bench_output_2" "ttl_expired")

if [ -n "$hits_2" ] && [ -n "$misses_2" ]; then
    total_ops=$((hits_2 + misses_2))
    if [ $total_ops -lt $((ops_1 * 9 / 10)) ]; then
        die "Test 2: hits + misses ($total_ops) < 90% of ops ($ops_1)"
    fi
    success "Test 2: Basic invariants satisfied"
else
    die "Test 2: Could not extract hits/misses metrics"
fi

# Print compact summary table
echo ""
echo "Benchmark Summary:"
echo "=================="
printf "%-15s %-8s %-8s %-8s %-12s %-10s\n" "Test" "Hits" "Misses" "Evictions" "TTL_Expired" "Total_Ops"
echo "------------------------------------------------------------"
printf "%-15s %-8s %-8s %-8s %-12s %-10s\n" "No TTL" "$hits_1" "$misses_1" "$(extract_metric "$bench_output_1" "evictions")" "N/A" "$((hits_1 + misses_1))"
printf "%-15s %-8s %-8s %-8s %-12s %-10s\n" "With TTL" "$hits_2" "$misses_2" "$(extract_metric "$bench_output_2" "evictions")" "${ttl_expired_2:-0}" "$((hits_2 + misses_2))"

success "Benchmark sanity check passed"

# =============================================================================
# Thread-Safe Wrapper Smoke Test
# =============================================================================
section "Thread-Safe Wrapper Smoke Test"

echo "Checking for multi-thread benchmark support..."
if ./build/lru_bench --help 2>&1 | grep -q "thread"; then
    echo "Multi-thread benchmark support detected"
    echo "Running multi-thread smoke test..."
    
    # Run a small multi-thread test
    multi_thread_output=$(./build/lru_bench --cap=1000 --ops=10000 --read-ratio=0.8 --keys=1000 --zipf=1.1 --ttl-ms=0 --threads=2 2>&1)
    echo "$multi_thread_output"
    
    if echo "$multi_thread_output" | grep -q "ThreadSafeLRUCache"; then
        success "Multi-thread benchmark completed successfully"
    else
        warn "Multi-thread benchmark may not have used thread-safe implementation"
    fi
else
    echo "Multi-thread bench not available—skipping"
fi

# =============================================================================
# Final Success
# =============================================================================
section "QA Check Complete"

echo -e "${GREEN}ALL CHECKS PASSED ✅${NC}"
echo ""
echo "Summary of completed checks:"
echo "✓ Tool presence verification"
echo "✓ Clean build trees"
echo "✓ Release build and unit tests"
echo "✓ Sanitizer build and tests"
echo "✓ clang-tidy analysis (if available)"
echo "✓ clang-format check (if available)"
echo "✓ Benchmark sanity tests"
echo "✓ Thread-safe wrapper smoke test"
echo ""
echo "The cpp-lru-cache project is ready for production! 🚀"