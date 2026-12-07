#include "vfat.h"
#include "emufile.h"

VFAT::VFAT() : file(NULL) {}
VFAT::~VFAT() { detach(); }
EMUFILE* VFAT::detach() { EMUFILE* ret = file; file = NULL; return ret; }
bool VFAT::build(const char* path, int dataSectors) { return false; }
