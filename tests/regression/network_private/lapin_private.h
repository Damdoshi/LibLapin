#ifndef                         LIBLAPIN_REVIEW_PRIVATE_H
# define                        LIBLAPIN_REVIEW_PRIVATE_H
# include                       "lapin.h"
# include                       <ctime>
# include                       <cstring>
# include                       <cmath>
# include                       "private/network/network.hpp"
# include                       "private/security.h"

# ifndef NBRCELL
#  define NBRCELL(a)            (sizeof(a) / sizeof((a)[0]))
# endif
#endif  //                      LIBLAPIN_REVIEW_PRIVATE_H

#ifndef scream_log_if
# define scream_log_if(...)     ((void)0)
#endif
