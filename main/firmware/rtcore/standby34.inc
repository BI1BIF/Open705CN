/* The reference values are not an arm request. Only an actual new,
 * debounced mic edge can admit a local TX_ARM, once, on the same VFO. */
static uint32_t ref_hz, candidate_since, last_check;
static unsigned ref_mode,ref_dv,ref_pct;
static int candidate;
int owner_mic_policy(void) { return !mic_lock; }
int owner_mic_ready(void) { return local_ref && primed && !rechecking && !mic_lock && !debugging && !UB.phase; }
int owner_mic_edge(void) { return mic_edge && owner_mic_ready() && mic_raw && mic_st && mic_ok; }
static int local_target(void)
{
    return ref_hz==vfo_tx_hz() && ref_hz==rx_tuned_hz() && ref_mode==X.rx_mode &&
        ref_pct==owner_usb_pct() && ref_dv==owner_usb_mode() &&
        owner_local_match(ref_dv,ref_pct,ref_mode,ref_hz) && owner_usb_home() &&
        owner_tx_band(ref_hz) && ref_hz>=1800000u && owner_voice_mode(ref_mode) &&
        cap_pct(ref_pct)==ref_pct && owner_tx_profile() && !ota_busy();
}
/* Holding an RX reference never retains a PTT edge or authorization.
 * Requalify through the same RX, bus and analog checks before a new key. */
static void local_recheck(void)
{
    candidate_since=tick_ms;
    candidate=rechecking=1;
}
static void local_clear(void)
{
    candidate=rechecking=0;
    if (!local_ref) return;
    local_ref=primed=0;
    X.micbs_kick=1;
    if (!ub_reference(0)) {
        mic_lock=1; X.reason=O705_TXR_FAULT; X.dirty=1;
    }
}
static void standby34_poll(void)
{
    if (UB.phase || X.hw!=HW_IDLE || X.st==2) return;
    if (mic_lock==2 && !mic_raw && !mic_st && mic_ok && !X.mic_sent &&
        !X.st && !X.enable && !X.txbit && !tras_on && !X.txerr &&
        !diag.errors && diag.recovered && rx_running() && !owner_debug_active()) {
        /* Invalidate the old candidate: normal RX prequalification, new down edge. */
        candidate=rechecking=mic_edge=0;
        mic_lock=0;
    }
    if (mic_edge) {
        if (mic_raw && mic_st && X.enable && local_target() && !mic_lock) return;
        mic_edge=0; X.enable=0; X.dirty=1;
        if (X.st) set_st(0,X.reason,"Mic released");
    }
    if (X.st || X.enable || mic_lock || owner_debug_active() || !mic_ok ||
        !owner_usb_home() || X.txbit || P.idle || S.pend || S.key || S.dly || tras_on ||
        send_raw || send_st || tx_bt_link || !rx_running() || ota_busy()) {
        local_clear(); return;
    }
    uint32_t hz=vfo_tx_hz();
    unsigned mode=X.rx_mode,pct=owner_usb_pct(),dv=owner_usb_mode();
    if (!candidate || hz!=ref_hz || mode!=ref_mode || pct!=ref_pct || dv!=ref_dv) {
        local_clear();
        ref_hz=hz;ref_mode=mode;ref_pct=pct;ref_dv=dv;
        candidate=1;candidate_since=tick_ms;
        return;
    }
    if (!local_target()) {local_clear();return;}
    if (local_ref) {
        if (!owner_calibrated() || sub_link_dead() || !ifd_alive() || !pre_epoch ||
            pre_epoch!=rfp_epoch() || (rechecking &&
            (mic_raw || mic_st || tick_ms-candidate_since>1200u))) {
            local_clear(); return;
        }
        if (!rechecking) return;
    }
    if (mic_st || mic_raw || tick_ms-candidate_since<180u || tick_ms-last_check<400u) return;
    last_check=tick_ms;
    if (!owner_tx_path() || ov_claim || txa_is_open() || txa_play_running()) return;
    C=cal_get();
    X.vd_f=0xffffu; X.vd_cut=(uint16_t)vd_thr(C[0x18E]);
    int reason=0;
    if (hold_alive(&reason)<=0 || X.level>=2) {
        if (rechecking) local_clear();
        return;
    }
    struct vals v;
    values_mode(mode,hz,pct,X.vd_f,0,0,&v);
    if (rechecking) {
        if (v.pocv!=pre_poc || v.iccv!=pre_icc || mic_raw || mic_st ||
            !X.micbs_rx || !owner_tx_path() || !local_target() ||
            !pre_epoch || pre_epoch!=rfp_epoch()) local_clear();
        else rechecking=0;
        return;
    }
    if (!v.pocv || !v.iccv || v.iccv==255 || mic_raw || !local_target()) return;
    micbs_rx(1);
    if (!X.micbs_rx || mic_raw || !local_target()) return;
    pre_poc=v.pocv;pre_icc=v.iccv;
    primed=local_ref=1;
    if (!ub_reference(pre_poc)) {
        local_clear();mic_lock=1;X.reason=O705_TXR_FAULT;X.dirty=1;return;
    }
    primed_at=tick_ms;
    log_printf("pa34: RX hz=%u mode=%u dv=%u pct=%u icc=%u poc=%u",hz,mode,dv,pct,pre_icc,pre_poc);
}
