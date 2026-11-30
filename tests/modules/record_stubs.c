/* What the record's files name and these checks never reach (the CD, ADPCM and pad routines beside the ones run):
 * each stops the check if it is reached. Test code only. */
#include <stdio.h>
#include <stdlib.h>

#define UNREACHED(name) void name(void); void name(void) { fprintf(stderr, "record: %s reached\n", #name); exit(2); }
UNREACHED(ad_play_latch)
UNREACHED(ad_stop_clear)
UNREACHED(cd_send_command_start)
UNREACHED(cd_subrd_read)
UNREACHED(clear_cd_command)
UNREACHED(cplay_advance)
UNREACHED(ex_colorcmd)
UNREACHED(ex_joysns)
