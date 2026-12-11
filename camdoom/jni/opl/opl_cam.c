// CamDoom OPL driver: a port of Chocolate Doom's opl_sdl.c (GPLv2+, Simon Howard) without SDL.
// The DOSBox DBOPL emulator (fast enough for this Cortex-A5) is advanced from the Sony audio thread through OPL_Cam_Render(),
// which camsound.c calls while mixing; callbacks (music timing) run on that thread too.

#include <pthread.h>
#include <stdint.h>
#include <string.h>

#include "opl.h"
#include "opl_internal.h"
#include "opl_queue.h"
#include "dbopl.h"

typedef struct
{
    unsigned int rate;        // Number of times the timer is advanced per sec.
    unsigned int enabled;     // Non-zero if timer is enabled.
    unsigned int value;       // Last value that was set.
    uint64_t expire_time;     // Calculated time that timer will expire.
} opl_timer_t;

static pthread_mutex_t callback_mutex;         // held while callbacks run (OPL_Lock)
static pthread_mutex_t callback_queue_mutex;
static opl_callback_queue_t *callback_queue;
static uint64_t current_time;                  // us since startup
static int opl_cam_paused;
static uint64_t pause_offset;
static Chip opl_chip;
static int opl_opl3mode;
static int32_t mix_buffer[4096 * 2];
static int register_num = 0;
static int mixing_freq = 48000;
static int initialized;

static opl_timer_t timer1 = { 12500, 0, 0, 0 };
static opl_timer_t timer2 = { 3125, 0, 0, 0 };

static void InitMutex(pthread_mutex_t *m)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(m, &attr);
    pthread_mutexattr_destroy(&attr);
}

// Advance time by `us` microseconds, invoking any callbacks that became due.
static void AdvanceTimeUs(uint64_t us)
{
    opl_callback_t callback;
    void *callback_data;

    pthread_mutex_lock(&callback_queue_mutex);
    current_time += us;
    if (opl_cam_paused)
    {
        pause_offset += us;
    }
    while (!OPL_Queue_IsEmpty(callback_queue)
        && current_time >= OPL_Queue_Peek(callback_queue) + pause_offset)
    {
        if (!OPL_Queue_Pop(callback_queue, &callback, &callback_data))
        {
            break;
        }
        pthread_mutex_unlock(&callback_queue_mutex);
        pthread_mutex_lock(&callback_mutex);
        callback(callback_data);
        pthread_mutex_unlock(&callback_mutex);
        pthread_mutex_lock(&callback_queue_mutex);
    }
    pthread_mutex_unlock(&callback_queue_mutex);
}

// Used by OPL_Delay() during chip detection, before audio is streaming.
void OPL_Cam_AdvanceTime(uint64_t us)
{
    if (initialized)
    {
        AdvanceTimeUs(us);
    }
}

static int16_t Clip16(int32_t v)
{
    return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}

// Generate n stereo frames (n <= 4096) from DBOPL, which is mono in OPL2 mode.
static void GenerateStereo(int16_t *out, unsigned int n)
{
    unsigned int i;

    if (opl_opl3mode)
    {
        Chip__GenerateBlock3(&opl_chip, n, mix_buffer);
        for (i = 0; i < n * 2; ++i)
        {
            out[i] = Clip16(mix_buffer[i]);
        }
    }
    else
    {
        Chip__GenerateBlock2(&opl_chip, n, mix_buffer);
        for (i = 0; i < n; ++i)
        {
            out[i * 2] = out[i * 2 + 1] = Clip16(mix_buffer[i]);
        }
    }
}

// Render `frames` stereo frames of music into buffer (interleaved 16-bit).
void OPL_Cam_Render(int16_t *buffer, unsigned int frames)
{
    unsigned int filled = 0;

    if (!initialized)
    {
        memset(buffer, 0, frames * 4);
        return;
    }
    while (filled < frames)
    {
        uint64_t nsamples;

        pthread_mutex_lock(&callback_queue_mutex);
        if (opl_cam_paused || OPL_Queue_IsEmpty(callback_queue))
        {
            nsamples = frames - filled;
        }
        else
        {
            uint64_t next = OPL_Queue_Peek(callback_queue) + pause_offset;
            nsamples = next > current_time ? next - current_time : 0;
            nsamples = (nsamples * mixing_freq + OPL_SECOND - 1) / OPL_SECOND;
            if (nsamples > frames - filled)
            {
                nsamples = frames - filled;
            }
        }
        pthread_mutex_unlock(&callback_queue_mutex);

        if (nsamples > 0)
        {
            pthread_mutex_lock(&callback_mutex);
            GenerateStereo(buffer + filled * 2, nsamples);
            pthread_mutex_unlock(&callback_mutex);
        }
        filled += nsamples;
        AdvanceTimeUs((nsamples * OPL_SECOND) / mixing_freq
                      + (nsamples == 0 ? 1 : 0));
    }
}

static void OPL_Cam_Shutdown(void)
{
    // Only stop rendering: the audio thread may still be inside OPL_Cam_Render, so the queue and
    // mutexes are kept (they are reused if OPL is initialised again, and freed at process exit).
    if (initialized)
    {
        pthread_mutex_lock(&callback_mutex);
        initialized = 0;
        pthread_mutex_unlock(&callback_mutex);
    }
}

static int OPL_Cam_Init(unsigned int port_base)
{
    mixing_freq = opl_sample_rate;
    opl_cam_paused = 0;
    pause_offset = 0;
    current_time = 0;
    if (callback_queue == NULL)
    {
        callback_queue = OPL_Queue_Create();
        InitMutex(&callback_mutex);
        InitMutex(&callback_queue_mutex);
    }
    OPL_Queue_Clear(callback_queue);
    DBOPL_InitTables();
    Chip__Chip(&opl_chip);
    Chip__Setup(&opl_chip, mixing_freq);
    opl_opl3mode = 0;
    initialized = 1;
    return 1;
}

static unsigned int OPL_Cam_PortRead(opl_port_t port)
{
    unsigned int result = 0;

    if (port == OPL_REGISTER_PORT_OPL3)
    {
        return 0xff;
    }
    if (timer1.enabled && current_time > timer1.expire_time)
    {
        result |= 0x80;   // Either have expired
        result |= 0x40;   // Timer 1 has expired
    }
    if (timer2.enabled && current_time > timer2.expire_time)
    {
        result |= 0x80;   // Either have expired
        result |= 0x20;   // Timer 2 has expired
    }
    return result;
}

static void OPLTimer_CalculateEndTime(opl_timer_t *timer)
{
    if (timer->enabled)
    {
        int tics = 0x100 - timer->value;
        timer->expire_time = current_time + ((uint64_t) tics * OPL_SECOND) / timer->rate;
    }
}

static void WriteRegister(unsigned int reg_num, unsigned int value)
{
    switch (reg_num)
    {
        case OPL_REG_TIMER1:
            timer1.value = value;
            OPLTimer_CalculateEndTime(&timer1);
            break;

        case OPL_REG_TIMER2:
            timer2.value = value;
            OPLTimer_CalculateEndTime(&timer2);
            break;

        case OPL_REG_TIMER_CTRL:
            if (value & 0x80)
            {
                timer1.enabled = 0;
                timer2.enabled = 0;
            }
            else
            {
                if ((value & 0x40) == 0)
                {
                    timer1.enabled = (value & 0x01) != 0;
                    OPLTimer_CalculateEndTime(&timer1);
                }
                if ((value & 0x20) == 0)
                {
                    timer2.enabled = (value & 0x02) != 0;
                    OPLTimer_CalculateEndTime(&timer2);
                }
            }
            break;

        case OPL_REG_NEW:
            opl_opl3mode = value & 0x01;
            // fall through
        default:
            pthread_mutex_lock(&callback_mutex);
            Chip__WriteReg(&opl_chip, reg_num, value);
            pthread_mutex_unlock(&callback_mutex);
            break;
    }
}

static void OPL_Cam_PortWrite(opl_port_t port, unsigned int value)
{
    if (port == OPL_REGISTER_PORT)
    {
        register_num = value;
    }
    else if (port == OPL_REGISTER_PORT_OPL3)
    {
        register_num = value | 0x100;
    }
    else if (port == OPL_DATA_PORT)
    {
        WriteRegister(register_num, value);
    }
}

static void OPL_Cam_SetCallback(uint64_t us, opl_callback_t callback, void *data)
{
    pthread_mutex_lock(&callback_queue_mutex);
    OPL_Queue_Push(callback_queue, callback, data, current_time - pause_offset + us);
    pthread_mutex_unlock(&callback_queue_mutex);
}

static void OPL_Cam_ClearCallbacks(void)
{
    pthread_mutex_lock(&callback_queue_mutex);
    OPL_Queue_Clear(callback_queue);
    pthread_mutex_unlock(&callback_queue_mutex);
}

static void OPL_Cam_Lock(void)
{
    pthread_mutex_lock(&callback_mutex);
}

static void OPL_Cam_Unlock(void)
{
    pthread_mutex_unlock(&callback_mutex);
}

static void OPL_Cam_SetPaused(int paused)
{
    opl_cam_paused = paused;
}

static void OPL_Cam_AdjustCallbacks(float factor)
{
    pthread_mutex_lock(&callback_queue_mutex);
    OPL_Queue_AdjustCallbacks(callback_queue, current_time, factor);
    pthread_mutex_unlock(&callback_queue_mutex);
}

opl_driver_t opl_cam_driver =
{
    "CamDoom",
    OPL_Cam_Init,
    OPL_Cam_Shutdown,
    OPL_Cam_PortRead,
    OPL_Cam_PortWrite,
    OPL_Cam_SetCallback,
    OPL_Cam_ClearCallbacks,
    OPL_Cam_Lock,
    OPL_Cam_Unlock,
    OPL_Cam_SetPaused,
    OPL_Cam_AdjustCallbacks,
};
