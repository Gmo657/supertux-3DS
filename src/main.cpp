//  SuperTux
//  Copyright (C) 2009 Ingo Ruhnke <grumbel@gmail.com>
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include <SDL.h>

#include <config.h>
#include <memory>

#include "supertux/main.hpp"

static std::unique_ptr<Main> g_main;

#ifdef __3DS__
// libctru déclare aussi un type « Profile », comme SuperTux : on le renomme.
#define Profile CtruProfile
#include <3ds.h>
#undef Profile
#include <cstdio>
#include "port/trace_3ds.hpp"
#include <sys/stat.h>

// La pile par défaut (32 Ko) est bien trop petite pour SuperTux.
u32 __stacksize__ = 1024 * 1024;
// Tailles des deux réserves de mémoire choisies par libctru.
extern "C" u32 __ctru_heap_size;
extern "C" u32 __ctru_linear_heap_size;
extern "C" u32 supertux_memory_shortfall; // voir port/3ds/heaps.c
#endif

int main(int argc, char** argv)
{
#ifdef __3DS__
  osSetSpeedupEnable(true); // processeur rapide de la New 3DS
  mkdir("sdmc:/3ds", 0777);
  mkdir("sdmc:/3ds/supertux2", 0777);
  std::remove("sdmc:/3ds/supertux2/etapes.txt");
  trace_3ds("main");
  char memory[96];
  std::snprintf(memory, sizeof(memory), "mémoire : %lu Mo + %lu Mo graphique (%lu Mo refusés)",
                static_cast<unsigned long>(__ctru_heap_size >> 20),
                static_cast<unsigned long>(__ctru_linear_heap_size >> 20),
                static_cast<unsigned long>(supertux_memory_shortfall));
  trace_3ds(memory);
  const Result romfs = romfsInit(); // données du jeu, incluses dans le .3dsx
  trace_3ds(R_SUCCEEDED(romfs) ? "romfs prêt" : "ÉCHEC romfs");

  // Pas de terminal : les messages vont dans un fichier.
  freopen("sdmc:/3ds/supertux2/log.txt", "w", stdout);
  freopen("sdmc:/3ds/supertux2/log.txt", "a", stderr);
  setvbuf(stdout, nullptr, _IOLBF, 512); // écrit ligne par ligne
  setvbuf(stderr, nullptr, _IONBF, 0);

  static char name[] = "sdmc:/3ds/supertux2.3dsx";
  static char datadir[] = "--datadir", datapath[] = "romfs:/data";
  static char userdir[] = "--userdir", userpath[] = "sdmc:/3ds/supertux2";
  static char* args[7] = {};
  args[0] = argc > 0 ? argv[0] : name;
  args[1] = datadir; args[2] = datapath; args[3] = userdir; args[4] = userpath;
  argv = args;
  argc = 5;

  // Pour les essais : un niveau à ouvrir directement (« /levels/... »).
  static char level[256];
  if (FILE* f = std::fopen("sdmc:/3ds/supertux2/niveau.txt", "r"))
  {
    if (std::fscanf(f, "%255s", level) == 1)
      args[argc++] = level;
    std::fclose(f);
  }
#endif

  g_main = std::make_unique<Main>();

  int ret = g_main->run(argc, argv);

#if !defined(__EMSCRIPTEN__)
  // Manually destroy, as atexit() functions are called before global
  // destructors and thus would make the destruction crash.
  g_main.reset();
#endif

  return ret;
}
