
/**
 * @file Multiserver.cpp
 * @brief Redis-compatible server with master-slave replication support
 * @author Hema R
 * @date March 31, 2025
 */
#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <atomic>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <list>
#include "blinkdb.h"

class RedisServer;
/** @brief Global pointer to the server instance for signal handling */
RedisServer* server_instance = nullptr;

// Signal handler function
/**
 * @brief Signal handler function for graceful shutdown
 * @param signum The signal number received
 */
void signal_handler(int signum);
/**
 * @class Logger
 * @brief Utility class for logging messages
 * 
 * Provides static methods for logging informational and error messages.
 */
// Logging utility
class Logger {
public:
/**
     * @brief Log a message to the console
     * @param message The message to log
     * @param error Whether this is an error message (default: false)
     */
    static void log(const std::string& message, bool error = false) {
        std::cerr << (error ? "[ERROR] " : "[INFO] ")
                  << message << std::endl;
    }
};
/**
 * @class RESPParser
 * @brief Parser for Redis RESP (REdis Serialization Protocol) messages
 * 
 * Converts raw RESP protocol messages into a vector of strings representing
 * the command and its arguments.
 */
// RESP Protocol Parser
class RESPParser {
public:
  /**
     * @brief Parse a RESP protocol message
     * @param raw_message The raw message to parse
     * @return Vector of strings representing the command and its arguments
     */
    static std::vector<std::string> parse(const std::string& raw_message) {
        std::vector<std::string> result;
        // Trim any whitespace
        std::string message = raw_message;
        message.erase(0, message.find_first_not_of(" \t\r\n"));
        message.erase(message.find_last_not_of(" \t\r\n") + 1);
        
        // Special handling for simple commands like PING
        if (message == "PING" || message == "*1\r\n$4\r\nPING\r\n") {
            result.push_back("PING");
            return result;
        }
        
        // Basic RESP array parsing
        if (message.empty() || message[0] != '*') {
            return result;
        }
        
        size_t pos = 0;
        try {
            // Parse array count
            size_t count_end = message.find("\r\n", pos);
            if (count_end == std::string::npos) {
                throw std::runtime_error("Invalid array format");
            }
            
            int array_count = std::stoi(message.substr(1, count_end - pos));
            pos = count_end + 2; // Move past count and CRLF
            
            // Parse each bulk string
            for (int i = 0; i < array_count; ++i) {
                if (pos >= message.length() || message[pos] != '$') {
                    throw std::runtime_error("Invalid bulk string marker");
                }
                
                // Find length of bulk string
                size_t length_end = message.find("\r\n", pos);
                if (length_end == std::string::npos) {
                    throw std::runtime_error("Invalid bulk string length");
                }
                
                int length = std::stoi(message.substr(pos + 1, length_end - pos - 1));
                pos = length_end + 2; // Move to start of string
                
                // Handle null bulk string
                if (length == -1) {
                    result.push_back("");
                    pos += 2; // Skip CRLF
                    continue;
                }
                
                // Extract string
                std::string arg = message.substr(pos, length);
                result.push_back(arg);
                pos += length + 2; // Move past string and CRLF
            }
        }
        catch (const std::exception& e) {
            // Error handling
        }
        
        return result;
    }
};
/**
 * @class ThreadPool
 * @brief Thread pool for handling concurrent client connections
 * 
 * Manages a pool of worker threads that process client requests concurrently.
 */
// Thread Pool for managing concurrent connections
class ThreadPool {
private:
    std::vector<std::thread> workers;
    std::queue<std::function<void()>> tasks;
    std::mutex queue_mutex;
    std::condition_variable condition;
    std::atomic<bool> stop{false};
    
public:
 /**
     * @brief Constructor that initializes the thread pool
     * @param threads Number of worker threads to create
     */
    ThreadPool(size_t threads) {
        for (size_t i = 0; i < threads; ++i) {
            workers.emplace_back([this] {
                while (true) {
                    std::function<void()> task;
                    {
                        std::unique_lock<std::mutex> lock(this->queue_mutex);
                        this->condition.wait(lock, [this] {
                            return this->stop || !this->tasks.empty();
                        });
                        
                        if (this->stop && this->tasks.empty()) {
                            return;
                        }
                        
                        task = std::move(this->tasks.front());
                        this->tasks.pop();
                    }
                    
                    task();
                }
            });
        }
    }
      /**
     * @brief Add a task to the thread pool queue
     * @param task Function to be executed by a worker thread
     */
    void enqueue(std::function<void()> task) {
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            tasks.emplace(task);
        }
        condition.notify_one();
    }
    /**
     * @brief Destructor that ensures all threads are properly joined
     */
    ~ThreadPool() {
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            stop = true;
        }
        condition.notify_all();
        for (std::thread& worker : workers) {
            worker.join();
        }
    }
};
/**
 * @class RedisServer
 * @brief Redis-compatible server with master-slave replication support
 * 
 * Implements a server that can operate in either master or slave mode,
 * supporting read/write operations with load balancing and replication.
 */
// Redis-like Server Implementation with Master-Slave support
class RedisServer {
private:
    BlinkDB db;
    int server_fd;
    std::unique_ptr<ThreadPool> thread_pool;
    std::atomic<bool> is_running{true};
    bool is_master = true;
    std::vector<std::string> slave_servers; // List of slave server addresses and ports
    std::string master_address;
    int master_port;
    std::atomic<size_t> current_slave{0}; // For round-robin load balancing
    std::unordered_map<size_t, std::chrono::time_point<std::chrono::steady_clock>> last_health_check;
     /**
     * @brief Connect to a remote server (slave or master)
     * @param address IP address of the remote server
     * @param port Port number of the remote server
     * @return Socket file descriptor or -1 on failure
     */
    // Connect to a remote server (slave or master)
    int connectToServer(const std::string& address, int port) {
        int sock = socket(AF_INET, SOCK_STREAM, 0);
        if (sock < 0) {
            Logger::log("Socket creation failed: " + std::string(strerror(errno)), true);
            return -1;
        }
        
        struct sockaddr_in server_addr;
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(port);
        
        if (inet_pton(AF_INET, address.c_str(), &server_addr.sin_addr) <= 0) {
            Logger::log("Invalid address: " + address, true);
            close(sock);
            return -1;
        }
        
        if (connect(sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
            Logger::log("Connection failed: " + std::string(strerror(errno)), true);
            close(sock);
            return -1;
        }
        
        return sock;
    }
      /**
     * @brief Find a healthy slave server for load balancing
     * @return Index of a healthy slave or SIZE_MAX if none available
     */
    // Find a healthy slave instead of simple round-robin
    size_t findHealthySlave() {
        if (slave_servers.empty()) {
            return SIZE_MAX;
        }
        
        auto now = std::chrono::steady_clock::now();
        for (size_t i = 0; i < slave_servers.size(); i++) {
            size_t index = (current_slave.fetch_add(1) % slave_servers.size());
            
            // Check if we've recently checked this slave
            auto it = last_health_check.find(index);
            if (it != last_health_check.end()) {
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - it->second).count();
                if (elapsed < 30) { // Don't check too frequently
                    continue;
                }
            }
            
            // Update last check time
            last_health_check[index] = now;
            
            if (isSlaveHealthy(index)) return index;
        }
        return SIZE_MAX;
    }
     /**
     * @brief Check if a slave server is healthy and responsive
     * @param index Index of the slave server in the slave_servers vector
     * @return true if the slave is healthy, false otherwise
     */
    
    bool isSlaveHealthy(size_t index) {
        if (index >= slave_servers.size()) {
            return false;
        }
        
        // Parse slave address and port
        const std::string& slave = slave_servers[index];
        size_t colon_pos = slave.find(':');
        if (colon_pos == std::string::npos) {
            Logger::log("Invalid slave address format: " + slave, true);
            return false;
        }
        
        std::string slave_address = slave.substr(0, colon_pos);
        int slave_port = std::stoi(slave.substr(colon_pos + 1));
        
        // Connect to slave
        int slave_fd = connectToServer(slave_address, slave_port);
        if (slave_fd < 0) {
            return false;
        }
        
        // Send PING command to check if server is responsive
        std::string ping_cmd = "*1\r\n$4\r\nPING\r\n";
        if (write(slave_fd, ping_cmd.c_str(), ping_cmd.size()) < 0) {
            Logger::log("Failed to send PING to slave", true);
            close(slave_fd);
            return false;
        }
        
        // Set a timeout for the response
        struct timeval timeout;
        timeout.tv_sec = 2; // 2 second timeout
        timeout.tv_usec = 0;
        setsockopt(slave_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        
        // Read response
        char buffer[128] = {0};
        int bytes_received = read(slave_fd, buffer, sizeof(buffer) - 1);
        close(slave_fd);
        
        if (bytes_received <= 0) {
            return false;
        }
        
        // Check if response is PONG
        std::string response(buffer, bytes_received);
        return response == "+PONG\r\n";
    }
     /**
     * @brief Forward a request to a slave server
     * @param raw_message The raw message to forward
     * @param client_fd The client socket to send the response back to
     * @return true if successfully forwarded, false otherwise
     */
    // Forward a request to a slave server
    bool forwardToSlave(const std::string& raw_message, int client_fd) {
        if (slave_servers.empty()) return false;
        
        size_t healthySlaveIndex = findHealthySlave();
        if (healthySlaveIndex == SIZE_MAX) {
            return false;
        }
        
        const auto& slave = slave_servers[healthySlaveIndex];
        size_t colon_pos = slave.find(':');
        if (colon_pos == std::string::npos) {
            Logger::log("Invalid slave address format: " + slave, true);
            return false;
        }
        
        std::string slave_address = slave.substr(0, colon_pos);
        int slave_port = std::stoi(slave.substr(colon_pos + 1));
        
        // Connect to slave
        int slave_fd = connectToServer(slave_address, slave_port);
        if (slave_fd < 0) {
            return false;
        }
        
        // Forward request
        if (write(slave_fd, raw_message.c_str(), raw_message.size()) < 0) {
            Logger::log("Failed to forward request to slave", true);
            close(slave_fd);
            return false;
        }
        
        // Read response from slave
        char buffer[4096] = {0};
        int bytes_received = read(slave_fd, buffer, sizeof(buffer) - 1);
        if (bytes_received <= 0) {
            Logger::log("Failed to read response from slave", true);
            close(slave_fd);
            return false;
        }
        
        // Forward response back to client
        write(client_fd, buffer, bytes_received);
        close(slave_fd);
        return true;
    }
    /**
     * @brief Replicate a write command to all slave servers
     * @param command The command to replicate
     */
    void replicateToSlaves(const std::string& command) {
        // Skip replication if no slaves are configured
        if (slave_servers.empty()) {
            return;
        }
        
        size_t healthySlaveIndex = findHealthySlave();
        if (healthySlaveIndex != SIZE_MAX) {
            // Use the healthy slave
            const auto& slave = slave_servers[healthySlaveIndex];
            // Parse slave address and port
            size_t colon_pos = slave.find(':');
            if (colon_pos == std::string::npos) {
                return;
            }
            
            std::string slave_address = slave.substr(0, colon_pos);
            int slave_port = std::stoi(slave.substr(colon_pos + 1));
            
            // Connect to slave
            int slave_fd = connectToServer(slave_address, slave_port);
            if (slave_fd < 0) {
                return;
            }
            
            // Send replication command
            write(slave_fd, command.c_str(), command.size());
            close(slave_fd);
        }
    }
     /**
     * @brief Process a client message according to the RESP protocol
     * @param raw_message The raw message received from the client
     * @param client_fd The client socket file descriptor
     */
    void processMessage(const std::string& raw_message, int client_fd) {
        std::vector<std::string> parts = RESPParser::parse(raw_message);
        if (parts.empty()) {
            return;
        }
        
        std::string operation = parts[0];
        std::transform(operation.begin(), operation.end(), operation.begin(),
                      [](unsigned char c){ return std::toupper(c); });
        
        // Load balancing logic for master server
        if (is_master && operation == "GET" && !slave_servers.empty()) {
            // For read operations, distribute between master and slaves
            static std::atomic<bool> process_locally{true};
            bool should_process_locally = process_locally.exchange(!process_locally);
            
            if (!should_process_locally) {
                if (forwardToSlave(raw_message, client_fd)) {
                    return; // Successfully forwarded
                }
                // If forwarding fails, process locally
            }
        }
        
        try {
            if (operation == "PING") {
                std::string response = "+PONG\r\n";
                write(client_fd, response.c_str(), response.size());
                return;
            }
            
            if (operation == "SET" && parts.size() >= 3) {
                std::string key = parts[1];
                std::string value = parts[2];
                if (key.substr(0, 4) == "key:") {
                    key = key.substr(4);
                }
                
                db.set(key, value);
                std::string response = "+OK\r\n";
                write(client_fd, response.c_str(), response.size());
                
                // If master, replicate to slaves
                if (is_master) {
                    replicateToSlaves(raw_message);
                }
            } else if (operation == "GET" && parts.size() >= 2) {
                std::string key = parts[1];
                std::string result = db.get(key);
                
                if (result == "NULL") {
                    std::string response = "$-1\r\n";
                    write(client_fd, response.c_str(), response.size());
                } else {
                    std::string response = "$" + std::to_string(result.size()) + "\r\n" + result + "\r\n";
                    write(client_fd, response.c_str(), response.size());
                }
            } else if (operation == "DEL" && parts.size() >= 2) {
                std::string key = parts[1];
                bool success = db.del(key);
                std::string response = ":" + std::to_string(success ? 1 : 0) + "\r\n";
                write(client_fd, response.c_str(), response.size());
                
                // If master, replicate to slaves
                if (is_master && success) {
                    replicateToSlaves(raw_message);
                }
            } else if (operation == "CONFIG" && parts.size() >= 3) {
                std::string subcommand = parts[1];
                std::transform(subcommand.begin(), subcommand.end(), subcommand.begin(),
                              [](unsigned char c){ return std::toupper(c); });
                
                std::string argument = parts.size() > 2 ? parts[2] : "";
                
                if (subcommand == "GET") {
                    if (argument == "save" || argument == "appendonly") {
                        std::string response = "*1\r\n$4\r\nsave\r\n$0\r\n\r\n";
                        write(client_fd, response.c_str(), response.size());
                    } else if (argument.empty()) {
                        std::string response = "*0\r\n";
                        write(client_fd, response.c_str(), response.size());
                    } else {
                        std::string response = "*0\r\n";
                        write(client_fd, response.c_str(), response.size());
                    }
                } else if (subcommand == "SET") {
                    std::string response = "+OK\r\n";
                    write(client_fd, response.c_str(), response.size());
                } else {
                    std::string error_response = "-ERR Unsupported CONFIG subcommand\r\n";
                    write(client_fd, error_response.c_str(), error_response.size());
                }
            } else {
                std::string error_response = "-ERR unknown command\r\n";
                write(client_fd, error_response.c_str(), error_response.size());
            }
        } catch (const std::exception& e) {
            std::string error_response = "-ERR internal error\r\n";
            write(client_fd, error_response.c_str(), error_response.size());
        }
    }
      /**
     * @brief Handle communication with a connected client
     * @param client_fd The client socket file descriptor
     */
    void handleClient(int client_fd) {
        // Use non-blocking I/O to prevent thread blocking
        fcntl(client_fd, F_SETFL, fcntl(client_fd, F_GETFL, 0) | O_NONBLOCK);
        
        char buffer[4096] = {0};
        while (is_running) {
            fd_set read_fds;
            FD_ZERO(&read_fds);
            FD_SET(client_fd, &read_fds);
            
            struct timeval timeout;
            timeout.tv_sec = 5; // 5-second timeout
            timeout.tv_usec = 0;
            
            int ready = select(client_fd + 1, &read_fds, NULL, NULL, &timeout);
            if (ready < 0) {
                break;
            }
            
            if (ready == 0) {
                // Timeout, continue checking
                continue;
            }
            
            int bytes_received = read(client_fd, buffer, sizeof(buffer)-1);
            if (bytes_received <= 0) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
                    break;
                }
                
                continue;
            }
            
            buffer[bytes_received] = '\0';
            std::string message(buffer, bytes_received);
            processMessage(message, client_fd);
        }
        
        close(client_fd);
    }
    public:
    /**
     * @brief Constructor that initializes the server
     * @param port Port number to listen on (default: 9001)
     * @param max_threads Maximum number of concurrent threads (default: 20)
     * @param master Whether this server is a master (default: true)
     */
    RedisServer(int port = 9001, int max_threads = 20, bool master = true)
        : is_master(master) {
        // Create thread pool
        thread_pool = std::make_unique<ThreadPool>(max_threads);
        
        // Create server socket
        server_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (server_fd < 0) {
            perror("Socket creation failed");
            throw std::runtime_error("Socket creation failed");
        }
        
        // Allow socket reuse
        int opt = 1;
        if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
            perror("Setsockopt failed");
            throw std::runtime_error("Setsockopt failed");
        }
        
        // Set up server address
        struct sockaddr_in server_addr;
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(port);
        server_addr.sin_addr.s_addr = INADDR_ANY;
        
        // Bind the socket
        if (bind(server_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
            perror("Bind failed");
            throw std::runtime_error("Bind failed");
        }
        
        // Listen for connections
        if (listen(server_fd, 1000) < 0) { // Increased backlog
            throw std::runtime_error("Listen failed");
        }
        
        server_instance = this;
        
        // Register signal handlers for common termination signals
        signal(SIGINT, signal_handler); // Ctrl+C
        signal(SIGTERM, signal_handler); // kill command
        signal(SIGHUP, signal_handler); // Terminal closed
        
        Logger::log("Server started in " + std::string(is_master ? "MASTER" : "SLAVE") + " mode");
        Logger::log("Server listening on port " + std::to_string(port));
    }
    /**
     * @brief Add a slave server to the master's list
     * @param address IP address of the slave server
     * @param port Port number of the slave server
     */
    void addSlaveServer(const std::string& address, int port) {
        if (!is_master) {
            Logger::log("Cannot add slave to a slave server", true);
            return;
        }
        
        std::string slave = address + ":" + std::to_string(port);
        slave_servers.push_back(slave);
        Logger::log("Added slave server: " + slave);
    }
    /**
     * @brief Set the master server for a slave
     * @param address IP address of the master server
     * @param port Port number of the master server
     */
    void setMasterServer(const std::string& address, int port) {
        if (is_master) {
            Logger::log("Cannot set master for a master server", true);
            return;
        }
        
        master_address = address;
        master_port = port;
        Logger::log("Set master server: " + address + ":" + std::to_string(port));
    }
    /**
     * @brief Start the server and begin accepting connections
     */
    void start() {
        while (is_running) {
            // Accept connection
            struct sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            int client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
            
            if (client_fd < 0) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
                    Logger::log("Accept failed", true);
                }
                continue;
            }
            
            char client_ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &(client_addr.sin_addr), client_ip, INET_ADDRSTRLEN);
            Logger::log("New client connected from " + std::string(client_ip));
            
            // Enqueue client handling to thread pool
            thread_pool->enqueue([this, client_fd]() {
                handleClient(client_fd);
            });
        }
    }
     /**
     * @brief Stop the server gracefully and persist data
     */
    void stop() {
        is_running = false;
        db.persistToFile();
    }
    
    ~RedisServer() {
        close(server_fd);
    }
};
/**
 * @brief Signal handler function implementation
 * @param signum The signal number received
 * 
 * Stops the server gracefully when a termination signal is received.
 */

void signal_handler(int signum) {
    if (server_instance) {
        server_instance->stop();
        // Allow time for cleanup before exit
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    exit(signum);
}
/**
 * @brief Main function to start the server with master-slave support
 * @param argc Number of command-line arguments
 * @param argv Array of command-line arguments
 * @return 0 on successful execution, 1 on error
 * 
 * Parses command-line arguments to configure the server mode and
 * starts the server with the specified configuration. Supported arguments:
 * - --port <port>: Specify the port to listen on
 * - --slave: Run in slave mode instead of master mode
 * - --master-address <address>: Specify master server address (for slave mode)
 * - --master-port <port>: Specify master server port (for slave mode)
 * - --add-slave <address> <port>: Add a slave server (for master mode)
 */
// Main function to start the server with master-slave support
int main(int argc, char* argv[]) {
    int port = 9001;
    bool is_master = true;
    std::string master_address = "";
    int master_port = 9001;
    std::vector<std::pair<std::string, int>> slave_servers;
    
    // Parse command line arguments
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--port" && i + 1 < argc) {
            port = std::stoi(argv[i + 1]);
            i++;
        } else if (std::string(argv[i]) == "--slave") {
            is_master = false;
        } else if (std::string(argv[i]) == "--master-address" && i + 1 < argc) {
            master_address = argv[i + 1];
            i++;
        } else if (std::string(argv[i]) == "--master-port" && i + 1 < argc) {
            master_port = std::stoi(argv[i + 1]);
            i++;
        } else if (std::string(argv[i]) == "--add-slave" && i + 2 < argc) {
            // For master to add slave servers
            std::string slave_address = argv[i + 1];
            int slave_port = std::stoi(argv[i + 2]);
            slave_servers.push_back({slave_address, slave_port});
            i += 2;
        }
    }
    
    try {
        Logger::log("Starting BlinkDB Server...");
        RedisServer server(port, 20, is_master);
        
        // Configure master-slave relationship
        if (is_master) {
            // Add slave servers if master
            for (const auto& slave : slave_servers) {
                server.addSlaveServer(slave.first, slave.second);
            }
            Logger::log("Master server configured with " + std::to_string(slave_servers.size()) + " slaves");
        } else if (!master_address.empty()) {
            // Set master if slave
            server.setMasterServer(master_address, master_port);
            Logger::log("Slave server configured with master at " + master_address + ":" + std::to_string(master_port));
        }
        
        Logger::log("Server created. Starting...");
        server.start();
    }
    catch (const std::exception& e) {
        Logger::log("Critical Error: " + std::string(e.what()), true);
        return 1;
    }
    catch (...) {
        Logger::log("Unknown critical error occurred", true);
        return 1;
    }
    
    return 0;
}