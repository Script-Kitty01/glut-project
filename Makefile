CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic
LDFLAGS  := -lGL -lGLU -lglut -lm

TARGET   := astroguard
SRCS     := src/main.cpp src/cg_algorithms.cpp src/game_state.cpp src/renderer.cpp
OBJS     := $(SRCS:.cpp=.o)

TEST_BIN := test_cg_algorithms

.PHONY: all clean run test

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

src/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): tests/test_cg_algorithms.cpp src/cg_algorithms.cpp
	$(CXX) $(CXXFLAGS) -DCG_ALGORITHMS_NO_GL -Isrc -o $@ $^ -lm

clean:
	rm -f $(OBJS) $(TARGET) $(TEST_BIN)
