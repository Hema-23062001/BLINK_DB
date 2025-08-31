/**
 * @file server.cpp
 * @brief Redis-compatible server implementation for BlinkDB
 * @author Hema R
 * @date March 31, 2025
 */
#include <sys/epoll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <iostream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <vector>
#include <stdexcept>
#include <thread>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <queue>
#include <memory>
#include <errno.h>
#include <functional>

#include "blinkdb.h"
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
       // Logger::log("Parsing message: " + raw_message);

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
           // Logger::log("Invalid RESP message: " + message, true);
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
            pos = count_end + 2;  // Move past count and CRLF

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
                pos = length_end + 2;  // Move to start of string

                // Handle null bulk string
                if (length == -1) {
                    result.push_back("");
                    pos += 2;  // Skip CRLF
                    continue;
                }

                // Extract string
                std::string arg = message.substr(pos, length);
                result.push_back(arg);
                
                pos += length + 2;  // Move past string and CRLF
            }
        } 
        catch (const std::exception& e) {
          //  Logger::log("Parsing error: " + std::string(e.what()), true);
        }

        // Log parsed parts
      //  for (const auto& part : result) {
        //    Logger::log("Parsed part: " + part);
     //   }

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
 * @brief Redis-compatible server implementation for BlinkDB
 * 
 * Implements a server that accepts connections and processes Redis commands,
 * interfacing with the BlinkDB database for storage operations.
 */
// Redis-like Server Implementation
class RedisServer {
private:
    BlinkDB db;
    int server_fd;
    std::unique_ptr<ThreadPool> thread_pool;
    std::atomic<bool> is_running{true};
      /**
     * @brief Process a client message according to the RESP protocol
     * @param raw_message The raw message received from the client
     * @param client_fd The client socket file descriptor
     */
    void processMessage(const std::string& raw_message, int client_fd) {
      //  Logger::log("Received message: [" + raw_message + "]");

        std::vector<std::string> parts = RESPParser::parse(raw_message);

        if (parts.empty()) {
       //     Logger::log("Empty message parts", true);
            return;
        }

        std::string operation = parts[0];
        std::transform(operation.begin(), operation.end(), operation.begin(),
                       [](unsigned char c){ return std::toupper(c); });

        try {
            if (operation == "PING") {
              //  Logger::log("Responding to PING");
                std::string response = "+PONG\r\n";
                write(client_fd, response.c_str(), response.size());
                return;
            }

            if (operation == "SET" && parts.size() >= 3) {
                std::string key = parts[1];
                std::string value = parts[2];

             //   Logger::log("SET: key=" + key + ", value=" + value);

                db.set(key, value);

                std::string response = "+OK\r\n";
                write(client_fd, response.c_str(), response.size());
            } else if (operation == "GET" && parts.size() >= 2) {
                std::string key = parts[1];

         //       Logger::log("GET: key=" + key);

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

           //     Logger::log("DEL: key=" + key);

                bool success = db.del(key);

                std::string response = ":" + std::to_string(success ? 1 : 0) + "\r\n";
                write(client_fd, response.c_str(), response.size());
            } else if (operation == "CONFIG" && parts.size() >= 3) {
                std::string subcommand = parts[1];
                std::transform(subcommand.begin(), subcommand.end(), subcommand.begin(),
                               [](unsigned char c){ return std::toupper(c); });

                std::string argument = parts.size() > 2 ? parts[2] : "";

           //     Logger::log("CONFIG: subcommand=" + subcommand + ", argument=" + argument);

                if (subcommand == "GET") {
                    if (argument == "save" || argument == "appendonly") {
                        std::string response = "*1\r\n$4\r\nsave\r\n$0\r\n\r\n";
                    //    Logger::log("Sending CONFIG GET response: " + response);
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
               // Logger::log("Unknown operation: " + operation, true);
                std::string error_response = "-ERR unknown command\r\n";
                write(client_fd, error_response.c_str(), error_response.size());
            }
        } catch (const std::exception& e) {
          //  Logger::log("Exception: " + std::string(e.what()), true);
            std::string error_response = "-ERR internal error\r\n";
            write(client_fd, error_response.c_str(), error_response.size());
        }
    }
   /**
     * @brief Handle communication with a connected client
     * @param client_fd The client socket file descriptor
     * 
     * Reads messages from the client, processes them, and sends responses.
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
            timeout.tv_sec = 5;  // 5-second timeout
            timeout.tv_usec = 0;

            int ready = select(client_fd + 1, &read_fds, NULL, NULL, &timeout);
            
            if (ready < 0) {
               // Logger::log("Select error", true);
                break;
            }
            
            if (ready == 0) {
                // Timeout, continue checking
                continue;
            }

            int bytes_received = read(client_fd, buffer, sizeof(buffer)-1);
            
            if (bytes_received <= 0) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
              //      Logger::log("Client disconnected or read error", true);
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
     * @param max_threads Maximum number of concurrent threads (default: 100)
     * 
     * Creates a socket, binds it to the specified port, and prepares to accept connections.
     */
    RedisServer(int port = 9001, int max_threads = 100) {
        // Create thread pool
        thread_pool = std::make_unique<ThreadPool>(max_threads);

        // Create server socket
        server_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (server_fd < 0) {
            perror("Socket creation failed");
         //   Logger::log("Socket error: " + std::string(strerror(errno)), true);
            throw std::runtime_error("Socket creation failed");
        }

        // Allow socket reuse
        int opt = 1;
        if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt)) < 0) {
            perror("Setsockopt failed");
           // Logger::log("Setsockopt failed: " + std::string(strerror(errno)), true);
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
          //  Logger::log("Bind failed: " + std::string(strerror(errno)), true);
            throw std::runtime_error("Bind failed");
        }

        // Listen for connections
        if (listen(server_fd, 1000) < 0) {  // Increased backlog
         //   Logger::log("Listen failed: " + std::string(strerror(errno)), true);
            throw std::runtime_error("Listen failed");
        }

       // Logger::log("Server listening on port " + std::to_string(port));
    }
  /**
     * @brief Start the server and begin accepting connections
     * 
     * Enters a loop that accepts client connections and dispatches them
     * to the thread pool for handling.
     */
    void start() {
        while (is_running) {
            // Accept connection
            struct sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            int client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
            
            if (client_fd < 0) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
               //     Logger::log("Accept failed", true);
                }
                continue;
            }

            char client_ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &(client_addr.sin_addr), client_ip, INET_ADDRSTRLEN);
           // Logger::log("New client connected from " + std::string(client_ip));

            // Enqueue client handling to thread pool
            thread_pool->enqueue([this, client_fd]() {
                handleClient(client_fd);
            });
        }
    }
 /**
     * @brief Stop the server gracefully
     */
    void stop() {
        is_running = false;
    }
 /**
     * @brief Destructor that cleans up resources
     */
    ~RedisServer() {
        close(server_fd);
    }
};
/**
 * @brief Main function to start the server
 * @return 0 on successful execution, 1 on error
 * 
 * Creates and starts a RedisServer instance to handle client connections.
 */
// Main function to start the server
int main() {
    try {
        Logger::log("Starting BlinkDB Server...");
        RedisServer server(9001, 1000);  // Increased thread pool size
        Logger::log("Server created. Starting...");
        server.start();
    }
    catch (const std::exception& e) {
       // Logger::log("Critical Error: " + std::string(e.what()), true);
        return 1;
    }
    catch (...) {
       // Logger::log("Unknown critical error occurred", true);
        return 1;
    }
    return 0;
}
