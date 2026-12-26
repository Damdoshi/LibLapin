#################################################################################

 ###############################################################################
 ## Jason Brillante "Damdoshi"                  Hanged Bunny Studio 2014-2027 ##
 ## Pentacle Technologie 2008-2027                           EFRITS 2022-2027 ##
 ## "libmy" V9.15                                                             ##
 ##                                                                           ##
 ## ------------------------------------------------------------------------- ##
 ## ------------------------------------ ---   -   --- ---- --  --   - --- -- ##
 ## ------------------------------------ ---- --- - -- --- - - - -- --  -- -- ##
 ## -----|\-//-------------------------- ---- ---   -- --- - -  --- -- - - -- ##
 ## -----||//___------------------------ ---- --- - -- ---   - ---- -- - - -- ##
 ## ----O  /    \----------------------- ---- --- - -- --- - - ---- -- --  -- ##
 ## ---<________/-----------------------   -   -   ---   - - - ---   - --- -- ##
 ## ------------------------------------------------------------------------- ##
 ##                                                                           ##
 ##                              - LibLapin -                                 ##
 ##                                                                           ##
 ###############################################################################

#################################################################################
## Information about the project                                               ##
#################################################################################

  NAME		=	lapin
  OUTPUT_DIR	?=
  PRODSO	=	$(OUTPUT_DIR)lib$(NAME).so
  PRODA		=	$(OUTPUT_DIR)lib$(NAME).a
  DBGSO		=	$(OUTPUT_DIR)lib$(NAME)-dbg.so
  DBGA		=	$(OUTPUT_DIR)lib$(NAME)-dbg.a
  TSTA		=	$(OUTPUT_DIR)lib$(NAME)-test.a

  TITLE		=	"LIBLAPIN - BUNNY LIBRARY"
  LAPINOPTS	=	-DBUNNY_COMPILATION					\
			-DBUNNY_ALLOCATOR_DEACTIVATED				\
			-DBUNNY_EXTENDED_DATA_LENGTH=8

#################################################################################
## Building details                                                            ##
#################################################################################

  # Present recursive builds as a single build instead of exposing make's
  # internal directory stack.
  MAKEFLAGS	+=	--no-print-directory

  ALINKER	?=	ar rcs
  SOLINKER	?=	g++ -shared -o
  COMPILER	?=	g++ -std=gnu++23
  WARNINGS	=	-W -Wall						\
			-Wno-write-strings					\
			-Wno-unused-result					\
			-Wno-format-security					\
			-Wno-frame-address					\
			-Wno-narrowing						\
			-Wno-cast-function-type

  DEBUGOPTS	=	-O0 -Og -g -g3 -ggdb					\
			-fno-omit-frame-pointer					\
			-fno-align-functions					\
			-fno-align-loops
  TESTOPTS	=	$(DEBUGOPTS) -fprofile-arcs -ftest-coverage		\
			--coverage
  PRODOPTS	=	-O3 -ffast-math -DNDEBUG
  DEPS		=	-lsfml-graphics -lsfml-audio				\
			-lsfml-window -lsfml-system				\
			-lopencv_imgproc -lopencv_highgui			\
			-lopencv_objdetect -lopencv_video			\
			-lopencv_videoio -lopencv_core				\
			-lavcall -lusb -ludev -lm -ldl -lpthread
  DESTDIR	?=
  INSTALL_BIN_DIR =	$(DESTDIR)/usr/bin/
  INSTALL_ETC_DIR =	$(DESTDIR)/etc/lapin/
  INSTALL_SHR_DIR =	$(DESTDIR)/usr/share/lapin/
  INSTALL_INC_DIR =	$(DESTDIR)/usr/include/
  INSTALL_LIB_DIR =	$(DESTDIR)/usr/lib/

  BUILD_TOOLS	=	bcc b++ bcontext

  UTILS_DIR 	=	misc/programs/utils/

#################################################################################
## Source                                                                      ##
#################################################################################

  HEADER	=	-I./include						\
			-I./include/lapin/					\
			-I./include/lapin/deps/					\
			-I./external/include/					\
			-I/opt/local/include/					\
			-I/usr/include/opencv4/
  SRC		:=	$(shell find src/ -name "*.cpp")

#################################################################################
## Misc                                                                        ##
#################################################################################

  PRODSRC	=	$(SRC)
  DBGSRC	=	$(patsubst %.cpp,%-dbg.cpp,$(SRC))
  TSTSRC	=	$(patsubst %.cpp,%-test.cpp,$(SRC))
  PRODOBJ	=	$(PRODSRC:.cpp=.o)
  DBGOBJ	=	$(DBGSRC:.cpp=.o)
  TSTOBJ	=	$(TSTSRC:.cpp=.o)
  OBJ		=	$(PRODOBJ) $(DBGOBJ) $(TSTOBJ)
  DEP		=	$(OBJ:.o=.d)

  RM		=	rm -f
  ECHO		=	/bin/echo -e
  LOGDIR	=	errors/
  DEFAULT	=	"\033[00m"
  PINK		=	"\033[1;35m"
  GREEN		=	"\033[0;32m"
  TEAL		=	"\033[1;36m"
  RED		=	"\033[0;31m"

#################################################################################
## Rules                                                                       ##
#################################################################################

  COMMON	=	$(WARNINGS) -fPIC $(LAPINOPTS) $(HEADER)
  PRODFLAGS	=	$(COMMON) $(PRODOPTS)
  DBGFLAGS	=	$(COMMON) $(DEBUGOPTS)
  TSTFLAGS	=	$(COMMON) $(TESTOPTS)

.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

# Report a failed command and preserve its exit status for make.
define build_logged
	@log="$(LOGDIR)$(subst /,-,$@).log"; \
	if { $(1); } 2>"$$log"; then \
	  [ -s "$$log" ] || $(RM) "$$log"; \
	  $(ECHO) $(TEAL) "[$(2)-OK]" $(GREEN) "$@" $(DEFAULT); \
	else \
	  status=$$?; \
	  $(ECHO) $(RED) "[$(2)-KO]" "$@" $(DEFAULT) >&2; \
	  cat "$$log" >&2; \
	  exit $$status; \
	fi
endef

define compile
	$(call build_logged,$(COMPILER) $(1) -MMD -MP -MF "$(@:.o=.d).tmp" \
	  -MQ "$@" -c "$<" -o "$@" && mv -f "$(@:.o=.d).tmp" "$(@:.o=.d)",$(2))
endef

all:			title $(PRODA) $(DBGA) $(TSTA) build_utils
prod:			$(PRODA)
debug:			$(DBGA)
tests:			$(TSTA)
			+$(MAKE) -C tests LAPIN_ARCHIVE="$(abspath $(TSTA))"

$(PRODSO):		$(PRODOBJ)
$(DBGSO):		$(DBGOBJ)
$(PRODSO) $(DBGSO):	| prepare_logs
			$(call build_logged,$(SOLINKER) "$@" $^ $(DEPS),SO)

$(PRODA):		$(PRODOBJ)
$(DBGA):		$(DBGOBJ)
$(TSTA):		$(TSTOBJ)
$(PRODA) $(DBGA) $(TSTA): | prepare_logs
			$(call build_logged,$(RM) "$@.tmp" && $(ALINKER) "$@.tmp" $^ && mv -f "$@.tmp" "$@",AR)

%.o:			%.cpp | prepare_logs
			$(call compile,$(PRODFLAGS),PRD)
%-dbg.o:		%.cpp | prepare_logs
			$(call compile,$(DBGFLAGS),DBG)
%-test.o:		%.cpp | prepare_logs
			$(call compile,$(TSTFLAGS),TST)

# Generate missing dependencies for existing objects without recompiling them.
# The following make invocation reads the generated files.
ifneq ($(filter deps,$(MAKECMDGOALS)),)
ifneq ($(filter-out deps,$(MAKECMDGOALS)),)
$(error Run 'make deps' separately before building)
endif
deps:			$(filter-out $(wildcard $(DEP)),$(patsubst %.o,%.d,$(wildcard $(OBJ))))

define scan_deps
	$(call build_logged,$(COMPILER) $(1) -MM -MP -MQ "$(@:.d=.o)" \
	  -MF "$@.tmp" "$<" && mv -f "$@.tmp" "$@",DEP)
endef

%.d:			%.cpp | prepare_logs
			$(call scan_deps,$(PRODFLAGS))
%-dbg.d:		%.cpp | prepare_logs
			$(call scan_deps,$(DBGFLAGS))
%-test.d:		%.cpp | prepare_logs
			$(call scan_deps,$(TSTFLAGS))
else
-include $(DEP)
endif

#################################################################################
## Misc                                                                        ##
#################################################################################

prepare_logs:
			@mkdir -p $(LOGDIR)

title:			prepare_logs
			@$(ECHO) $(TEAL) $(TITLE) $(DEFAULT)
clean:
			@find src $(wildcard tests misc/programs) -type f \( -name '*.o' -o -name '*.d' \
			  -o -name '*.d.tmp' -o -name '*.gcno' -o -name '*.gcda' \) -delete
fclean:			clean erase
			@$(RM) $(PRODSO) $(DBGSO) $(PRODA) $(DBGA) $(TSTA) $(addsuffix .tmp,$(PRODA) $(DBGA) $(TSTA))
re:
			+$(MAKE) fclean
			+$(MAKE) all
erase:
			@$(RM) -r $(LOGDIR)/*.*

# Build a standalone example with the tools, headers and archive of this tree.
ifneq ($(filter program,$(MAKECMDGOALS)),)
ifeq ($(wildcard $(PROGRAM)/Makefile),)
$(error Use 'make program PROGRAM=misc/programs/toys/<name>')
endif
endif
program:		$(PRODA)
			+@PATH="$(CURDIR):$$PATH" \
			 CPATH="$(CURDIR)/include:$(CURDIR)/include/lapin/deps$${CPATH:+:$$CPATH}" \
			 LIBRARY_PATH="$(CURDIR)$${LIBRARY_PATH:+:$$LIBRARY_PATH}" \
			 BUNNY_LAPIN_ARCHIVE="$(abspath $(PRODA))" \
			 $(MAKE) -C "$(PROGRAM)" LIBPATH="-L$(CURDIR) -L$$HOME/.froot/lib/ -L/usr/local/lib/"

utils:			build_utils
build_utils:		$(PRODA) | prepare_logs
			@if [ -d "$(UTILS_DIR)" ]; then				\
			  $(ECHO) $(TEAL) "[UTILS]" $(GREEN) "Bundled programs" $(DEFAULT); \
			  for makefile in "$(UTILS_DIR)"*/Makefile; do		\
			    [ -f "$$makefile" ] || continue;			\
			    directory="$${makefile%/Makefile}";			\
			    utility="$${directory##*/}";			\
			    trace="$(LOGDIR)utils-$$utility.log";		\
			    $(RM) "$$trace";					\
			    if $(MAKE) --silent -C "$$directory"			\
			       LAPIN_ARCHIVE="$(abspath $(PRODA))" LIBPATH="$(LIBPATH)"			\
			       >/dev/null 2>"$$trace"; then			\
			      if [ -s "$$trace" ]; then				\
			        $(ECHO) $(PINK) "[UTL-WARN]" $(GREEN) "$$utility" \
			          $(DEFAULT) "(details: $$trace)";			\
			      else						\
			        $(RM) "$$trace";					\
			        $(ECHO) $(TEAL) "[UTL-OK]" $(GREEN) "$$utility" $(DEFAULT); \
			      fi;						\
			    else							\
			      status=$$?;					\
			      $(ECHO) $(RED) "[UTL-KO]" "$$utility" $(DEFAULT) \
			        "(details: $$trace)";				\
			      [ ! -s "$$trace" ] || sed 's/^/    /' "$$trace";	\
			      exit $$status;					\
			    fi;							\
			  done;							\
			fi
install_build_tools:
			@mkdir -p "$(INSTALL_BIN_DIR)"
			@install -m 755 $(BUILD_TOOLS) "$(INSTALL_BIN_DIR)"
			@$(ECHO) $(TEAL) "[TOOLS-OK]" $(GREEN) $(BUILD_TOOLS) $(DEFAULT)

install_utils:		build_utils
			+@$(MAKE) install_build_tools
			@set -e; if [ -d "$(UTILS_DIR)" ]; then			\
			  for makefile in "$(UTILS_DIR)"*/Makefile; do	\
			    [ -f "$$makefile" ] || continue;			\
			    directory="$${makefile%/Makefile}";			\
			    utility="$${directory##*/}";			\
			    if [ ! -x "$$directory/$$utility" ]; then		\
			      $(ECHO) $(RED) "[UTL-KO]" $(DEFAULT)		\
			        "missing built utility: $$directory/$$utility";	\
			      exit 1;						\
			    fi;							\
			    install -m 755 "$$directory/$$utility" "$(INSTALL_BIN_DIR)"; \
			  done;							\
			fi

install_tools:		install_utils
			@mkdir -p "$(INSTALL_ETC_DIR)"
			@mkdir -p "$(INSTALL_SHR_DIR)context/"
			@cp -r misc/ressources/context/* "$(INSTALL_SHR_DIR)context/"
			@$(ECHO) $(TEAL) "[RES-OK]" $(GREEN) "context resources" $(DEFAULT)

install_headers:	install_tools
			@mkdir -p "$(INSTALL_INC_DIR)" "$(INSTALL_INC_DIR)lapin/"
			@cp include/lapin.h "$(INSTALL_INC_DIR)"
			@cp -r include/lapin/* "$(INSTALL_INC_DIR)lapin/"
			@chmod 644 "$(INSTALL_INC_DIR)lapin.h"
			@find "$(INSTALL_INC_DIR)lapin/" -type d -exec chmod 755 {} + \
			 -o -type f -exec chmod 644 {} +
			@$(ECHO) $(TEAL) "[HDR-OK]" $(GREEN) "LibLapin headers" $(DEFAULT)

install_debug:		debug build_utils
			+@$(MAKE) install_headers
			@mkdir -p "$(INSTALL_LIB_DIR)"
			@install -m 644 "$(DBGA)" "$(INSTALL_LIB_DIR)"
			@$(ECHO) $(TEAL) "[DBG-OK]" $(GREEN) "$(notdir $(DBGA))" $(DEFAULT)

install_main:		install_debug
			@mkdir -p "$(INSTALL_LIB_DIR)"
			@install -m 644 "$(PRODA)" "$(INSTALL_LIB_DIR)"
			@$(ECHO) $(TEAL) "[PRD-OK]" $(GREEN) "$(notdir $(PRODA))" $(DEFAULT)

install_arduino_tools:
			@sh misc/arduino/install.sh "$(DESTDIR)"

install:		install_main
			+@$(MAKE) install_arduino_tools
			@$(ECHO) $(TEAL) "[INSTALL-OK]" $(GREEN) "LibLapin" $(DEFAULT)

package:
			dpkg-buildpackage -us -uc
.POSIX:
.PHONY:			all prod debug deps tests clean fclean re prepare_logs title erase program install install_build_tools install_utils install_tools install_headers install_debug install_main install_package build_utils utils install_arduino_tools
