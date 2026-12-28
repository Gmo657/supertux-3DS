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
#endif

int main(int argc, char** argv)
{
#ifdef __3DS__
  osSetSpeedupEnable(true); // processeur rapide de la New 3DS
  mkdir("sdmc:/3ds", 0777);
  mkdir("sdmc:/3ds/supertux2", 0777);
  std::remove("sdmc:/3ds/supertux2/etapes.txt");
  trace_3ds("main");
  const Result romfs = romfsInit(); // données du jeu, incluses dans le .3dsx
  trace_3ds(R_SUCCEEDED(romfs) ? "romfs prêt" : "ÉCHEC romfs");

  // Pas de terminal : les messages vont dans un fichier.
  freopen("sdmc:/3ds/supertux2/log.txt", "w", stdout);
  freopen("sdmc:/3ds/supertux2/log.txt", "a", stderr);
  setvbuf(stdout, nullptr, _IONBF, 0);
  setvbuf(stderr, nullptr, _IONBF, 0);

  char name[] = "sdmc:/3ds/supertux2.3dsx";
  char datadir[] = "--datadir", datapath[] = "romfs:/data";
  char userdir[] = "--userdir", userpath[] = "sdmc:/3ds/supertux2";
  char* args[] = { argc > 0 ? argv[0] : name, datadir, datapath, userdir, userpath, nullptr };
  argv = args;
  argc = 5;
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
