# =============================================================================
# Makefile — TC_Export_Toolkit
# Teamcenter 2312 / 2412  |  TC ITK SDK 13.x  |  GCC
#
# Prerequisites:
#   export TC_ROOT=/opt/siemens/teamcenter/2412
#   export UGII_BASE_DIR=/opt/siemens/nx/2406
#   source $TC_ROOT/tc_profilevars
#
# Usage:
#   make              → build release binary
#   make debug        → build with debug symbols
#   make clean        → remove build artifacts
#   make install      → copy binary to $TC_ROOT/tcbin (requires permissions)
# =============================================================================

# ---------------------------------------------------------------------------
# Tool chain
# ---------------------------------------------------------------------------
CC      = gcc
CFLAGS  = -std=c99 -Wall -Wextra -Wno-unused-parameter
LDFLAGS =

# ---------------------------------------------------------------------------
# Teamcenter SDK paths  (override via env if different)
# ---------------------------------------------------------------------------
TC_ROOT       ?= /opt/siemens/teamcenter/2412
UGII_BASE_DIR ?= /opt/siemens/nx/2406

TC_INC  = $(TC_ROOT)/include
TC_LIB  = $(TC_ROOT)/lib

# ---------------------------------------------------------------------------
# Target
# ---------------------------------------------------------------------------
TARGET  = TC_Export_Toolkit
SRC     = TC_Export_Toolkit.c

# ---------------------------------------------------------------------------
# Include paths
# ---------------------------------------------------------------------------
INCLUDES = \
    -I$(TC_INC) \
    -I$(TC_INC)/tccore \
    -I$(TC_INC)/ae \
    -I$(TC_INC)/vis \
    -I$(TC_INC)/plotting \
    -I$(TC_INC)/itk

# ---------------------------------------------------------------------------
# Libraries
# ---------------------------------------------------------------------------
LIBS = \
    -L$(TC_LIB) \
    -litk \
    -lae \
    -ltccore \
    -lvis \
    -lcgmplot \
    -lm \
    -Wl,-rpath,$(TC_LIB)

# ---------------------------------------------------------------------------
# Targets
# ---------------------------------------------------------------------------
.PHONY: all debug clean install

all: $(TARGET)

$(TARGET): $(SRC)
	@echo ">>> Building $(TARGET) (release)..."
	$(CC) $(CFLAGS) -O2 $(INCLUDES) -o $@ $< $(LIBS)
	@echo ">>> Build complete: $(TARGET)"

debug: $(SRC)
	@echo ">>> Building $(TARGET) (debug)..."
	$(CC) $(CFLAGS) -g -DDEBUG $(INCLUDES) -o $(TARGET)_debug $< $(LIBS)
	@echo ">>> Debug build complete: $(TARGET)_debug"

clean:
	@echo ">>> Cleaning build artifacts..."
	rm -f $(TARGET) $(TARGET)_debug *.o
	@echo ">>> Clean complete."

install: $(TARGET)
	@echo ">>> Installing to $(TC_ROOT)/tcbin ..."
	install -m 755 $(TARGET) $(TC_ROOT)/tcbin/
	@echo ">>> Installed: $(TC_ROOT)/tcbin/$(TARGET)"

# ---------------------------------------------------------------------------
# Quick smoke test (requires TC environment variables set)
# ---------------------------------------------------------------------------
test:
	@echo ">>> Running with --help equivalent (no args)..."
	./$(TARGET) 2>&1 || true
