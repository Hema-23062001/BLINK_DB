/**
 * @file blinkdb.cpp
 * @brief Implementation of the BlinkDB class
 * @author Hema R
 * @date March 31, 2025
 */
#include "blinkdb.h"
#include <iostream>
#include <mutex>
#include <fstream>


/**
 * @brief Constructor initializes the database and loads data from disk
 * 
 * Loads any existing data from the persistence file into memory when
 * the database is first created.
 */


BlinkDB::BlinkDB() {
    loadFromFile();
}
/**
 * @brief Destructor ensures data is persisted if modified
 * 
 * If any data has been modified since the last save (dirty flag is true),
 * the destructor will save all data to the persistence file before cleanup.
 */
BlinkDB::~BlinkDB() {
    if (dirty) {
        persistToFile();
    }
}
/**
 * @brief Sets a value for the given key
 * @param key The key to set
 * @param value The value to associate with the key
 * 
 * This method acquires a unique lock to ensure thread safety,
 * updates the LRU cache, and marks the database as dirty.
 */


void BlinkDB::set(const std::string& key, const std::string& value) {
    std::unique_lock<std::shared_mutex> lock(db_mutex);
    // Update LRU
    updateLRU(key);
    // Store value
    store[key] = value;
    dirty = true;
}
/**
 * @brief Gets the value associated with a key
 * @param key The key to look up
 * @return The value associated with the key, or "NULL" if not found
 * 
 * This method first acquires a shared lock for reading. If the key is not
 * in memory but has been evicted, it attempts to restore it from disk.
 * It then updates the LRU cache to reflect this access.
 */

std::string BlinkDB::get(const std::string& key) {
    std::shared_lock<std::shared_mutex> read_lock(db_mutex);
    auto it = store.find(key);
    if (it == store.end()) {
        // Check if key is evicted
        if (evicted_keys.find(key) != evicted_keys.end()) {
            // Restore from disk
            restoreFromDisk(key);
            it = store.find(key);
        }
        if (it == store.end()) {
            return "NULL";
        }
    }
    // Convert to unique lock to update LRU
    read_lock.unlock();
    std::unique_lock<std::shared_mutex> write_lock(db_mutex);
    // Update LRU cache
    updateLRU(key);
    return it->second;
}

/**
 * @brief Restores an evicted key from disk
 * @param key The key to restore
 * 
 * When a key has been evicted from memory but is requested again,
 * this method reads the persistence file to find and restore the key-value pair.
 */

void BlinkDB::restoreFromDisk(const std::string& key) {
    std::ifstream in(PERSISTENCE_FILE);
    if (in) {
        std::string line_key, value;
        while (std::getline(in, line_key, '\t') && std::getline(in, value)) {
            if (line_key == key) {
                store[key] = value;
                lru_keys.push_front(key);
                lru_map[key] = lru_keys.begin();
                evicted_keys.erase(key); // Remove from evicted keys
                break;
            }
        }
    }
}
/**
 * @brief Deletes a key-value pair
 * @param key The key to delete
 * @return true if the key was found and deleted, false otherwise
 * 
 * This method acquires a unique lock, removes the key from both
 * the store and the LRU cache, and marks the database as dirty.
 */
bool BlinkDB::del(const std::string& key) {
    std::unique_lock<std::shared_mutex> lock(db_mutex);
    auto it = store.find(key);
    if (it == store.end()) {
        return false;
    }
    // Remove from LRU cache
    if (lru_map.find(key) != lru_map.end()) {
        lru_keys.erase(lru_map[key]);
        lru_map.erase(key);
    }
    // Remove from store
    store.erase(it);
    dirty = true;
    return true;
}
/**
 * @brief Updates the LRU cache when a key is accessed
 * @param key The key being accessed
 * 
 * This method implements the Least Recently Used (LRU) caching policy.
 * It moves the accessed key to the front of the LRU list and evicts
 * the least recently used key if the cache size exceeds the maximum.
 */
void BlinkDB::updateLRU(const std::string& key) {
    // If key exists in LRU, remove it
    if (lru_map.find(key) != lru_map.end()) {
        lru_keys.erase(lru_map[key]);
        lru_map.erase(key);
    }
    // Add key to front of LRU list
    lru_keys.push_front(key);
    lru_map[key] = lru_keys.begin();
    // Evict if needed
    if (lru_keys.size() > MAX_CACHE_SIZE) {
        std::string evict_key = lru_keys.back();
        // Before evicting, save the key to a map if it exists in store
        if (store.find(evict_key) != store.end()) {
            evicted_keys[evict_key] = true; // Mark as evicted
        }
        store.erase(evict_key);
        lru_map.erase(evict_key);
        lru_keys.pop_back();
        dirty = true;
    }
}
/**
 * @brief Writes all in-memory data to the persistence file
 * 
 * This method saves all key-value pairs currently in memory to the
 * persistence file and resets the dirty flag.
 */
void BlinkDB::persistToFile() {
    std::ofstream out(PERSISTENCE_FILE);
    if (out) {
        for (const auto& [key, value] : store) {
            out << key << "\t" << value << "\n";
        }
        dirty = false;
    }
}
/**
 * @brief Loads data from persistence file into memory
 * 
 * This method reads the persistence file and loads all key-value pairs
 * into memory, adding them to the LRU cache as well.
 */
void BlinkDB::loadFromFile() {
    std::ifstream in(PERSISTENCE_FILE);
    if (in) {
        std::string key, value;
        while (std::getline(in, key, '\t') && std::getline(in, value)) {
            store[key] = value;
            lru_keys.push_front(key);
            lru_map[key] = lru_keys.begin();
        }
    }
}
/**
 * @brief Returns the number of key-value pairs in memory
 * @return Current size of the database
 * 
 * This method acquires a shared lock and returns the number of
 * key-value pairs currently stored in memory.
 */
size_t BlinkDB::size() const {
    std::shared_lock<std::shared_mutex> lock(db_mutex);
    return store.size();
}
