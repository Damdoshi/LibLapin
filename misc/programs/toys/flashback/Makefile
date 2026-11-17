.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

LAPIN_ROOT := $(abspath ../../../..)
BXX := $(LAPIN_ROOT)/b++
ifndef LAPIN_ARCHIVE
LAPIN_ARCHIVE := $(LAPIN_ROOT)/liblapin-dbg.a
$(LAPIN_ARCHIVE): force_lapin
	+$(MAKE) -C "$(LAPIN_ROOT)" debug
endif

FLAGS = -DMAX_HISTORY=1024 -I./include -I$(LAPIN_ROOT)/include -std=gnu++2a -g -g3 -ggdb
HEADERS = $(wildcard include/*.hpp)
BUILD_DEPS = $(HEADERS) $(LAPIN_ARCHIVE) $(BXX) $(LAPIN_ROOT)/bcc Makefile
COMPILE = BUNNY_LAPIN_ARCHIVE="$(abspath $(LAPIN_ARCHIVE))" "$(BXX)" $(FLAGS)

all: offline network
offline: flashback
network: flashback-network
headless: flashback-network-headless

flashback: src/main.cpp src/loop.cpp src/key.cpp src/display.cpp $(BUILD_DEPS)
	$(COMPILE) $(filter %.cpp,$^) -o "$@"

flashback-network: src/network_main.cpp src/scenario.cpp src/loop.cpp src/display.cpp $(BUILD_DEPS)
	$(COMPILE) $(filter %.cpp,$^) -o "$@"

flashback-network-headless: src/network_main.cpp src/scenario.cpp src/loop.cpp $(BUILD_DEPS)
	$(COMPILE) -DFLASHBACK_HEADLESS_ONLY $(filter %.cpp,$^) -o "$@"

clean:
fclean:
	rm -f flashback flashback-network flashback-network-headless
re:
	+$(MAKE) fclean
	+$(MAKE) all

.PHONY: all offline network headless clean fclean re force_lapin
