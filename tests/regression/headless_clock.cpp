// Only the graphics-free regression build replaces the SFML presentation clock.
// Transport deadlines use the real bunny_get_time implementation in this test.
#include		"lapin.h"
extern "C"
double				bunny_get_current_time(void)
{
  return (bunny_get_time() / 1e9);
}
