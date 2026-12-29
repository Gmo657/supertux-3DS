/* Réservation de la mémoire au démarrage, à la place de celle de libctru (option
   --wrap de l'éditeur de liens). libctru réserve tout ce que la limite annonce et
   arrête la console (svcBreak) au moindre refus : c'est ce qui arrivait avec la CIA
   en mode 178 Mo. Ici on vise le maximum, puis on réduit tant que le système refuse.
   La mémoire « linéaire » (textures et son) passe de 32 Mo à 64 Mo ou plus. */
#include <3ds.h>
#include <3ds/allocator/mappable.h>

#define MO (1024u * 1024u)

extern char* fake_heap_start;
extern char* fake_heap_end;
extern u32 __ctru_heap;
extern u32 __ctru_heap_size;
extern u32 __ctru_linear_heap;
extern u32 __ctru_linear_heap_size;

/* Ce qu'il a fallu laisser de côté, en Mo (écrit dans le journal). */
u32 supertux_memory_shortfall = 0;

void __wrap___system_allocateHeaps(void)
{
  Handle limit = 0;
  s64 max = 0, used = 0;
  ResourceLimitType type = RESLIMIT_COMMIT;
  if (R_FAILED(svcGetResourceLimit(&limit, CUR_PROCESS_HANDLE)))
    svcBreak(USERBREAK_PANIC);
  svcGetResourceLimitLimitValues(&max, limit, &type, 1);
  svcGetResourceLimitCurrentValues(&used, limit, &type, 1);
  svcCloseHandle(limit);

  u32 wanted = (u32)(max - used) & ~(MO - 1);
  u32 available = wanted;
  /* Ce que la zone des applications a réellement de libre peut être plus petit. */
  u32 region = osGetMemRegionFree(MEMREGION_APPLICATION) & ~(MO - 1);
  if (region != 0 && region < available)
    available = region;

  u32 linear = available >= 140 * MO ? 64 * MO : available >= 96 * MO ? 48 * MO : 32 * MO;
  /* Le tas normal ne peut pas dépasser sa zone d'adresses (96 Mo) : demander plus
     arrête la console. Le reste va à la mémoire graphique. */
  const u32 heap_max = OS_HEAP_AREA_END - OS_HEAP_AREA_BEGIN;
  if (available > heap_max + linear)
    linear = available - heap_max;
  if (linear > available / 2)
    linear = (available / 2) & ~(MO - 1);
  while (R_FAILED(svcControlMemory(&__ctru_linear_heap, 0, 0, linear,
                                   MEMOP_ALLOC_LINEAR, MEMPERM_READ | MEMPERM_WRITE)))
  {
    if (linear <= 16 * MO)
      svcBreak(USERBREAK_PANIC);
    linear -= 4 * MO;
  }

  u32 heap = available - linear;
  if (heap > heap_max)
    heap = heap_max;
  while (R_FAILED(svcControlMemory(&__ctru_heap, OS_HEAP_AREA_BEGIN, 0, heap,
                                   MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE)))
  {
    if (heap <= 8 * MO)
      svcBreak(USERBREAK_PANIC);
    heap -= MO;
  }

  __ctru_heap_size = heap;
  __ctru_linear_heap_size = linear;
  supertux_memory_shortfall = (wanted - heap - linear) / MO;

  mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
  fake_heap_start = (char*)__ctru_heap;
  fake_heap_end = fake_heap_start + heap;
}
