#################################################################################

 ###############################################################################
 ## Jason Brillante "Damdoshi"                  Hanged Bunny Studio 2014-2025 ##
 ## Pentacle Technologie 2008-2025                           EFRITS 2022-2025 ##
 ## "MyLib" V9.12                                                             ##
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

  SRC_DIR	=	../src/
  REPORT	?=	./report/
  LAPIN_ROOT	:=	$(abspath ..)
  COMPILER	?=	$(LAPIN_ROOT)/bcc

  INC_DIR	?=	/usr/include/

  LIB		=	-lgcov
  STANDARD	?=	-std=gnu11
  WARNINGS	=	-W -Wall -Wno-format-security

  OPTS		=	-O0 -g -g3 -ggdb -fprofile-arcs -ftest-coverage		\
			--coverage -rdynamic -fno-omit-frame-pointer		\
			-fno-align-functions -fno-align-loops
  FLAGS		=	$(OPTS) $(WARNINGS) $(STANDARD)

  RM		=	rm -rf
  ECHO		=	/bin/echo -e
  LOGFILE	=	errors~
  ERRLOG	=	2>> $(LOGFILE)
  FERRLOG	=	>> $(LOGFILE) 2>> $(LOGFILE)
  NEGATE	= 	> /dev/null 2> /dev/null

  DEFLT		=	"\033[00m"
  PINK		=	"\033[1;35m"
  GREEN		=	"\033[0;32m"
  TEAL		=	"\033[1;36m"
  RED		=	"\033[0;31m"
  SBAR		=	"----------------------------------------"
  BAR		=	$(SBAR)$(SBAR)"\n"

#################################################################################
## Source                                                                      ##
#################################################################################

  HEADER	=	-I./../include/
  SRC		=	$(wildcard src/*.c)
  NAME		=	$(notdir $(SRC:.c=))
  BINS		=	$(addprefix src/,$(NAME))
  DEP		=	$(addsuffix .d,$(BINS))
  TRACE		=	$(addsuffix -trace, $(NAME))

#################################################################################
## Rules                                                                       ##
#################################################################################

.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

ifndef LAPIN_ARCHIVE
LAPIN_ARCHIVE := $(LAPIN_ROOT)/liblapin-test.a
$(LAPIN_ARCHIVE): force_lapin
			+$(MAKE) -C "$(LAPIN_ROOT)" liblapin-test.a
endif

all:			$(REPORT)
build:			$(BINS)
src/%:			src/%.c $(LAPIN_ARCHIVE) Makefile | rmlog
			@BUNNY_LAPIN_ARCHIVE="$(abspath $(LAPIN_ARCHIVE))" \
			 $(COMPILER) $(FLAGS) $(HEADER) -MMD -MP -MF "$@.d.tmp" -MQ "$@" \
			 "$<" -o "$@" $(LIB) $(ERRLOG)
			@mv -f "$@.d.tmp" "$@.d"
%-trace:		src/% | rmlog
			@$(ECHO) $(BAR) "$<\n" $(BAR) $(FERRLOG)
			@(./$< 1> /dev/null 2> $@ &&				\
			 $(ECHO) $(TEAL) "[OK]" $(GREEN)$< $(DEFLT)		\
			 ) ||							\
			 $(ECHO) $(RED) "[KO]" $< $(DEFLT)

$(REPORT):		$(TRACE)
			@lcov --directory . --directory $(SRC_DIR) -c		\
			 -o coverage_raw.info $(NEGATE) &&			\
			 lcov --remove coverage_raw.info '$(INC_DIR)*' '7/*'	\
			 -o coverage.info $(NEGATE) &&				\
			 genhtml -o $(REPORT) -t "TechnoCore" coverage.info |	\
			 grep "\%" ;						\
			 $(RM) coverage_raw.info

#################################################################################
## Misc                                                                        ##
#################################################################################

rmlog:
			@$(RM) $(LOGFILE)
clean:
			@find . -name "*.gc*" -delete
			@find . -name "*.info" -delete
			@$(RM) $(BINS) $(DEP) $(addsuffix .tmp,$(DEP))
fclean:			clean
			@$(RM) $(REPORT) $(TRACE) $(LOGFILE)
re:
			+$(MAKE) fclean
			+$(MAKE) all

-include $(DEP)
.PHONY:			all build clean fclean re rmlog force_lapin
.PRECIOUS:		$(BINS)
