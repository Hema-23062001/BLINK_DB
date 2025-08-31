/**
 * @file benchmark.cpp
 * @brief Performance benchmarking tool for BlinkDB
 * @author Hema R
 * @date March 31, 2025
 */
 #include "blinkdb.h"
#include <iostream>
#include <chrono>
#include <random>
#include <string>
/** @brief Number of operations to perform in each benchmark */
const int NUM_QUERIES = 10000;
/** @brief Number of unique keys to use in benchmarks */
const int NUM_KEYS = 100;
/**
 * @brief Generates a random key for benchmarking
 * @param rng Random number generator
 * @param max_keys Maximum number of unique keys
 * @return A randomly generated key
 */
// Helper to generate random keys
std::string generateRandomKey(std::mt19937& rng, int max_keys) {
    std::uniform_int_distribution<int> dist(0, max_keys - 1);
    return "key_" + std::to_string(dist(rng));
}
/**
 * @brief Generates a random value for benchmarking
 * @param rng Random number generator
 * @return A randomly generated value
 */
// Helper to generate random values
std::string generateRandomValue(std::mt19937& rng) {
    std::uniform_int_distribution<int> dist(0, 9999);
    return "value_" + std::to_string(dist(rng));
}
/**
 * @brief Runs a read-heavy workload benchmark (90% reads, 10% writes)
 * @param db Reference to the BlinkDB instance
 * 
 * This benchmark simulates a read-heavy workload with 90% read operations
 * and 10% write operations, measuring performance in operations per second.
 */

// Read-heavy workload (80% reads, 15% writes, 5% deletes)
void benchmarkReadHeavy(BlinkDB& db) {
    std::mt19937 rng(std::random_device{}());
    
    // Preload some data
    //for (int i = 0; i < NUM_KEYS / 2; i++) {
      //  db.set("key_" + std::to_string(i), "value_" + std::to_string(i));
  //  }
    
    auto start = std::chrono::high_resolution_clock::now();
    
    for (int i = 0; i < NUM_QUERIES; i++) {
        int op = i % 100; // Determine operation
        
        if (op < 90) { // 90% reads
            db.get(generateRandomKey(rng, NUM_KEYS));
        } else { // 10% writes
            db.set(generateRandomKey(rng, NUM_KEYS), generateRandomValue(rng));
        }
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    
    std::cout << "Read-heavy workload: " << NUM_QUERIES << " operations in "
              << std::chrono::duration<double>(end - start).count() << " seconds\n";
    std::cout << "Operations per second: " 
              << NUM_QUERIES / std::chrono::duration<double>(end - start).count() << "\n";
}
/**
 * @brief Runs a write-heavy workload benchmark (10% reads, 90% writes)
 * @param db Reference to the BlinkDB instance
 * 
 * This benchmark simulates a write-heavy workload with 90% write operations
 * and 10% read operations, measuring performance in operations per second.
 */

// Write-heavy workload (20% reads, 70% writes, 10% deletes)
void benchmarkWriteHeavy(BlinkDB& db) {
    std::mt19937 rng(std::random_device{}());
    
    // Preload some data
   // for (int i = 0; i < NUM_KEYS / 2; i++) {
   //     db.set("key_" + std::to_string(i), "value_" + std::to_string(i));
  //  }
    
    auto start = std::chrono::high_resolution_clock::now();
    
    for (int i = 0; i < NUM_QUERIES; i++) {
        int op = i % 100; // Determine operation
        
        if (op < 90) { // 90% writes
            db.set(generateRandomKey(rng, NUM_KEYS), generateRandomValue(rng));
        } else { // 10% reads
            db.get(generateRandomKey(rng, NUM_KEYS));
        }
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    
    std::cout << "Write-heavy workload: " << NUM_QUERIES << " operations in "
              << std::chrono::duration<double>(end - start).count() << " seconds\n";
    std::cout << "Operations per second: " 
              << NUM_QUERIES / std::chrono::duration<double>(end - start).count() << "\n";
}
/**
 * @brief Runs a mixed workload benchmark (60% reads, 30% writes, 10% deletes)
 * @param db Reference to the BlinkDB instance
 * 
 * This benchmark simulates a balanced workload with 60% read operations,
 * 30% write operations, and 10% delete operations, measuring performance
 * in operations per second.
 */
// Balanced workload (50% reads, 40% writes, 10% deletes)
void benchmarkMixedWorkload(BlinkDB& db) {
    std::mt19937 rng(std::random_device{}());
    
    // Preload some data
   // for (int i = 0; i < NUM_KEYS / 2; i++) {
     //   db.set("key_" + std::to_string(i), "value_" + std::to_string(i));
 //   }
    
    auto start = std::chrono::high_resolution_clock::now();
    
    for (int i = 0; i < NUM_QUERIES; i++) {
        int op = i % 100; // Determine operation
        
        if (op < 60) { // 60% reads
            db.get(generateRandomKey(rng, NUM_KEYS));
        } else if (op < 90) { // 30% writes
            db.set(generateRandomKey(rng, NUM_KEYS), generateRandomValue(rng));
        } else { // 10% deletes
            db.del(generateRandomKey(rng, NUM_KEYS));
        }
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    
    std::cout << "Mixed workload: " << NUM_QUERIES << " operations in "
              << std::chrono::duration<double>(end - start).count() << " seconds\n";
    std::cout << "Operations per second: " 
              << NUM_QUERIES / std::chrono::duration<double>(end - start).count() << "\n";
}
/**
 * @brief Main function that runs the benchmarks
 * @param argc Number of command-line arguments
 * @param argv Array of command-line arguments
 * @return 0 on successful execution
 * 
 * This function creates a BlinkDB instance and runs one or more benchmarks
 * based on the command-line argument provided. Valid arguments are:
 * - "read": Run only the read-heavy benchmark
 * - "write": Run only the write-heavy benchmark
 * - "mixed" or "balanced": Run only the mixed workload benchmark
 * - "all" or no argument: Run all three benchmarks
 */
int main(int argc, char* argv[]) {
    BlinkDB db;
    
    std::string mode = "all";
    if (argc > 1) {
        mode = argv[1];
    }
    //std::cout << "Mode: " << mode;
    if (mode == "read" || mode == "all") {
        benchmarkReadHeavy(db);
    }
    
    if (mode == "write" || mode == "all") {
        benchmarkWriteHeavy(db);
    }
    
    if (mode == "mixed" || mode == "all" || mode == "balanced") {
        std::cout << "Running Mixed Workload...\n";
        benchmarkMixedWorkload(db); // Ensure this function is called
    }
    
    return 0;
}
