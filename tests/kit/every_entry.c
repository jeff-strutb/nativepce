/*
 * every_entry.c: a game's decompiled C as it would call each of System Card 3.0's entries and commands, in the
 * record's style. Test input for tools/npce-find-hardware (tests/kit/kit.py): never compiled. Each of the jump table's
 * 81 entries is called once, a third of them through call_orig at its address, a third through its vec_ name and a
 * third through its abi_ wrapper; each of psg_bios's 21 commands and grp_bios's 17 by name.
 */
void every_entry(void)
{
    call_orig(0x8000, 0xE000);          /* cd_boot */
    (void)vec_cd_reset(cpu.a, cpu.x);
    abi_cd_base();
    call_orig(0x8009, 0xE009);          /* cd_read */
    (void)vec_cd_seek(cpu.a, cpu.x);
    abi_cd_exec();
    call_orig(0x8012, 0xE012);          /* cd_play */
    (void)vec_cd_search(cpu.a, cpu.x);
    abi_cd_pause();
    call_orig(0x801B, 0xE01B);          /* cd_stat */
    (void)vec_cd_subq(cpu.a, cpu.x);
    abi_cd_dinfo();
    call_orig(0x8024, 0xE024);          /* cd_contnts */
    (void)vec_cd_subrd(cpu.a, cpu.x);
    abi_cd_pcmrd();
    call_orig(0x802D, 0xE02D);          /* cd_fade */
    (void)vec_ad_reset(cpu.a, cpu.x);
    abi_ad_trans();
    call_orig(0x8036, 0xE036);          /* ad_read */
    (void)vec_ad_write(cpu.a, cpu.x);
    abi_ad_play();
    call_orig(0x803F, 0xE03F);          /* ad_cplay */
    (void)vec_ad_stop(cpu.a, cpu.x);
    abi_ad_stat();
    call_orig(0x8048, 0xE048);          /* bm_format */
    (void)vec_bm_free(cpu.a, cpu.x);
    abi_bm_read();
    call_orig(0x8051, 0xE051);          /* bm_write */
    (void)vec_bm_delete(cpu.a, cpu.x);
    abi_bm_files();
    call_orig(0x805A, 0xE05A);          /* ex_getver */
    (void)vec_ex_setvec(cpu.a, cpu.x);
    abi_ex_getfnt();
    call_orig(0x8063, 0xE063);          /* ex_joysns */
    vec_return_only();
    abi_ex_scrsiz();
    call_orig(0x806C, 0xE06C);          /* ex_dotmod */
    (void)vec_ex_scrmod(cpu.a, cpu.x);
    abi_ex_imode();
    call_orig(0x8075, 0xE075);          /* ex_vmode */
    (void)vec_ex_hmode(cpu.a, cpu.x);
    abi_ex_vsync();
    call_orig(0x807E, 0xE07E);          /* ex_rcron */
    (void)vec_ex_rcroff(cpu.a, cpu.x);
    abi_ex_irqon();
    call_orig(0x8087, 0xE087);          /* ex_irqoff */
    (void)vec_ex_bgon(cpu.a, cpu.x);
    abi_ex_bgoff();
    call_orig(0x8090, 0xE090);          /* ex_spron */
    (void)vec_ex_sproff(cpu.a, cpu.x);
    abi_ex_dspon();
    call_orig(0x8099, 0xE099);          /* ex_dspoff */
    (void)vec_ex_dmamod(cpu.a, cpu.x);
    abi_ex_sprdma();
    call_orig(0x80A2, 0xE0A2);          /* ex_satclr */
    (void)vec_ex_sprput(cpu.a, cpu.x);
    abi_ex_setrcr();
    call_orig(0x80AB, 0xE0AB);          /* ex_setred */
    (void)vec_ex_setwrt(cpu.a, cpu.x);
    abi_ex_setdma();
    call_orig(0x80B4, 0xE0B4);          /* ex_binbcd */
    (void)vec_ex_bcdbin(cpu.a, cpu.x);
    abi_ex_rnd();
    call_orig(0x80BD, 0xE0BD);          /* ma_mul8u */
    (void)vec_ma_mul8s(cpu.a, cpu.x);
    abi_ma_mul16u();
    call_orig(0x80C6, 0xE0C6);          /* ma_div16s */
    (void)vec_ma_div16u(cpu.a, cpu.x);
    abi_ma_sqrt();
    call_orig(0x80CF, 0xE0CF);          /* ma_sin */
    (void)vec_ma_cos(cpu.a, cpu.x);
    abi_ma_atni();
    call_orig(0x80D8, 0xE0D8);          /* psg_bios */
    (void)vec_grp_bios(cpu.a, cpu.x);
    abi_ex_memopen();
    call_orig(0x80E1, 0xE0E1);          /* run_bank2_tasks */
    (void)vec_ex_colorcmd(cpu.a, cpu.x);
    abi_ad_trans_begin();
    call_orig(0x80EA, 0xE0EA);          /* ad_trans_step */
    (void)vec_ma_mul16s(cpu.a, cpu.x);
    abi_ma_div8u();
    (void)psg_on();
    (void)psg_off();
    (void)psg_init();
    (void)psg_bank();
    (void)psg_track();
    (void)psg_wave();
    (void)psg_env();
    (void)psg_fm();
    (void)psg_pe();
    (void)psg_pc();
    (void)psg_tempo();
    (void)psg_play();
    (void)psg_mstat();
    (void)psg_sstat();
    (void)psg_mstop();
    (void)psg_sstop();
    (void)psg_astop();
    (void)psg_mvoff();
    (void)psg_cont();
    (void)psg_fdout();
    (void)psg_dcnt();
    (void)grp_set_base();
    (void)grp_forget_dot();
    (void)grp_get_base();
    (void)grp_dot_address();
    (void)grp_clear();
    (void)grp_dot();
    (void)grp_point();
    (void)grp_line();
    (void)grp_box();
    (void)grp_fill_box();
    (void)grp_paint();
    (void)grp_paint_border();
    (void)grp_map_fill();
    (void)grp_set_mode();
    (void)grp_char();
    (void)grp_char_dots();
    (void)grp_show_text();
}
