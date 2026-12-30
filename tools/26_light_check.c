/* Offline host replay of the actual idle.c and BACKLIGHT handler. */
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "idle.c"

static uint32_t tick, last, writes, blocked, blocked_adc;
static int an0=300, reads, beacons, failed, stuck, full;
int rad_bl=60,rad_tx_st;
char rad_msg[41];
uint32_t rad_msg_t;
static int poweroff,flush_request;
void owner_before_power(void) {flush_request++;}
void rad_ui_mark(void) {}
int ustrlen(const char *s) { return (int)__builtin_strlen(s); }
uint32_t app_ms(void) { return tick; }
/* Run the existing, bounded IRQ conversion with simulated ADCSR + AN0
 * registers. Ensure it never starts before regular ADC initialisation. */
static struct { int adc_ok; } C;
static int an6_on,masked,polls,ready=4;
static uint16_t ctrl,sample;
static uint32_t irq_save(void) {
    assert(!masked);reads++;masked=1;polls=0;return 0x80;
}
static void irq_restore(uint32_t state) {
    assert(masked && state==0x80 && !(ctrl&0xA000u));
    if (an0<0) {assert(!ctrl && polls>=4000 && polls<=4001);blocked_adc++;}
    masked=0;
}
static volatile uint16_t *reg16(uint32_t addr);
#define REG16(a) (*reg16(a))
#include "26_light_wire.inc"
static volatile uint16_t *reg16(uint32_t addr) {
    assert(masked && (addr==ADC || addr==ADCSR));
    if (addr==ADC) return &sample;
    if (ctrl&0x2000u) {
        assert(ctrl==0x2080u);
        if (++polls>=ready && an0>=0) {
            ctrl=0x8080u;
            sample=(uint16_t)((an0<<6)|0x3Fu);
        }
    }
    return &ctrl;
}
int aprs_txa_busy(void) { return 0; }
int aprs_beacon_armed(void) { return beacons; }
void rad_say(const char *fmt,...) { (void)fmt; }
void app_logf(const char *fmt,...) { (void)fmt; }
int app_snprintf(char *p,int n,const char *fmt,...) {
    va_list args;va_start(args,fmt);int r=vsnprintf(p,n,fmt,args);va_end(args);return r;
}
int app_cmd(uint16_t type, const void *q, uint16_t n, uint32_t *seq) {
    assert(type==O705_MSG_POWER_OFF && !q && !n && !seq);poweroff++;return 0;
}
int diag_tx_frame_ok(const uint8_t *f,int n) { (void)f; (void)n; return 0; }
int sub_link_dead(void){return stuck;}
int sub_tx(const uint8_t *f,int n){
    assert(n==5 && f[0]==0xFC && f[1]==0 && f[2]==0 && f[3]<=100 && f[4]==0xFE);
    assert(frame_allowed(f,n));
    if (failed) return -1;
    if (writes) assert(tick-last>=16u);
    writes++;last=tick;
    printf("B %u %u\n",tick,f[3]);return SUB_OK;
}
uint32_t api_cmd(uint16_t t,const void *v,uint16_t n){
    assert(t==O705_MSG_BACKLIGHT && n==sizeof(struct o705_set_u8));
    if (full) {blocked++;return 0;}
    struct cmd c={v};
    int old=idle_bl_level,r=h_backlight(&c);
    if (r!=O705_OK)assert((stuck||failed||!hmi_sub_ok)&&idle_bl_level==old);
    else assert(tx_bl_level==idle_bl_level && idle_bl_level!=old);
    return 7;
}
static void wait_ms(uint32_t ms) {while(ms--) idle_poll(++tick);}
static void monotone(int ms,int dest) {
    int up=idle_bl_level<dest, level=idle_bl_level;
    while(ms--) {
        wait_ms(1);
        assert((up ? level<=idle_bl_level : level>=idle_bl_level)&&idle_bl_level>=0&&idle_bl_level<=100);
        level=idle_bl_level;
    }
    assert(level==dest);
}
static void dark(void){idle_t_act=tick-120000;wait_ms(460);assert(idle_dimmed==2&&!idle_bl_level);}
static int touch(int down) {struct o705_touch e={.x=276,.y=113,.down=down};return idle_touch(&e);}
static int key(int code,int act){struct o705_key e={.code=code,.action=act};return idle_key(&e);}
static int knob(void){struct o705_knob e={.id=O705_KNOB_MAIN,.delta=1};return idle_knob(&e);}
int main(void){
    assert(api_ambient()==-1 && !masked && !reads);
    C.adc_ok=1;ready=4000;assert(api_ambient()==300 && !masked);
    C.adc_ok=0;an6_on=1;an0=-1;assert(api_ambient()==-1 && !masked && blocked_adc==1);
    ready=4;an0=300;assert(api_ambient()==300 && !masked && reads==3);
    reads=blocked_adc=0;
    printf("PASS AN0 readiness, channel, masked section, poll 4000 completion, timeout and retry\n");
    struct o705_set_u8 invalid={.v=101};
    struct cmd req={(const void*)&invalid};
    assert(h_backlight(&req)==O705_EINVAL && !writes);
    for (int n=0;n<=101;n++) {
        const uint8_t f[5]={0xFC,0,0,(uint8_t)n,0xFE};
        assert(!!frame_allowed(f,5)==(n<=100));
    }
    printf("PASS stock allowlist for all 0..100 levels, invalid 101 rejected\n");
    assert(idle_bl_s==30 && idle_bl_off_s==90 && idle_bl_dim==12 && !idle_bl_auto && !idle_bl_preview);
    assert(!key(O705_KEY_POWER,O705_KEY_HOLD)&&!touch(1)&&!knob());
    idle_poll(0); wait_ms(29999); assert(!writes&&!idle_dimmed&&!reads);
    idle_poll(++tick);assert(idle_dimmed==1 && idle_bl_level==60);
    monotone(460,12); assert(writes>10&&writes<28);
    wait_ms(120000-tick-1);assert(idle_bl_level==12&&idle_dimmed==1);
    idle_poll(++tick);assert(idle_dimmed==2);monotone(460,0);
    printf("PASS first dim/off targets and timings\n");
    assert(touch(1));monotone(370,60); assert(touch(1));assert(touch(0));assert(!touch(1)&&!touch(0));
    dark();
    for(int b=0;b<16;b++){
        int code=O705_KEY_PANEL+b;
        assert(key(code,O705_KEY_PRESS));monotone(370,60);
        assert(key(code,O705_KEY_HOLD)&&key(code,O705_KEY_RELEASE));
        assert(!key(code,O705_KEY_PRESS)&&!key(code,O705_KEY_RELEASE));dark();
    }
    for (int code=O705_KEY_MICUP;code<=O705_KEY_MICB;code++) {
        assert(key(code,O705_KEY_PRESS));monotone(370,60);
        for (int i=0;i<20;i++) { wait_ms(40); assert(key(code,O705_KEY_HOLD)); }
        assert(key(code,O705_KEY_RELEASE));
        assert(!key(code,O705_KEY_PRESS)&&!key(code,O705_KEY_HOLD)&&!key(code,O705_KEY_RELEASE));
        dark();
    }
    assert(key(O705_KEY_POWER,O705_KEY_PRESS));monotone(370,60);dark();
    assert(!key(O705_KEY_POWER,O705_KEY_HOLD));monotone(370,60);dark();
    assert(!key(O705_KEY_MICPTT,O705_KEY_PRESS));monotone(370,60);dark();
    assert(knob());monotone(399,60);assert(knob());wait_ms(1);assert(!knob());
    printf("PASS touch cycles, all 16 panel keys, 4 HM-243 keys incl. HOLD repeats, short POWER, long POWER, PTT exception, knob 400ms guard\n");
    idle_bl_off_s=0;wait_ms(125000);assert(idle_dimmed==1&&idle_bl_level==12);
    idle_bl_s=0;idle_bl_off_s=90;monotone(370,60);wait_ms(120001);assert(!idle_dimmed&&idle_bl_level==60);
    idle_bl_s=30;touch(1);touch(0);idle_bl_auto=1;wait_ms(500);
    assert(idle_bl_level==46 && idle_bl_raw==300 && reads==3);
    int at=writes;
    for(int i=0;i<16;i++){an0=(i&1)?301:299;wait_ms(200);}
    assert(writes==(unsigned)at);
    an0=0;monotone(5400,12);assert(!idle_dimmed);
    an0=1023;monotone(2900,60);
    an0=0;monotone(5800,12);
    an0=-1;wait_ms(400);assert(blocked_adc==2&&idle_bl_raw<0&&idle_bl_level==12);
    monotone(700,60);an0=0;monotone(700,12);
    idle_bl_preview=98;monotone(400,98);dark();
    at=reads;wait_ms(3000);assert(reads==at&&idle_bl_raw<0);
    assert(touch(1)&&touch(0));monotone(370,98);
    idle_bl_preview=0;monotone(470,12);
    idle_bl_auto=0;monotone(370,60);assert(idle_bl_raw<0);
    printf("PASS AN0 raw 0 299 300 301 1023, jitter, failed samples and recovery, preview and ADC asleep\n");
    rad_bl=2;monotone(470,2);
    for(int i=3;i<=100;i++){idle_bl_preview=i;wait_ms(10);if (i==32) assert(idle_bl_level>=20);}
    monotone(370,100);idle_bl_preview=0;monotone(470,2);
    rad_bl=60;full=1;wait_ms(460);assert(idle_bl_level==2&&blocked);full=0;
    failed=1;wait_ms(250);assert(idle_bl_level==2);failed=0;wait_ms(25);assert(idle_bl_level==60);
    dark();stuck=1;assert(touch(1)&&touch(0));wait_ms(500);assert(!idle_bl_level);
    assert(touch(1)&&touch(0));stuck=0;wait_ms(50);assert(idle_bl_level==60);
    printf("PASS live scrub, read-only level after failure, retries, black wake guard\n");
    idle_bl_s=1;idle_bl_off_s=1;
    rad_bl=5;monotone(450,5);wait_ms(850);assert(idle_dimmed==1 && idle_bl_level==5);
    assert(touch(1)&&touch(0));
    rad_bl=60;monotone(380,60);idle_bl_preview=90;monotone(360,90);
    wait_ms(770);assert(idle_dimmed==1 && idle_bl_level==12);
    wait_ms(1000);assert(idle_dimmed==2 && idle_bl_level==0);
    idle_bl_preview=0;idle_cw();monotone(370,60);
    printf("PASS dim cap, preview timeout priority, CW activity wake\n");
    wait_ms(2700);assert(!idle_bl_level);
    rad_tx_st=1;monotone(370,60);wait_ms(3000);assert(idle_bl_level==60);
    rad_tx_st=0;idle_apo_min=2;beacons=1;wait_ms(130000);assert(!poweroff&&!idle_warn&&!idle_bl_level);
    beacons=0;wait_ms(61600);assert(idle_warn&&idle_bl_level==60);
    idle_note_remote();assert(!idle_warn);
    tick=0xfffffff0u;idle_t_act=tick;idle_t_busy=tick;idle_apo_min=0;
    wait_ms(2500);assert(!idle_bl_level&&idle_dimmed==2);
    idle_apo_min=2;idle_t_act=tick-120001;idle_t_busy=idle_t_act;wait_ms(10);assert(poweroff==1 && flush_request==1);
    printf("PASS TX model activity, beacon, warning, clock rollover, poweroff once; frames=%u reads=%d\n",writes,reads);
    return 0;
}
