# Shared by the bundled C programs. The parent build already has an archive
# prerequisite. A standalone subdirectory build updates its own local archive.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

LAPIN_ROOT := $(abspath ../../../..)
BCC ?= $(LAPIN_ROOT)/bcc
LAPIN_TARGET ?= prod
LAPIN_LOCAL_ARCHIVE ?= liblapin.a
ifndef LAPIN_ARCHIVE
LAPIN_ARCHIVE := $(LAPIN_ROOT)/$(LAPIN_LOCAL_ARCHIVE)
$(LAPIN_ARCHIVE): force_lapin
	+$(MAKE) -C "$(LAPIN_ROOT)" $(LAPIN_TARGET)
endif

BIN = $(notdir $(CURDIR))
FLAG ?= -W -Wall -g -g3 -ggdb
override INCLUDE += -I./include/
LAPIN_INCLUDE = -I$(LAPIN_ROOT)/include -I$(LAPIN_ROOT)/include/lapin \
	-I$(LAPIN_ROOT)/include/lapin/deps -I$(LAPIN_ROOT)/external/include \
	-I/opt/local/include -I/usr/include/opencv4
SRC ?= $(wildcard src/*.c)
OBJ = $(SRC:.c=.o)
DEP = $(OBJ:.o=.d)
LIBPATH ?= -L$(HOME)/.froot/lib/

all: title bin
title:
	@echo $(BIN)
bin: $(BIN)

$(BIN): $(OBJ) $(LAPIN_ARCHIVE) $(BCC)
	BUNNY_LAPIN_ARCHIVE="$(abspath $(LAPIN_ARCHIVE))" "$(BCC)" $(LIBPATH) $(OBJ) -o "$@" $(LIB)
	@echo "[OUT] $@"

$(OBJ): Makefile $(lastword $(MAKEFILE_LIST))
%.o: %.c
	"$(BCC)" $(LAPIN_INCLUDE) $(INCLUDE) $(FLAG) -MMD -MP -MF "$(@:.o=.d).tmp" -MQ "$@" -c "$<" -o "$@"
	@mv -f "$(@:.o=.d).tmp" "$(@:.o=.d)"

clean:
	rm -f $(OBJ) $(DEP) $(addsuffix .tmp,$(DEP))
fclean: clean
	rm -f $(BIN)
re:
	+$(MAKE) fclean
	+$(MAKE) all

-include $(DEP)
.PHONY: all title bin clean fclean re force_lapin
