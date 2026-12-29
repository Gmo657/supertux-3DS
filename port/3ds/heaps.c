/* Par défaut libctru limite la mémoire « linéaire » (textures et son) à 32 Mo, ce
   qui ne suffit pas à SuperTux. Quand la console en a assez, on lui en donne 48, et 64 en mode mémoire étendue (version CIA).
   Appelé avant tout le reste (option --wrap de l'éditeur de liens). */
#include <3ds.h>

extern u32 __ctru_linear_heap_size;
void __real___system_allocateHeaps(void);

void __wrap___system_allocateHeaps(void)
{
  Handle limit = 0;
  s64 max = 0, used = 0;
  ResourceLimitType type = RESLIMIT_COMMIT;
  if (R_SUCCEEDED(svcGetResourceLimit(&limit, CUR_PROCESS_HANDLE)))
  {
    svcGetResourceLimitLimitValues(&max, limit, &type, 1);
    svcGetResourceLimitCurrentValues(&used, limit, &type, 1);
    svcCloseHandle(limit);
    if (max - used >= 140 * 1024 * 1024)
      __ctru_linear_heap_size = 64 * 1024 * 1024;
    else if (max - used >= 96 * 1024 * 1024)
      __ctru_linear_heap_size = 48 * 1024 * 1024;
  }
  __real___system_allocateHeaps();
}
