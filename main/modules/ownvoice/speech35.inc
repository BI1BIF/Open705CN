/* 8 kHz decoded PCM only. Carry DC blocker and gain across pulls. Never
 * filter the microphone, modem input, sidetone or analog RX. */
struct speech35 { int dc,previous,correction,until; unsigned index; };
static struct speech35 speech;
static void speech_reset(void) { memset(&speech,0,sizeof speech); }
static int16_t speech_sample(int x)
{
    /* f_c ~125 Hz. Remove frame steps with a short decaying offset only
       for large discontinuities, not a recurring 20 ms amplitude window. */
    int dx=x-speech.previous;
    if(!(speech.index%160) && speech.index && (dx>5200 || dx< -5200)) {
        speech.correction=dx; speech.until=10;
    }
    speech.previous=x;
    if(speech.until) x-=speech.correction*speech.until--/10;
    speech.dc+=(x*256-speech.dc)/11;
    int v=x-speech.dc/256;
    if(speech.index<32) v=v*(int)speech.index/32;
    ++speech.index;
    int a=v<0?-v:v;
    a*=3;
    if(a>16000) a=16000+(int)((unsigned)(a-16000)*13000u/(unsigned)(13000+a-16000));
    return (int16_t)(v<0?-a:a);
}
