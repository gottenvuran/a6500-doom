// Sound effects for CamDoom: a small software mixer. The camera's Android audio HAL is a null sink,
// so Java (SonyAudio) pulls mixed 48 kHz stereo PCM through nativeMixAudio() and feeds it to Sony's
// com.sony.scalar.media.AudioTrack. Doom SFX lumps are DMX format (8-bit unsigned mono, usually 11025 Hz).
// Music is OPL FM synthesis (i_oplmusic.c + opl/), mixed in here.
#include <pthread.h>
#include <string.h>

#include "doomtype.h"
#include "i_sound.h"
#include "m_misc.h"
#include "w_wad.h"
#include "z_zone.h"
#include "deh_str.h"
#include <jni.h>

// Referenced by the config code when FEATURE_SOUND is on (libsamplerate isn't used here).
int use_libsamplerate = 0;
float libsamplerate_scale = 0.65f;

#define OUT_RATE    48000        // what Sony's AudioTrack accepts
#define MAX_FRAMES  2048
#define NUM_CH      16

typedef struct {
    const uint8_t *data;   // NULL = idle
    uint32_t len;          // samples
    uint32_t pos;          // 16.16 fixed point
    uint32_t step;         // 16.16 fixed point
    int left, right;       // 0..255
} channel_t;

typedef struct {
    const uint8_t *data;
    uint32_t len;
    uint32_t rate;
} sfxdata_t;

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static channel_t s_ch[NUM_CH];
static boolean s_prefix;

void OPL_Cam_Render(int16_t *buffer, unsigned int frames);   // opl/opl_cam.c

// Mixes `frames` stereo frames of all active channels plus OPL music into out (interleaved L/R, 16-bit).
static void mix(int16_t *out, int frames)
{
    static int32_t acc[MAX_FRAMES * 2];
    memset(acc, 0, frames * 2 * sizeof acc[0]);
    pthread_mutex_lock(&s_lock);
    for (int c = 0; c < NUM_CH; c++) {
        channel_t *ch = &s_ch[c];
        if (!ch->data) continue;
        for (int i = 0; i < frames; i++) {
            uint32_t idx = ch->pos >> 16;
            if (idx >= ch->len) { ch->data = NULL; break; }
            int s = ((int)ch->data[idx] - 128) << 8;     // -> signed 16-bit
            acc[2 * i]     += (s * ch->left) >> 8;
            acc[2 * i + 1] += (s * ch->right) >> 8;
            ch->pos += ch->step;
        }
    }
    pthread_mutex_unlock(&s_lock);
    static int16_t music[MAX_FRAMES * 2];
    OPL_Cam_Render(music, frames);
    for (int i = 0; i < frames * 2; i++) {
        int v = acc[i] + music[i];
        out[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
    }
}

// Called from the Java audio thread: fills `out` (16-bit LE stereo) with mixed sound. Returns frames.
JNIEXPORT jint JNICALL Java_dev_camdoom_SonyAudio_nativeMixAudio(JNIEnv *env, jclass cls, jbyteArray out)
{
    static int16_t buf[MAX_FRAMES * 2];
    int frames = (*env)->GetArrayLength(env, out) / 4;
    if (frames > MAX_FRAMES) frames = MAX_FRAMES;
    mix(buf, frames);
    (*env)->SetByteArrayRegion(env, out, 0, frames * 4, (const jbyte *)buf);
    return frames;
}

static boolean Snd_Init(boolean use_sfx_prefix)
{
    s_prefix = use_sfx_prefix;
    pthread_mutex_lock(&s_lock);
    memset(s_ch, 0, sizeof s_ch);
    pthread_mutex_unlock(&s_lock);
    printf("camsound: mixer ready, %d Hz stereo, %d channels\n", OUT_RATE, NUM_CH);
    return true;
}

static void Snd_Shutdown(void)
{
    pthread_mutex_lock(&s_lock);
    memset(s_ch, 0, sizeof s_ch);
    pthread_mutex_unlock(&s_lock);
}

static int Snd_GetSfxLumpNum(sfxinfo_t *sfx)
{
    char name[9];
    if (sfx->link) sfx = sfx->link;
    if (s_prefix) M_snprintf(name, sizeof name, "ds%s", DEH_String(sfx->name));
    else M_StringCopy(name, DEH_String(sfx->name), sizeof name);
    return W_GetNumForName(name);
}

// Decode (once) the DMX lump for this sfx.
static sfxdata_t *loadSfx(sfxinfo_t *sfx)
{
    if (sfx->driver_data) return sfx->driver_data;
    int lump = sfx->lumpnum;
    int lumplen = W_LumpLength(lump);
    const uint8_t *d = W_CacheLumpNum(lump, PU_STATIC);
    if (lumplen < 8 || d[0] != 0x03 || d[1] != 0x00) return NULL;
    uint32_t rate = d[2] | (d[3] << 8);
    uint32_t len = d[4] | (d[5] << 8) | (d[6] << 16) | ((uint32_t)d[7] << 24);
    if (len > (uint32_t)lumplen - 8 || len <= 48) return NULL;
    sfxdata_t *s = Z_Malloc(sizeof *s, PU_STATIC, NULL);
    s->data = d + 8 + 16;      // DMX pads 16 bytes at each end
    s->len = len - 32;
    s->rate = rate ? rate : 11025;
    sfx->driver_data = s;
    return s;
}

static void setParams(channel_t *ch, int vol, int sep)
{
    // vol 0..127, sep 0 (left) .. 254 (right), 128 = centre
    if (sep < 0) sep = 0;
    if (sep > 254) sep = 254;
    ch->left  = ((254 - sep) * vol) / 127;
    ch->right = (sep * vol) / 127;
}

static void Snd_UpdateSoundParams(int c, int vol, int sep)
{
    if (c < 0 || c >= NUM_CH) return;
    pthread_mutex_lock(&s_lock);
    setParams(&s_ch[c], vol, sep);
    pthread_mutex_unlock(&s_lock);
}

static int Snd_StartSound(sfxinfo_t *sfx, int c, int vol, int sep)
{
    if (c < 0 || c >= NUM_CH) return -1;
    sfxdata_t *s = loadSfx(sfx);
    if (!s) return -1;
    pthread_mutex_lock(&s_lock);
    channel_t *ch = &s_ch[c];
    ch->data = s->data;
    ch->len = s->len;
    ch->pos = 0;
    ch->step = (uint32_t)(((uint64_t)s->rate << 16) / OUT_RATE);
    setParams(ch, vol, sep);
    pthread_mutex_unlock(&s_lock);
    return c;
}

static void Snd_StopSound(int c)
{
    if (c < 0 || c >= NUM_CH) return;
    pthread_mutex_lock(&s_lock);
    s_ch[c].data = NULL;
    pthread_mutex_unlock(&s_lock);
}

static boolean Snd_SoundIsPlaying(int c)
{
    if (c < 0 || c >= NUM_CH) return false;
    pthread_mutex_lock(&s_lock);
    boolean playing = s_ch[c].data != NULL;
    pthread_mutex_unlock(&s_lock);
    return playing;
}

static void Snd_Update(void) {}

static void Snd_CacheSounds(sfxinfo_t *sounds, int num) {}

static snddevice_t s_devices[] = { SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS,
                                   SNDDEVICE_WAVEBLASTER, SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32 };

sound_module_t DG_sound_module = {
    s_devices, sizeof s_devices / sizeof s_devices[0],
    Snd_Init, Snd_Shutdown, Snd_GetSfxLumpNum, Snd_Update,
    Snd_UpdateSoundParams, Snd_StartSound, Snd_StopSound, Snd_SoundIsPlaying,
    Snd_CacheSounds,
};

// ---- music: OPL (i_oplmusic.c + opl/), rendered in mix() through OPL_Cam_Render ----
