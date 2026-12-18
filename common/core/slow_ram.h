/* SLOW_RAM marks variables that need not be in a platform's fastest
   memory: large, and not read in an inner loop. The GBA build puts them in
   its 256 KiB of external work RAM, the 32 KiB inside the CPU being short;
   elsewhere it means nothing. */
#ifndef CORE_SLOW_RAM_H
#define CORE_SLOW_RAM_H

#ifndef SLOW_RAM
#define SLOW_RAM
#endif

#endif
