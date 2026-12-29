//  SuperTux - affichage 3DS par la puce graphique (citro2d)
//  SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __3DS__

// libctru déclare aussi un type « Profile », comme SuperTux : on le renomme.
#define Profile CtruProfile
#include <3ds.h>
#include <citro2d.h>
#undef Profile

#include "video/c2d_video_system.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <vector>

#include "math/util.hpp"
#include "port/trace_3ds.hpp"
#include "supertux/game_session.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/level.hpp"
#include "supertux/player_status.hpp"
#include "supertux/savegame.hpp"
#include "supertux/screen_manager.hpp"
#include "supertux/globals.hpp"
#include "util/log.hpp"
#include "video/compositor.hpp"
#include "video/drawing_request.hpp"
#include "video/null/null_renderer.hpp"
#include "video/painter.hpp"
#include "video/renderer.hpp"
#include "video/sdl_surface_ptr.hpp"
#include "video/texture.hpp"
#include "video/surface.hpp"
#include "video/texture_manager.hpp"
#include "video/ttf_surface_manager.hpp"
#include "worldmap/worldmap.hpp"

namespace {

constexpr int MAX_SIZE = 1024; // limite de la puce graphique

/** Textures à libérer une fois que la puce a fini l'image en cours. */
std::vector<C3D_Tex> s_garbage;
int s_failed_textures = 0;
bool s_memory_full = false; // une texture vient d'être refusée
bool s_in_frame = false;
u64 s_upload_ms = 0;

/** À n'appeler que lorsque la puce ne dessine plus avec ces textures. */
void free_garbage()
{
  for (auto& tex : s_garbage)
    C3D_TexDelete(&tex);
  s_garbage.clear();
}

/** Attend la puce graphique, puis libère les textures abandonnées. */
void collect_garbage()
{
  C3D_FrameBegin(0); // ne rend la main qu'une fois le dessin précédent fini
  free_garbage();
  C3D_FrameEnd(0);
}

int next_pow2(int n)
{
  int p = 8;
  while (p < n) p *= 2;
  return p;
}

class C2DTexture final : public Texture
{
public:
  struct Chunk { C3D_Tex tex; int x, y, w, h; };

  C2DTexture(const SDL_Surface& image, const Sampler& sampler) :
    Texture(sampler)
  {
    reload(image);
  }

  ~C2DTexture() override { release(); }

  void reload(const SDL_Surface& image) override
  {
    release();
    const u64 start = osGetTime();
    m_width = image.w;
    m_height = image.h;

    // Conversion ligne par ligne, sans copie entière de l'image (la mémoire est
    // comptée). Les images à palette, elles, doivent être converties d'un bloc.
    SDL_Surface* source = const_cast<SDL_Surface*>(&image);
    SDL_Surface* converted = nullptr;
    if (SDL_ISPIXELFORMAT_INDEXED(image.format->format) || SDL_HasColorKey(source))
    {
      converted = SDL_ConvertSurfaceFormat(source, SDL_PIXELFORMAT_RGBA8888, 0);
      if (!converted)
        throw std::runtime_error(SDL_GetError());
      source = converted;
    }

    SDL_LockSurface(source);
    for (int y = 0; y < m_height; y += MAX_SIZE)
      for (int x = 0; x < m_width; x += MAX_SIZE)
        upload(*source, x, y, std::min(MAX_SIZE, m_width - x), std::min(MAX_SIZE, m_height - y));
    SDL_UnlockSurface(source);
    if (converted)
      SDL_FreeSurface(converted);
    s_upload_ms += osGetTime() - start;
  }

  int get_texture_width() const override { return m_width; }
  int get_texture_height() const override { return m_height; }
  int get_image_width() const override { return m_width * get_scale(); }
  int get_image_height() const override { return m_height * get_scale(); }

  const std::vector<Chunk>& chunks() const { return m_chunks; }

private:
  void release()
  {
    for (const Chunk& chunk : m_chunks)
      s_garbage.push_back(chunk.tex);
    m_chunks.clear();
  }

  /** Copie un morceau dans une texture, au format « en tuiles 8×8 » de la puce. */
  void upload(const SDL_Surface& image, int x0, int y0, int w, int h)
  {
    Chunk chunk;
    chunk.x = x0;
    chunk.y = y0;
    chunk.w = w;
    chunk.h = h;
    const int tw = next_pow2(w);
    const int th = next_pow2(h);

    std::vector<u32> row(w);
    const auto read_row = [&](int y) {
      const u8* pixels = static_cast<const u8*>(image.pixels) + (y0 + y) * image.pitch +
                         x0 * image.format->BytesPerPixel;
      SDL_ConvertPixels(w, 1, image.format->format, pixels, image.pitch,
                        SDL_PIXELFORMAT_RGBA8888, row.data(), w * 4);
    };

    // Format le plus léger qui convient : la mémoire graphique est petite.
    bool opaque = true;
    bool binary = true;
    for (int y = 0; y < h && binary; ++y)
    {
      read_row(y);
      for (const u32 p : row)
      {
        const u32 alpha = p & 0xff;
        opaque = opaque && alpha == 0xff;
        binary = binary && (alpha == 0xff || alpha == 0);
      }
    }
    const GPU_TEXCOLOR format = opaque ? GPU_RGB565 : binary ? GPU_RGBA5551 :
                                w * h > 128 * 128 ? GPU_RGBA4 : GPU_RGBA8;

    bool ok = C3D_TexInit(&chunk.tex, static_cast<u16>(tw), static_cast<u16>(th), format);
    if (!ok && !s_in_frame && !s_garbage.empty())
    {
      // Pendant un chargement, aucune image n'est dessinée : les textures
      // abandonnées s'accumulent. On les libère et on réessaie.
      collect_garbage();
      ok = C3D_TexInit(&chunk.tex, static_cast<u16>(tw), static_cast<u16>(th), format);
    }
    if (!ok)
    {
      s_memory_full = true;
      if (s_failed_textures++ == 0)
      {
        char text[96];
        std::snprintf(text, sizeof(text), "texture %d×%d refusée, %lu Ko libres", tw, th,
                      static_cast<unsigned long>(linearSpaceFree() / 1024));
        trace_3ds(text, SDL_GetTicks());
      }
      return;
    }
    C3D_TexSetFilter(&chunk.tex, GPU_NEAREST, GPU_NEAREST);
    std::memset(chunk.tex.data, 0, chunk.tex.size);

    u32* out32 = static_cast<u32*>(chunk.tex.data);
    u16* out16 = static_cast<u16*>(chunk.tex.data);
    for (int y = 0; y < h; ++y)
    {
      read_row(y);
      for (int x = 0; x < w; ++x)
      {
        const int morton = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) |
                           ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
        const int offset = ((y >> 3) * (tw >> 3) + (x >> 3)) * 64 + morton;
        const u32 p = row[x];
        const u32 r = p >> 24, g = (p >> 16) & 0xff, b = (p >> 8) & 0xff, a = p & 0xff;
        if (format == GPU_RGBA8)
          out32[offset] = p;
        else if (format == GPU_RGB565)
          out16[offset] = static_cast<u16>((r >> 3 << 11) | (g >> 2 << 5) | (b >> 3));
        else if (format == GPU_RGBA5551)
          out16[offset] = static_cast<u16>((r >> 3 << 11) | (g >> 3 << 6) | (b >> 3 << 1) | (a >> 7));
        else
          out16[offset] = static_cast<u16>((r >> 4 << 12) | (g >> 4 << 8) | (b >> 4 << 4) | (a >> 4));
      }
    }
    C3D_TexFlush(&chunk.tex);
    m_chunks.push_back(chunk);
  }

private:
  int m_width = 0;
  int m_height = 0;
  std::vector<Chunk> m_chunks;
};

u32 to_c2d(const Color& color, float alpha = 1.0f)
{
  return C2D_Color32f(color.red, color.green, color.blue, color.alpha * alpha);
}

Color mix(const Color& a, const Color& b, float p)
{
  return Color(a.red + (b.red - a.red) * p, a.green + (b.green - a.green) * p,
               a.blue + (b.blue - a.blue) * p, a.alpha + (b.alpha - a.alpha) * p);
}

/** Cale une coordonnée logique sur un pixel de l'écran (un pour deux). Sans cela,
    des raies apparaissent par moments entre les tuiles quand la caméra bouge. */
float snap(float v)
{
  return std::floor(v * 0.5f + 0.5f) * 2.0f;
}

/** Dessine la zone (sx, sy, sw, sh), en pixels de la texture, dans dst. */
void draw_region(const C2DTexture& texture, float sx, float sy, float sw, float sh,
                 const Rectf& dst, Flip flip, float angle, const C2D_ImageTint& tint,
                 bool snapping = true)
{
  if (sw <= 0.0f || sh <= 0.0f)
    return;

  for (const auto& chunk : texture.chunks())
  {
    const float left = std::max(sx, static_cast<float>(chunk.x));
    const float top = std::max(sy, static_cast<float>(chunk.y));
    const float right = std::min(sx + sw, static_cast<float>(chunk.x + chunk.w));
    const float bottom = std::min(sy + sh, static_cast<float>(chunk.y + chunk.h));
    if (right <= left || bottom <= top)
      continue;

    const float tw = static_cast<float>(chunk.tex.width);
    const float th = static_cast<float>(chunk.tex.height);
    const Tex3DS_SubTexture sub = {
      static_cast<u16>(right - left), static_cast<u16>(bottom - top),
      (left - chunk.x) / tw, 1.0f - (top - chunk.y) / th,
      (right - chunk.x) / tw, 1.0f - (bottom - chunk.y) / th
    };

    float fx = (left - sx) / sw;
    float fy = (top - sy) / sh;
    const float fw = (right - left) / sw;
    const float fh = (bottom - top) / sh;
    const bool hflip = (flip & HORIZONTAL_FLIP) != 0;
    const bool vflip = (flip & VERTICAL_FLIP) != 0;
    if (hflip) fx = 1.0f - fx - fw;
    if (vflip) fy = 1.0f - fy - fh;

    float x1 = dst.get_left() + fx * dst.get_width();
    float y1 = dst.get_top() + fy * dst.get_height();
    float w = fw * dst.get_width();
    float h = fh * dst.get_height();
    if (angle == 0.0f && snapping)
    {
      // Les deux bords sont calés, pour que les voisins restent jointifs.
      w = snap(x1 + w) - snap(x1);
      h = snap(y1 + h) - snap(y1);
      x1 = snap(x1);
      y1 = snap(y1);
    }

    C2D_DrawParams params;
    params.pos.x = x1 + w / 2;
    params.pos.y = y1 + h / 2;
    params.pos.w = hflip ? -w : w;
    params.pos.h = vflip ? -h : h;
    params.center.x = w / 2;
    params.center.y = h / 2;
    params.depth = 0.0f;
    params.angle = angle * 3.14159265f / 180.0f;

    C2D_Image image = { const_cast<C3D_Tex*>(&chunk.tex), &sub };
    C2D_DrawImage(image, &params, &tint);
  }
}

class C2DPainter final : public Painter
{
public:
  C2DPainter(C2DVideoSystem& video) : m_video(video) {}

  /** À appeler au début de chaque image. */
  void reset()
  {
    m_blend = Blend::BLEND;
    m_clip.reset();
  }

  void draw_texture(const DrawingRequest& draw_req) override
  {
    const auto& request = std::get<TextureRequest>(draw_req.request);
    const auto& texture = static_cast<const C2DTexture&>(*request.texture);
    set_blend(draw_req.blend);

    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, to_c2d(request.color, draw_req.alpha), 1.0f);

    const float scale = static_cast<float>(texture.get_scale());
    const float width = static_cast<float>(texture.get_texture_width());
    const float height = static_cast<float>(texture.get_texture_height());
    Vector animate = texture.get_sampler().get_animate() / scale;
    animate *= g_game_time;

    for (size_t i = 0; i < request.srcrects.size(); ++i)
    {
      const Rectf& src = request.srcrects[i];
      const Rectf& dst = request.dstrects[i];
      const float angle = request.angles[i];
      float sx = src.get_left() / scale;
      float sy = src.get_top() / scale;
      const float sw = src.get_width() / scale;
      const float sh = src.get_height() / scale;

      if ((animate.x == 0.0f && animate.y == 0.0f) || draw_req.flip != 0 || angle != 0.0f)
      {
        draw_region(texture, sx, sy, sw, sh, dst, draw_req.flip, angle, tint);
        continue;
      }

      // Texture animée (eau, lave...) : la zone source défile et reboucle.
      sx = static_cast<float>(math::positive_mod(static_cast<int>(sx + animate.x), static_cast<int>(width)));
      sy = static_cast<float>(math::positive_mod(static_cast<int>(sy + animate.y), static_cast<int>(height)));
      const float w1 = std::min(sw, width - sx);
      const float h1 = std::min(sh, height - sy);
      const float xs[2][3] = { { sx, w1, 0.0f }, { 0.0f, sw - w1, w1 } };
      const float ys[2][3] = { { sy, h1, 0.0f }, { 0.0f, sh - h1, h1 } };
      for (const auto& x : xs)
        for (const auto& y : ys)
        {
          if (x[1] <= 0.0f || y[1] <= 0.0f)
            continue;
          const Vector pos(dst.get_left() + x[2] / sw * dst.get_width(),
                           dst.get_top() + y[2] / sh * dst.get_height());
          const Sizef size(x[1] / sw * dst.get_width(), y[1] / sh * dst.get_height());
          draw_region(texture, x[0], y[0], x[1], y[1], Rectf(pos, size), NO_FLIP, 0.0f, tint);
        }
    }
  }

  void draw_gradient(const DrawingRequest& draw_req) override
  {
    const auto& request = std::get<GradientRequest>(draw_req.request);
    const Rectf& region = request.region;
    const GradientDirection direction = request.direction;
    const bool vertical = direction == VERTICAL || direction == VERTICAL_SECTOR;

    Color begin = request.top;
    Color end = request.bottom;
    Rectf rect = region;
    if (direction == HORIZONTAL_SECTOR || direction == VERTICAL_SECTOR)
    {
      const Size size = m_video.get_viewport().get_screen_size();
      const float from = direction == HORIZONTAL_SECTOR ?
        -region.get_left() / region.get_right() : -region.get_top() / region.get_bottom();
      const float to = direction == HORIZONTAL_SECTOR ?
        (-region.get_left() + size.width) / region.get_right() :
        (-region.get_top() + size.height) / region.get_bottom();
      begin = mix(request.top, request.bottom, math::clamp(from, 0.0f, 1.0f));
      end = mix(request.top, request.bottom, math::clamp(to, 0.0f, 1.0f));
    }

    set_blend(draw_req.blend);
    const u32 a = to_c2d(begin);
    const u32 b = to_c2d(end);
    C2D_DrawRectangle(rect.get_left(), rect.get_top(), 0.0f, rect.get_width(), rect.get_height(),
                      a, vertical ? a : b, vertical ? b : a, b);
  }

  void draw_filled_rect(const DrawingRequest& draw_req) override
  {
    const auto& request = std::get<FillRectRequest>(draw_req.request);
    set_blend(Blend::BLEND);
    // Coins arrondis abandonnés.
    C2D_DrawRectSolid(request.rect.get_left(), request.rect.get_top(), 0.0f,
                      request.rect.get_width(), request.rect.get_height(), to_c2d(request.color));
  }

  void draw_inverse_ellipse(const DrawingRequest& draw_req) override
  {
    const auto& request = std::get<InverseEllipseRequest>(draw_req.request);
    const Size screen = m_video.get_viewport().get_screen_size();
    const float x = request.pos.x;
    const float w = request.size.x;
    const float h = request.size.y;
    const float top = request.pos.y - h / 2;
    const u32 color = to_c2d(request.color);
    set_blend(Blend::BLEND);

    const int slices = std::min(static_cast<int>(h), 48);
    for (int i = 0; i < slices; ++i)
    {
      const float p = (i + 0.5f) / slices * 2.0f - 1.0f;
      const float off = std::sqrt(1.0f - p * p) * w / 2;
      const float y = top + i * h / slices;
      const float height = h / slices + 0.5f;
      C2D_DrawRectSolid(0.0f, y, 0.0f, std::max(0.0f, x - off), height, color);
      C2D_DrawRectSolid(x + off, y, 0.0f, std::max(0.0f, screen.width - x - off), height, color);
    }
    C2D_DrawRectSolid(0.0f, 0.0f, 0.0f, screen.width, std::max(0.0f, top), color);
    C2D_DrawRectSolid(0.0f, top + h, 0.0f, screen.width, std::max(0.0f, screen.height - top - h), color);
  }

  void draw_line(const DrawingRequest& draw_req) override
  {
    const auto& request = std::get<LineRequest>(draw_req.request);
    set_blend(Blend::BLEND);
    const u32 color = to_c2d(request.color);
    C2D_DrawLine(request.pos.x, request.pos.y, color,
                 request.dest_pos.x, request.dest_pos.y, color, 2.0f, 0.0f);
  }

  void draw_triangle(const DrawingRequest& draw_req) override
  {
    const auto& request = std::get<TriangleRequest>(draw_req.request);
    set_blend(Blend::BLEND);
    const u32 color = to_c2d(request.color);
    C2D_DrawTriangle(request.pos1.x, request.pos1.y, color, request.pos2.x, request.pos2.y, color,
                     request.pos3.x, request.pos3.y, color, 0.0f);
  }

  void clear(const Color& color) override
  {
    const Size screen = m_video.get_viewport().get_screen_size();
    set_blend(Blend::NONE);
    C2D_DrawRectSolid(0.0f, 0.0f, 0.0f, screen.width, screen.height, to_c2d(color));
  }

  void get_pixel(const DrawingRequest&) const override {}

  void set_clip_rect(const Rect& rect) override
  {
    if (m_clip && m_clip->left == rect.left && m_clip->top == rect.top &&
        m_clip->right == rect.right && m_clip->bottom == rect.bottom)
      return;
    m_clip = rect;

    const Viewport& viewport = m_video.get_viewport();
    const Rect view = viewport.get_rect();
    const Vector scale = viewport.get_scale();
    const int left = std::clamp(view.left + static_cast<int>(rect.left * scale.x), 0, 400);
    const int right = std::clamp(view.left + static_cast<int>(std::ceil(rect.right * scale.x)), left, 400);
    const int top = std::clamp(view.top + static_cast<int>(rect.top * scale.y), 0, 240);
    const int bottom = std::clamp(view.top + static_cast<int>(std::ceil(rect.bottom * scale.y)), top, 240);

    C2D_Flush();
    // L'écran de la 3DS est physiquement tourné d'un quart de tour.
    C3D_SetScissor(GPU_SCISSOR_NORMAL, 240 - bottom, 400 - right, 240 - top, 400 - left);
  }

  void clear_clip_rect() override
  {
    if (!m_clip)
      return;
    m_clip.reset();
    C2D_Flush();
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
  }

private:
  void set_blend(Blend blend)
  {
    if (blend == m_blend)
      return;
    m_blend = blend;

    GPU_BLENDFACTOR src = GPU_SRC_ALPHA;
    GPU_BLENDFACTOR dst = GPU_ONE_MINUS_SRC_ALPHA;
    if (blend == Blend::ADD) dst = GPU_ONE;
    else if (blend == Blend::MOD) { src = GPU_DST_COLOR; dst = GPU_ZERO; }
    else if (blend == Blend::NONE) { src = GPU_ONE; dst = GPU_ZERO; }

    C2D_Flush();
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, src, dst, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
  }

private:
  C2DVideoSystem& m_video;
  Blend m_blend = Blend::BLEND;
  std::optional<Rect> m_clip;
};

/** Écrit sur l'écran du bas, qui n'est plus redessiné ensuite. */
/** Fond bleu de l'écran du bas (320×240). */
void draw_blue_background()
{
  const u32 top = C2D_Color32(24, 70, 150, 255);
  const u32 bottom = C2D_Color32(110, 180, 235, 255);
  C2D_DrawRectangle(0.0f, 0.0f, 0.0f, 320.0f, 240.0f, top, top, bottom, bottom);
}

/** La police de la console, sans laquelle tout texte citro2d plante. */
bool has_system_font()
{
  static const bool loaded = R_SUCCEEDED(fontEnsureMapped());
  return loaded;
}

/** Une ligne centrée, rétrécie si elle dépasse de l'écran du bas. */
void draw_bottom_text(C2D_TextBuf buffer, const char* string, float y, float size)
{
  if (!buffer)
    return;
  C2D_Text text;
  C2D_TextParse(&text, buffer, string);
  C2D_TextOptimize(&text);
  float width = 0.0f;
  C2D_TextGetDimensions(&text, size, size, &width, nullptr);
  if (width > 304.0f)
    size *= 304.0f / width;
  C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, 160.0f, y, 0.0f, size, size,
               C2D_Color32(255, 255, 255, 255));
}

void show_loading_screen()
{
  if (!has_system_font())
    return;
  C3D_RenderTarget* bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
  C2D_TextBuf buffer = C2D_TextBufNew(128);
  C2D_Text text;
  C2D_TextParse(&text, buffer, "SuperTux 3DS\n\nLoading, please wait...");
  C2D_TextOptimize(&text);
  for (int i = 0; i < 2; ++i) // les deux tampons de l'écran
  {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TargetClear(bottom, C2D_Color32(24, 70, 150, 255));
    C2D_SceneBegin(bottom);
    C2D_Prepare();
    C2D_ViewReset();
    draw_blue_background();
    C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, 160.0f, 70.0f, 0.0f, 0.7f, 0.7f,
                 C2D_Color32(255, 255, 255, 255));
    C3D_FrameEnd(0);
  }
  C2D_TextBufDelete(buffer);
  C3D_FrameSync();
  C3D_RenderTargetDelete(bottom);
}

} // namespace

class C2DRenderer final : public Renderer
{
public:
  C2DRenderer(C2DVideoSystem& video) :
    m_video(video),
    m_target(C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT)),
    m_bottom(C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT)),
    m_painter(video)
  {
    if (!m_target)
      throw std::runtime_error("citro2d : écran indisponible");
  }

  ~C2DRenderer() override { if (m_text) C2D_TextBufDelete(m_text); }

  void start_draw() override
  {
    if (!m_logo && TextureManager::current())
      m_logo = TextureManager::current()->get("images/engine/menu/logo_bas.png");
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    s_in_frame = true;
    // L'image précédente est terminée : les vieilles textures peuvent partir.
    free_garbage();

    C2D_TargetClear(m_target, C2D_Color32(0, 0, 0, 255));
    C2D_SceneBegin(m_target);
    C2D_Prepare();
    C2D_SetTintMode(C2D_TintMult);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    m_painter.reset();

    // Le jeu dessine en coordonnées logiques (800×480 par défaut).
    const Viewport& viewport = m_video.get_viewport();
    C2D_ViewReset();
    C2D_ViewTranslate(viewport.get_rect().left, viewport.get_rect().top);
    C2D_ViewScale(viewport.get_scale().x, viewport.get_scale().y);
  }

  void end_draw() override
  {
    C2D_Flush();
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    draw_bottom_screen();
    C2D_Flush();
  }

  Painter& get_painter() override { return m_painter; }
  Rect get_rect() const override { return m_video.get_viewport().get_rect(); }
  Size get_logical_size() const override { return m_video.get_viewport().get_screen_size(); }
  TexturePtr get_texture() const override { return {}; }

private:
  /** Logo, niveau en cours, pièces et images par seconde. */
  void draw_bottom_screen()
  {
    ++m_frames;
    const u64 now = osGetTime();
    if (now - m_since >= 1000)
    {
      m_fps = static_cast<int>(m_frames * 1000 / (now - m_since));
      m_frames = 0;
      m_since = now;
    }

    const ScreenManager* screens = ScreenManager::current();
    Screen* screen = nullptr;
    if (screens && !const_cast<ScreenManager*>(screens)->get_screen_stack().empty())
      screen = const_cast<ScreenManager*>(screens)->get_screen_stack().back().get();

    std::string title;
    std::string coins;
    const Savegame* savegame = nullptr;
    if (auto* session = dynamic_cast<GameSession*>(screen))
    {
      title = session->get_current_level().get_name();
      savegame = &session->get_savegame();
    }
    else if (auto* map = dynamic_cast<worldmap::WorldMap*>(screen))
    {
      title = "World Map";
      savegame = &map->get_savegame();
    }
    if (savegame)
      coins = "Coins: " +
        std::to_string(const_cast<Savegame*>(savegame)->get_player_status().coins);
    const std::string speed = std::to_string(m_fps) + " FPS";

    // L'écran du bas n'est redessiné que s'il change (deux fois : il a deux
    // tampons). Le reste du temps, la console ne fait rien pour lui.
    const std::string content = title + '\n' + coins + '\n' + speed;
    if (content != m_content)
    {
      m_content = content;
      m_redraw = 2;
    }
    if (m_redraw == 0)
      return;
    --m_redraw;

    C2D_TargetClear(m_bottom, C2D_Color32(24, 70, 150, 255));
    C2D_SceneBegin(m_bottom);
    C2D_ViewReset();
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    draw_blue_background();

    if (m_logo)
    {
      C2D_ImageTint tint;
      C2D_PlainImageTint(&tint, C2D_Color32(255, 255, 255, 255), 1.0f);
      draw_region(static_cast<const C2DTexture&>(*m_logo), 0.0f, 0.0f, 200.0f, 120.0f,
                  Rectf(Vector(60.0f, 16.0f), Sizef(200.0f, 120.0f)), NO_FLIP, 0.0f, tint, false);
    }

    if (m_text)
      C2D_TextBufClear(m_text);
    if (!title.empty())
      draw_bottom_text(m_text, title.c_str(), 160.0f, 0.7f);
    if (!coins.empty())
      draw_bottom_text(m_text, coins.c_str(), 186.0f, 0.6f);
    draw_bottom_text(m_text, speed.c_str(), 220.0f, 0.4f);
  }

private:
  TexturePtr m_logo;
  C2D_TextBuf m_text = has_system_font() ? C2D_TextBufNew(256) : nullptr;
  u64 m_since = 0;
  int m_frames = 0;
  int m_fps = 0;
  std::string m_content;
  int m_redraw = 2;
  C2DVideoSystem& m_video;
  C3D_RenderTarget* m_target;
  C3D_RenderTarget* m_bottom;
  C2DPainter m_painter;
};

C2DVideoSystem::C2DVideoSystem() :
  m_viewport(),
  m_renderer(),
  m_lightmap(),
  m_texture_manager()
{
  create_sdl_window(0);

  // SDL a ouvert les écrans en RGBA8 ; citro3d transfère en BGR8.
  gfxSetScreenFormat(GFX_TOP, GSP_BGR8_OES);
  gfxSetDoubleBuffering(GFX_TOP, true);
  gfxSetScreenFormat(GFX_BOTTOM, GSP_BGR8_OES);
  gfxSetDoubleBuffering(GFX_BOTTOM, true);
  if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 4) || !C2D_Init(16384))
    throw std::runtime_error("citro2d : initialisation impossible");

  Compositor::s_render_lighting = false;

  show_loading_screen();
  m_renderer.reset(new C2DRenderer(*this));
  m_lightmap.reset(new NullRenderer);
  apply_config();
  m_texture_manager.reset(new TextureManager);
}

C2DVideoSystem::~C2DVideoSystem()
{
  m_renderer.reset(); // tient une texture
  m_texture_manager.reset();
  free_garbage();
  C2D_Fini();
  C3D_Fini();
}

Renderer& C2DVideoSystem::get_renderer() const { return *m_renderer; }
Renderer& C2DVideoSystem::get_lightmap() const { return *m_lightmap; }

TexturePtr
C2DVideoSystem::new_texture(const SDL_Surface& image, const Sampler& sampler)
{
  return TexturePtr(new C2DTexture(image, sampler));
}

void
C2DVideoSystem::apply_config()
{
  m_viewport = Viewport::from_size(Size(400, 240), Size(400, 240));
}

void
C2DVideoSystem::flip()
{
  C3D_FrameEnd(0);
  s_in_frame = false;

  // Mémoire graphique pleine : on rend les tuiles et les textes en réserve. Ce
  // qui est à l'écran se recharge à l'image suivante.
  static u64 last_cleanup = 0;
  if ((s_memory_full || linearSpaceFree() < 3 * 1024 * 1024) && osGetTime() - last_cleanup > 3000)
  {
    last_cleanup = osGetTime();
    s_memory_full = false;
    Surface::unload_lazy();
    if (TTFSurfaceManager::current())
      TTFSurfaceManager::current()->clear_cache();
    collect_garbage();
    static int cleanups = 0;
    if (++cleanups <= 20)
    {
      char text[96];
      std::snprintf(text, sizeof(text), "mémoire graphique pleine : %lu Ko libres après ménage",
                    static_cast<unsigned long>(linearSpaceFree() / 1024));
      trace_3ds(text, SDL_GetTicks());
    }
  }

  static int frames = 0;
  if (++frames == 1 || frames == 300)
  {
    char text[96];
    std::snprintf(text, sizeof(text), "envoi des textures : %lu ms", static_cast<unsigned long>(s_upload_ms));
    trace_3ds(text, SDL_GetTicks());
    std::snprintf(text, sizeof(text), "décodage des images : %lu ms (%d fichiers)",
                  trace_3ds_decode_ms(), trace_3ds_decoded());
    trace_3ds(text, SDL_GetTicks());
    std::snprintf(text, sizeof(text), "image %d : %lu Ko libres (graphique), %d textures refusées",
                  frames, static_cast<unsigned long>(linearSpaceFree() / 1024), s_failed_textures);
    trace_3ds(text, SDL_GetTicks());
  }
}

SDLSurfacePtr
C2DVideoSystem::make_screenshot()
{
  return {};
}

#endif
