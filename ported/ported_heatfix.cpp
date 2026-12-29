// Heat: Turn Everything Off for its three switches, and the tests of the changes in src/. The work itself is in src/heat.cpp.
#include "kerosene.h"
#include <windows.h>
#include <string>

namespace heat {
void nocatOff();
}
namespace nocat::modes { const char* blocked(); }

namespace nocat::ported_heatfix {
void install() {}
void tick(double) {}
void off() { heat::nocatOff(); }

}  // namespace nocat::ported_heatfix
