/**
 * @file blinkdb.h
 * @brief Header file for BlinkDB, a high-performance key-value database
 * @author Hema R
 * @date March 31, 2025
 */
#ifndef BLINKDB_H
#define BLINKDB_H

#include <string>
#include <unordered_map>
#include <list>
#include <shared_mutex>
#include <fstream>
#include <sstream>
/**
 * @class BlinkDB
 * @brief A high-performance in-memory key-value database with LRU caching
 * 
 * BlinkDB provides efficient storage and retrieval of key-value pairs with
 * LRU-based cache eviction and persistence capabilities. It supports basic
 * operations like set, get, and delete while maintaining thread safety
 * through shared mutexes.
 */
class BlinkDB {
private:

    /** @brief Main storage for key-value pairs */
    std::unordered_map<std::string, std::string> store;
    
    /** @brief LRU list to track key access order */
    std::list<std::string> lru_keys;
    
    /** @brief Map to quickly locate keys in the LRU list */
    std::unordered_map<std::string, std::list<std::string>::iterator> lru_map;
    
    /** @brief Tracks keys that have been evicted from memory */
    std::unordered_map<std::string, bool> evicted_keys;
    
    /** @brief Mutex for thread-safe operations */
    mutable std::shared_mutex db_mutex;
    
    /** @brief Maximum number of keys to keep in memory */
    const size_t MAX_CACHE_SIZE = 10000;
    
    /** @brief File path for data persistence */
    const std::string PERSISTENCE_FILE = "blinkdb_snapshot.txt";
    
    /** @brief Flag indicating if data has been modified since last save */
    bool dirty = false;

    /**
     * @brief Loads data from persistence file into memory
     * 
     * Called during initialization to restore previously saved data.
     */
    void loadFromFile();

    /**
     * @brief Updates the LRU cache when a key is accessed
     * @param key The key being accessed
     * 
     * Implements the Least Recently Used caching policy by moving
     * accessed keys to the front of the list and evicting least
     * recently used keys when necessary.
     */
    void updateLRU(const std::string& key);

    /**
     * @brief Restores an evicted key from disk
     * @param key The key to restore
     * 
     * When a key has been evicted from memory but is requested again,
     * this method reads the persistence file to find and restore it.
     */
    void restoreFromDisk(const std::string& key);


    

public:
 /**
     * @brief Constructor that initializes the database
     * 
     * Loads any existing data from the persistence file.
     */
    BlinkDB();
      /**
     * @brief Destructor that ensures data is persisted
     * 
     * If any data has been modified (dirty flag is true),
     * saves all data to the persistence file before cleanup.
     */
    ~BlinkDB();
     /**
     * @brief Sets a value for the given key
     * @param key The key to set
     * @param value The value to associate with the key
     * 
     * Thread-safe method that updates or creates a key-value pair
     * and updates the LRU cache.
     */

    void set(const std::string& key, const std::string& value);
     /**
     * @brief Gets the value associated with a key
     * @param key The key to look up
     * @return The value associated with the key, or "NULL" if not found
     * 
     * Thread-safe method that retrieves a value, potentially restoring
     * it from disk if it was evicted, and updates the LRU cache.
     */
    std::string get(const std::string& key);
     /**
     * @brief Deletes a key-value pair
     * @param key The key to delete
     * @return true if the key was found and deleted, false otherwise
     * 
     * Thread-safe method that removes a key-value pair from both
     * the store and the LRU cache.
     */
    bool del(const std::string& key);
     /**
     * @brief Returns the number of key-value pairs in memory
     * @return Current size of the database
     * 
     * Thread-safe method that returns the count of key-value pairs
     * currently stored in memory.
     */

    // For benchmarking
    size_t size() const;
       /**
     * @brief Writes all in-memory data to the persistence file
     * 
     * Saves all key-value pairs currently in memory to disk and
     * resets the dirty flag.
     */
     void persistToFile();
};

#endif // BLINKDB_H
