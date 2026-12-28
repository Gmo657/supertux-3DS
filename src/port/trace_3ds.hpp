#pragma once

#ifdef __3DS__
#include <cstdio>

/** Temps total passé à lire et décoder les images, et leur nombre. */
inline unsigned long& trace_3ds_decode_ms() { static unsigned long ms = 0; return ms; }
inline int& trace_3ds_decoded() { static int count = 0; return count; }

/** Note une étape dans sdmc:/3ds/supertux2/etapes.txt. Le fichier est refermé à
    chaque fois : il reste lisible même si la console se fige juste après. */
inline void trace_3ds(const char* etape, unsigned long ms = 0)
{
  if (std::FILE* f = std::fopen("sdmc:/3ds/supertux2/etapes.txt", "a"))
  {
    std::fprintf(f, "%lu ms : %s\n", ms, etape);
    std::fclose(f);
  }
}
#endif
