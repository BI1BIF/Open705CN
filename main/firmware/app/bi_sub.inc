/* Included by bi.c. Only built-in layout widgets use these labels. */
extern const char *bi_editor_name(void);
extern int bi_edit_range(int *lo,int *hi,int *cur);
extern int bi_menu_value_kind(int i), bi_record_name(const char *s);

struct sub_word { const char *en, *zh; };
/* Sorted by ASCII key for sub_lookup(). */
static const struct sub_word sub_names[]={
    {"3D depth","3D 深度"},
    {"3D height","3D 高度"},
    {"3D rows","3D 行数"},
    {"A = B","同步 VFO A / B"},
    {"AF at start","开机音量"},
    {"AF level","音量"},
    {"AF limit","音量上限"},
    {"AGC","自动增益 AGC"},
    {"AP SSID","热点 SSID"},
    {"AP channel","热点信道"},
    {"AP password","热点密码"},
    {"AP security","热点安全类型"},
    {"API","接口"},
    {"APRS screen","APRS 页面"},
    {"ATT","衰减 ATT"},
    {"Airband TX","航空频段发射"},
    {"Anti-aliasing","抗锯齿"},
    {"Audio","音频"},
    {"Audio > Recorder","录音机"},
    {"Audio off after","音频自动关闭"},
    {"Auto brightness","自动亮度"},
    {"Auto connect","自动连接"},
    {"Auto mode","自动模式"},
    {"Auto power off","自动关机"},
    {"Backlight","背光亮度"},
    {"Band plan","波段规划"},
    {"Band plan strip","频段规划条"},
    {"Band select","选择波段"},
    {"Beacon","信标"},
    {"Beacon now","立即发送信标"},
    {"Bluetooth","蓝牙"},
    {"Bluetooth > Headset","蓝牙耳机"},
    {"Boot menu (restart)","引导菜单 (重启)"},
    {"Break-in (semi)","半插入"},
    {"CESSB level","CESSB 电平"},
    {"CI-V USB echo back","USB 回显"},
    {"CI-V address","CI-V 地址"},
    {"CI-V decode push","解码推送"},
    {"CI-V echo back","CI-V 回显"},
    {"CI-V frequency","CI-V 频率"},
    {"CI-V transceive","CI-V 联动"},
    {"Charger","充电状态"},
    {"Colour map","瀑布配色"},
    {"Comment","备注"},
    {"Connect","连接"},
    {"Control","控制"},
    {"D-PRS beacon now","立即发送 D-PRS 信标"},
    {"D-PRS receive","D-PRS 接收"},
    {"D-STAR UR","D-STAR 目标"},
    {"DATV (digital TV) screen","数字电视 DATV"},
    {"DCF77: sync now","DCF77 立即同步"},
    {"DMR / YSF filter","DMR / YSF 过滤"},
    {"DMR color code","DMR 色码"},
    {"DMR direct slot","DMR 直通时隙"},
    {"DMR radio ID","DMR 本机 ID"},
    {"DMR talkgroup","DMR 通话组"},
    {"DTCS code","DTCS 编码"},
    {"DTCS polarity","DTCS 极性"},
    {"Decoded frames","已解码帧数"},
    {"Delete memory","删除信道"},
    {"Dial speed","主旋钮速度"},
    {"Digital RX alert","数字接收提示音"},
    {"Dim after","空闲后调暗"},
    {"Dim brightness","调暗亮度"},
    {"Disconnect","断开连接"},
    {"Display range","显示范围"},
    {"Dot / dash ratio","点划比"},
    {"Duplex","双工"},
    {"FM / repeater / memories","FM 中继与存储"},
    {"FM squelch","FM 静噪"},
    {"FM tone","FM 亚音"},
    {"FM tone mode","FM 亚音模式"},
    {"Filter","滤波器"},
    {"Firmware","固件"},
    {"Fixed latitude","固定纬度"},
    {"Fixed level","独立音量"},
    {"Fixed longitude","固定经度"},
    {"Frame rate","频谱刷新率"},
    {"Frequency","频率"},
    {"Frequency entry","频率输入"},
    {"Frequency markers","频点标记"},
    {"GPS receiver","GPS 接收机"},
    {"GPS screen","GPS 信息"},
    {"Headset","蓝牙耳机"},
    {"History line","历史曲线"},
    {"Home screen","主屏样式"},
    {"IF-DSP running","接收处理器"},
    {"Keep settings","保存设置"},
    {"Key sound","按键音"},
    {"Keyer mode","电键模式"},
    {"LO (kHz)","本振 (kHz)"},
    {"LO error (Hz)","本振误差 (Hz)"},
    {"Language","界面语言"},
    {"Layout errors","布局错误"},
    {"Layout meter style","自定义布局表样式"},
    {"Level (%)","音量 (%)"},
    {"Load MEMORY.CSV","导入 MEMORY.CSV"},
    {"Locator in use","当前网格"},
    {"MULTI step","MULTI 步进"},
    {"Manual override","手动模式优先"},
    {"Map","地图"},
    {"Memories","存储信道"},
    {"Message text","消息内容"},
    {"Message to","收件人"},
    {"Meter pair","收发仪表组合"},
    {"Meter shown","显示仪表"},
    {"Mic AM","话筒增益 AM"},
    {"Mic BT AM","蓝牙话筒增益 AM"},
    {"Mic BT FM","蓝牙话筒增益 FM"},
    {"Mic BT SSB","蓝牙话筒增益 SSB"},
    {"Mic FM","话筒增益 FM"},
    {"Mic SSB","话筒增益 SSB"},
    {"Mic UP/DN speed","手咪 UP/DN 速度"},
    {"Mic gain (dB)","话筒增益 (dB)"},
    {"Mic key A","手咪 A 键"},
    {"Mic key B","手咪 B 键"},
    {"Mic noise gate","话筒噪声门"},
    {"Mode","模式"},
    {"Motion / level screen","水平仪"},
    {"Movement","表针响应"},
    {"Mute + zero AF at start","开机音量归零并静音"},
    {"Muted at start","开机静音"},
    {"My call","本台呼号"},
    {"My call-SSID","本台呼号和 SSID"},
    {"My locator","本台网格"},
    {"NB","脉冲抑制 NB"},
    {"NR","降噪 NR"},
    {"NTP server","NTP 服务器"},
    {"NTP: sync now","NTP 立即同步"},
    {"NXDN radio ID","NXDN 本机 ID"},
    {"NXDN talkgroup","NXDN 通话组"},
    {"Name","名称"},
    {"Name for Store","存储名称"},
    {"Offset 144 MHz (kHz)","144 MHz 频差 (kHz)"},
    {"Offset 430 MHz (kHz)","430 MHz 频差 (kHz)"},
    {"Offset 50 / 70 MHz (kHz)","50 / 70 MHz 频差 (kHz)"},
    {"Offset HF (kHz)","HF 频差 (kHz)"},
    {"Offset now (kHz)","当前频差 (kHz)"},
    {"Operating region","所在地区"},
    {"P.AMP","前置放大 P.AMP"},
    {"P25 radio ID","P25 本机 ID"},
    {"P25 talkgroup","P25 通话组"},
    {"PBT SHIFT","PBT 偏移"},
    {"PBT WIDTH","PBT 带宽"},
    {"PMR446 TX","PMR446 发射"},
    {"PTT time-out","PTT 限时"},
    {"Paddle reverse","拨片反向"},
    {"Pairing (120 s)","配对 (120 秒)"},
    {"Password","密码"},
    {"Path","路径"},
    {"Peak needle (METER)","峰值指针"},
    {"Pitch (Hz)","音调 (Hz)"},
    {"Po bench correction","Po 表校正"},
    {"Po peak (PEP)","峰值功率 PEP"},
    {"Position","位置"},
    {"Power limit (mW)","功率上限 (mW)"},
    {"Practice (side tone)","练习 (侧音)"},
    {"Profile","配置"},
    {"Profile screen","配置页面"},
    {"QUICK","快捷设置"},
    {"Quick split","快速异频"},
    {"REF offset","参考电平"},
    {"RF GAIN","射频增益"},
    {"RF power","射频功率"},
    {"RIT","接收微调 RIT"},
    {"RIT / dTX shift","RIT / dTX 偏移"},
    {"RTC time zone","原厂时钟时区"},
    {"RX EQ (speaker)","接收均衡 (扬声器)"},
    {"RX audio gain","接收增益"},
    {"RX high 2.5 kHz","接收高频 2.5 kHz"},
    {"RX low 200 Hz","接收低频 200 Hz"},
    {"RX mid 1 kHz","接收中频 1 kHz"},
    {"Radio IF (kHz)","中频 (kHz)"},
    {"Recall memory","调出存储"},
    {"Receiver","接收机"},
    {"Receiver > FM / repeater","FM 中继与存储"},
    {"Record","录音"},
    {"Record TX","录制发射音频"},
    {"Recorder","录音机"},
    {"Recorder > Recordings","录音列表"},
    {"Recordings","录音列表"},
    {"Reload layouts","重载布局"},
    {"Restore ICOM","恢复原厂"},
    {"Reverse (RX on input)","倒频 (接收上行)"},
    {"S-meter dBm","S 表显示 dBm"},
    {"S-meter style","S 表样式"},
    {"S-meter table","S 表校准"},
    {"SEND input","SEND 输入"},
    {"SEND output","SEND 输出"},
    {"SPLIT","异频 SPLIT"},
    {"SPLIT offset","异频偏移"},
    {"SQUELCH","静噪"},
    {"Save MEMORY.CSV","导出 MEMORY.CSV"},
    {"Scope","频谱显示"},
    {"Scope background","频谱底图"},
    {"Scope brightness","底图亮度"},
    {"Scope image","底图选择"},
    {"Scope reload","重新读取"},
    {"Scope status","读取状态"},
    {"Search","搜索"},
    {"Search networks","搜索网络"},
    {"Security","安全类型"},
    {"Send message","发送消息"},
    {"Side tone by","侧音来源"},
    {"Source","时间源"},
    {"Span","频谱宽度"},
    {"Speed (2D)","2D 瀑布速度"},
    {"Speed (3D)","3D 瀑布速度"},
    {"Speed (wpm)","速度 (wpm)"},
    {"Split files","分段录音"},
    {"Start with the receiver","随接收机启动"},
    {"Status","状态"},
    {"Stop playback","停止播放"},
    {"Store to memory","存入信道"},
    {"Symbol","图标"},
    {"System update","系统更新"},
    {"TCP port","TCP 端口"},
    {"TX EQ (mic)","发射均衡 (话筒)"},
    {"TX bandwidth","发射带宽"},
    {"TX delay (ms)","发射延时 (ms)"},
    {"TX delay 144 MHz","发射延时 144 MHz"},
    {"TX delay 430 MHz","发射延时 430 MHz"},
    {"TX delay 50 MHz","发射延时 50 MHz"},
    {"TX delay HF","发射延时 HF"},
    {"TX enable","允许发射"},
    {"TX high 2 kHz","发射高频 2 kHz"},
    {"TX low 200 Hz","发射低频 200 Hz"},
    {"TX mid 1 kHz","发射中频 1 kHz"},
    {"TX time-out","发射限时"},
    {"Theme color","主题色"},
    {"Time now","当前时间 (UTC)"},
    {"Time zone","时区"},
    {"Tone scan","亚音扫描"},
    {"Tone volume","提示音量"},
    {"Trace smoothing","曲线平滑"},
    {"Transmit","发射"},
    {"Transmit at","发射频率"},
    {"Transverter RF (kHz)","射频 (kHz)"},
    {"Tuning step","调谐步进"},
    {"Turn off after dim","调暗后熄屏"},
    {"USB debugging","USB 调试"},
    {"VFO A <-> B","交换 VFO A / B"},
    {"VOLUME","音量"},
    {"Voice TX path","直通格式"},
    {"Voice callsign","本机呼号"},
    {"Voice mode","语音模式"},
    {"Voice status","语音状态"},
    {"Waterfall","频谱样式"},
    {"Weight","加权"},
    {"YSF DG-ID","YSF DG-ID"},
    {"above","以上"},
    {"dTX","发射微调 dTX"},
    {"e-CzasPL: sync now","e-CzasPL 立即同步"},
};
static const struct sub_word sub_vals[]={
    {"(My call of Spots)","使用上报呼号"},
    {"(module's own)","模块默认名称"},
    {"(none)","无"},
    {"(none, direct)","无 (直通)"},
    {"(not set)","未设置"},
    {"(the channel's own)","信道原名"},
    {"- (practice off)","练习已关闭"},
    {"/- house","/- 房屋"},
    {"/< motorcycle","/< 摩托车"},
    {"/> car","/> 汽车"},
    {"/Y yacht","/Y 游艇"},
    {"/[ jogger","/[ 跑步"},
    {"/_ weather","/_ 气象"},
    {"/b bike","/b 自行车"},
    {"/k truck","/k 卡车"},
    {"/v van","/v 厢式车"},
    {"0.5 /s lines","0.5 行/秒"},
    {"1 /s lines","1 行/秒"},
    {"1/16 a frame","每帧 1/16"},
    {"1/2 a frame","每帧 1/2"},
    {"1/4 a frame","每帧 1/4"},
    {"1/8 a frame","每帧 1/8"},
    {"10 /s lines","10 行/秒"},
    {"128 lines","128 行"},
    {"192 lines","192 行"},
    {"2 /s lines","2 行/秒"},
    {"20 /s lines","20 行/秒"},
    {"32 lines","32 行"},
    {"48 lines","48 行"},
    {"5 /s lines","5 行/秒"},
    {"64 lines","64 行"},
    {"96 lines","96 行"},
    {"AMBER","琥珀"},
    {"ANALOG","模拟表"},
    {"Amber gold","琥珀黄"},
    {"Analog needle","模拟指针"},
    {"Auto (10x step)","自动 (10 倍步进)"},
    {"Auto (best)","自动择优"},
    {"BAR","条形"},
    {"Band down","下一波段"},
    {"Band up","上一波段"},
    {"Blue","蓝色"},
    {"Classic amber","经典琥珀"},
    {"Coral","珊瑚"},
    {"DCF77 only","仅 DCF77"},
    {"DISABLED (TX enable off)","已禁用 (允许发射已关闭)"},
    {"DUAL","双频"},
    {"DUP+ (TX above)","DUP+ (发射频率高)"},
    {"DUP- (TX below)","DUP- (发射频率低)"},
    {"Day","日间"},
    {"FAST","快"},
    {"Fast","快"},
    {"Filter","滤波器"},
    {"GPS (MENU > Time > GPS on)","GPS (菜单 > 时间 > 开启 GPS)"},
    {"GPS only","仅 GPS"},
    {"IARU R1 (Europe, Africa)","IARU R1 (欧洲和非洲)"},
    {"IARU R1, docs/SMETER_CAL.md (read only)","IARU R1  docs/SMETER_CAL.md (只读)"},
    {"IARU R2 (Americas)","IARU R2 (美洲)"},
    {"IARU R3 (Asia, Pacific)","IARU R3 (亚太地区)"},
    {"IF-DSP side tone","IF-DSP 侧音"},
    {"Ice silver","冰银"},
    {"Indigo","靛蓝"},
    {"Japan","日本"},
    {"Lime","草绿"},
    {"MAIN","主屏"},
    {"METER","仪表"},
    {"MID","中"},
    {"MUTE","静音"},
    {"Magenta","玫红"},
    {"Mint","浅绿"},
    {"Mode","模式"},
    {"NEEDLE","指针"},
    {"NTP only","仅 NTP"},
    {"Night","夜间"},
    {"OFF","关"},
    {"ON","开"},
    {"ON (TX on the other VFO)","开 (另一 VFO 发射)"},
    {"ON - tap: off","开  点按关闭"},
    {"Off","关"},
    {"Offline only","仅离线可用"},
    {"Orange","橙色"},
    {"POWER off; hold POWER at power-on: boot menu","关机后长按 POWER 进入引导菜单"},
    {"Phosphor","荧光"},
    {"Pink","粉色"},
    {"Purple","紫色"},
    {"RECORDING - tap: stop","录音中  点按停止"},
    {"RTC only","仅 RTC"},
    {"Red","红色"},
    {"S-meter (all modes)","S 表 (所有模式)"},
    {"SLOW","慢"},
    {"Segmented scale","分格刻度"},
    {"Simplex","单工"},
    {"Sky blue","天蓝"},
    {"Slow","慢"},
    {"Teal","青绿"},
    {"Tuning step","调谐步进"},
    {"UNLOCKED (108-137 MHz)","已解锁 (108-137 MHz)"},
    {"UNLOCKED 0.5 W - not legal in EU","已解锁 0.5 W (欧盟禁止)"},
    {"Vd (PA supply)","Vd (功放电压)"},
    {"WLAN off","无线网络关闭"},
    {"Yellow","亮黄"},
    {"\\n node","\\n 节点"},
    {"access point","热点"},
    {"access point mode","热点模式"},
    {"allowed (lease)","允许 (租约)"},
    {"allowed (needs control)","允许 (需控制权)"},
    {"auto","自动"},
    {"auto (GPS)","自动 (GPS)"},
    {"auto (follow line)","自动 (跟随线路)"},
    {"auto: no time yet","自动  未获取时间"},
    {"average","平均"},
    {"beep (no DSP side tone)","提示音 (无 DSP 侧音)"},
    {"blocked (RX only)","禁止 (仅接收)"},
    {"bug","半自动键"},
    {"classic (strength)","经典 (强度)"},
    {"e-CzasPL only","仅 e-CzasPL"},
    {"fixed (below)","固定坐标"},
    {"headset + speaker","耳机和扬声器"},
    {"headset only","仅耳机"},
    {"iambic A","双桨 A"},
    {"iambic B","双桨 B"},
    {"idle: sense","待机检测"},
    {"inverted (I)","反相 (I)"},
    {"level (hold)","电平 (按住)"},
    {"locked","已锁定"},
    {"manual (BCN key)","手动 (BCN 键)"},
    {"mono","单色"},
    {"no SSID set (MENU > WLAN > SSID)","未设置 SSID (菜单 > 无线网络)"},
    {"no WLAN link","无线网络未连接"},
    {"no WLAN link (MENU > WLAN: station)","无线网络未连接 (菜单 > 无线网络)"},
    {"no call (My call)","未设置本台呼号"},
    {"no headsets found","未发现耳机"},
    {"no locator: GPS has no fix","GPS 未定位"},
    {"no networks found","未发现网络"},
    {"noise (FM detector)","噪声 (FM 检波)"},
    {"none","无"},
    {"none: GPS has no fix (mygrid=auto)","未定位 (网格由 GPS 自动获取)"},
    {"normal (N)","正常 (N)"},
    {"not received (MENU > Time > Sync)","未收到信号 (菜单 > 时间 > 同步)"},
    {"nothing playing","未播放"},
    {"off","关"},
    {"off (PTT only)","关 (仅 PTT)"},
    {"off (RX only)","关 (仅接收)"},
    {"off (one file)","关 (单个文件)"},
    {"off (speaker)","关 (扬声器)"},
    {"off - tap: on","关  点按开启"},
    {"on","开"},
    {"on (RX + TX)","开 (接收和发射)"},
    {"one-touch","单按"},
    {"open","不加密"},
    {"peak hold","峰值保持"},
    {"read only","只读"},
    {"receiver off (MENU > Time > GPS)","接收机关闭 (菜单 > 时间 > GPS)"},
    {"receiving - tap: stop","接收中  点按停止"},
    {"scanning - tap: stop","扫描中  点按停止"},
    {"searching ...","正在搜索..."},
    {"searching ... (headset in pairing mode)","正在搜索... 请将耳机置于配对模式"},
    {"simplex (the dial)","单工 (当前频率)"},
    {"smart beaconing (GPS)","智能信标 (GPS)"},
    {"split: the other VFO","异频 (另一 VFO)"},
    {"station","客户端"},
    {"straight","手键"},
    {"tap","点按"},
    {"tap: paired / last headset","连接已配对或上次使用的耳机"},
    {"tap: request now","立即请求"},
    {"tap: search","搜索"},
    {"tap: start","开始"},
    {"tap: start (10 s - 2 min)","启动 (10 秒至 2 分钟)"},
    {"tap: start (2-5 min)","启动 (2 至 5 分钟)"},
    {"tap: start (FM, a signal)","启动 (需 FM 信号)"},
    {"tap: stop","停止"},
    {"the dial (duplex: FM only)","当前频率 (仅 FM 可双工)"},
    {"theme","跟随主题"},
};

static const char *sub_lookup(const struct sub_word *words,int n,const char *s)
{
    int lo=0,hi=n;
    while (lo<hi) {
        int mid=(lo+hi)/2;
        const unsigned char *a=(const unsigned char *)s,*b=(const unsigned char *)words[mid].en;
        while (*a && *a==*b) { a++; b++; }
        if (*a==*b) return words[mid].zh;
        if (*a<*b) hi=mid; else lo=mid+1;
    }
    return s;
}
static const char *bi_sub_label(const char *s)
{
    if (!bi_zh || bi_record_name(s)) return s;
    /* The keyboard's native edit.name includes a group prefix. Use the
     * original item name, including any current mode / microphone suffix. */
    if (ui_cur==SC_KBD && gfx_fb!=gfx_ovl && contains(s," > ")) s=bi_editor_name();
    return sub_lookup(sub_names,COUNT(sub_names),s);
}
static void sub_value(int kind,char *v,int cap)
{
    if (!bi_zh || !kind || !*v) return;
    const char *s;
    /* Translate service messages only within their own read-only row.
     * Keep SSIDs, calls, comments and operator-entered strings literal. */
    if (kind==11 && contains(v," (manual)")) {
        char grid[8];int j=0;
        while (v[j] && v[j]!=' ' && j<6) {grid[j]=v[j];j++;}
        grid[j]=0;
        snprintf_(v,cap,"%s (手动)",grid);
        return;
    }
    if (kind>=8 && kind<=10) {
        if (streq(v,"starting") || streq(v,"module starting")) s="正在启动";
        else if (streq(v,"waits for the receiver")) s="等待接收就绪";
        else if (streq(v,"switching off")) s="正在关闭";
        else if (streq(v,"searching networks")) s="正在搜索网络";
        else if (streq(v,"access point starting")) s="正在开启热点";
        else if (prefix(v,"AP password not set")) s="请设置热点密码";
        else if (prefix(v,"no password set")) s="请设置无线网络密码";
        else if (prefix(v,"WPA2 password shorter")) s="WPA2 密码至少 8 位";
        else if (streq(v,"Bluetooth not ready")) s="蓝牙未就绪";
        else if (streq(v,"no headset")) s="未连接耳机";
        else if (streq(v,"idle")) s="待机";
        else s=0;
        if (s) {snprintf_(v,cap,"%s",s);return;}
        if (kind==8 && (prefix(v,"joined ") || prefix(v,"AP "))) {
            const char *ip=0;
            for (const char *p=v;*p;p++) if (prefix(p,", IP ")) ip=p+5;
            char addr[16];int j=0,ap=v[0]=='A';
            while (ip && j<15 && (ip[j]=='.' || (ip[j]>='0' && ip[j]<='9'))) {
                addr[j]=ip[j];j++;
            }
            addr[j]=0;
            int user=ip && streq(ip+j,", client");
            snprintf_(v,cap,"%s%s  %s",ap?"热点已开启":"已连接",user?"  有客户端":"",addr);
            return;
        }
        if (kind==8 && prefix(v,"joining ")) {snprintf_(v,cap,"正在连接");return;}
        if (kind==8 && prefix(v,"retry in ")) {
            unsigned delay=0;
            for (char *p=v+9;*p>='0' && *p<='9';p++) delay=delay*10+(*p-'0');
            snprintf_(v,cap,"连接失败  %u 秒后重试",delay);return;
        }
        if (kind==9 && contains(v,", link from ")) {snprintf_(v,cap,"数据已连接");return;}
        if (kind==9 && contains(v,", ready, ")) {
            unsigned n=0;
            for (char *p=v;*p;p++) if (prefix(p,", ready, ")) {
                for (char *q=p+9;*q>='0' && *q<='9';q++) n=n*10+(*q-'0');
            }
            snprintf_(v,cap,"已就绪  已配对 %u 台",n);return;
        }
        if (kind==10 && (prefix(v,"linking ") || prefix(v,"pairing ") || prefix(v,"disconnecting "))) {
            s=prefix(v,"pairing ")?"正在配对":prefix(v,"linking ")?"正在连接":"正在断开";
            snprintf_(v,cap,"%s",s);return;
        }
        if (kind==10 && contains(v," connected (")) {
            snprintf_(v,cap,"%s  %s",contains(v,"(HSP)")?"HSP":"HFP",contains(v,"audio on")?"音频已连接":"音频待机");
            return;
        }
    }
    if (kind==6) {
        /* The source selector already has its own row. Announce the active
         * source here, not the unrelated lock preference or internal qNN. */
        if (contains(v,"no time yet")) snprintf_(v,cap,"尚未对时");
        else {
            const char *src=v;
            while (*src && *src!=':') ++src;
            if (*src) {
                char name[20],time[18];int i=0;
                ++src;while (*src==' ') ++src;
                while (*src && *src!=' ' && i<18) name[i++]=*src++;
                name[i]=0;
                while (*src && *src!=',') ++src;
                if (*src) {
                    snprintf_(time,sizeof time,"%s",src+1);
                    snprintf_(v,cap,"%s %s",name,time);
                }
            }
        }
        return;
    }
    if (kind==7) {
        if (prefix(v,"starting")) {snprintf_(v,cap,"正在启动");return;}
        if (prefix(v,"searching, ")) {
            unsigned n=0;
            for (char *p=v+11;*p>='0' && *p<='9';p++) n=n*10+(*p-'0');
            snprintf_(v,cap,"正在搜星  可见 %u 颗",n);return;
        }
        if (prefix(v,"fix ")) {
            const char *p=v+4; char mode[12];int i=0;
            while (*p && *p!=',' && i<10) mode[i++]=*p++;
            mode[i]=0;unsigned n=0;
            if (*p==',') ++p;
            while (*p==' ') ++p;
            while (*p>='0' && *p<='9') n=n*10+(*p++-'0');
            snprintf_(v,cap,"%s 定位  使用 %u 颗",mode,n);return;
        }
        if (prefix(v,"module silent")) {snprintf_(v,cap,"模块未响应  1 分钟后重试");return;}
        if (prefix(v,"no data")) {snprintf_(v,cap,"等待卫星数据");return;}
        if (prefix(v,"receiver off")) {snprintf_(v,cap,"已关闭");return;}
    }
    if (kind==5) {
        extern uint32_t aprs_tx_frames;
        struct aprs_rx_status a;
        aprs_rx_status(&a);
        const char *status=a.on?"接收":prefix(v,"waiting")?"等待 FM":"关";
        snprintf_(v,cap,"%s%s  %u 帧  FCS 错 %u  %u 台  TX %u",
                  status,a.dstar?" D-STAR":"",a.frames,a.crc_bad,(unsigned)aprs_db.nst,aprs_tx_frames);
        return;
    }
    if (kind==4 && prefix(v,"auto: ") && !streq(v,"auto: no time yet")) {
        char text[72]; snprintf_(text,sizeof text,"自动  %s",v+6);
        snprintf_(v,cap,"%s",text);
        return;
    }
    if (kind==2 && streq(v,"open")) s="打开";
    else if (kind==3 && streq(v,"ANALOG")) s="模拟";
    else if (prefix(v,"every ") && contains(v," min")) {
        int min=0;
        for (const char *p=v+6;*p>='0' && *p<='9';p++) min=min*10+*p-'0';
        snprintf_(v,cap,"每 %d 分钟",min);
        return;
    } else s=sub_lookup(sub_vals,COUNT(sub_vals),v);
    if (s!=v) snprintf_(v,cap,"%s",s);
}
static void bi_sub_value(int row,char *v,int cap)
{
    if (bi_zh) sub_value(bi_menu_value_kind(row),v,cap);
}
static void sub_row(int x,int y,int width,int height,int selected,int marker)
{
    gfx_rect(x,y,width,height,selected?BI_SEL:BI_ROW);
    if (marker && selected) gfx_rect(x,y,3,height,ACC);
}
/* popup_draw redirects gfx_fb without changing ui_cur. A popup may thus
 * appear above MAIN, SCOPE or any other view. Never use a frequency font
 * for these bind strings. Keep custom TF layouts on their original path. */
#include "bi_pbt.inc"
static int sub_popup(struct uiw *w)
{
    if (ui_scr[rad_mpop?SC_MPOP:SC_POPUP].sd) return 0;
    if (!rad_mpop && (rad_pop_kind==4 || rad_pop_kind==5)) {
        if (w->type==W_BOX) pbt45_plot(w->x,w->y,w->w,w->h);
        return 1;
    }
    int x=w->x,y=w->y,width=w->w,height=w->h;
    /* SCOPE reserves the second status line through y=141 and its
     * bottom frequency scale from y=252. Three compact rows stay entirely
     * inside MPOP.LAY's transparent overlay and clear the unused fourth. */
    if (rad_mpop && rad_mpop_rows()==3) {
        y+=24;
        if (w->type==W_BOX) height=110;
        if (w->bind==B_MPOP_NAME || w->bind==B_MPOP_VALUE) {
            y-=4*w->barg;
            height=24;
        }
    }
    if (w->type==W_BOX) {
        gfx_rect(x,y,width,height,RULE);
        gfx_rect(x+1,y+1,width-2,height-2,BG);
        return 1;
    }
    if (w->bind==B_MPOP_TITLE) {
        bi_string(x,width,y+17,13,ACC,0,ui_cur==SC_SCOPE?BI("MULTI   频谱","MULTI   SCOPE"):"MULTI");
        bi_string(x,width,y+17,13,DIM,2,BI("按下切换","Push to cycle"));
        return 1;
    }
    char v[56];
    if (w->bind==B_MPOP_NAME || w->bind==B_MPOP_VALUE) {
        int i=w->barg,sel=i==rad_mpop_sel(),left=w->bind==B_MPOP_NAME;
        if (i<0 || i>=rad_mpop_rows()) return 1;
        char label[sizeof v];
        rad_mpop_row(i,label,v,sizeof v);
        sub_value(1,v,sizeof v);
        sub_row(x,y,width,height,sel,left);
        bi_string(x+10,width-20,y+height/2+6,13,left?FG:sel?ACC:DIM,left?0:2,
                  left?bi_sub_label(label[0]?label+2:label):v);
        return 1;
    }
    if (w->bind==B_POP_NAME || w->bind==B_POP_VALUE || w->bind==B_POP_LEVEL) {
        int lvl=ui_bind_text(w->bind,w->barg,v,sizeof v);
        if (w->bind==B_POP_LEVEL) {
            gfx_rect(x,y+6,width,height-12,EDGE);
            if (lvl>0) gfx_rect(x,y+6,width*lvl/1000,height-12,ACC);
        } else {
            int right=w->bind==B_POP_VALUE;
            bi_string(x,width,y+21,13,right?ACC:FG,right?2:0,right?v:bi_sub_label(v));
        }
        return 1;
    }
    return 0;
}
static void sub_choices(struct uiw *w,int full)
{
    int n=rad_menu_count(),base=rad_menu_page*w->rows,kind=bi_menu_value_kind(base);
    uint32_t h=rad_sel+128u*base+65536u*n;
    char values[5][64];
    for (int i=0;i<w->rows && base+i<n;i++) {
        /* rad_menu_item uses shared scratch space for an enum label. */
        snprintf_(values[i],sizeof values[i],"%s",rad_menu_item(base+i));
        sub_value(kind,values[i],sizeof values[i]);
        h=hash(h*2u+rad_menu_cur(base+i),values[i]);
    }
    if (!dirty(w,full,h)) return;
    int rh=w->h/w->rows;
    for (int i=0;i<w->rows;i++) {
        int j=base+i,y=w->y+rh*i,sel=j==rad_sel;
        gfx_rect(w->x,y,w->w,rh,j<n?EDGE:BG);
        if (j>=n) continue;
        sub_row(w->x,y,w->w,rh-1,sel,1);
        if (bi_aprs_choice() || bi_pair_choice()) {
            char *value=values[i];
            while (*value && *value!='|') value++;
            if (*value) {
                *value++=0;
                bi_string(w->x+206,w->w-252,y+(rh+13)/2,13,sel?ACC:DIM,2,value);
            }
        }
        int size=text_width(values[i],13)>w->w-50?11:13;
        bi_string(w->x+13,w->w-50,y+(rh+size)/2,size,sel?ACC:FG,0,values[i]);
        if (bi_color_choice()) {
            uint16_t accent=ui_accent(ui_color_id(j));
            for (int k=0;k<12;k++)
                gfx_rect(w->x+w->w-155+k*8,y+rh/2-4,8,8,aa_mix(accent,BG,k+5));
        }
        if (rad_menu_cur(j)) {
            int x=w->x+w->w-27;
            for (int k=0;k<5;k++) gfx_rect(x+k,y+19+k,3,3,ACC);
            for (int k=0;k<11;k++) gfx_rect(x+4+k,y+23-k,3,3,ACC);
        }
        m_radio_sample();
    }
}
static void sub_edit_key(struct uiw *w,int digits)
{
    int a=w->tap,x=w->x+w->w/2,y=w->y+w->h/2;
    const char *s=a==A_EDIT_CANCEL?BI("取消","Cancel"):a==A_EDIT_OK?BI("确定","OK"):
                  a==A_MENU_PREV?BI("上页","Prev"):a==A_MENU_NEXT?BI("下页","Next"):"";
    surface(w,s,13,a==A_EDIT_OK);
    if (a==A_EDIT_INC || a==A_EDIT_DEC) {
        gfx_rect(x-9,y-1,19,3,FG);
        if (a==A_EDIT_INC) gfx_rect(x-1,y-9,3,19,FG);
    }
    if (a==A_EDIT_LEFT || a==A_EDIT_RIGHT) {
        int dir=a==A_EDIT_LEFT?-1:1;
        for (int i=-9;i<=9;i++) gfx_rect(x-2+(5-(i<0?-i:i))*dir,y+i,4,2,digits?FG:RULE);
    }
}
/* Luminance end stops. The short and long rays distinguish them without
   encoding the dimmed level as a different theme colour. */
static void light_sun(int x,int r)
{
    int y=BL_Y;
    aa_rrect(x-r,y-r,r*2,r*2,r,BG,DIM,BG);
    for (int d=-1;d<=1;d+=2) {
        int k=d>0?r+2:-2*r;
        gfx_rect(x+k,y-1,r-2,2,DIM);
        gfx_rect(x-1,y+k,2,r-2,DIM);
        for (int a=-1;a<=1;a+=2)
            gfx_rect(x+d*(r+1)-1,y+a*(r+1)-1,2,2,DIM);
    }
}
static void light_scale(struct uiw *w,int level,int hi)
{
    char value[12];
    int x=BL_LEFT+(hi>1?((level-1)*BL_RUN+(hi-1)/2)/(hi-1):0);
    gfx_rect(w->x,w->y,w->w,w->h,BG);
    snprintf_(value,sizeof value,"%d",level);
    int left=(480-uf_width(F_BIG,value)-text_width("%",13)-4)/2;
    uf_text(F_BIG,left,78,FG,UF_BLEND,value);
    bi_string(left+uf_width(F_BIG,value)+4,32,78,13,DIM,0,"%");
    light_sun(19,4);
    light_sun(461,5);
    gfx_rect(BL_LEFT,BL_Y-2,BL_RUN,4,aa_mix(DIM,BG,5));
    if (x>BL_LEFT) gfx_rect(BL_LEFT,BL_Y-2,x-BL_LEFT,4,ACC);
    for (int j=0;j<=10;j++)
        gfx_rect(BL_LEFT+(BL_RUN*j+5)/10,BL_Y+13,1,j%5?3:6,EDGE);
    aa_rrect(x-9,BL_Y-9,18,18,9,ACC,-1,BG);
    aa_rrect(x-4,BL_Y-4,8,8,4,FG,-1,ACC);
    bi_string(BL_LEFT,60,154,11,DIM,0,"1%");
    snprintf_(value,sizeof value,"%d%%",hi);
    bi_string(BL_LEFT+BL_RUN-60,60,154,11,DIM,2,value);
}
static void value_track(struct uiw *w,int lo,int hi,int level)
{
    char v[36];
    int range=hi-lo;
    int x=BL_LEFT+((level-lo)*BL_RUN+range/2)/range;
    int zero=lo<0?BL_LEFT+((-lo)*BL_RUN+range/2)/range:BL_LEFT;
    gfx_rect(w->x,w->y,w->w,w->h,BG);
    ui_bind_text(B_EDIT_VALUE,0,v,sizeof v);
    uf_text(F_BIG,(LCD_W-uf_width(F_BIG,v))/2,78,FG,UF_BLEND,v);
    gfx_rect(BL_LEFT,BL_Y-2,BL_RUN,4,aa_mix(DIM,BG,5));
    if (x!=zero) gfx_rect(x<zero?x:zero,BL_Y-2,x>zero?x-zero:zero-x,4,ACC);
    for (int j=0;j<=10;j++)
        gfx_rect(BL_LEFT+(BL_RUN*j+5)/10,BL_Y+13,1,j%5?3:6,EDGE);
    aa_rrect(x-9,BL_Y-9,18,18,9,ACC,-1,BG);
    aa_rrect(x-4,BL_Y-4,8,8,4,FG,-1,ACC);
    int pct=(hi==100 || hi==10) && lo==0;
    snprintf_(v,sizeof v,pct?"%d%%":"%d",lo);
    bi_string(BL_LEFT,60,154,11,DIM,0,v);
    if (lo<0) bi_string(zero-20,40,154,11,DIM,1,"0");
    snprintf_(v,sizeof v,pct?"%s%d%%":"%s%d",lo<0?"+":"",hi);
    bi_string(BL_LEFT+BL_RUN-60,60,154,11,DIM,2,v);
}
static int bi_sub_widget(struct uiw *w,int full)
{
    if (gfx_fb==gfx_ovl) return sub_popup(w);
    if (ui_cur==SC_GROUP && bi_list_layout() && w->type==W_LABEL && w->tap==A_BACK &&
        set_grp>=16 && !bi_update_page()) {
        char s[64]; set_group_text(set_grp,s,sizeof s);
        for (char *p=s;*p;p++) if (*p=='|') { *p=0; break; }
        const char *name=bi_sub_label(s);
        if (dirty(w,full,hash(1,name))) {
            gfx_rect(w->x,w->y,w->w,w->h,BG);
            bi_string(w->x,w->w,17,text_width(name,13)>w->w?11:13,BI_HEADING,0,name);
        }
        return 1;
    }
    if ((ui_cur!=SC_CHOICE && ui_cur!=SC_EDIT) || ui_scr[ui_cur].sd) return 0;
    if (w->type==W_LIST && w->rows==5) { sub_choices(w,full); return 1; }
    if (w->type==W_SEP) {
        if (dirty(w,full,1)) gfx_rect(w->x,w->y,w->w,w->h,RULE);
        return 1;
    }
    int lo,hi,cur,dg=bi_edit_range(&lo,&hi,&cur);
    if (w->type==W_KEY) {
        if (w->w && w->h && dirty(w,full,dg)) sub_edit_key(w,dg);
        return 1;
    }
    if (w->type!=W_LABEL) return 0;
    char buf[96]; const char *s=buf;
    int center=0;
    if (w->bind==B_EDIT_NAME) s=bi_aprs_choice()?BI("APRS 频率","APRS Frequency"):bi_sub_label(bi_editor_name());
    else if (w->bind==B_PAGE) {
        snprintf_(buf,sizeof buf,"%d / %d",rad_menu_page+1,(rad_menu_count()+4)/5);
        center=1;
    } else if (w->bind==B_EDIT_VALUE) {
        if (bi_rail_edit()) {
            int level=bi_rail_value();
            if (dirty(w,full,level+1024*hi)) {
                if (bi_light_edit() || (lo==1 && hi==100)) light_scale(w,level,hi);
                else if (hi>lo && level>=lo && level<=hi) value_track(w,lo,hi,level);
            }
            return 1;
        }
        ui_bind_text(B_EDIT_VALUE,0,buf,sizeof buf);
        sub_value(1,buf,sizeof buf);
        center=1;
    } else if (w->bind==B_EDIT_HELP) {
        if (bi_rail_edit()) s=BI("滑动调节    MULTI 微调","Slide or turn MULTI");
        else if (dg) snprintf_(buf,sizeof buf,BI("第 %d / %d 位     < > 移动     范围 %d - %d","Digit %d / %d     < > move     Range %d - %d"),cur+1,dg,lo,hi);
        else if (streq(bi_editor_name(),"Time zone") || streq(bi_editor_name(),"RTC time zone"))
            s=BI("MULTI 调整    每格 15 分钟","Turn MULTI    15 min per step");
        else if (streq(bi_editor_name(),"CI-V address")) s=BI("范围 01h - DFh","Range 01h - DFh");
        else snprintf_(buf,sizeof buf,BI("MULTI 调整     范围 %d - %d","Turn MULTI     Range %d - %d"),lo,hi);
        center=1;
    } else return 0;
    if (dirty(w,full,hash(1,s))) {
        int value=w->bind==B_EDIT_VALUE;
        gfx_rect(w->x,w->y,w->w,w->h,value?BUTTON:BG);
        int ascii=1;
        for (const char *q=s;*q;q++) if ((unsigned char)*q>=128) ascii=0;
        if (value && ascii && uf_width(F_BIG,s)<w->w-8) {
            uf_text(F_BIG,w->x+(w->w-uf_width(F_BIG,s))/2,w->y+(w->h+uf_cap(F_BIG))/2,FG,UF_BLEND,s);
        } else {
            int fs=ascii && text_width(s,13)>w->w?11:13;
            bi_string(w->x,w->w,w->y+(w->h+fs)/2,fs,
                      value?FG:w->bind==B_EDIT_HELP?DIM:BI_HEADING,center,s);
        }
    }
    return 1;
}
