# BlinkDB

BlinkDB is a high-performance in-memory key-value database implemented in **C++**, featuring **LRU caching**, **disk persistence**, and **Redis-compatible protocol support**.  
The project is structured into two phases:

- **Part A**: Core BlinkDB engine with REPL interface and benchmarking.
- **Part B**: Redis protocol server with master-slave replication and load balancing.

---

## 🚀 System Architecture

### Core Components
- **BlinkDB Engine (`blinkdb.cpp`, `blinkdb.h`)**
  - In-memory key-value store (`std::unordered_map`)
  - LRU eviction policy with `std::list`
  - Persistence with disk save/load
  - Thread-safe operations using `std::shared_mutex`

- **REPL Interface (`main.cpp`)**
  - Interactive CLI supporting `SET`, `GET`, `DEL`, `EXIT/QUIT`

- **Benchmarking Tool (`benchmark.cpp`)**
  - Simulates read-heavy, write-heavy, and balanced workloads
  - Generates random keys/values for stress testing

- **Redis Protocol Server (`server.cpp`)**
  - RESP protocol support (SET, GET, DEL, PING)
  - Thread pool for handling concurrent clients
  - Master-slave replication for high availability
  - Load balancing for read operations

- **Multiserver (`Multiserver.cpp`)**
  - Utility for testing master-slave setups
  - Automates replication and load balancing across servers

---

## 🛠 Key Features

### Part A
1. **In-Memory Storage** with fast operations
2. **LRU Caching** for memory management
3. **Persistence** with file-based durability
4. **Thread-Safe Operations** with concurrent reads/writes
5. **Benchmarking** under different workloads

### Part B
1. **Thread Pool** for concurrent client management
2. **RESP Protocol Parsing** for Redis compatibility
3. **Master-Slave Replication** for redundancy
4. **Load Balancing** for efficient GET requests
5. **Multiserver Utility** for distributed setups

---

## ⚙️ Compilation & Running

### Build
```bash
make
```

### Run REPL (Part A)
```bash
./blinkdb
```

### Run Benchmarks (Part A)
- Read-heavy: `make benchmark-read`
- Write-heavy: `make benchmark-write`
- Balanced: `make benchmark-balanced`
- All: `make benchmark-all`

### Run Server (Part B)
```bash
./blinkdb_server
```

### Custom Benchmark (Client-Side)
```bash
make benchmark-custom REQUESTS=10000 CONNECTIONS=50
```

### Run Multiserver (Part B)
```bash
./Multiserver --port 9001 --add-slave <ip> 9002
./Multiserver --port 9002 --slave --master-address <ip> --master-port 9001
```

---

## 🧹 Cleaning
```bash
make clean       # remove binaries
make deepclean   # remove binaries + snapshots
```

---

## 📜 Conclusion
BlinkDB is designed for **speed, persistence, and scalability**.  
- Part A focuses on single-node storage with LRU and persistence.  
- Part B extends it with Redis compatibility, replication, and distributed multi-server support.  

This makes BlinkDB suitable for both **development environments** and **production workloads** requiring efficient in-memory data storage.
