// Pre-main probe: exits immediately.  Outside-the-process timing
// of this exe = process creation + DLL loading, nothing else.
#include <cstdio>
int main() { std::puts("probe"); return 0; }
