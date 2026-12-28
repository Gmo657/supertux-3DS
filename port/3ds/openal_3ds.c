/* La petite partie d'OpenAL dont SuperTux a besoin, sur la puce son de la 3DS (ndsp).
   Il faut sdmc:/3ds/dspfirm.cdc ; sans lui le jeu reste simplement muet. */
#include <3ds.h>
#include <al.h>
#include <alc.h>
#include <errno.h>
#include <math.h>
#include <spawn.h>
#include <stdbool.h>
#include <string.h>

#define MAX_BUFFERS 512
#define MAX_SOURCES 128
#define MAX_QUEUE 16
#define CHANNELS 24

typedef struct {
  bool used;
  void* data; /* mémoire « linéaire », lisible par la puce son */
  u32 samples;
  int channels, bits, rate;
} Buffer;

typedef struct {
  ndspWaveBuf wave;
  ALuint buffer;
} Item;

typedef struct {
  bool used, looping, relative;
  ALint state;
  int channel; /* -1 : aucun */
  float gain, pitch, reference, x, y, z;
  ALuint buffer; /* tampon fixe, 0 : file d'attente */
  ndspWaveBuf wave;
  Item queue[MAX_QUEUE]; /* anneau : la puce garde des pointeurs sur ces cases */
  int head, count;
} Source;

static Buffer buffers[MAX_BUFFERS];
static Source sources[MAX_SOURCES];
static bool channel_used[CHANNELS];
static float listener[3];
static ALenum last_error = AL_NO_ERROR;

static Buffer* get_buffer(ALuint id)
{
  return id >= 1 && id <= MAX_BUFFERS && buffers[id - 1].used ? &buffers[id - 1] : NULL;
}

static Source* get_source(ALuint id)
{
  if (id >= 1 && id <= MAX_SOURCES && sources[id - 1].used)
    return &sources[id - 1];
  last_error = AL_INVALID_NAME;
  return NULL;
}

static Item* item_at(Source* s, int i) { return &s->queue[(s->head + i) % MAX_QUEUE]; }

/** Volume et position gauche/droite, comme le modèle par défaut d'OpenAL. */
static void apply_mix(Source* s)
{
  if (s->channel < 0) return;
  float dx = s->x, dy = s->y, dz = s->z;
  if (!s->relative) { dx -= listener[0]; dy -= listener[1]; dz -= listener[2]; }
  const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
  float gain = s->gain;
  if (distance > s->reference && s->reference > 0.0f)
    gain *= s->reference / distance;
  if (gain > 1.0f) gain = 1.0f;
  const float pan = distance > 1.0f ? dx / distance : 0.0f;
  float mix[12];
  memset(mix, 0, sizeof(mix));
  mix[0] = gain * (pan > 0.0f ? 1.0f - pan : 1.0f);
  mix[1] = gain * (pan < 0.0f ? 1.0f + pan : 1.0f);
  ndspChnSetMix(s->channel, mix);
}

static void release_channel(Source* s)
{
  if (s->channel < 0) return;
  ndspChnWaveBufClear(s->channel);
  channel_used[s->channel] = false;
  s->channel = -1;
}

static void stop_source(Source* s)
{
  release_channel(s);
  for (int i = 0; i < s->count; ++i)
    item_at(s, i)->wave.status = NDSP_WBUF_DONE;
  s->state = AL_STOPPED;
}

/** La puce a-t-elle fini de jouer cette source ? */
static void refresh(Source* s)
{
  if (s->state != AL_PLAYING) return;
  if (s->buffer)
  {
    if (s->wave.status != NDSP_WBUF_DONE) return;
  }
  else
  {
    for (int i = 0; i < s->count; ++i)
      if (item_at(s, i)->wave.status != NDSP_WBUF_DONE) return;
  }
  release_channel(s);
  s->state = AL_STOPPED;
}

static void fill_wave(ndspWaveBuf* wave, const Buffer* b, bool looping)
{
  memset(wave, 0, sizeof(*wave));
  wave->data_vaddr = b->data;
  wave->nsamples = b->samples;
  wave->looping = looping;
}

static bool start_channel(Source* s, const Buffer* b)
{
  int channel = -1;
  for (int pass = 0; pass < 2 && channel < 0; ++pass)
  {
    if (pass == 1)
      for (int i = 0; i < MAX_SOURCES; ++i)
        if (sources[i].used) refresh(&sources[i]);
    for (int i = 0; i < CHANNELS; ++i)
      if (!channel_used[i]) { channel = i; break; }
  }
  if (channel < 0) return false;

  channel_used[channel] = true;
  s->channel = channel;
  ndspChnReset(channel);
  ndspChnSetInterp(channel, NDSP_INTERP_LINEAR);
  ndspChnSetRate(channel, b->rate * s->pitch);
  ndspChnSetFormat(channel, b->channels == 2 ?
    (b->bits == 16 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_STEREO_PCM8) :
    (b->bits == 16 ? NDSP_FORMAT_MONO_PCM16 : NDSP_FORMAT_MONO_PCM8));
  apply_mix(s);
  return true;
}

/* --- Périphérique --- */

static int device_token, context_token;

ALCdevice* alcOpenDevice(const ALCchar* name)
{
  (void)name;
  if (R_FAILED(ndspInit())) return NULL;
  ndspSetOutputMode(NDSP_OUTPUT_STEREO);
  return (ALCdevice*)&device_token;
}

ALCboolean alcCloseDevice(ALCdevice* d) { if (d) ndspExit(); return ALC_TRUE; }
ALCcontext* alcCreateContext(ALCdevice* d, const ALCint* a) { (void)a; return d ? (ALCcontext*)&context_token : NULL; }
void alcDestroyContext(ALCcontext* c) { (void)c; }
ALCboolean alcMakeContextCurrent(ALCcontext* c) { (void)c; return ALC_TRUE; }
void alcProcessContext(ALCcontext* c) { (void)c; }
ALCenum alcGetError(ALCdevice* d) { (void)d; return ALC_NO_ERROR; }
const ALCchar* alcGetString(ALCdevice* d, ALCenum p) { (void)d; (void)p; return ""; }

ALenum alGetError(void)
{
  const ALenum error = last_error;
  last_error = AL_NO_ERROR;
  return error;
}

const ALchar* alGetString(ALenum p) { return p == AL_OUT_OF_MEMORY ? "out of memory" : "3DS ndsp"; }

/* --- Tampons --- */

void alGenBuffers(ALsizei n, ALuint* out)
{
  for (int i = 0; n > 0; ++i)
  {
    if (i == MAX_BUFFERS)
    {
      last_error = AL_OUT_OF_MEMORY;
      while (n > 0) out[--n] = 0;
      return;
    }
    if (buffers[i].used) continue;
    memset(&buffers[i], 0, sizeof(Buffer));
    buffers[i].used = true;
    out[--n] = i + 1;
  }
}

/** Arrête les sources qui lisent encore ce tampon avant de le libérer. */
static void detach(ALuint id)
{
  for (int i = 0; i < MAX_SOURCES; ++i)
  {
    Source* s = &sources[i];
    if (!s->used) continue;
    bool uses = s->buffer == id;
    for (int j = 0; j < s->count; ++j)
      uses = uses || item_at(s, j)->buffer == id;
    if (!uses) continue;
    stop_source(s);
    s->buffer = 0;
    s->head = s->count = 0;
  }
}

void alDeleteBuffers(ALsizei n, const ALuint* ids)
{
  for (int i = 0; i < n; ++i)
  {
    Buffer* b = get_buffer(ids[i]);
    if (!b) continue;
    detach(ids[i]);
    if (b->data) linearFree(b->data);
    memset(b, 0, sizeof(Buffer));
  }
}

void alBufferData(ALuint id, ALenum format, const ALvoid* data, ALsizei size, ALsizei rate)
{
  Buffer* b = get_buffer(id);
  if (!b) { last_error = AL_INVALID_NAME; return; }
  b->channels = (format == AL_FORMAT_STEREO8 || format == AL_FORMAT_STEREO16) ? 2 : 1;
  b->bits = (format == AL_FORMAT_MONO16 || format == AL_FORMAT_STEREO16) ? 16 : 8;
  b->rate = rate;
  if (b->data) linearFree(b->data);
  b->samples = 0;
  b->data = linearAlloc(size > 0 ? size : 4);
  if (!b->data) { last_error = AL_OUT_OF_MEMORY; return; }
  if (b->bits == 16)
    memcpy(b->data, data, size);
  else /* WAV : 8 bits non signés ; la puce les veut signés */
    for (ALsizei i = 0; i < size; ++i)
      ((u8*)b->data)[i] = ((const u8*)data)[i] ^ 0x80;
  b->samples = size / (b->channels * b->bits / 8);
  DSP_FlushDataCache(b->data, size);
}

/* --- Sources --- */

void alGenSources(ALsizei n, ALuint* out)
{
  for (int i = 0; n > 0; ++i)
  {
    if (i == MAX_SOURCES)
    {
      last_error = AL_OUT_OF_MEMORY;
      while (n > 0) out[--n] = 0;
      return;
    }
    Source* s = &sources[i];
    if (s->used) continue;
    memset(s, 0, sizeof(*s));
    s->used = true;
    s->state = AL_INITIAL;
    s->channel = -1;
    s->gain = s->pitch = s->reference = 1.0f;
    out[--n] = i + 1;
  }
}

void alDeleteSources(ALsizei n, const ALuint* ids)
{
  for (int i = 0; i < n; ++i)
  {
    Source* s = get_source(ids[i]);
    if (!s) continue;
    stop_source(s);
    s->used = false;
  }
}

void alGetSourcei(ALuint id, ALenum p, ALint* value)
{
  Source* s = get_source(id);
  if (!s) return;
  refresh(s);
  if (p == AL_SOURCE_STATE)
    *value = s->state;
  else if (p == AL_BUFFERS_QUEUED)
    *value = s->count;
  else if (p == AL_BUFFERS_PROCESSED)
  {
    int done = 0;
    while (done < s->count && item_at(s, done)->wave.status == NDSP_WBUF_DONE) ++done;
    *value = done;
  }
  else
    *value = 0;
}

void alSourcei(ALuint id, ALenum p, ALint value)
{
  Source* s = get_source(id);
  if (!s) return;
  if (p == AL_BUFFER)
  {
    stop_source(s);
    s->buffer = value;
    s->head = s->count = 0;
  }
  else if (p == AL_LOOPING)
  {
    s->looping = value != AL_FALSE;
    if (s->buffer) s->wave.looping = s->looping;
  }
  else if (p == AL_SOURCE_RELATIVE)
  {
    s->relative = value != AL_FALSE;
    apply_mix(s);
  }
}

void alSourcef(ALuint id, ALenum p, ALfloat value)
{
  Source* s = get_source(id);
  if (!s) return;
  if (p == AL_GAIN) s->gain = value;
  else if (p == AL_REFERENCE_DISTANCE) s->reference = value;
  else if (p == AL_PITCH)
  {
    s->pitch = value;
    const Buffer* b = get_buffer(s->buffer ? s->buffer : (s->count ? item_at(s, 0)->buffer : 0));
    if (b && s->channel >= 0) ndspChnSetRate(s->channel, b->rate * value);
  }
  apply_mix(s);
}

void alSource3f(ALuint id, ALenum p, ALfloat x, ALfloat y, ALfloat z)
{
  Source* s = get_source(id);
  if (!s || p != AL_POSITION) return;
  s->x = x; s->y = y; s->z = z;
  apply_mix(s);
}

void alSourcePlay(ALuint id)
{
  Source* s = get_source(id);
  if (!s) return;
  if (s->state == AL_PAUSED && s->channel >= 0)
  {
    ndspChnSetPaused(s->channel, false);
    s->state = AL_PLAYING;
    return;
  }
  release_channel(s);
  s->state = AL_STOPPED;

  if (s->buffer)
  {
    const Buffer* b = get_buffer(s->buffer);
    if (!b || !b->samples || !start_channel(s, b)) return;
    fill_wave(&s->wave, b, s->looping);
    ndspChnWaveBufAdd(s->channel, &s->wave);
  }
  else
  {
    if (!s->count) return;
    const Buffer* first = get_buffer(item_at(s, 0)->buffer);
    if (!first || !start_channel(s, first)) return;
    for (int i = 0; i < s->count; ++i)
    {
      Item* item = item_at(s, i);
      const Buffer* b = get_buffer(item->buffer);
      if (!b || !b->samples) { item->wave.status = NDSP_WBUF_DONE; continue; }
      fill_wave(&item->wave, b, false);
      ndspChnWaveBufAdd(s->channel, &item->wave);
    }
  }
  s->state = AL_PLAYING;
}

void alSourcePause(ALuint id)
{
  Source* s = get_source(id);
  if (!s) return;
  refresh(s);
  if (s->state != AL_PLAYING) return;
  ndspChnSetPaused(s->channel, true);
  s->state = AL_PAUSED;
}

void alSourceStop(ALuint id)
{
  Source* s = get_source(id);
  if (s) stop_source(s);
}

void alSourceRewindv(ALsizei n, const ALuint* ids)
{
  for (int i = 0; i < n; ++i) alSourceStop(ids[i]);
}

void alSourceQueueBuffers(ALuint id, ALsizei n, const ALuint* ids)
{
  Source* s = get_source(id);
  if (!s) return;
  for (int i = 0; i < n; ++i)
  {
    const Buffer* b = get_buffer(ids[i]);
    if (!b || s->count == MAX_QUEUE) { last_error = AL_INVALID_OPERATION; return; }
    Item* item = item_at(s, s->count++);
    item->buffer = ids[i];
    fill_wave(&item->wave, b, false);
    if (s->channel >= 0 && b->samples)
      ndspChnWaveBufAdd(s->channel, &item->wave);
  }
}

void alSourceUnqueueBuffers(ALuint id, ALsizei n, ALuint* out)
{
  Source* s = get_source(id);
  if (!s) return;
  for (int i = 0; i < n; ++i)
  {
    if (!s->count || item_at(s, 0)->wave.status != NDSP_WBUF_DONE)
    {
      out[i] = 0;
      last_error = AL_INVALID_VALUE;
      continue;
    }
    out[i] = item_at(s, 0)->buffer;
    s->head = (s->head + 1) % MAX_QUEUE;
    --s->count;
  }
}

/* --- Auditeur --- */

void alListener3f(ALenum p, ALfloat x, ALfloat y, ALfloat z)
{
  if (p != AL_POSITION) return;
  listener[0] = x; listener[1] = y; listener[2] = z;
  for (int i = 0; i < MAX_SOURCES; ++i)
    if (sources[i].used) apply_mix(&sources[i]);
}

void alListenerfv(ALenum p, const ALfloat* v) { (void)p; (void)v; }

/* La 3DS ne peut pas lancer d'autres programmes. */
int posix_spawnp(pid_t* pid, const char* file, const posix_spawn_file_actions_t* actions,
                 const posix_spawnattr_t* attr, char* const argv[], char* const envp[])
{
  (void)pid; (void)file; (void)actions; (void)attr; (void)argv; (void)envp;
  return ENOSYS;
}
