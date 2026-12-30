/* Run after the reset-stage power latch and before LCD, touch or TF setup.
 * Only the POWER contact P8_7 and the power indicator P10_3 are used here. */
#define START_HOLD_MS 3000u
volatile unsigned startup_menu;
void startup_probe(void)
{
    led_key_override=1;
    if(key_boot_hold>0){
        uint32_t begin=key_since;
        unsigned released=0;
        while(released<3){
            delay_ms(10);
            if(!pwrk_pressed()){
                released++;
                continue;
            }
            released=0;
            uint32_t held=ms_now()-begin;
            if(held>=START_HOLD_MS){
                startup_menu=1;
                led_set(((held-START_HOLD_MS)/200u)&1u);
            }
        }
        led_set(1);
    }
    /* Do not repair a torn selector automatically. Only an explicit choice
     * in the rescue menu can do so. A good current marker is not rewritten. */
    if(startup_menu || !bl_started || current_slot()<0)return;
    op_inhibit=1;
    trial_target=2;
}
void startup_picture(void){
    if(trial_target!=2)return;
    trial_page=1;
    open_radio(240,76,OPEN_ACCENT,BG);
    label(L_open705cn,240,132,FG,BG);
    label(L_hold,240,208,GRAY,BG);
    begin_bar(178);
}
void startup_launch(void){
    if(trial_target!=2)return;
    if(disp_is_on())trial_status=1;
    dual_error=boot_bank(1);
    trial_target=0;
    op_inhibit=0;
    trial_status=2;
}
