/* Bouchons provisoires pour la 3DS.
   OpenAL : alcOpenDevice échoue, donc SuperTux coupe le son de lui-même.
   Le reste n'existe que pour l'édition des liens. À remplacer par un vrai son. */
#include <al.h>
#include <alc.h>
#include <errno.h>
#include <spawn.h>

ALCdevice* alcOpenDevice(const ALCchar* n) { (void)n; return NULL; }
ALCboolean alcCloseDevice(ALCdevice* d) { (void)d; return ALC_TRUE; }
ALCcontext* alcCreateContext(ALCdevice* d, const ALCint* a) { (void)d; (void)a; return NULL; }
void alcDestroyContext(ALCcontext* c) { (void)c; }
ALCboolean alcMakeContextCurrent(ALCcontext* c) { (void)c; return ALC_FALSE; }
void alcProcessContext(ALCcontext* c) { (void)c; }
ALCenum alcGetError(ALCdevice* d) { (void)d; return ALC_NO_ERROR; }
const ALCchar* alcGetString(ALCdevice* d, ALCenum p) { (void)d; (void)p; return ""; }

ALenum alGetError(void) { return AL_NO_ERROR; }
const ALchar* alGetString(ALenum p) { (void)p; return ""; }
void alGenBuffers(ALsizei n, ALuint* b) { while (n-- > 0) b[n] = 0; }
void alDeleteBuffers(ALsizei n, const ALuint* b) { (void)n; (void)b; }
void alBufferData(ALuint b, ALenum f, const ALvoid* d, ALsizei s, ALsizei r) { (void)b; (void)f; (void)d; (void)s; (void)r; }
void alGenSources(ALsizei n, ALuint* s) { while (n-- > 0) s[n] = 0; }
void alDeleteSources(ALsizei n, const ALuint* s) { (void)n; (void)s; }
void alGetSourcei(ALuint s, ALenum p, ALint* v) { (void)s; *v = p == AL_SOURCE_STATE ? AL_STOPPED : 0; }
void alSourcei(ALuint s, ALenum p, ALint v) { (void)s; (void)p; (void)v; }
void alSourcef(ALuint s, ALenum p, ALfloat v) { (void)s; (void)p; (void)v; }
void alSource3f(ALuint s, ALenum p, ALfloat x, ALfloat y, ALfloat z) { (void)s; (void)p; (void)x; (void)y; (void)z; }
void alSourcePlay(ALuint s) { (void)s; }
void alSourcePause(ALuint s) { (void)s; }
void alSourceStop(ALuint s) { (void)s; }
void alSourceRewindv(ALsizei n, const ALuint* s) { (void)n; (void)s; }
void alSourceQueueBuffers(ALuint s, ALsizei n, const ALuint* b) { (void)s; (void)n; (void)b; }
void alSourceUnqueueBuffers(ALuint s, ALsizei n, ALuint* b) { (void)s; while (n-- > 0) b[n] = 0; }
void alListener3f(ALenum p, ALfloat x, ALfloat y, ALfloat z) { (void)p; (void)x; (void)y; (void)z; }
void alListenerfv(ALenum p, const ALfloat* v) { (void)p; (void)v; }

/* La 3DS ne peut pas lancer d'autres programmes. */
int posix_spawnp(pid_t* pid, const char* file, const posix_spawn_file_actions_t* actions,
                 const posix_spawnattr_t* attr, char* const argv[], char* const envp[])
{
  (void)pid; (void)file; (void)actions; (void)attr; (void)argv; (void)envp;
  return ENOSYS;
}
