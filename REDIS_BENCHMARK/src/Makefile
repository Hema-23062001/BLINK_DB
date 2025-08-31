CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -I.
LDFLAGS = -pthread

SRCS = server.cpp blinkdb.cpp
OBJS = $(SRCS:.cpp=.o)
TARGET = blinkdb_server

MULTI_SRCS = Multiserver.cpp blinkdb.cpp
MULTI_OBJS = $(MULTI_SRCS:.cpp=.o)
MULTI_TARGET = multiserver

# Benchmark parameters
CONCURRENT_REQUESTS = 10000 100000 1000000
PARALLEL_CONNECTIONS = 10 100 1000
RESULT_DIR = result

all: $(TARGET) $(MULTI_TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(MULTI_TARGET): $(MULTI_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(MULTI_OBJS) $(TARGET) $(MULTI_TARGET)

# Deep clean (including snapshot file)
deepclean: clean
	rm -f blinkdb_snapshot.txt 

# Create result directory if it doesn't exist
$(RESULT_DIR):
	mkdir -p $(RESULT_DIR)

# Run all benchmarks
benchmark: $(TARGET) $(RESULT_DIR)
	@echo "Starting benchmarks..."
	@for req in $(CONCURRENT_REQUESTS); do \
		for conn in $(PARALLEL_CONNECTIONS); do \
			echo "Running benchmark with $$req requests and $$conn connections..."; \
			./$(TARGET) & \
			SERVER_PID=$$!; \
			sleep 2; \
			redis-benchmark -t set,get -n $$req -c $$conn --threads 10 > $(RESULT_DIR)/result_$${req}_$${conn}.txt; \
			kill $$SERVER_PID; \
			sleep 1; \
		done; \
	done
	@echo "All benchmarks completed. Results saved in $(RESULT_DIR)/"

# Run individual benchmark
benchmark-custom:
	@if [ -z "$(REQUESTS)" ] || [ -z "$(CONNECTIONS)" ]; then \
		echo "Usage: make benchmark-custom REQUESTS=<num_requests> CONNECTIONS=<num_connections>"; \
		exit 1; \
	fi
	@mkdir -p $(RESULT_DIR)
	@echo "Running benchmark with $(REQUESTS) requests and $(CONNECTIONS) connections..."
	@./$(TARGET) & \
	SERVER_PID=$$!; \
	sleep 2; \
	redis-benchmark -t set,get -n $(REQUESTS) -c $(CONNECTIONS) --threads 10 > $(RESULT_DIR)/result_$(REQUESTS)_$(CONNECTIONS).txt; \
	kill $$SERVER_PID; \
	echo "Benchmark completed. Results saved in $(RESULT_DIR)/result_$(REQUESTS)_$(CONNECTIONS).txt"

.PHONY: all clean benchmark benchmark-custom
