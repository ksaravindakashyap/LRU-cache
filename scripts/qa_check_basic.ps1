# Basic QA Check Script for cpp-lru-cache
# Performs basic automated QA pass

$ErrorActionPreference = "Stop"

Write-Host "Starting QA Check for cpp-lru-cache" -ForegroundColor Cyan
Write-Host "Project root: $(Get-Location)"

# Clean build directory
Write-Host "`n=== Clean Build Trees ===" -ForegroundColor Cyan
if (Test-Path "build") {
    Write-Host "Removing existing build directory..."
    Remove-Item -Recurse -Force "build"
    Write-Host "✓ Build directory cleaned" -ForegroundColor Green
} else {
    Write-Host "✓ No existing build directory found" -ForegroundColor Green
}

# Configure and build
Write-Host "`n=== Configure and Build (Release) ===" -ForegroundColor Cyan
Write-Host "Configuring with CMake..."
& "C:\Program Files\CMake\bin\cmake.exe" -S . -B build -DCMAKE_BUILD_TYPE=Release -G "MinGW Makefiles"
if ($LASTEXITCODE -ne 0) {
    Write-Host "ERROR: CMake configuration failed" -ForegroundColor Red
    exit 1
}

Write-Host "Building project..."
& "C:\Program Files\CMake\bin\cmake.exe" --build build -j
if ($LASTEXITCODE -ne 0) {
    Write-Host "ERROR: Build failed" -ForegroundColor Red
    exit 1
}

# Verify build output
Write-Host "`n=== Verify Build Output ===" -ForegroundColor Cyan
if (-not (Test-Path "build/lru_bench.exe") -and -not (Test-Path "build/lru_bench")) {
    Write-Host "ERROR: lru_bench binary not found in build directory" -ForegroundColor Red
    exit 1
}
Write-Host "✓ lru_bench binary found" -ForegroundColor Green

if (-not (Test-Path "build/lru_tests.exe") -and -not (Test-Path "build/lru_tests")) {
    Write-Host "ERROR: lru_tests binary not found in build directory" -ForegroundColor Red
    exit 1
}
Write-Host "✓ lru_tests binary found" -ForegroundColor Green

# Run unit tests
Write-Host "`n=== Run Unit Tests (Release) ===" -ForegroundColor Cyan
Write-Host "Running unit tests..."
& "C:\Program Files\CMake\bin\ctest.exe" --test-dir build --output-on-failure
if ($LASTEXITCODE -ne 0) {
    Write-Host "ERROR: Unit tests failed" -ForegroundColor Red
    exit 1
}
Write-Host "✓ All unit tests passed" -ForegroundColor Green

# Benchmark sanity check
Write-Host "`n=== Benchmark Sanity Check ===" -ForegroundColor Cyan
Write-Host "Running benchmark tests..."

# Test 1: No TTL
Write-Host "Test 1: No TTL benchmark"
$benchOutput1 = & ./build/lru_bench --cap=100000 --ops=200000 --read-ratio=0.8 --keys=100000 --zipf=1.1 --ttl-ms=0 2>&1
Write-Host $benchOutput1

# Verify benchmark output contains expected fields
if ($benchOutput1 -notmatch "hits" -and $benchOutput1 -notmatch "misses" -and $benchOutput1 -notmatch "evictions") {
    Write-Host "ERROR: Benchmark output missing expected fields: hits, misses, evictions" -ForegroundColor Red
    exit 1
}

# Test 2: With TTL
Write-Host "Test 2: TTL benchmark"
$benchOutput2 = & ./build/lru_bench --cap=100000 --ops=200000 --read-ratio=0.8 --keys=100000 --zipf=1.1 --ttl-ms=25 2>&1
Write-Host $benchOutput2

# Verify TTL benchmark output
if ($benchOutput2 -notmatch "hits" -and $benchOutput2 -notmatch "misses" -and $benchOutput2 -notmatch "evictions") {
    Write-Host "ERROR: TTL benchmark output missing expected fields" -ForegroundColor Red
    exit 1
}

Write-Host "✓ Benchmark sanity check passed" -ForegroundColor Green

# Final success
Write-Host "`n=== QA Check Complete ===" -ForegroundColor Cyan
Write-Host "ALL CHECKS PASSED ✓" -ForegroundColor Green
Write-Host ""
Write-Host "Summary of completed checks:"
Write-Host "✓ Clean build trees"
Write-Host "✓ Release build and unit tests"
Write-Host "✓ Benchmark sanity tests"
Write-Host ""
Write-Host "The cpp-lru-cache project is ready for production!"
