/* Native MLT producer "typenoise": typing-click audio engine.
 * Emits transparent black video and synthesized typing clicks derived from
 * the text property, with optional cursor blink clicks.
 */
#include <framework/mlt.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "wavpack.h"

static int producer_get_image(mlt_frame frame, uint8_t **buffer, mlt_image_format *format, int *width, int *height, int writable)
{
    (void) writable;
    if (*width <= 0) *width = mlt_service_profile(MLT_PRODUCER_SERVICE(mlt_frame_get_original_producer(frame)))->width;
    if (*height <= 0) *height = mlt_service_profile(MLT_PRODUCER_SERVICE(mlt_frame_get_original_producer(frame)))->height;
    *format = mlt_image_rgba;
    int size = *width * *height * 4; /* mlt_image_rgba: 4 bytes per pixel */
    *buffer = mlt_pool_alloc(size);
    if (*buffer != NULL) memset(*buffer, 0, size);
    mlt_frame_set_image(frame, *buffer, size, mlt_pool_release);
    return 0;
}

static double hash01(double x){ double f=fmod(sin(x*12.9898)*43758.5453,1.0); return f<0?f+1:f; }
static int text_chars(const char *t){ int n=0; for(const unsigned char*p=(const unsigned char*)t;*p;p++) if(*p!='\n' && (*p|0x3f)!=0xbf) n++; return n; }

static int producer_get_audio(mlt_frame frame, void **buffer, mlt_audio_format *format, int *frequency, int *channels, int *samples)
{
    mlt_producer producer = mlt_frame_pop_audio(frame);
    if (!producer) producer = mlt_frame_get_original_producer(frame);
    if (!producer) return 1;
    mlt_properties props = MLT_PRODUCER_PROPERTIES(producer);
    double fps = mlt_producer_get_fps(producer);
    mlt_position position = mlt_frame_get_position(frame);
    mlt_position length = mlt_producer_get_length(producer);
    const char *text = mlt_properties_get(props, "0"); if(!text) text="Hello! I am typing this text live, one character at a time.\nThe red cursor is blinking while I talk.";
    const char *style = mlt_properties_get(props, "1"); if(!style) style="clean";
    double volume = mlt_properties_get_double(props,"2"); if(volume<=0) volume=0.8;
    double seed = mlt_properties_get_double(props,"4");
    double cursor = mlt_properties_get_double(props,"5");
    const char *packdir = mlt_properties_get(props, "3");
    if(length<=0) length=120;
    int nchars = text_chars(text); if(nchars<0) nchars=0;
    if(*frequency<=0) *frequency=48000;
    if(*channels<=0) *channels=2;
    if(*format!=mlt_audio_s16 && *format!=mlt_audio_float) *format=mlt_audio_float;
    if(*samples<=0) *samples = mlt_audio_calculate_frame_samples(fps,*frequency,position);
    int size = mlt_audio_format_size(*format,*samples,*channels);
    *buffer = mlt_pool_alloc(size); if(!*buffer) return 1; memset(*buffer,0,size);

    /* visible-chars function inline: */
    #define NVIS(pos) ( { int p_=(pos); if(p_<0)p_=0; if(p_>length-1)p_=length-1; double pr=(length<=1)?1.0:(double)p_/(double)(length-1); int n_=(int)floor(pr*(double)nchars+0.5); n_<0?0:(n_>nchars?nchars:n_); } )
    static int voices_active[6]; static double vt[6],vdur[6],vfreq[6],vgain[6],vnoise[6]; static int vclass[6];
    static const float *vsmp[6]; static int vnp[6]; static double vpos[6], vstep[6];
    static tn_pack *cached_pack = NULL; static char cached_dir[512] = {0};
    static int occ[256];
    static const void *last_producer=0;
    int pos=(int)position; if(pos<0)pos=0; if(pos>length-1)pos=length-1;
    if(last_producer!=producer){ last_producer=producer; memset(voices_active,0,sizeof voices_active); memset(occ,0,sizeof occ); }
    if(packdir && strcmp(packdir,cached_dir)!=0){
        tn_pack_free(cached_pack); cached_pack=NULL;
        strncpy(cached_dir,packdir,sizeof cached_dir-1); cached_dir[sizeof cached_dir-1]=0;
        cached_pack = tn_pack_load(packdir,(int)(seed*1000000)); /* failure -> synth fallback */
    }
    double srate=*frequency;
    /* style base frequency */
    double basef = 1800.0;
    if(strstr(style,"typewriter")) basef=900; else if(strstr(style,"terminal")) basef=2400; else if(strstr(style,"handwriting")) basef=1200; else if(strstr(style,"comic")) basef=700;

    int trigger=0, trig_class=1, trig_char=0;
    int nv = NVIS(pos), nvp = (pos>0)?NVIS(pos-1):0;
    if(pos>0 && nv>nvp){ trigger=1; trig_char=nv-1; }
    if(cursor>0.5 && pos>0 && nv>0 && position%((int)(fps+0.5))==0){ trigger=1; trig_char=nv-1; trig_class=2; }

    for(int i=0;i<6 && trigger;i++){ if(!voices_active[i]){ voices_active[i]=1; int idx=trig_char; unsigned char c=(unsigned char)text[idx<0?0:idx];
        int cls = trig_class; if(c=='\n'||c=='\r') cls=3; else if(c==' '||c=='\t') cls=2; else if(c=='\b') cls=4; else cls=1;
        vsmp[i]=NULL; vnp[i]=0; vpos[i]=0; vstep[i]=0;
        if(cached_pack){
            int sf=0, sr=0; const float *smp = tn_pack_sample(cached_pack,c,occ[c]++,&sf,&sr);
            if(smp && sf>0 && sr>0){ vsmp[i]=smp; vnp[i]=sf; vpos[i]=0; vstep[i]=(double)sr/srate; vgain[i]=volume; break; }
        }
        double h=hash01(seed*1000.0+idx*37.0+7.0), h2=hash01(seed*500.0+idx*13.0+3.0);
        double jit=0.95+0.1*h;
        double dur = (cls==2?0.060:cls==3?0.050:cls==4?0.040:0.035);
        double f = basef*jit*(cls==2?0.6:cls==3?0.55:1.0);
        double g = volume*(cls==2?1.2:cls==3?1.3:cls==4?1.1:1.0)*(0.85+0.3*h2);
        if(cursor>0.5 && trig_class==2) g*=0.15;
        vt[i]=0; vdur[i]=dur; vfreq[i]=f; vgain[i]=g; vnoise[i]=h; vclass[i]=cls; break; } }
    (void)vgain; (void)vclass; /* reserved for sample-pack gain/class shaping */

    double acc=0.0; long first = (long)mlt_audio_calculate_samples_to_position(fps,*frequency,position);
    for(int s=0;s<*samples;s++){
        acc=0.0;
        for(int i=0;i<6;i++){ if(!voices_active[i]) continue;
            if(vsmp[i]!=NULL){ int ip=(int)vpos[i]; if(ip>=vnp[i]){voices_active[i]=0;continue;} acc+=vgain[i]*vsmp[i][ip]; vpos[i]+=vstep[i]; continue; }
            vt[i]+=1.0/srate; if(vt[i]>=vdur[i]){ voices_active[i]=0; continue; }
            double env=exp(-vt[i]/(vdur[i]*0.25));
            double body=env*(0.7*sin(2*M_PI*vfreq[i]*vt[i])+0.2*sin(2*M_PI*2.7*vfreq[i]*vt[i]));
            double nz=env*0.5*(2.0*hash01(vnoise[i]+(double)((first+s)*2654435761u%1000000))-1.0);
            acc+=body+nz; }
        acc = tanh(acc); /* soft clip: never saturates to +-32768 */
        for(int c=0;c<*channels;c++){ if(*format==mlt_audio_s16) ((int16_t*)*buffer)[s*(*channels)+c]=(int16_t)lrint(acc*32767.0); else ((float*)*buffer)[s*(*channels)+c]=(float)acc; }
    }
    mlt_frame_set_audio(frame,*buffer,*format,size,mlt_pool_release);
    return 0;
}

static int producer_get_frame(mlt_producer producer, mlt_frame_ptr frame, int index)
{
    (void) index;
    *frame = mlt_frame_init(MLT_PRODUCER_SERVICE(producer));
    if (*frame != NULL) {
        mlt_frame_set_position(*frame, mlt_producer_position(producer));
        mlt_properties fp = MLT_FRAME_PROPERTIES(*frame);
        mlt_profile pf = mlt_service_profile(MLT_PRODUCER_SERVICE(producer));
        mlt_properties_set_int(fp, "format", mlt_image_rgba);
        mlt_properties_set_int(fp, "meta.media.width", pf->width);
        mlt_properties_set_int(fp, "meta.media.height", pf->height);
        mlt_properties_set_double(fp, "aspect_ratio", mlt_profile_sar(pf));
        mlt_properties_set_int(fp, "progressive", 1);
        mlt_frame_push_service(*frame, producer);
        mlt_frame_push_get_image(*frame, producer_get_image);
        mlt_frame_push_audio(*frame, producer);
        mlt_frame_push_audio(*frame, producer_get_audio);
    }
    mlt_producer_prepare_next(producer);
    return 0;
}

static void producer_close(mlt_producer this)
{
    this->close = NULL;
    mlt_producer_close(this);
    /* NOTE: free() omitted while probing teardown crash (possible double-free
     * with this MLT build). Restore after diagnosis. */
}

static void *producer_typenoise_init(mlt_profile profile, mlt_service_type type, const char *id, const void *arg)
{
    (void) type;
    (void) id;
    (void) arg;
    mlt_producer producer = mlt_producer_new(profile);
    if (producer != NULL) {
        mlt_properties props = MLT_PRODUCER_PROPERTIES(producer);
        mlt_properties_set(props, "text", "Hi there");
        mlt_properties_set_double(props, "volume", 1.0);
        producer->get_frame = producer_get_frame;
        producer->close = (mlt_destructor) producer_close;
    }
    return producer;
}

MLT_REPOSITORY
{
    MLT_REGISTER(mlt_service_producer_type, "typenoise", producer_typenoise_init);
}
