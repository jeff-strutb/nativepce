; @card 00:E006 vec_cd_base
; WHAT IT DOES: The jump table's entry for cd_base: goes to it.
; HOW: A JMP to cd_base, no frame of its own: the caller's JSR frame is the one cd_base returns through.
; WAITS: no.
; Entry, exit: as cd_base.
vec_cd_base:
    jmp cd_base

; @card 00:E009 vec_cd_read
; WHAT IT DOES: The jump table's entry for cd_read: goes to it.
; HOW: A JMP to cd_read, no frame of its own: the caller's JSR frame is the one cd_read returns through.
; WAITS: no.
; Entry, exit: as cd_read.
vec_cd_read:
    jmp cd_read

; @card 00:E012 vec_cd_play
; WHAT IT DOES: The jump table's entry for cd_play: goes to it.
; HOW: A JMP to cd_play, no frame of its own: the caller's JSR frame is the one cd_play returns through.
; WAITS: no.
; Entry, exit: as cd_play.
vec_cd_play:
    jmp cd_play

; @card 00:E015 vec_cd_search
; WHAT IT DOES: The jump table's entry for cd_search: goes to it.
; HOW: A JMP to cd_search, no frame of its own: the caller's JSR frame is the one cd_search returns through.
; WAITS: no.
; Entry, exit: as cd_search.
vec_cd_search:
    jmp cd_search

; @card 00:E018 vec_cd_pause
; WHAT IT DOES: The jump table's entry for cd_pause: goes to it.
; HOW: A JMP to cd_pause, no frame of its own: the caller's JSR frame is the one cd_pause returns through.
; WAITS: no.
; Entry, exit: as cd_pause.
vec_cd_pause:
    jmp cd_pause

; @card 00:E01B vec_cd_stat
; WHAT IT DOES: The jump table's entry for cd_stat: goes to it.
; HOW: A JMP to cd_stat, no frame of its own: the caller's JSR frame is the one cd_stat returns through.
; WAITS: no.
; Entry, exit: as cd_stat.
vec_cd_stat:
    jmp cd_stat

; @card 00:E02D vec_cd_fade
; WHAT IT DOES: The jump table's entry for cd_fade: goes to it.
; HOW: A JMP to cd_fade, no frame of its own: the caller's JSR frame is the one cd_fade returns through.
; WAITS: no.
; Entry, exit: as cd_fade.
vec_cd_fade:
    jmp cd_fade

; @card 00:E033 vec_ad_trans
; WHAT IT DOES: The jump table's entry for ad_trans: goes to it.
; HOW: A JMP to ad_trans, no frame of its own: the caller's JSR frame is the one ad_trans returns through.
; WAITS: no.
; Entry, exit: as ad_trans.
vec_ad_trans:
    jmp ad_trans

; @card 00:E036 vec_ad_read
; WHAT IT DOES: The jump table's entry for ad_read: goes to it.
; HOW: A JMP to ad_read, no frame of its own: the caller's JSR frame is the one ad_read returns through.
; WAITS: no.
; Entry, exit: as ad_read.
vec_ad_read:
    jmp ad_read

; @card 00:E03C vec_ad_play
; WHAT IT DOES: The jump table's entry for ad_play: goes to it.
; HOW: A JMP to ad_play, no frame of its own: the caller's JSR frame is the one ad_play returns through.
; WAITS: no.
; Entry, exit: as ad_play.
vec_ad_play:
    jmp ad_play

; @card 00:E03F vec_ad_cplay
; WHAT IT DOES: The jump table's entry for ad_cplay: goes to it.
; HOW: A JMP to ad_cplay, no frame of its own: the caller's JSR frame is the one ad_cplay returns through.
; WAITS: only through ad_cplay.
; Entry, exit: as ad_cplay.
vec_ad_cplay:
    jmp ad_cplay

; @card 00:E042 vec_ad_stop
; WHAT IT DOES: The jump table's entry for ad_stop: goes to it.
; HOW: A JMP to ad_stop, no frame of its own: the caller's JSR frame is the one ad_stop returns through.
; WAITS: no.
; Entry, exit: as ad_stop.
vec_ad_stop:
    jmp ad_stop

; @card 00:E045 vec_ad_stat
; WHAT IT DOES: The jump table's entry for ad_stat: goes to it.
; HOW: A JMP to ad_stat, no frame of its own: the caller's JSR frame is the one ad_stat returns through.
; WAITS: no.
; Entry, exit: as ad_stat.
vec_ad_stat:
    jmp ad_stat

; @card 00:E04B vec_bm_free
; WHAT IT DOES: The jump table's entry for bm_free: goes to it.
; HOW: A JMP to bm_free, no frame of its own: the caller's JSR frame is the one bm_free returns through.
; WAITS: no.
; Entry, exit: as bm_free.
vec_bm_free:
    jmp bm_free

; @card 00:E04E vec_bm_read
; WHAT IT DOES: The jump table's entry for bm_read: goes to it.
; HOW: A JMP to bm_read, no frame of its own: the caller's JSR frame is the one bm_read returns through.
; WAITS: no.
; Entry, exit: as bm_read.
vec_bm_read:
    jmp bm_read

; @card 00:E051 vec_bm_write
; WHAT IT DOES: The jump table's entry for bm_write: goes to it.
; HOW: A JMP to bm_write, no frame of its own: the caller's JSR frame is the one bm_write returns through.
; WAITS: no.
; Entry, exit: as bm_write.
vec_bm_write:
    jmp bm_write

; @card 00:E054 vec_bm_delete
; WHAT IT DOES: The jump table's entry for bm_delete: goes to it.
; HOW: A JMP to bm_delete, no frame of its own: the caller's JSR frame is the one bm_delete returns through.
; WAITS: no.
; Entry, exit: as bm_delete.
vec_bm_delete:
    jmp bm_delete

; @card 00:E05A vec_ex_getver
; WHAT IT DOES: The jump table's entry for ex_getver: goes to it.
; HOW: A JMP to ex_getver, no frame of its own: the caller's JSR frame is the one ex_getver returns through.
; WAITS: no.
; Entry, exit: as ex_getver.
vec_ex_getver:
    jmp ex_getver

; @card 00:E05D vec_ex_setvec
; WHAT IT DOES: The jump table's entry for ex_setvec: goes to it.
; HOW: A JMP to ex_setvec, no frame of its own: the caller's JSR frame is the one ex_setvec returns through.
; WAITS: no.
; Entry, exit: as ex_setvec.
vec_ex_setvec:
    jmp ex_setvec

; @card 00:E060 vec_ex_getfnt
; WHAT IT DOES: The jump table's entry for ex_getfnt: goes to it.
; HOW: A JMP to ex_getfnt, no frame of its own: the caller's JSR frame is the one ex_getfnt returns through.
; WAITS: no.
; Entry, exit: as ex_getfnt.
vec_ex_getfnt:
    jmp ex_getfnt

; @card 00:E069 vec_ex_scrsiz
; WHAT IT DOES: The jump table's entry for ex_scrsiz: goes to it.
; HOW: A JMP to ex_scrsiz, no frame of its own: the caller's JSR frame is the one ex_scrsiz returns through.
; WAITS: no.
; Entry, exit: as ex_scrsiz.
vec_ex_scrsiz:
    jmp ex_scrsiz

; @card 00:E06C vec_ex_dotmod
; WHAT IT DOES: The jump table's entry for ex_dotmod: goes to it.
; HOW: A JMP to ex_dotmod, no frame of its own: the caller's JSR frame is the one ex_dotmod returns through.
; WAITS: no.
; Entry, exit: as ex_dotmod.
vec_ex_dotmod:
    jmp ex_dotmod

; @card 00:E06F vec_ex_scrmod
; WHAT IT DOES: The jump table's entry for ex_scrmod: goes to it.
; HOW: A JMP to ex_scrmod, no frame of its own: the caller's JSR frame is the one ex_scrmod returns through.
; WAITS: no.
; Entry, exit: as ex_scrmod.
vec_ex_scrmod:
    jmp ex_scrmod

; @card 00:E0A2 vec_ex_satclr
; WHAT IT DOES: The jump table's entry for ex_satclr: goes to it.
; HOW: A JMP to ex_satclr, no frame of its own: the caller's JSR frame is the one ex_satclr returns through.
; WAITS: no.
; Entry, exit: as ex_satclr.
vec_ex_satclr:
    jmp ex_satclr

; @card 00:E0BD vec_ma_mul8u
; WHAT IT DOES: The jump table's entry for ma_mul8u: goes to it.
; HOW: A JMP to ma_mul8u, no frame of its own: the caller's JSR frame is the one ma_mul8u returns through.
; WAITS: no.
; Entry, exit: as ma_mul8u.
vec_ma_mul8u:
    jmp ma_mul8u

; @card 00:E0DE vec_ex_memopen
; WHAT IT DOES: The jump table's entry for ex_memopen: goes to it.
; HOW: A JMP to ex_memopen, no frame of its own: the caller's JSR frame is the one ex_memopen returns through.
; WAITS: no.
; Entry, exit: as ex_memopen.
vec_ex_memopen:
    jmp ex_memopen

; @card 00:E063 vec_ex_joysns
; WHAT IT DOES: The jump table's entry for ex_joysns: goes to it.
; HOW: A JMP to ex_joysns, no frame of its own: the caller's JSR frame is the one ex_joysns returns through.
; WAITS: no.
; Entry, exit: as ex_joysns.
vec_ex_joysns:
    jmp ex_joysns

; @card 00:E003 vec_cd_reset
; WHAT IT DOES: The jump table's entry for cd_reset: goes to it.
; HOW: A JMP to cd_reset, no frame of its own: the caller's JSR frame is the one cd_reset returns through.
; WAITS: as cd_reset.
; Entry, exit: as cd_reset.
vec_cd_reset:
    jmp cd_reset

; @card 00:E00C vec_cd_seek
; WHAT IT DOES: The jump table's entry for cd_seek: goes to it.
; HOW: A JMP to cd_seek, no frame of its own: the caller's JSR frame is the one cd_seek returns through.
; WAITS: as cd_seek.
; Entry, exit: as cd_seek.
vec_cd_seek:
    jmp cd_seek

; @card 00:E01E vec_cd_subq
; WHAT IT DOES: The jump table's entry for cd_subq: goes to it.
; HOW: A JMP to cd_subq, no frame of its own: the caller's JSR frame is the one cd_subq returns through.
; WAITS: as cd_subq.
; Entry, exit: as cd_subq.
vec_cd_subq:
    jmp cd_subq

; @card 00:E021 vec_cd_dinfo
; WHAT IT DOES: The jump table's entry for cd_dinfo: goes to it.
; HOW: A JMP to cd_dinfo, no frame of its own: the caller's JSR frame is the one cd_dinfo returns through.
; WAITS: as cd_dinfo.
; Entry, exit: as cd_dinfo.
vec_cd_dinfo:
    jmp cd_dinfo

; @card 00:E024 vec_cd_contnts
; WHAT IT DOES: The jump table's entry for cd_contnts: goes to it.
; HOW: A JMP to cd_contnts, no frame of its own: the caller's JSR frame is the one cd_contnts returns through.
; WAITS: as cd_contnts.
; Entry, exit: as cd_contnts.
vec_cd_contnts:
    jmp cd_contnts

; @card 00:E027 vec_cd_subrd
; WHAT IT DOES: The jump table's entry for cd_subrd: goes to it.
; HOW: A JMP to cd_subrd, no frame of its own: the caller's JSR frame is the one cd_subrd returns through.
; WAITS: as cd_subrd.
; Entry, exit: as cd_subrd.
vec_cd_subrd:
    jmp cd_subrd

; @card 00:E02A vec_cd_pcmrd
; WHAT IT DOES: The jump table's entry for cd_pcmrd: goes to it.
; HOW: A JMP to cd_pcmrd, no frame of its own: the caller's JSR frame is the one cd_pcmrd returns through.
; WAITS: as cd_pcmrd.
; Entry, exit: as cd_pcmrd.
vec_cd_pcmrd:
    jmp cd_pcmrd

; @card 00:E030 vec_ad_reset
; WHAT IT DOES: The jump table's entry for ad_reset: goes to it.
; HOW: A JMP to ad_reset, no frame of its own: the caller's JSR frame is the one ad_reset returns through.
; WAITS: as ad_reset.
; Entry, exit: as ad_reset.
vec_ad_reset:
    jmp ad_reset

; @card 00:E039 vec_ad_write
; WHAT IT DOES: The jump table's entry for ad_write: goes to it.
; HOW: A JMP to ad_write, no frame of its own: the caller's JSR frame is the one ad_write returns through.
; WAITS: as ad_write.
; Entry, exit: as ad_write.
vec_ad_write:
    jmp ad_write

; @card 00:E048 vec_bm_format
; WHAT IT DOES: The jump table's entry for bm_format: goes to it.
; HOW: A JMP to bm_format, no frame of its own: the caller's JSR frame is the one bm_format returns through.
; WAITS: as bm_format.
; Entry, exit: as bm_format.
vec_bm_format:
    jmp bm_format

; @card 00:E057 vec_bm_files
; WHAT IT DOES: The jump table's entry for bm_files: goes to it.
; HOW: A JMP to bm_files, no frame of its own: the caller's JSR frame is the one bm_files returns through.
; WAITS: as bm_files.
; Entry, exit: as bm_files.
vec_bm_files:
    jmp bm_files

; @card 00:E066 vec_return_only
; WHAT IT DOES: A jump table entry that does nothing: it goes to the RTS that ends check_boot_disc.
; HOW: A JMP to $E175, that RTS: the caller's JSR frame is the one it returns through.
; WAITS: no.
; Entry: nothing. Exit: every register and flag as they were.
vec_return_only:
    jmp check_boot_disc_at1+1

; @card 00:E072 vec_ex_imode
; WHAT IT DOES: The jump table's entry for ex_imode: goes to it.
; HOW: A JMP to ex_imode, no frame of its own: the caller's JSR frame is the one ex_imode returns through.
; WAITS: as ex_imode.
; Entry, exit: as ex_imode.
vec_ex_imode:
    jmp ex_imode

; @card 00:E075 vec_ex_vmode
; WHAT IT DOES: The jump table's entry for ex_vmode: goes to it.
; HOW: A JMP to ex_vmode, no frame of its own: the caller's JSR frame is the one ex_vmode returns through.
; WAITS: as ex_vmode.
; Entry, exit: as ex_vmode.
vec_ex_vmode:
    jmp ex_vmode

; @card 00:E078 vec_ex_hmode
; WHAT IT DOES: The jump table's entry for ex_hmode: goes to it.
; HOW: A JMP to ex_hmode, no frame of its own: the caller's JSR frame is the one ex_hmode returns through.
; WAITS: as ex_hmode.
; Entry, exit: as ex_hmode.
vec_ex_hmode:
    jmp ex_hmode

; @card 00:E07B vec_ex_vsync
; WHAT IT DOES: The jump table's entry for ex_vsync: goes to it.
; HOW: A JMP to ex_vsync, no frame of its own: the caller's JSR frame is the one ex_vsync returns through.
; WAITS: as ex_vsync.
; Entry, exit: as ex_vsync.
vec_ex_vsync:
    jmp ex_vsync

; @card 00:E07E vec_ex_rcron
; WHAT IT DOES: The jump table's entry for ex_rcron: goes to it.
; HOW: A JMP to ex_rcron, no frame of its own: the caller's JSR frame is the one ex_rcron returns through.
; WAITS: as ex_rcron.
; Entry, exit: as ex_rcron.
vec_ex_rcron:
    jmp ex_rcron

; @card 00:E081 vec_ex_rcroff
; WHAT IT DOES: The jump table's entry for ex_rcroff: goes to it.
; HOW: A JMP to ex_rcroff, no frame of its own: the caller's JSR frame is the one ex_rcroff returns through.
; WAITS: as ex_rcroff.
; Entry, exit: as ex_rcroff.
vec_ex_rcroff:
    jmp ex_rcroff

; @card 00:E084 vec_ex_irqon
; WHAT IT DOES: The jump table's entry for ex_irqon: goes to it.
; HOW: A JMP to ex_irqon, no frame of its own: the caller's JSR frame is the one ex_irqon returns through.
; WAITS: as ex_irqon.
; Entry, exit: as ex_irqon.
vec_ex_irqon:
    jmp ex_irqon

; @card 00:E087 vec_ex_irqoff
; WHAT IT DOES: The jump table's entry for ex_irqoff: goes to it.
; HOW: A JMP to ex_irqoff, no frame of its own: the caller's JSR frame is the one ex_irqoff returns through.
; WAITS: as ex_irqoff.
; Entry, exit: as ex_irqoff.
vec_ex_irqoff:
    jmp ex_irqoff

; @card 00:E08A vec_ex_bgon
; WHAT IT DOES: The jump table's entry for ex_bgon: goes to it.
; HOW: A JMP to ex_bgon, no frame of its own: the caller's JSR frame is the one ex_bgon returns through.
; WAITS: as ex_bgon.
; Entry, exit: as ex_bgon.
vec_ex_bgon:
    jmp ex_bgon

; @card 00:E08D vec_ex_bgoff
; WHAT IT DOES: The jump table's entry for ex_bgoff: goes to it.
; HOW: A JMP to ex_bgoff, no frame of its own: the caller's JSR frame is the one ex_bgoff returns through.
; WAITS: as ex_bgoff.
; Entry, exit: as ex_bgoff.
vec_ex_bgoff:
    jmp ex_bgoff

; @card 00:E090 vec_ex_spron
; WHAT IT DOES: The jump table's entry for ex_spron: goes to it.
; HOW: A JMP to ex_spron, no frame of its own: the caller's JSR frame is the one ex_spron returns through.
; WAITS: as ex_spron.
; Entry, exit: as ex_spron.
vec_ex_spron:
    jmp ex_spron

; @card 00:E093 vec_ex_sproff
; WHAT IT DOES: The jump table's entry for ex_sproff: goes to it.
; HOW: A JMP to ex_sproff, no frame of its own: the caller's JSR frame is the one ex_sproff returns through.
; WAITS: as ex_sproff.
; Entry, exit: as ex_sproff.
vec_ex_sproff:
    jmp ex_sproff

; @card 00:E096 vec_ex_dspon
; WHAT IT DOES: The jump table's entry for ex_dspon: goes to it.
; HOW: A JMP to ex_dspon, no frame of its own: the caller's JSR frame is the one ex_dspon returns through.
; WAITS: as ex_dspon.
; Entry, exit: as ex_dspon.
vec_ex_dspon:
    jmp ex_dspon

; @card 00:E099 vec_ex_dspoff
; WHAT IT DOES: The jump table's entry for ex_dspoff: goes to it.
; HOW: A JMP to ex_dspoff, no frame of its own: the caller's JSR frame is the one ex_dspoff returns through.
; WAITS: as ex_dspoff.
; Entry, exit: as ex_dspoff.
vec_ex_dspoff:
    jmp ex_dspoff

; @card 00:E09C vec_ex_dmamod
; WHAT IT DOES: The jump table's entry for ex_dmamod: goes to it.
; HOW: A JMP to ex_dmamod, no frame of its own: the caller's JSR frame is the one ex_dmamod returns through.
; WAITS: as ex_dmamod.
; Entry, exit: as ex_dmamod.
vec_ex_dmamod:
    jmp ex_dmamod

; @card 00:E09F vec_ex_sprdma
; WHAT IT DOES: The jump table's entry for ex_sprdma: goes to it.
; HOW: A JMP to ex_sprdma, no frame of its own: the caller's JSR frame is the one ex_sprdma returns through.
; WAITS: as ex_sprdma.
; Entry, exit: as ex_sprdma.
vec_ex_sprdma:
    jmp ex_sprdma

; @card 00:E0A5 vec_ex_sprput
; WHAT IT DOES: The jump table's entry for ex_sprput: goes to it.
; HOW: A JMP to ex_sprput, no frame of its own: the caller's JSR frame is the one ex_sprput returns through.
; WAITS: as ex_sprput.
; Entry, exit: as ex_sprput.
vec_ex_sprput:
    jmp ex_sprput

; @card 00:E0A8 vec_ex_setrcr
; WHAT IT DOES: The jump table's entry for ex_setrcr: goes to it.
; HOW: A JMP to ex_setrcr, no frame of its own: the caller's JSR frame is the one ex_setrcr returns through.
; WAITS: as ex_setrcr.
; Entry, exit: as ex_setrcr.
vec_ex_setrcr:
    jmp ex_setrcr

; @card 00:E0AB vec_ex_setred
; WHAT IT DOES: The jump table's entry for ex_setred: goes to it.
; HOW: A JMP to ex_setred, no frame of its own: the caller's JSR frame is the one ex_setred returns through.
; WAITS: as ex_setred.
; Entry, exit: as ex_setred.
vec_ex_setred:
    jmp ex_setred

; @card 00:E0AE vec_ex_setwrt
; WHAT IT DOES: The jump table's entry for ex_setwrt: goes to it.
; HOW: A JMP to ex_setwrt, no frame of its own: the caller's JSR frame is the one ex_setwrt returns through.
; WAITS: as ex_setwrt.
; Entry, exit: as ex_setwrt.
vec_ex_setwrt:
    jmp ex_setwrt

; @card 00:E0B1 vec_ex_setdma
; WHAT IT DOES: The jump table's entry for ex_setdma: goes to it.
; HOW: A JMP to ex_setdma, no frame of its own: the caller's JSR frame is the one ex_setdma returns through.
; WAITS: as ex_setdma.
; Entry, exit: as ex_setdma.
vec_ex_setdma:
    jmp ex_setdma

; @card 00:E0B4 vec_ex_binbcd
; WHAT IT DOES: The jump table's entry for ex_binbcd: goes to it.
; HOW: A JMP to ex_binbcd, no frame of its own: the caller's JSR frame is the one ex_binbcd returns through.
; WAITS: as ex_binbcd.
; Entry, exit: as ex_binbcd.
vec_ex_binbcd:
    jmp ex_binbcd

; @card 00:E0B7 vec_ex_bcdbin
; WHAT IT DOES: The jump table's entry for ex_bcdbin: goes to it.
; HOW: A JMP to ex_bcdbin, no frame of its own: the caller's JSR frame is the one ex_bcdbin returns through.
; WAITS: as ex_bcdbin.
; Entry, exit: as ex_bcdbin.
vec_ex_bcdbin:
    jmp ex_bcdbin

; @card 00:E0BA vec_ex_rnd
; WHAT IT DOES: The jump table's entry for ex_rnd: goes to it.
; HOW: A JMP to ex_rnd, no frame of its own: the caller's JSR frame is the one ex_rnd returns through.
; WAITS: as ex_rnd.
; Entry, exit: as ex_rnd.
vec_ex_rnd:
    jmp ex_rnd

; @card 00:E0D8 vec_psg_bios
; WHAT IT DOES: The jump table's entry for psg_bios: goes to it.
; HOW: A JMP to psg_bios, no frame of its own: the caller's JSR frame is the one psg_bios returns through.
; WAITS: as psg_bios.
; Entry, exit: as psg_bios.
vec_psg_bios:
    jmp psg_bios

; @card 00:E0E1 vec_run_bank2_tasks
; WHAT IT DOES: The jump table's entry for run_bank2_tasks: goes to it.
; HOW: A JMP to run_bank2_tasks, no frame of its own: the caller's JSR frame is the one run_bank2_tasks returns through.
; WAITS: as run_bank2_tasks.
; Entry, exit: as run_bank2_tasks.
vec_run_bank2_tasks:
    jmp run_bank2_tasks

; @card 00:E0E4 vec_ex_colorcmd
; WHAT IT DOES: The jump table's entry for ex_colorcmd: goes to it.
; HOW: A JMP to ex_colorcmd, no frame of its own: the caller's JSR frame is the one ex_colorcmd returns through.
; WAITS: as ex_colorcmd.
; Entry, exit: as ex_colorcmd.
vec_ex_colorcmd:
    jmp ex_colorcmd

; @card 00:E0E7 vec_ad_trans_begin
; WHAT IT DOES: The jump table's entry for ad_trans_begin: goes to it.
; HOW: A JMP to ad_trans_begin, no frame of its own: the caller's JSR frame is the one ad_trans_begin returns through.
; WAITS: as ad_trans_begin.
; Entry, exit: as ad_trans_begin.
vec_ad_trans_begin:
    jmp ad_trans_begin

; @card 00:E0EA vec_ad_trans_step
; WHAT IT DOES: The jump table's entry for ad_trans_step: goes to it.
; HOW: A JMP to ad_trans_step, no frame of its own: the caller's JSR frame is the one ad_trans_step returns through.
; WAITS: as ad_trans_step.
; Entry, exit: as ad_trans_step.
vec_ad_trans_step:
    jmp ad_trans_step

; @card 00:E0C0 vec_ma_mul8s
; WHAT IT DOES: The jump table's entry for ma_mul8s: goes to it.
; HOW: A JMP to ma_mul8s, no frame of its own: the caller's JSR frame is the one ma_mul8s returns through.
; WAITS: as ma_mul8s.
; Entry, exit: as ma_mul8s.
vec_ma_mul8s:
    jmp ma_mul8s

; @card 00:E0C3 vec_ma_mul16u
; WHAT IT DOES: The jump table's entry for ma_mul16u: goes to it.
; HOW: A JMP to ma_mul16u, no frame of its own: the caller's JSR frame is the one ma_mul16u returns through.
; WAITS: as ma_mul16u.
; Entry, exit: as ma_mul16u.
vec_ma_mul16u:
    jmp ma_mul16u

; @card 00:E0C6 vec_ma_div16s
; WHAT IT DOES: The jump table's entry for ma_div16s: goes to it.
; HOW: A JMP to ma_div16s, no frame of its own: the caller's JSR frame is the one ma_div16s returns through.
; WAITS: as ma_div16s.
; Entry, exit: as ma_div16s.
vec_ma_div16s:
    jmp ma_div16s

; @card 00:E0C9 vec_ma_div16u
; WHAT IT DOES: The jump table's entry for ma_div16u: goes to it.
; HOW: A JMP to ma_div16u, no frame of its own: the caller's JSR frame is the one ma_div16u returns through.
; WAITS: as ma_div16u.
; Entry, exit: as ma_div16u.
vec_ma_div16u:
    jmp ma_div16u

; @card 00:E0CC vec_ma_sqrt
; WHAT IT DOES: The jump table's entry for ma_sqrt: goes to it.
; HOW: A JMP to ma_sqrt, no frame of its own: the caller's JSR frame is the one ma_sqrt returns through.
; WAITS: as ma_sqrt.
; Entry, exit: as ma_sqrt.
vec_ma_sqrt:
    jmp ma_sqrt

; @card 00:E0CF vec_ma_sin
; WHAT IT DOES: The jump table's entry for ma_sin: goes to it.
; HOW: A JMP to ma_sin, no frame of its own: the caller's JSR frame is the one ma_sin returns through.
; WAITS: as ma_sin.
; Entry, exit: as ma_sin.
vec_ma_sin:
    jmp ma_sin

; @card 00:E0D2 vec_ma_cos
; WHAT IT DOES: The jump table's entry for ma_cos: goes to it.
; HOW: A JMP to ma_cos, no frame of its own: the caller's JSR frame is the one ma_cos returns through.
; WAITS: as ma_cos.
; Entry, exit: as ma_cos.
vec_ma_cos:
    jmp ma_cos

; @card 00:E0D5 vec_ma_atni
; WHAT IT DOES: The jump table's entry for ma_atni: goes to it.
; HOW: A JMP to ma_atni, no frame of its own: the caller's JSR frame is the one ma_atni returns through.
; WAITS: as ma_atni.
; Entry, exit: as ma_atni.
vec_ma_atni:
    jmp ma_atni

; @card 00:E0ED vec_ma_mul16s
; WHAT IT DOES: The jump table's entry for ma_mul16s: goes to it.
; HOW: A JMP to ma_mul16s, no frame of its own: the caller's JSR frame is the one ma_mul16s returns through.
; WAITS: as ma_mul16s.
; Entry, exit: as ma_mul16s.
vec_ma_mul16s:
    jmp ma_mul16s

; @card 00:E0F0 vec_ma_div8u
; WHAT IT DOES: The jump table's entry for ma_div8u: goes to it.
; HOW: A JMP to ma_div8u, no frame of its own: the caller's JSR frame is the one ma_div8u returns through.
; WAITS: as ma_div8u.
; Entry, exit: as ma_div8u.
vec_ma_div8u:
    jmp ma_div8u

; @card 00:E0DB vec_grp_bios
; WHAT IT DOES: The jump table's entry for grp_bios: goes to it.
; HOW: A JMP to grp_bios, no frame of its own: the caller's JSR frame is the one grp_bios returns through.
; WAITS: as grp_bios.
; Entry, exit: as grp_bios.
vec_grp_bios:
    jmp grp_bios

; @card 00:E000 vec_cd_boot
; WHAT IT DOES: The jump table's entry for card_reset: goes to it.
; HOW: A JMP to card_reset, no frame of its own.
; WAITS: as card_reset.
; Entry, exit: as card_reset.
vec_cd_boot:
    jmp card_reset

; @card 00:E00F vec_cd_exec
; WHAT IT DOES: The jump table's entry for cd_exec: goes to it.
; HOW: A JMP to cd_exec, no frame of its own.
; WAITS: as cd_exec.
; Entry, exit: as cd_exec.
vec_cd_exec:
    jmp cd_exec
