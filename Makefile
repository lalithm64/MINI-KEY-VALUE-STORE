CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pthread -Iinclude

all: kvstore test_kvstore

kvstore: src/main.cpp include/*.hpp
	$(CXX) $(CXXFLAGS) src/main.cpp -o $@

test_kvstore: tests/test_kvstore.cpp include/*.hpp
	$(CXX) $(CXXFLAGS) tests/test_kvstore.cpp -o $@

test: test_kvstore
	./test_kvstore

# Detect data races with ThreadSanitizer
tsan: tests/test_kvstore.cpp include/*.hpp
	$(CXX) -std=c++17 -O1 -g -fsanitize=thread -pthread -Iinclude tests/test_kvstore.cpp -o test_tsan
	./test_tsan

clean:
	rm -f kvstore test_kvstore test_tsan

.PHONY: all test tsan clean
