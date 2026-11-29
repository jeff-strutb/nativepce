/* The jump table at $E000: each entry is a JMP to a BIOS routine. */
#include "card.h"
#include "syscard.h"

/* The wrappers the vectors go through: each is defined with its routine. */
void abi_cd_reset(void);
void abi_cd_seek(void);
void abi_cd_subq(void);
void abi_cd_dinfo(void);
void abi_cd_contnts(void);
void abi_cd_subrd(void);
void abi_cd_pcmrd(void);
void abi_ad_reset(void);
void abi_ad_write(void);
void abi_bm_format(void);
void abi_bm_files(void);
void abi_ex_imode(void);
void abi_ex_vmode(void);
void abi_ex_hmode(void);
void abi_ex_vsync(void);
void abi_ex_rcron(void);
void abi_ex_rcroff(void);
void abi_ex_irqon(void);
void abi_ex_irqoff(void);
void abi_ex_bgon(void);
void abi_ex_bgoff(void);
void abi_ex_spron(void);
void abi_ex_sproff(void);
void abi_ex_dspon(void);
void abi_ex_dspoff(void);
void abi_ex_dmamod(void);
void abi_ex_sprdma(void);
void abi_ex_sprput(void);
void abi_ex_setrcr(void);
void abi_ex_setred(void);
void abi_ex_setwrt(void);
void abi_ex_setdma(void);
void abi_ex_binbcd(void);
void abi_ex_bcdbin(void);
void abi_ex_rnd(void);
void abi_psg_bios(void);
void abi_run_bank2_tasks(void);
void abi_ex_colorcmd(void);
void abi_ad_trans_begin(void);
void abi_ad_trans_step(void);
void abi_ma_mul8s(void);
void abi_ma_mul16u(void);
void abi_ma_div16s(void);
void abi_ma_div16u(void);
void abi_ma_sqrt(void);
void abi_ma_sin(void);
void abi_ma_cos(void);
void abi_ma_atni(void);
void abi_ma_mul16s(void);
void abi_ma_div8u(void);
void abi_ex_joysns(void);
void abi_cd_base(void);
void abi_cd_read(void);
void abi_cd_play(void);
void abi_cd_search(void);
void abi_cd_pause(void);
void abi_cd_stat(void);
void abi_cd_fade(void);
void abi_ad_trans(void);
void abi_ad_read(void);
void abi_ad_play(void);
void abi_ad_cplay(void);
void abi_ad_stop(void);
void abi_ad_stat(void);
void abi_bm_free(void);
void abi_bm_read(void);
void abi_bm_write(void);
void abi_bm_delete(void);
void abi_ex_getver(void);
void abi_ex_setvec(void);
void abi_ex_getfnt(void);
void abi_ex_scrsiz(void);
void abi_ex_dotmod(void);
void abi_ex_scrmod(void);
void abi_ex_satclr(void);
void abi_grp_bios(void);
void abi_ma_mul8u(void);
void abi_ex_memopen(void);


/*
 * @card 00:E006 vec_cd_base
 * WHAT IT DOES: The jump table's entry for cd_base: goes to it.
 * HOW: A JMP to cd_base, no frame of its own: the caller's JSR frame is the one cd_base returns through.
 * WAITS: no.
 * Entry, exit: as cd_base.
 */
CardExit vec_cd_base(uint8_t a, uint8_t x)
{
    return cd_base(a, x);
}

void abi_vec_cd_base(void)
{
    abi_cd_base();
}

/*
 * @card 00:E009 vec_cd_read
 * WHAT IT DOES: The jump table's entry for cd_read: goes to it.
 * HOW: A JMP to cd_read, no frame of its own: the caller's JSR frame is the one cd_read returns through.
 * WAITS: no.
 * Entry, exit: as cd_read.
 */
CdRead vec_cd_read(uint8_t a, uint8_t x)
{
    return cd_read(a, x);
}

void abi_vec_cd_read(void)
{
    abi_cd_read();
}

/*
 * @card 00:E012 vec_cd_play
 * WHAT IT DOES: The jump table's entry for cd_play: goes to it.
 * HOW: A JMP to cd_play, no frame of its own: the caller's JSR frame is the one cd_play returns through.
 * WAITS: no.
 * Entry, exit: as cd_play.
 */
CdPlay vec_cd_play(uint8_t a, uint8_t x)
{
    return cd_play(a, x);
}

void abi_vec_cd_play(void)
{
    abi_cd_play();
}

/*
 * @card 00:E015 vec_cd_search
 * WHAT IT DOES: The jump table's entry for cd_search: goes to it.
 * HOW: A JMP to cd_search, no frame of its own: the caller's JSR frame is the one cd_search returns through.
 * WAITS: no.
 * Entry, exit: as cd_search.
 */
CdSearch vec_cd_search(uint8_t a, uint8_t x)
{
    return cd_search(a, x);
}

void abi_vec_cd_search(void)
{
    abi_cd_search();
}

/*
 * @card 00:E018 vec_cd_pause
 * WHAT IT DOES: The jump table's entry for cd_pause: goes to it.
 * HOW: A JMP to cd_pause, no frame of its own: the caller's JSR frame is the one cd_pause returns through.
 * WAITS: no.
 * Entry, exit: as cd_pause.
 */
CdPause vec_cd_pause(uint8_t x)
{
    return cd_pause(x);
}

void abi_vec_cd_pause(void)
{
    abi_cd_pause();
}

/*
 * @card 00:E01B vec_cd_stat
 * WHAT IT DOES: The jump table's entry for cd_stat: goes to it.
 * HOW: A JMP to cd_stat, no frame of its own: the caller's JSR frame is the one cd_stat returns through.
 * WAITS: no.
 * Entry, exit: as cd_stat.
 */
CdStat vec_cd_stat(uint8_t what, uint8_t x)
{
    return cd_stat(what, x);
}

void abi_vec_cd_stat(void)
{
    abi_cd_stat();
}

/*
 * @card 00:E02D vec_cd_fade
 * WHAT IT DOES: The jump table's entry for cd_fade: goes to it.
 * HOW: A JMP to cd_fade, no frame of its own: the caller's JSR frame is the one cd_fade returns through.
 * WAITS: no.
 * Entry, exit: as cd_fade.
 */
uint8_t vec_cd_fade(uint8_t type)
{
    return cd_fade(type);
}

void abi_vec_cd_fade(void)
{
    abi_cd_fade();
}

/*
 * @card 00:E033 vec_ad_trans
 * WHAT IT DOES: The jump table's entry for ad_trans: goes to it.
 * HOW: A JMP to ad_trans, no frame of its own: the caller's JSR frame is the one ad_trans returns through.
 * WAITS: no.
 * Entry, exit: as ad_trans.
 */
AdTrans vec_ad_trans(uint8_t a, uint8_t x)
{
    return ad_trans(a, x);
}

void abi_vec_ad_trans(void)
{
    abi_ad_trans();
}

/*
 * @card 00:E036 vec_ad_read
 * WHAT IT DOES: The jump table's entry for ad_read: goes to it.
 * HOW: A JMP to ad_read, no frame of its own: the caller's JSR frame is the one ad_read returns through.
 * WAITS: no.
 * Entry, exit: as ad_read.
 */
CardExit vec_ad_read(void)
{
    return ad_read();
}

void abi_vec_ad_read(void)
{
    abi_ad_read();
}

/*
 * @card 00:E03C vec_ad_play
 * WHAT IT DOES: The jump table's entry for ad_play: goes to it.
 * HOW: A JMP to ad_play, no frame of its own: the caller's JSR frame is the one ad_play returns through.
 * WAITS: no.
 * Entry, exit: as ad_play.
 */
AdPlay vec_ad_play(void)
{
    return ad_play();
}

void abi_vec_ad_play(void)
{
    abi_ad_play();
}

/*
 * @card 00:E03F vec_ad_cplay
 * WHAT IT DOES: The jump table's entry for ad_cplay: goes to it.
 * HOW: A JMP to ad_cplay, no frame of its own: the caller's JSR frame is the one ad_cplay returns through.
 * WAITS: only through ad_cplay.
 * Entry, exit: as ad_cplay.
 */
AdCplay vec_ad_cplay(uint8_t a, uint8_t x)
{
    return ad_cplay(a, x);
}

void abi_vec_ad_cplay(void)
{
    abi_ad_cplay();
}

/*
 * @card 00:E042 vec_ad_stop
 * WHAT IT DOES: The jump table's entry for ad_stop: goes to it.
 * HOW: A JMP to ad_stop, no frame of its own: the caller's JSR frame is the one ad_stop returns through.
 * WAITS: no.
 * Entry, exit: as ad_stop.
 */
uint8_t vec_ad_stop(void)
{
    return ad_stop();
}

void abi_vec_ad_stop(void)
{
    abi_ad_stop();
}

/*
 * @card 00:E045 vec_ad_stat
 * WHAT IT DOES: The jump table's entry for ad_stat: goes to it.
 * HOW: A JMP to ad_stat, no frame of its own: the caller's JSR frame is the one ad_stat returns through.
 * WAITS: no.
 * Entry, exit: as ad_stat.
 */
AdStat vec_ad_stat(void)
{
    return ad_stat();
}

void abi_vec_ad_stat(void)
{
    abi_ad_stat();
}

/*
 * @card 00:E04B vec_bm_free
 * WHAT IT DOES: The jump table's entry for bm_free: goes to it.
 * HOW: A JMP to bm_free, no frame of its own: the caller's JSR frame is the one bm_free returns through.
 * WAITS: no.
 * Entry, exit: as bm_free.
 */
BackupAccess vec_bm_free(uint8_t a)
{
    return bm_free(a);
}

void abi_vec_bm_free(void)
{
    abi_bm_free();
}

/*
 * @card 00:E04E vec_bm_read
 * WHAT IT DOES: The jump table's entry for bm_read: goes to it.
 * HOW: A JMP to bm_read, no frame of its own: the caller's JSR frame is the one bm_read returns through.
 * WAITS: no.
 * Entry, exit: as bm_read.
 */
BackupAccess vec_bm_read(uint8_t a)
{
    return bm_read(a);
}

void abi_vec_bm_read(void)
{
    abi_bm_read();
}

/*
 * @card 00:E051 vec_bm_write
 * WHAT IT DOES: The jump table's entry for bm_write: goes to it.
 * HOW: A JMP to bm_write, no frame of its own: the caller's JSR frame is the one bm_write returns through.
 * WAITS: no.
 * Entry, exit: as bm_write.
 */
BackupAccess vec_bm_write(uint8_t a)
{
    return bm_write(a);
}

void abi_vec_bm_write(void)
{
    abi_bm_write();
}

/*
 * @card 00:E054 vec_bm_delete
 * WHAT IT DOES: The jump table's entry for bm_delete: goes to it.
 * HOW: A JMP to bm_delete, no frame of its own: the caller's JSR frame is the one bm_delete returns through.
 * WAITS: no.
 * Entry, exit: as bm_delete.
 */
BackupAccess vec_bm_delete(uint8_t a)
{
    return bm_delete(a);
}

void abi_vec_bm_delete(void)
{
    abi_bm_delete();
}

/*
 * @card 00:E05A vec_ex_getver
 * WHAT IT DOES: The jump table's entry for ex_getver: goes to it.
 * HOW: A JMP to ex_getver, no frame of its own: the caller's JSR frame is the one ex_getver returns through.
 * WAITS: no.
 * Entry, exit: as ex_getver.
 */
CardVersion vec_ex_getver(void)
{
    return ex_getver();
}

void abi_vec_ex_getver(void)
{
    abi_ex_getver();
}

/*
 * @card 00:E05D vec_ex_setvec
 * WHAT IT DOES: The jump table's entry for ex_setvec: goes to it.
 * HOW: A JMP to ex_setvec, no frame of its own: the caller's JSR frame is the one ex_setvec returns through.
 * WAITS: no.
 * Entry, exit: as ex_setvec.
 */
SetVec vec_ex_setvec(uint8_t which, uint8_t low, uint8_t high, uint8_t flags)
{
    return ex_setvec(which, low, high, flags);
}

void abi_vec_ex_setvec(void)
{
    abi_ex_setvec();
}

/*
 * @card 00:E060 vec_ex_getfnt
 * WHAT IT DOES: The jump table's entry for ex_getfnt: goes to it.
 * HOW: A JMP to ex_getfnt, no frame of its own: the caller's JSR frame is the one ex_getfnt returns through.
 * WAITS: no.
 * Entry, exit: as ex_getfnt.
 */
CardExit vec_ex_getfnt(void)
{
    return ex_getfnt();
}

void abi_vec_ex_getfnt(void)
{
    abi_ex_getfnt();
}

/*
 * @card 00:E069 vec_ex_scrsiz
 * WHAT IT DOES: The jump table's entry for ex_scrsiz: goes to it.
 * HOW: A JMP to ex_scrsiz, no frame of its own: the caller's JSR frame is the one ex_scrsiz returns through.
 * WAITS: no.
 * Entry, exit: as ex_scrsiz.
 */
CardExit vec_ex_scrsiz(uint8_t size)
{
    return ex_scrsiz(size);
}

void abi_vec_ex_scrsiz(void)
{
    abi_ex_scrsiz();
}

/*
 * @card 00:E06C vec_ex_dotmod
 * WHAT IT DOES: The jump table's entry for ex_dotmod: goes to it.
 * HOW: A JMP to ex_dotmod, no frame of its own: the caller's JSR frame is the one ex_dotmod returns through.
 * WAITS: no.
 * Entry, exit: as ex_dotmod.
 */
CardExit vec_ex_dotmod(uint8_t mode)
{
    return ex_dotmod(mode);
}

void abi_vec_ex_dotmod(void)
{
    abi_ex_dotmod();
}

/*
 * @card 00:E06F vec_ex_scrmod
 * WHAT IT DOES: The jump table's entry for ex_scrmod: goes to it.
 * HOW: A JMP to ex_scrmod, no frame of its own: the caller's JSR frame is the one ex_scrmod returns through.
 * WAITS: no.
 * Entry, exit: as ex_scrmod.
 */
CardExit vec_ex_scrmod(uint8_t mode, uint8_t columns, uint8_t rows)
{
    return ex_scrmod(mode, columns, rows);
}

void abi_vec_ex_scrmod(void)
{
    abi_ex_scrmod();
}

/*
 * @card 00:E0A2 vec_ex_satclr
 * WHAT IT DOES: The jump table's entry for ex_satclr: goes to it.
 * HOW: A JMP to ex_satclr, no frame of its own: the caller's JSR frame is the one ex_satclr returns through.
 * WAITS: no.
 * Entry, exit: as ex_satclr.
 */
CardExit vec_ex_satclr(void)
{
    return ex_satclr();
}

void abi_vec_ex_satclr(void)
{
    abi_ex_satclr();
}

/*
 * @card 00:E0BD vec_ma_mul8u
 * WHAT IT DOES: The jump table's entry for ma_mul8u: goes to it.
 * HOW: A JMP to ma_mul8u, no frame of its own: the caller's JSR frame is the one ma_mul8u returns through.
 * WAITS: no.
 * Entry, exit: as ma_mul8u.
 */
MaMul8u vec_ma_mul8u(uint8_t a, uint8_t flags)
{
    return ma_mul8u(a, flags);
}

void abi_vec_ma_mul8u(void)
{
    abi_ma_mul8u();
}

/*
 * @card 00:E0DE vec_ex_memopen
 * WHAT IT DOES: The jump table's entry for ex_memopen: goes to it.
 * HOW: A JMP to ex_memopen, no frame of its own: the caller's JSR frame is the one ex_memopen returns through.
 * WAITS: no.
 * Entry, exit: as ex_memopen.
 */
MemOpen vec_ex_memopen(void)
{
    return ex_memopen();
}

void abi_vec_ex_memopen(void)
{
    abi_ex_memopen();
}

/*
 * @card 00:E063 vec_ex_joysns
 * WHAT IT DOES: The jump table's entry for ex_joysns: goes to it.
 * HOW: A JMP to ex_joysns, no frame of its own: the caller's JSR frame is the one ex_joysns returns through.
 * WAITS: no.
 * Entry, exit: as ex_joysns.
 */
CardExit vec_ex_joysns(void)
{
    return ex_joysns();
}

void abi_vec_ex_joysns(void)
{
    abi_ex_joysns();
}

/*
 * @card 00:E003 vec_cd_reset
 * WHAT IT DOES: The jump table's entry for cd_reset: goes to it.
 * HOW: A JMP to cd_reset, no frame of its own: the caller's JSR frame is the one cd_reset returns through.
 * WAITS: as cd_reset.
 * Entry, exit: as cd_reset.
 */
CardExit vec_cd_reset(void)
{
    return cd_reset();
}

void abi_vec_cd_reset(void)
{
    abi_cd_reset();
}

/*
 * @card 00:E00C vec_cd_seek
 * WHAT IT DOES: The jump table's entry for cd_seek: goes to it.
 * HOW: A JMP to cd_seek, no frame of its own: the caller's JSR frame is the one cd_seek returns through.
 * WAITS: as cd_seek.
 * Entry, exit: as cd_seek.
 */
CardExit vec_cd_seek(uint8_t a, uint8_t x)
{
    return cd_seek(a, x);
}

void abi_vec_cd_seek(void)
{
    abi_cd_seek();
}

/*
 * @card 00:E01E vec_cd_subq
 * WHAT IT DOES: The jump table's entry for cd_subq: goes to it.
 * HOW: A JMP to cd_subq, no frame of its own: the caller's JSR frame is the one cd_subq returns through.
 * WAITS: as cd_subq.
 * Entry, exit: as cd_subq.
 */
CardExit vec_cd_subq(uint8_t a, uint8_t x)
{
    return cd_subq(a, x);
}

void abi_vec_cd_subq(void)
{
    abi_cd_subq();
}

/*
 * @card 00:E021 vec_cd_dinfo
 * WHAT IT DOES: The jump table's entry for cd_dinfo: goes to it.
 * HOW: A JMP to cd_dinfo, no frame of its own: the caller's JSR frame is the one cd_dinfo returns through.
 * WAITS: as cd_dinfo.
 * Entry, exit: as cd_dinfo.
 */
CardExit vec_cd_dinfo(uint8_t a, uint8_t x)
{
    return cd_dinfo(a, x);
}

void abi_vec_cd_dinfo(void)
{
    abi_cd_dinfo();
}

/*
 * @card 00:E024 vec_cd_contnts
 * WHAT IT DOES: The jump table's entry for cd_contnts: goes to it.
 * HOW: A JMP to cd_contnts, no frame of its own: the caller's JSR frame is the one cd_contnts returns through.
 * WAITS: as cd_contnts.
 * Entry, exit: as cd_contnts.
 */
CardExit vec_cd_contnts(uint8_t a, uint8_t x)
{
    return cd_contnts(a, x);
}

void abi_vec_cd_contnts(void)
{
    abi_cd_contnts();
}

/*
 * @card 00:E027 vec_cd_subrd
 * WHAT IT DOES: The jump table's entry for cd_subrd: goes to it.
 * HOW: A JMP to cd_subrd, no frame of its own: the caller's JSR frame is the one cd_subrd returns through.
 * WAITS: as cd_subrd.
 * Entry, exit: as cd_subrd.
 */
CdSubcodeRead vec_cd_subrd(void)
{
    return cd_subrd();
}

void abi_vec_cd_subrd(void)
{
    abi_cd_subrd();
}

/*
 * @card 00:E02A vec_cd_pcmrd
 * WHAT IT DOES: The jump table's entry for cd_pcmrd: goes to it.
 * HOW: A JMP to cd_pcmrd, no frame of its own: the caller's JSR frame is the one cd_pcmrd returns through.
 * WAITS: as cd_pcmrd.
 * Entry, exit: as cd_pcmrd.
 */
CdPcmRead vec_cd_pcmrd(uint8_t latch)
{
    return cd_pcmrd(latch);
}

void abi_vec_cd_pcmrd(void)
{
    abi_cd_pcmrd();
}

/*
 * @card 00:E030 vec_ad_reset
 * WHAT IT DOES: The jump table's entry for ad_reset: goes to it.
 * HOW: A JMP to ad_reset, no frame of its own: the caller's JSR frame is the one ad_reset returns through.
 * WAITS: as ad_reset.
 * Entry, exit: as ad_reset.
 */
uint8_t vec_ad_reset(void)
{
    return ad_reset();
}

void abi_vec_ad_reset(void)
{
    abi_ad_reset();
}

/*
 * @card 00:E039 vec_ad_write
 * WHAT IT DOES: The jump table's entry for ad_write: goes to it.
 * HOW: A JMP to ad_write, no frame of its own: the caller's JSR frame is the one ad_write returns through.
 * WAITS: as ad_write.
 * Entry, exit: as ad_write.
 */
CardExit vec_ad_write(void)
{
    return ad_write();
}

void abi_vec_ad_write(void)
{
    abi_ad_write();
}

/*
 * @card 00:E048 vec_bm_format
 * WHAT IT DOES: The jump table's entry for bm_format: goes to it.
 * HOW: A JMP to bm_format, no frame of its own: the caller's JSR frame is the one bm_format returns through.
 * WAITS: as bm_format.
 * Entry, exit: as bm_format.
 */
BackupAccess vec_bm_format(uint8_t a)
{
    return bm_format(a);
}

void abi_vec_bm_format(void)
{
    abi_bm_format();
}

/*
 * @card 00:E057 vec_bm_files
 * WHAT IT DOES: The jump table's entry for bm_files: goes to it.
 * HOW: A JMP to bm_files, no frame of its own: the caller's JSR frame is the one bm_files returns through.
 * WAITS: as bm_files.
 * Entry, exit: as bm_files.
 */
BackupAccess vec_bm_files(uint8_t a)
{
    return bm_files(a);
}

void abi_vec_bm_files(void)
{
    abi_bm_files();
}

/*
 * @card 00:E066 vec_return_only
 * WHAT IT DOES: A jump table entry that does nothing: it goes to the RTS that ends check_boot_disc.
 * HOW: A JMP to $E175, that RTS: the caller's JSR frame is the one it returns through.
 * WAITS: no.
 * Entry: nothing. Exit: every register and flag as they were.
 */
void vec_return_only(void)
{
}

void abi_vec_return_only(void)
{
}

/*
 * @card 00:E072 vec_ex_imode
 * WHAT IT DOES: The jump table's entry for ex_imode: goes to it.
 * HOW: A JMP to ex_imode, no frame of its own: the caller's JSR frame is the one ex_imode returns through.
 * WAITS: as ex_imode.
 * Entry, exit: as ex_imode.
 */
CardExit vec_ex_imode(uint8_t mode)
{
    return ex_imode(mode);
}

void abi_vec_ex_imode(void)
{
    abi_ex_imode();
}

/*
 * @card 00:E075 vec_ex_vmode
 * WHAT IT DOES: The jump table's entry for ex_vmode: goes to it.
 * HOW: A JMP to ex_vmode, no frame of its own: the caller's JSR frame is the one ex_vmode returns through.
 * WAITS: as ex_vmode.
 * Entry, exit: as ex_vmode.
 */
CardExit vec_ex_vmode(void)
{
    return ex_vmode();
}

void abi_vec_ex_vmode(void)
{
    abi_ex_vmode();
}

/*
 * @card 00:E078 vec_ex_hmode
 * WHAT IT DOES: The jump table's entry for ex_hmode: goes to it.
 * HOW: A JMP to ex_hmode, no frame of its own: the caller's JSR frame is the one ex_hmode returns through.
 * WAITS: as ex_hmode.
 * Entry, exit: as ex_hmode.
 */
CardExit vec_ex_hmode(void)
{
    return ex_hmode();
}

void abi_vec_ex_hmode(void)
{
    abi_ex_hmode();
}

/*
 * @card 00:E07B vec_ex_vsync
 * WHAT IT DOES: The jump table's entry for ex_vsync: goes to it.
 * HOW: A JMP to ex_vsync, no frame of its own: the caller's JSR frame is the one ex_vsync returns through.
 * WAITS: as ex_vsync.
 * Entry, exit: as ex_vsync.
 */
CardExit vec_ex_vsync(void)
{
    return ex_vsync();
}

void abi_vec_ex_vsync(void)
{
    abi_ex_vsync();
}

/*
 * @card 00:E07E vec_ex_rcron
 * WHAT IT DOES: The jump table's entry for ex_rcron: goes to it.
 * HOW: A JMP to ex_rcron, no frame of its own: the caller's JSR frame is the one ex_rcron returns through.
 * WAITS: as ex_rcron.
 * Entry, exit: as ex_rcron.
 */
CardExit vec_ex_rcron(void)
{
    return ex_rcron();
}

void abi_vec_ex_rcron(void)
{
    abi_ex_rcron();
}

/*
 * @card 00:E081 vec_ex_rcroff
 * WHAT IT DOES: The jump table's entry for ex_rcroff: goes to it.
 * HOW: A JMP to ex_rcroff, no frame of its own: the caller's JSR frame is the one ex_rcroff returns through.
 * WAITS: as ex_rcroff.
 * Entry, exit: as ex_rcroff.
 */
CardExit vec_ex_rcroff(void)
{
    return ex_rcroff();
}

void abi_vec_ex_rcroff(void)
{
    abi_ex_rcroff();
}

/*
 * @card 00:E084 vec_ex_irqon
 * WHAT IT DOES: The jump table's entry for ex_irqon: goes to it.
 * HOW: A JMP to ex_irqon, no frame of its own: the caller's JSR frame is the one ex_irqon returns through.
 * WAITS: as ex_irqon.
 * Entry, exit: as ex_irqon.
 */
CardExit vec_ex_irqon(void)
{
    return ex_irqon();
}

void abi_vec_ex_irqon(void)
{
    abi_ex_irqon();
}

/*
 * @card 00:E087 vec_ex_irqoff
 * WHAT IT DOES: The jump table's entry for ex_irqoff: goes to it.
 * HOW: A JMP to ex_irqoff, no frame of its own: the caller's JSR frame is the one ex_irqoff returns through.
 * WAITS: as ex_irqoff.
 * Entry, exit: as ex_irqoff.
 */
CardExit vec_ex_irqoff(void)
{
    return ex_irqoff();
}

void abi_vec_ex_irqoff(void)
{
    abi_ex_irqoff();
}

/*
 * @card 00:E08A vec_ex_bgon
 * WHAT IT DOES: The jump table's entry for ex_bgon: goes to it.
 * HOW: A JMP to ex_bgon, no frame of its own: the caller's JSR frame is the one ex_bgon returns through.
 * WAITS: as ex_bgon.
 * Entry, exit: as ex_bgon.
 */
void vec_ex_bgon(void)
{
    ex_bgon();
}

void abi_vec_ex_bgon(void)
{
    abi_ex_bgon();
}

/*
 * @card 00:E08D vec_ex_bgoff
 * WHAT IT DOES: The jump table's entry for ex_bgoff: goes to it.
 * HOW: A JMP to ex_bgoff, no frame of its own: the caller's JSR frame is the one ex_bgoff returns through.
 * WAITS: as ex_bgoff.
 * Entry, exit: as ex_bgoff.
 */
void vec_ex_bgoff(void)
{
    ex_bgoff();
}

void abi_vec_ex_bgoff(void)
{
    abi_ex_bgoff();
}

/*
 * @card 00:E090 vec_ex_spron
 * WHAT IT DOES: The jump table's entry for ex_spron: goes to it.
 * HOW: A JMP to ex_spron, no frame of its own: the caller's JSR frame is the one ex_spron returns through.
 * WAITS: as ex_spron.
 * Entry, exit: as ex_spron.
 */
void vec_ex_spron(void)
{
    ex_spron();
}

void abi_vec_ex_spron(void)
{
    abi_ex_spron();
}

/*
 * @card 00:E093 vec_ex_sproff
 * WHAT IT DOES: The jump table's entry for ex_sproff: goes to it.
 * HOW: A JMP to ex_sproff, no frame of its own: the caller's JSR frame is the one ex_sproff returns through.
 * WAITS: as ex_sproff.
 * Entry, exit: as ex_sproff.
 */
void vec_ex_sproff(void)
{
    ex_sproff();
}

void abi_vec_ex_sproff(void)
{
    abi_ex_sproff();
}

/*
 * @card 00:E096 vec_ex_dspon
 * WHAT IT DOES: The jump table's entry for ex_dspon: goes to it.
 * HOW: A JMP to ex_dspon, no frame of its own: the caller's JSR frame is the one ex_dspon returns through.
 * WAITS: as ex_dspon.
 * Entry, exit: as ex_dspon.
 */
void vec_ex_dspon(void)
{
    ex_dspon();
}

void abi_vec_ex_dspon(void)
{
    abi_ex_dspon();
}

/*
 * @card 00:E099 vec_ex_dspoff
 * WHAT IT DOES: The jump table's entry for ex_dspoff: goes to it.
 * HOW: A JMP to ex_dspoff, no frame of its own: the caller's JSR frame is the one ex_dspoff returns through.
 * WAITS: as ex_dspoff.
 * Entry, exit: as ex_dspoff.
 */
void vec_ex_dspoff(void)
{
    ex_dspoff();
}

void abi_vec_ex_dspoff(void)
{
    abi_ex_dspoff();
}

/*
 * @card 00:E09C vec_ex_dmamod
 * WHAT IT DOES: The jump table's entry for ex_dmamod: goes to it.
 * HOW: A JMP to ex_dmamod, no frame of its own: the caller's JSR frame is the one ex_dmamod returns through.
 * WAITS: as ex_dmamod.
 * Entry, exit: as ex_dmamod.
 */
CardExit vec_ex_dmamod(uint8_t mode)
{
    return ex_dmamod(mode);
}

void abi_vec_ex_dmamod(void)
{
    abi_ex_dmamod();
}

/*
 * @card 00:E09F vec_ex_sprdma
 * WHAT IT DOES: The jump table's entry for ex_sprdma: goes to it.
 * HOW: A JMP to ex_sprdma, no frame of its own: the caller's JSR frame is the one ex_sprdma returns through.
 * WAITS: as ex_sprdma.
 * Entry, exit: as ex_sprdma.
 */
CardExit vec_ex_sprdma(void)
{
    return ex_sprdma();
}

void abi_vec_ex_sprdma(void)
{
    abi_ex_sprdma();
}

/*
 * @card 00:E0A5 vec_ex_sprput
 * WHAT IT DOES: The jump table's entry for ex_sprput: goes to it.
 * HOW: A JMP to ex_sprput, no frame of its own: the caller's JSR frame is the one ex_sprput returns through.
 * WAITS: as ex_sprput.
 * Entry, exit: as ex_sprput.
 */
CardExit vec_ex_sprput(uint8_t y)
{
    return ex_sprput(y);
}

void abi_vec_ex_sprput(void)
{
    abi_ex_sprput();
}

/*
 * @card 00:E0A8 vec_ex_setrcr
 * WHAT IT DOES: The jump table's entry for ex_setrcr: goes to it.
 * HOW: A JMP to ex_setrcr, no frame of its own: the caller's JSR frame is the one ex_setrcr returns through.
 * WAITS: as ex_setrcr.
 * Entry, exit: as ex_setrcr.
 */
CardExit vec_ex_setrcr(uint8_t a, uint8_t x)
{
    return ex_setrcr(a, x);
}

void abi_vec_ex_setrcr(void)
{
    abi_ex_setrcr();
}

/*
 * @card 00:E0AB vec_ex_setred
 * WHAT IT DOES: The jump table's entry for ex_setred: goes to it.
 * HOW: A JMP to ex_setred, no frame of its own: the caller's JSR frame is the one ex_setred returns through.
 * WAITS: as ex_setred.
 * Entry, exit: as ex_setred.
 */
CardExit vec_ex_setred(uint8_t a, uint8_t x)
{
    return ex_setred(a, x);
}

void abi_vec_ex_setred(void)
{
    abi_ex_setred();
}

/*
 * @card 00:E0AE vec_ex_setwrt
 * WHAT IT DOES: The jump table's entry for ex_setwrt: goes to it.
 * HOW: A JMP to ex_setwrt, no frame of its own: the caller's JSR frame is the one ex_setwrt returns through.
 * WAITS: as ex_setwrt.
 * Entry, exit: as ex_setwrt.
 */
CardExit vec_ex_setwrt(uint8_t a, uint8_t x)
{
    return ex_setwrt(a, x);
}

void abi_vec_ex_setwrt(void)
{
    abi_ex_setwrt();
}

/*
 * @card 00:E0B1 vec_ex_setdma
 * WHAT IT DOES: The jump table's entry for ex_setdma: goes to it.
 * HOW: A JMP to ex_setdma, no frame of its own: the caller's JSR frame is the one ex_setdma returns through.
 * WAITS: as ex_setdma.
 * Entry, exit: as ex_setdma.
 */
CardExit vec_ex_setdma(void)
{
    return ex_setdma();
}

void abi_vec_ex_setdma(void)
{
    abi_ex_setdma();
}

/*
 * @card 00:E0B4 vec_ex_binbcd
 * WHAT IT DOES: The jump table's entry for ex_binbcd: goes to it.
 * HOW: A JMP to ex_binbcd, no frame of its own: the caller's JSR frame is the one ex_binbcd returns through.
 * WAITS: as ex_binbcd.
 * Entry, exit: as ex_binbcd.
 */
BcdConvert vec_ex_binbcd(uint8_t value, uint8_t x)
{
    return ex_binbcd(value, x);
}

void abi_vec_ex_binbcd(void)
{
    abi_ex_binbcd();
}

/*
 * @card 00:E0B7 vec_ex_bcdbin
 * WHAT IT DOES: The jump table's entry for ex_bcdbin: goes to it.
 * HOW: A JMP to ex_bcdbin, no frame of its own: the caller's JSR frame is the one ex_bcdbin returns through.
 * WAITS: as ex_bcdbin.
 * Entry, exit: as ex_bcdbin.
 */
BcdConvert vec_ex_bcdbin(uint8_t bcd, uint8_t x)
{
    return ex_bcdbin(bcd, x);
}

void abi_vec_ex_bcdbin(void)
{
    abi_ex_bcdbin();
}

/*
 * @card 00:E0BA vec_ex_rnd
 * WHAT IT DOES: The jump table's entry for ex_rnd: goes to it.
 * HOW: A JMP to ex_rnd, no frame of its own: the caller's JSR frame is the one ex_rnd returns through.
 * WAITS: as ex_rnd.
 * Entry, exit: as ex_rnd.
 */
RandomByte vec_ex_rnd(uint8_t flags)
{
    return ex_rnd(flags);
}

void abi_vec_ex_rnd(void)
{
    abi_ex_rnd();
}

/*
 * @card 00:E0D8 vec_psg_bios
 * WHAT IT DOES: The jump table's entry for psg_bios: goes to it.
 * HOW: A JMP to psg_bios, no frame of its own: the caller's JSR frame is the one psg_bios returns through.
 * WAITS: as psg_bios.
 * Entry, exit: as psg_bios.
 */
CardExit vec_psg_bios(uint8_t x, uint8_t y)
{
    return psg_bios(x, y);
}

void abi_vec_psg_bios(void)
{
    abi_psg_bios();
}

/*
 * @card 00:E0E1 vec_run_bank2_tasks
 * WHAT IT DOES: The jump table's entry for run_bank2_tasks: goes to it.
 * HOW: A JMP to run_bank2_tasks, no frame of its own: the caller's JSR frame is the one run_bank2_tasks returns through.
 * WAITS: as run_bank2_tasks.
 * Entry, exit: as run_bank2_tasks.
 */
CardExit vec_run_bank2_tasks(void)
{
    return run_bank2_tasks();
}

void abi_vec_run_bank2_tasks(void)
{
    abi_run_bank2_tasks();
}

/*
 * @card 00:E0E4 vec_ex_colorcmd
 * WHAT IT DOES: The jump table's entry for ex_colorcmd: goes to it.
 * HOW: A JMP to ex_colorcmd, no frame of its own: the caller's JSR frame is the one ex_colorcmd returns through.
 * WAITS: as ex_colorcmd.
 * Entry, exit: as ex_colorcmd.
 */
CardExit vec_ex_colorcmd(uint8_t x, uint8_t y)
{
    return ex_colorcmd(x, y);
}

void abi_vec_ex_colorcmd(void)
{
    abi_ex_colorcmd();
}

/*
 * @card 00:E0E7 vec_ad_trans_begin
 * WHAT IT DOES: The jump table's entry for ad_trans_begin: goes to it.
 * HOW: A JMP to ad_trans_begin, no frame of its own: the caller's JSR frame is the one ad_trans_begin returns through.
 * WAITS: as ad_trans_begin.
 * Entry, exit: as ad_trans_begin.
 */
CardExit vec_ad_trans_begin(void)
{
    return ad_trans_begin();
}

void abi_vec_ad_trans_begin(void)
{
    abi_ad_trans_begin();
}

/*
 * @card 00:E0EA vec_ad_trans_step
 * WHAT IT DOES: The jump table's entry for ad_trans_step: goes to it.
 * HOW: A JMP to ad_trans_step, no frame of its own: the caller's JSR frame is the one ad_trans_step returns through.
 * WAITS: as ad_trans_step.
 * Entry, exit: as ad_trans_step.
 */
CardExit vec_ad_trans_step(void)
{
    return ad_trans_step();
}

void abi_vec_ad_trans_step(void)
{
    abi_ad_trans_step();
}

/*
 * @card 00:E0C0 vec_ma_mul8s
 * WHAT IT DOES: The jump table's entry for ma_mul8s: goes to it.
 * HOW: A JMP to ma_mul8s, no frame of its own: the caller's JSR frame is the one ma_mul8s returns through.
 * WAITS: as ma_mul8s.
 * Entry, exit: as ma_mul8s.
 */
MathRegs vec_ma_mul8s(MathRegs r)
{
    return ma_mul8s(r);
}

void abi_vec_ma_mul8s(void)
{
    abi_ma_mul8s();
}

/*
 * @card 00:E0C3 vec_ma_mul16u
 * WHAT IT DOES: The jump table's entry for ma_mul16u: goes to it.
 * HOW: A JMP to ma_mul16u, no frame of its own: the caller's JSR frame is the one ma_mul16u returns through.
 * WAITS: as ma_mul16u.
 * Entry, exit: as ma_mul16u.
 */
MathRegs vec_ma_mul16u(MathRegs r)
{
    return ma_mul16u(r);
}

void abi_vec_ma_mul16u(void)
{
    abi_ma_mul16u();
}

/*
 * @card 00:E0C6 vec_ma_div16s
 * WHAT IT DOES: The jump table's entry for ma_div16s: goes to it.
 * HOW: A JMP to ma_div16s, no frame of its own: the caller's JSR frame is the one ma_div16s returns through.
 * WAITS: as ma_div16s.
 * Entry, exit: as ma_div16s.
 */
MathRegs vec_ma_div16s(MathRegs r)
{
    return ma_div16s(r);
}

void abi_vec_ma_div16s(void)
{
    abi_ma_div16s();
}

/*
 * @card 00:E0C9 vec_ma_div16u
 * WHAT IT DOES: The jump table's entry for ma_div16u: goes to it.
 * HOW: A JMP to ma_div16u, no frame of its own: the caller's JSR frame is the one ma_div16u returns through.
 * WAITS: as ma_div16u.
 * Entry, exit: as ma_div16u.
 */
MathRegs vec_ma_div16u(MathRegs r)
{
    return ma_div16u(r);
}

void abi_vec_ma_div16u(void)
{
    abi_ma_div16u();
}

/*
 * @card 00:E0CC vec_ma_sqrt
 * WHAT IT DOES: The jump table's entry for ma_sqrt: goes to it.
 * HOW: A JMP to ma_sqrt, no frame of its own: the caller's JSR frame is the one ma_sqrt returns through.
 * WAITS: as ma_sqrt.
 * Entry, exit: as ma_sqrt.
 */
MathRegs vec_ma_sqrt(MathRegs r)
{
    return ma_sqrt(r);
}

void abi_vec_ma_sqrt(void)
{
    abi_ma_sqrt();
}

/*
 * @card 00:E0CF vec_ma_sin
 * WHAT IT DOES: The jump table's entry for ma_sin: goes to it.
 * HOW: A JMP to ma_sin, no frame of its own: the caller's JSR frame is the one ma_sin returns through.
 * WAITS: as ma_sin.
 * Entry, exit: as ma_sin.
 */
MathRegs vec_ma_sin(MathRegs r)
{
    return ma_sin(r);
}

void abi_vec_ma_sin(void)
{
    abi_ma_sin();
}

/*
 * @card 00:E0D2 vec_ma_cos
 * WHAT IT DOES: The jump table's entry for ma_cos: goes to it.
 * HOW: A JMP to ma_cos, no frame of its own: the caller's JSR frame is the one ma_cos returns through.
 * WAITS: as ma_cos.
 * Entry, exit: as ma_cos.
 */
MathRegs vec_ma_cos(MathRegs r)
{
    return ma_cos(r);
}

void abi_vec_ma_cos(void)
{
    abi_ma_cos();
}

/*
 * @card 00:E0D5 vec_ma_atni
 * WHAT IT DOES: The jump table's entry for ma_atni: goes to it.
 * HOW: A JMP to ma_atni, no frame of its own: the caller's JSR frame is the one ma_atni returns through.
 * WAITS: as ma_atni.
 * Entry, exit: as ma_atni.
 */
MathRegs vec_ma_atni(MathRegs r)
{
    return ma_atni(r);
}

void abi_vec_ma_atni(void)
{
    abi_ma_atni();
}

/*
 * @card 00:E0ED vec_ma_mul16s
 * WHAT IT DOES: The jump table's entry for ma_mul16s: goes to it.
 * HOW: A JMP to ma_mul16s, no frame of its own: the caller's JSR frame is the one ma_mul16s returns through.
 * WAITS: as ma_mul16s.
 * Entry, exit: as ma_mul16s.
 */
MathRegs vec_ma_mul16s(MathRegs r)
{
    return ma_mul16s(r);
}

void abi_vec_ma_mul16s(void)
{
    abi_ma_mul16s();
}

/*
 * @card 00:E0F0 vec_ma_div8u
 * WHAT IT DOES: The jump table's entry for ma_div8u: goes to it.
 * HOW: A JMP to ma_div8u, no frame of its own: the caller's JSR frame is the one ma_div8u returns through.
 * WAITS: as ma_div8u.
 * Entry, exit: as ma_div8u.
 */
MathRegs vec_ma_div8u(MathRegs r)
{
    return ma_div8u(r);
}

void abi_vec_ma_div8u(void)
{
    abi_ma_div8u();
}

/*
 * @card 00:E0DB vec_grp_bios
 * WHAT IT DOES: The jump table's entry for grp_bios: goes to it.
 * HOW: A JMP to grp_bios, no frame of its own: the caller's JSR frame is the one grp_bios returns through.
 * WAITS: as grp_bios.
 * Entry, exit: as grp_bios.
 */
CardExit vec_grp_bios(void)
{
    return grp_bios();
}

void abi_vec_grp_bios(void)
{
    abi_grp_bios();
}

/*
 * @card 00:E000 vec_cd_boot
 * WHAT IT DOES: The jump table's entry for card_reset: goes to it.
 * HOW: A JMP to card_reset, no frame of its own.
 * WAITS: as card_reset.
 * Entry, exit: as card_reset.
 */
void vec_cd_boot(uint8_t y)
{
    card_reset(y);
}

void abi_vec_cd_boot(void)
{
    vec_cd_boot(cpu.y);
}

/*
 * @card 00:E00F vec_cd_exec
 * WHAT IT DOES: The jump table's entry for cd_exec: goes to it.
 * HOW: A JMP to cd_exec, no frame of its own.
 * WAITS: as cd_exec.
 * Entry, exit: as cd_exec.
 */
void vec_cd_exec(uint8_t x, uint8_t y)
{
    cd_exec(x, y);
}

void abi_vec_cd_exec(void)
{
    vec_cd_exec(cpu.x, cpu.y);
}
