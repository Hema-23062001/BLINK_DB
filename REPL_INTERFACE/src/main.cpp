/**
 * @file main.cpp
 * @brief REPL (Read-Eval-Print Loop) interface for BlinkDB
 * @author Hema R
 * @date March 31, 2025
 */
#include "blinkdb.h"
#include <iostream>
#include <sstream>
#include <string>
#include <chrono>
#include <algorithm>

/**
 * @brief Helper function to parse input and extract quoted values
 * @param iss Input string stream containing the command
 * @return The parsed value, with quotes removed if present
 * 
 * This function checks if the next character in the input stream is a quote.
 * If it is, it reads until the closing quote. Otherwise, it reads the next token.
 */
// Helper function to parse input and extract quoted values
std::string parseQuotedValue(std::istringstream& iss) {
    char quote;
    std::string value;

    // Check if the next character is a quote
    iss >> quote;
    if (quote == '"') {
        // Read until closing quote
        std::getline(iss, value, '"');
    } else {
        // If not a quote, put back the character and read the rest of the line
        iss.unget();
        iss >> value;
    }

    return value;
}

/**
 * @brief Main function implementing the REPL interface
 * @return 0 on successful execution
 * 
 * This function creates a BlinkDB instance and enters a loop that:
 * 1. Prompts the user for input
 * 2. Parses the command (SET, GET, DEL)
 * 3. Executes the appropriate operation on the database
 * 4. Displays the result and timing information
 * 5. Continues until the user enters EXIT or QUIT
 */
int main() {
    BlinkDB db;
    std::string command;

    std::cout << "BlinkDB REPL (Part 1)\n";
    std::cout << "Commands: SET <key> \"<value>\", GET <key>, DEL <key>\n";

    while (true) {
        std::cout << "User> ";
        std::getline(std::cin, command);

        if (command.empty()) continue;

        std::istringstream iss(command);
        std::string operation, key, value;

        iss >> operation;
        std::transform(operation.begin(), operation.end(), operation.begin(),
[](unsigned char c){ return std::toupper(c); });


        if (operation == "SET") {
    iss >> key;

    // Check if we have more input
    if (iss.eof()) {
        std::cout << "Invalid SET command. Use SET <key> <value> or SET <key> \"<value>\"\n";
        continue;
    }

    // Look ahead to see if the next character is a quote
    char next = iss.peek();
    if (next == '"') {
        // Skip the quote
        iss.get();

        // Read until the closing quote
        std::getline(iss, value, '"');
    } else {
        // Read the rest of the line as the value
        std::getline(iss, value);
        // Trim leading whitespace
        value.erase(0, value.find_first_not_of(" \t"));
        // Trim trailing whitespace
        value.erase(value.find_last_not_of(" \t") + 1);
    }

    auto start = std::chrono::high_resolution_clock::now();
    db.set(key, value);
    auto end = std::chrono::high_resolution_clock::now();
    std::cout << "OK (" << std::chrono::duration<double, std::milli>(end - start).count() << " ms)\n";
}
        //if (operation == "SET") {
        // iss >> key;
        //   std::string quotedValue;
         //   iss >> quotedValue; 
          //  if (quotedValue[0] != '"' || quotedValue.back() != '"') {
          //     std::cout << "Invalid SET command. Use SET <key> \"<value>\"\n";
         //      continue;
          //  }
          //  value = quotedValue.substr(1, quotedValue.size() - 2); // Remove quotes
          //  auto start = std::chrono::high_resolution_clock::now();
         //   db.set(key, value);
         //   auto end = std::chrono::high_resolution_clock::now();
          //  std::cout << "OK (" << std::chrono::duration<double, std::milli>(end - start).count() << " ms)\n";
     //  }
        else if (operation == "GET") {
            iss >> key;
            auto start = std::chrono::high_resolution_clock::now();
            std::string result = db.get(key);
            auto end = std::chrono::high_resolution_clock::now();
            std::cout << result << " (" << std::chrono::duration<double, std::milli>(end - start).count() << " ms)\n";
        }
        else if (operation == "DEL") {
            iss >> key;
            auto start = std::chrono::high_resolution_clock::now();
            bool success = db.del(key);
            auto end = std::chrono::high_resolution_clock::now();
            std::cout << (success ? "OK" : "Does not exist.") << " (" << std::chrono::duration<double, std::milli>(end - start).count() << " ms)\n";
        }
        else if (operation == "EXIT" || operation == "QUIT") {
            break;
        }
        else {
            std::cout << "ERROR: Invalid command\n";
        }
    }

    return 0;
}
