//  SuperTux - affichage 3DS par la puce graphique (citro2d)
//  SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#ifdef __3DS__

#include <memory>

#include "video/sdlbase_video_system.hpp"
#include "video/viewport.hpp"

class C2DRenderer;
class NullRenderer;
class TextureManager;

/** Remplace le rendu SDL, trop lent sur 3DS. L'éclairage dynamique est coupé. */
class C2DVideoSystem final : public SDLBaseVideoSystem
{
public:
  C2DVideoSystem();
  ~C2DVideoSystem() override;

  std::string get_name() const override { return "citro2d"; }

  Renderer* get_back_renderer() const override { return nullptr; }
  Renderer& get_renderer() const override;
  Renderer& get_lightmap() const override;

  TexturePtr new_texture(const SDL_Surface& image, const Sampler& sampler) override;

  const Viewport& get_viewport() const override { return m_viewport; }
  void apply_config() override;
  void flip() override;

  void set_vsync(int) override {}
  int get_vsync() const override { return 1; }

  SDLSurfacePtr make_screenshot() override;

private:
  Viewport m_viewport;
  std::unique_ptr<C2DRenderer> m_renderer;
  std::unique_ptr<NullRenderer> m_lightmap;
  std::unique_ptr<TextureManager> m_texture_manager;
};

#endif
