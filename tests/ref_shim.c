/* Test shim: the reference chip (tgeczy/ssi263-speech src/csrc/ssi263.c), plus one accessor the test needs.
   Built with -I<checkout>/src/csrc.  Nothing in the checkout is modified. */
#include "ssi263.c"

unsigned long long ref_tick(const ssi263 *c) { return c->tick; }
