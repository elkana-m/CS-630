CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pedantic
TARGET = basic_shell

.PHONY: build run clean

build: $(TARGET)

$(TARGET): basic_shell.cpp
	$(CXX) $(CXXFLAGS) basic_shell.cpp -o $(TARGET)

run: build
	./$(TARGET)

clean:
	rm -f $(TARGET)
