CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -I.
LDFLAGS = -pthread


MAIN_SRCS = main.cpp blinkdb.cpp
MAIN_TARGET = blinkdb

BENCHMARK_SRCS = benchmark.cpp blinkdb.cpp
BENCHMARK_TARGET = benchmark

# Default target
all: $(MAIN_TARGET) $(BENCHMARK_TARGET)

# REPL target
$(MAIN_TARGET): $(MAIN_SRCS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Benchmark target
$(BENCHMARK_TARGET): $(BENCHMARK_SRCS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Generic rule for object files
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Benchmark targets for different workloads
benchmark-read: $(BENCHMARK_TARGET)
	@echo "Running read-heavy benchmark..."
	./$(BENCHMARK_TARGET) read

benchmark-write: $(BENCHMARK_TARGET)
	@echo "Running write-heavy benchmark..."
	./$(BENCHMARK_TARGET) write

benchmark-balanced: $(BENCHMARK_TARGET)
	@echo "Running balanced benchmark..."
	./$(BENCHMARK_TARGET) balanced

# Run all benchmarks
benchmark-all: $(BENCHMARK_TARGET)
	@echo "Running all benchmarks..."
	./$(BENCHMARK_TARGET) all

clean:
	rm -f $(MAIN_TARGET) $(BENCHMARK_TARGET) *.o 

# Deep clean (including snapshot file)
deepclean: clean
	rm -f blinkdb_snapshot.txt 


