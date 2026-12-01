# ===========================================================================
# Build do simulador de alocacao de arquivos em disco (Trabalho 3 de SO).
# ===========================================================================
CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -O2
SRC_DIR  := src
OBJ_DIR  := build
ALVO     := simulador

SOURCES := $(wildcard $(SRC_DIR)/*.cpp)
OBJECTS := $(patsubst $(SRC_DIR)/%.cpp,$(OBJ_DIR)/%.o,$(SOURCES))
DEPS    := $(OBJECTS:.o=.d)

.PHONY: all test clean

all: $(ALVO)

$(ALVO): $(OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

# Casos de teste (inclui o caso obrigatorio dos i-nodes).
test: $(ALVO)
	./tests/run_tests.sh

clean:
	rm -rf $(OBJ_DIR) $(ALVO)

-include $(DEPS)
