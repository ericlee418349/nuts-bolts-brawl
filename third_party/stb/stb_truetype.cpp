// Compiles stb_truetype's implementation once, in its own target without the project's
// warning flags (see cmake/Dependencies.cmake).
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>
