CXX = g++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Iinclude -Ibuild
LEX = flex
YACC = bison

TARGET = inductl
SRCS = src/main.cpp src/ast.cpp src/semantic.cpp src/linear.cpp src/verifier.cpp src/codegen.cpp src/transpiler.cpp
OBJS = $(SRCS:src/%.cpp=build/%.o) build/parser.o build/lexer.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $@

build/%.o: src/%.cpp include/*.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Bison writes parser.cpp and parser.hpp; the lexer needs the header.
build/parser.cpp: src/parser.y
	@mkdir -p build
	$(YACC) -d $< -o $@

build/lexer.cpp: src/lexer.l build/parser.cpp
	$(LEX) -o $@ $<

# Generated code, so its warnings are not ours to fix.
build/parser.o build/lexer.o: %.o: %.cpp include/*.hpp
	$(CXX) $(CXXFLAGS) -w -c $< -o $@

test: $(TARGET)
	tests/run.sh

clean:
	rm -rf build $(TARGET) $(TARGET).exe

.PHONY: all test clean
