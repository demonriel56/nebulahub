// NEBULA HUB — Renderer (SDL2 + FreeType)

#include "renderer.h"
#include <cstring>
#include <cmath>
#include <algorithm>
#include <vector>

static std::vector<uint32_t> decodeUtf8(const std::string& text) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < text.size();) {
        unsigned char c = (unsigned char)text[i++];
        if (c < 0x80) {
            out.push_back(c);
        } else if ((c & 0xE0) == 0xC0 && i < text.size()) {
            uint32_t cp = ((uint32_t)(c & 0x1F) << 6) |
                          ((unsigned char)text[i++] & 0x3F);
            out.push_back(cp);
        } else if ((c & 0xF0) == 0xE0 && i + 1 < text.size()) {
            uint32_t cp = ((uint32_t)(c & 0x0F) << 12) |
                          ((uint32_t)((unsigned char)text[i] & 0x3F) << 6) |
                          ((unsigned char)text[i + 1] & 0x3F);
            i += 2;
            out.push_back(cp);
        } else if ((c & 0xF8) == 0xF0 && i + 2 < text.size()) {
            uint32_t cp = ((uint32_t)(c & 0x07) << 18) |
                          ((uint32_t)((unsigned char)text[i] & 0x3F) << 12) |
                          ((uint32_t)((unsigned char)text[i + 1] & 0x3F) << 6) |
                          ((unsigned char)text[i + 2] & 0x3F);
            i += 3;
            out.push_back(cp);
        } else {
            out.push_back(0xFFFD);
        }
    }
    return out;
}

Renderer::Renderer(SDL_Renderer* r) : sdl_(r) {
    if (FT_Init_FreeType(&ftLibrary_) != 0) return;
    FT_New_Face(ftLibrary_, "app0:/assets/fonts/NotoSans-Regular.ttf", 0, &regularFace_);
    FT_New_Face(ftLibrary_, "app0:/assets/fonts/NotoSans-Bold.ttf", 0, &boldFace_);
    if (!boldFace_) boldFace_ = regularFace_;
}

Renderer::~Renderer() {
    for (auto& [k, t] : texCache_) SDL_DestroyTexture(t);
    for (auto& [k, g] : glyphCache_)
        if (g.texture) SDL_DestroyTexture(g.texture);
    if (boldFace_ && boldFace_ != regularFace_) FT_Done_Face(boldFace_);
    if (regularFace_) FT_Done_Face(regularFace_);
    if (ftLibrary_) FT_Done_FreeType(ftLibrary_);
}

const Renderer::Glyph& Renderer::getGlyph(uint32_t codepoint, int size, bool bold) {
    const uint64_t key = ((uint64_t)(size & 0xFFFF) << 33) |
                         ((uint64_t)(bold ? 1 : 0) << 32) |
                         (uint64_t)codepoint;
    auto found = glyphCache_.find(key);
    if (found != glyphCache_.end()) return found->second;

    Glyph glyph;
    FT_Face face = bold ? boldFace_ : regularFace_;
    if (!face || FT_Set_Pixel_Sizes(face, 0, (FT_UInt)std::max(1, size)) != 0 ||
        FT_Load_Char(face, codepoint, FT_LOAD_RENDER) != 0) {
        return glyphCache_.emplace(key, glyph).first->second;
    }

    FT_GlyphSlot slot = face->glyph;
    glyph.advance = (int)(slot->advance.x >> 6);
    glyph.left = slot->bitmap_left;
    glyph.top = slot->bitmap_top;
    glyph.width = (int)slot->bitmap.width;
    glyph.height = (int)slot->bitmap.rows;

    if (glyph.width > 0 && glyph.height > 0) {
        SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
            0, glyph.width, glyph.height, 32, SDL_PIXELFORMAT_RGBA32);
        if (surface) {
            SDL_LockSurface(surface);
            for (int y = 0; y < glyph.height; ++y) {
                Uint32* row = (Uint32*)((Uint8*)surface->pixels + y * surface->pitch);
                const unsigned char* src = slot->bitmap.buffer + y * slot->bitmap.pitch;
                for (int x = 0; x < glyph.width; ++x) {
                    Uint8 alpha = 0;
                    if (slot->bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                        alpha = src[x];
                    } else if (slot->bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
                        alpha = (src[x >> 3] & (0x80 >> (x & 7))) ? 255 : 0;
                    }
                    row[x] = SDL_MapRGBA(surface->format, 255, 255, 255, alpha);
                }
            }
            SDL_UnlockSurface(surface);
            glyph.texture = SDL_CreateTextureFromSurface(sdl_, surface);
            SDL_FreeSurface(surface);
            if (glyph.texture) SDL_SetTextureBlendMode(glyph.texture, SDL_BLENDMODE_BLEND);
        }
    }

    return glyphCache_.emplace(key, glyph).first->second;
}

void Renderer::clear(Color bg) {
    SDL_SetRenderDrawColor(sdl_, bg.r, bg.g, bg.b, bg.a);
    SDL_RenderClear(sdl_);
}

void Renderer::present() { SDL_RenderPresent(sdl_); }

void Renderer::fillRect(int x, int y, int w, int h, Color c, float alpha) {
    SDL_SetRenderDrawBlendMode(sdl_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(sdl_, c.r, c.g, c.b, (uint8_t)(c.a * alpha));
    SDL_Rect r{x, y, w, h};
    SDL_RenderFillRect(sdl_, &r);
}

void Renderer::drawRect(int x, int y, int w, int h, Color c, int thick) {
    SDL_SetRenderDrawColor(sdl_, c.r, c.g, c.b, c.a);
    for (int t = 0; t < thick; ++t) {
        SDL_Rect r{x+t, y+t, w-2*t, h-2*t};
        SDL_RenderDrawRect(sdl_, &r);
    }
}

void Renderer::fillRoundRect(int x, int y, int w, int h, int radius, Color c, float alpha) {
    uint8_t a = (uint8_t)(c.a * alpha);
    SDL_SetRenderDrawBlendMode(sdl_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(sdl_, c.r, c.g, c.b, a);
    SDL_Rect center{x + radius, y, w - 2*radius, h};
    SDL_RenderFillRect(sdl_, &center);
    SDL_Rect left{x, y + radius, radius, h - 2*radius};
    SDL_RenderFillRect(sdl_, &left);
    SDL_Rect right{x + w - radius, y + radius, radius, h - 2*radius};
    SDL_RenderFillRect(sdl_, &right);
    for (int dy = 0; dy < radius; ++dy) {
        for (int dx = 0; dx < radius; ++dx) {
            if (dx*dx + dy*dy <= radius*radius) {
                SDL_RenderDrawPoint(sdl_, x + radius - 1 - dx, y + radius - 1 - dy);
                SDL_RenderDrawPoint(sdl_, x + w - radius + dx, y + radius - 1 - dy);
                SDL_RenderDrawPoint(sdl_, x + radius - 1 - dx, y + h - radius + dy);
                SDL_RenderDrawPoint(sdl_, x + w - radius + dx, y + h - radius + dy);
            }
        }
    }
}

void Renderer::drawLine(int x1, int y1, int x2, int y2, Color c) {
    SDL_SetRenderDrawColor(sdl_, c.r, c.g, c.b, c.a);
    SDL_RenderDrawLine(sdl_, x1, y1, x2, y2);
}

void Renderer::gradientH(int x, int y, int w, int h, Color left, Color right) {
    if (w <= 0 || h <= 0) return;
    for (int i = 0; i < w; ++i) {
        float t = (w == 1) ? 0.f : (float)i / (float)(w - 1);
        Color c {
            (uint8_t)(left.r + t*(right.r - left.r)),
            (uint8_t)(left.g + t*(right.g - left.g)),
            (uint8_t)(left.b + t*(right.b - left.b)),
            (uint8_t)(left.a + t*(right.a - left.a))
        };
        SDL_SetRenderDrawColor(sdl_, c.r, c.g, c.b, c.a);
        SDL_RenderDrawLine(sdl_, x+i, y, x+i, y+h);
    }
}

void Renderer::text(const std::string& str, int x, int y, Color c,
                    int size, bool bold, bool shadow) {
    if (!regularFace_ || size <= 0) return;
    int penX = x;
    const int baseline = y + size;
    for (uint32_t cp : decodeUtf8(str)) {
        const Glyph& glyph = getGlyph(cp, size, bold);
        if (glyph.texture) {
            SDL_Rect dst{penX + glyph.left, baseline - glyph.top,
                         glyph.width, glyph.height};
            if (shadow) {
                SDL_SetTextureColorMod(glyph.texture, 0, 0, 0);
                SDL_SetTextureAlphaMod(glyph.texture, c.a);
                SDL_Rect sh = dst;
                sh.x += 2; sh.y += 2;
                SDL_RenderCopy(sdl_, glyph.texture, nullptr, &sh);
            }
            SDL_SetTextureColorMod(glyph.texture, c.r, c.g, c.b);
            SDL_SetTextureAlphaMod(glyph.texture, c.a);
            SDL_RenderCopy(sdl_, glyph.texture, nullptr, &dst);
        }
        penX += glyph.advance;
    }
}

SDL_Point Renderer::measureText(const std::string& str, int size, bool bold) {
    if (!regularFace_ || size <= 0) {
        return {(int)(str.size() * size * 0.55f), (int)(size * 1.2f)};
    }
    int width = 0;
    for (uint32_t cp : decodeUtf8(str))
        width += getGlyph(cp, size, bold).advance;
    return {width, size};
}

void Renderer::textCentered(const std::string& str, int rx, int ry, int rw, int rh,
                             Color c, int size, bool bold) {
    auto dim = measureText(str, size, bold);
    int x = rx + (rw - dim.x) / 2;
    int y = ry + (rh - dim.y) / 2;
    text(str, x, y, c, size, bold);
}

std::string Renderer::truncate(const std::string& str, int maxWidth, int size, bool bold) {
    if (measureText(str, size, bold).x <= maxWidth) return str;
    std::string s = str;
    while (!s.empty()) {
        // Remove one complete UTF-8 codepoint.
        size_t p = s.size() - 1;
        while (p > 0 && ((unsigned char)s[p] & 0xC0) == 0x80) --p;
        s.erase(p);
        if (measureText(s + "…", size, bold).x <= maxWidth) return s + "…";
    }
    return "…";
}

SDL_Texture* Renderer::loadTexture(const std::string& path) {
    auto it = texCache_.find(path);
    if (it != texCache_.end()) return it->second;
    SDL_Texture* t = IMG_LoadTexture(sdl_, path.c_str());
    if (t) texCache_[path] = t;
    return t;
}

void Renderer::freeTexture(const std::string& path) {
    auto it = texCache_.find(path);
    if (it == texCache_.end()) return;
    SDL_DestroyTexture(it->second);
    texCache_.erase(it);
}

void Renderer::drawTexture(SDL_Texture* tex, int x, int y, int w, int h, float alpha) {
    if (!tex) return;
    SDL_SetTextureAlphaMod(tex, (uint8_t)(255.f * alpha));
    SDL_Rect r{x, y, w, h};
    SDL_RenderCopy(sdl_, tex, nullptr, &r);
}

void Renderer::drawTextureRounded(SDL_Texture* tex, int x, int y, int w, int h,
                                   int radius, float alpha) {
    (void)radius;
    drawTexture(tex, x, y, w, h, alpha);
}

void Renderer::progressBar(int x, int y, int w, int h, float progress,
                            Color bg, Color fg, int radius) {
    fillRoundRect(x, y, w, h, radius, bg);
    int fw = (int)(w * std::max(0.f, std::min(1.f, progress)));
    if (fw > 0) fillRoundRect(x, y, fw, h, radius, fg);
}

void Renderer::scrollBar(int x, int y, int h, float offset, float viewFraction) {
    Color track = fromHex(0x2A2A3AFF);
    Color thumb  = fromHex(COL_ACCENT);
    fillRoundRect(x, y, 6, h, 3, track);
    int th = (int)(h * viewFraction);
    int ty = y + (int)((h - th) * offset);
    fillRoundRect(x, ty, 6, th, 3, thumb);
}
