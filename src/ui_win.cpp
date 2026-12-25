// GTA San Andreas 1.0 US overlay: CHud::Draw hook, CSprite2d rectangles and
// CFont text. Text is appended to the game's per-frame glyph buffer without
// resetting it, so the normal DrawFonts call at the end of Render2dStuff
// renders both the stock HUD text and this overlay. All font globals we touch
// are restored afterwards for the remaining HUD code.
#include "ui.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "strings.h"

namespace ui {
namespace {

// ---------------------------------------------------------------------------
// Game functions (addresses verified against GTA SA 1.0 US / HOODLUM exe)
// ---------------------------------------------------------------------------

struct CRect {
    float left;
    float bottom;
    float right;
    float top;
};

typedef void (__cdecl *FnSetScale)(float, float);
typedef void (__cdecl *FnSetColor)(Color);
typedef void (__cdecl *FnSetFontStyle)(short);
typedef void (__cdecl *FnSetOrientation)(int);
typedef void (__cdecl *FnSetFloat)(float);
typedef void (__cdecl *FnSetBackground)(bool, bool);
typedef void (__cdecl *FnSetProportional)(bool);
typedef void (__cdecl *FnSetJustify)(bool);
typedef void (__cdecl *FnSetEdge)(short);
typedef void (__cdecl *FnSetDropShadow)(short);
typedef float (__cdecl *FnGetStringWidth)(const char*, bool, bool);
typedef void (__cdecl *FnPrintString)(float, float, const char*);
typedef void (__cdecl *FnDrawRect)(const CRect*, const Color*);

const uintptr_t kAddrFontState = 0xC71A60;       // 0x48 bytes of CFont globals
const uintptr_t kAddrFontStyleWord = 0xC71ACC;   // buffered-text atlas index
const uintptr_t kAddrHudDraw = 0x58FAE0;

#define UI_FN(type, addr) reinterpret_cast<type>(static_cast<uintptr_t>(addr))
static const FnSetScale GameSetScale = UI_FN(FnSetScale, 0x719380);
static const FnSetColor GameSetColor = UI_FN(FnSetColor, 0x719430);
static const FnSetFontStyle GameSetFontStyle = UI_FN(FnSetFontStyle, 0x719490);
static const FnSetFloat GameSetWrapx = UI_FN(FnSetFloat, 0x7194D0);
static const FnSetFloat GameSetCentreSize = UI_FN(FnSetFloat, 0x7194E0);
static const FnSetFloat GameSetRightJustifyWrap = UI_FN(FnSetFloat, 0x7194F0);
static const FnSetFloat GameSetAlphaFade = UI_FN(FnSetFloat, 0x719500);
static const FnSetColor GameSetDropColor = UI_FN(FnSetColor, 0x719510);
static const FnSetDropShadow GameSetDropShadow = UI_FN(FnSetDropShadow, 0x719570);
static const FnSetEdge GameSetEdge = UI_FN(FnSetEdge, 0x719590);
static const FnSetProportional GameSetProportional = UI_FN(FnSetProportional, 0x7195B0);
static const FnSetBackground GameSetBackground = UI_FN(FnSetBackground, 0x7195C0);
static const FnSetJustify GameSetJustify = UI_FN(FnSetJustify, 0x719600);
static const FnSetOrientation GameSetOrientation = UI_FN(FnSetOrientation, 0x719610);
static const FnGetStringWidth GameGetStringWidth = UI_FN(FnGetStringWidth, 0x71A0E0);
static const FnPrintString GamePrintString = UI_FN(FnPrintString, 0x71A700);
static const FnDrawRect GameDrawRect = UI_FN(FnDrawRect, 0x727B60);
#undef UI_FN

// Reference resolution the stock HUD uses to derive its font aspect ratio.
// (Both CFont and CSprite2d work in real screen pixels.)
constexpr float kRefW = 640.0f;
constexpr float kRefH = 448.0f;

int g_screenW = 1920;
int g_screenH = 1080;

Color Rgba(int r, int g, int b, int a = 255)
{
    Color c;
    c.r = static_cast<uint8_t>(std::max(0, std::min(255, r)));
    c.g = static_cast<uint8_t>(std::max(0, std::min(255, g)));
    c.b = static_cast<uint8_t>(std::max(0, std::min(255, b)));
    c.a = static_cast<uint8_t>(std::max(0, std::min(255, a)));
    return c;
}

float Clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// --- Font state guard ------------------------------------------------------

struct FontGuard {
    uint8_t state[0x48];
    uint16_t styleWord;

    FontGuard()
    {
        std::memcpy(state, reinterpret_cast<const void*>(kAddrFontState), sizeof(state));
        std::memcpy(&styleWord, reinterpret_cast<const void*>(kAddrFontStyleWord), sizeof(styleWord));
    }
    ~FontGuard()
    {
        std::memcpy(reinterpret_cast<void*>(kAddrFontState), state, sizeof(state));
        std::memcpy(reinterpret_cast<void*>(kAddrFontStyleWord), &styleWord, sizeof(styleWord));
    }
};

// --- Primitives ------------------------------------------------------------

void RectPx(float x, float y, float w, float h, Color color)
{
    if (color.a == 0 || w <= 0.0f || h <= 0.0f)
        return;
    // CRect is stored as { left, bottom, right, top } in memory.
    CRect r{ x, y + h, x + w, y };
    GameDrawRect(&r, &color);
}

void RectCentered(float cx, float cy, float w, float h, Color color)
{
    RectPx(cx - w * 0.5f, cy - h * 0.5f, w, h, color);
}

void ApplyFont(float fontPx, int style, Color color, int edge, int shadow)
{
    // CFont renders in real screen pixels. A glyph box is 20 * scaleY pixels
    // tall, so scaleY is chosen to make it fontPx tall. scaleX follows the
    // stock HUD's convention (scaleX = 0.5 * (W/640) / (H/448) * scaleY),
    // which gives normal-looking glyph proportions on 4:3 and widescreen.
    const float scaleY = fontPx / 20.0f;
    const float scaleX = scaleY * 0.5f * (static_cast<float>(g_screenW) / kRefW) /
                         (static_cast<float>(g_screenH) / kRefH);
    GameSetScale(scaleX, scaleY);
    GameSetFontStyle(static_cast<short>(style));
    GameSetColor(color);
    GameSetOrientation(1); // ALIGN_LEFT; alignment is done from measured widths
    GameSetBackground(false, false);
    GameSetProportional(true);
    GameSetJustify(false);
    GameSetWrapx(static_cast<float>(g_screenW));      // pixels, like the stock HUD
    GameSetCentreSize(static_cast<float>(g_screenW));
    GameSetRightJustifyWrap(0.0f);
    GameSetAlphaFade(100.0f);
    GameSetEdge(static_cast<short>(edge));
    GameSetDropColor(Rgba(0, 0, 0, color.a));
    GameSetDropShadow(static_cast<short>(shadow));
}

float WidthOfGameText(const std::string& gameText, float fontPx, int style, int edge)
{
    // CFont::GetStringWidth returns the width in screen pixels.
    ApplyFont(fontPx, style, Rgba(255, 255, 255, 255), edge, 0);
    const float w = GameGetStringWidth(gameText.c_str(), true, false);
    return w > 0.0f ? w : 0.0f;
}

std::string FitText(const std::string& utf8, float maxPx, float fontPx, int style, int edge = 0)
{
    if (utf8.empty() || maxPx <= 0.0f)
        return "";
    const std::string fullGame = str::ToGameText(utf8);
    if (WidthOfGameText(fullGame, fontPx, style, edge) <= maxPx)
        return utf8;

    std::vector<uint32_t> cps;
    str::DecodeUtf8(utf8, cps);
    const std::string ellipsis = "...";
    const float ellipsisW = WidthOfGameText(ellipsis, fontPx, style, edge);
    if (ellipsisW > maxPx || cps.empty())
        return "";
    const float limit = maxPx - ellipsisW;

    size_t lo = 0, hi = cps.size();
    while (lo < hi) {
        size_t mid = lo + (hi - lo + 1) / 2;
        std::string candidate;
        for (size_t i = 0; i < mid; ++i)
            str::AppendUtf8(candidate, cps[i]);
        const std::string game = str::ToGameText(candidate);
        if (WidthOfGameText(game, fontPx, style, edge) <= limit)
            lo = mid;
        else
            hi = mid - 1;
    }
    std::string out;
    for (size_t i = 0; i < lo; ++i)
        str::AppendUtf8(out, cps[i]);
    out += ellipsis;
    return out;
}

void DrawGameText(const std::string& gameText, float xLeft, float yTop, float fontPx, int style, Color color, int edge, int shadow)
{
    if (gameText.empty() || color.a == 0)
        return;
    ApplyFont(fontPx, style, color, edge, shadow);
    // PrintString takes screen pixel coordinates; y is the top of the glyph box.
    GamePrintString(xLeft, yTop, gameText.c_str());
}

// Left-aligned, clipped with an ellipsis. Returns the width drawn.
float DrawTextLeft(const std::string& utf8, float xLeft, float yTop, float maxWidth, float fontPx, int style, Color color, int edge = 0, int shadow = 1)
{
    if (utf8.empty() || maxWidth <= 0.0f)
        return 0.0f;
    const std::string fit = FitText(utf8, maxWidth, fontPx, style, edge);
    if (fit.empty())
        return 0.0f;
    const std::string game = str::ToGameText(fit);
    DrawGameText(game, xLeft, yTop, fontPx, style, color, edge, shadow);
    return WidthOfGameText(game, fontPx, style, edge);
}

void DrawTextCentered(const std::string& utf8, float centerX, float yTop, float maxWidth, float fontPx, int style, Color color, int edge = 0, int shadow = 1)
{
    const std::string fit = FitText(utf8, maxWidth, fontPx, style, edge);
    if (fit.empty())
        return;
    const std::string game = str::ToGameText(fit);
    const float w = WidthOfGameText(game, fontPx, style, edge);
    DrawGameText(game, centerX - w * 0.5f, yTop, fontPx, style, color, edge, shadow);
}

// ---------------------------------------------------------------------------
// HUD (centered bottom block, volume, status, exterior distance, visualizer)
// ---------------------------------------------------------------------------

void DrawSongHud(const HudModel& hud)
{
    if (!hud.showVolume && !hud.showStatus && !hud.showSong && !hud.showDistance)
        return;
    const float W = static_cast<float>(g_screenW);
    const float H = static_cast<float>(g_screenH);
    const float s = H / 1080.0f;
    const float cx = W * 0.5f;
    const Color white = Rgba(255, 255, 255, 255);
    const Color theme = hud.theme;

    if (hud.showVolume) {
        const float barW = W * 0.15f;
        const float barH = std::max(4.0f * s, H * 0.0074f);
        const float barCx = cx;
        const float barCy = H * 0.934f;
        const float left = barCx - barW * 0.5f;
        RectPx(left, barCy - barH * 0.5f, barW, barH, Rgba(0, 0, 0, hud.volBgAlpha));
        const float fgW = barW * Clamp01(hud.volume);
        if (fgW > 0.0f) {
            Color fg = theme;
            fg.a = static_cast<uint8_t>(std::max(0, std::min(255, hud.volFgAlpha)));
            RectPx(left, barCy - barH * 0.5f, fgW, barH, fg);
        }
        const float fontPx = H * 0.021f;
        const float textTop = (barCy - barH * 0.5f) - H * 0.006f - fontPx;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "VOLUME: %d%%", static_cast<int>(hud.volume * 100.0f + 0.0001f));
        Color c = white;
        c.a = static_cast<uint8_t>(std::max(0, std::min(255, hud.volTextAlpha)));
        DrawTextCentered(buf, cx, textTop, W * 0.9f, fontPx, 2, c, 0, 1);
    }

    if (hud.showStatus) {
        Color c = hud.statusColor;
        c.a = static_cast<uint8_t>(std::max(0, std::min(255, hud.statusAlpha)));
        const float fontPx = H * 0.036f;
        DrawTextCentered(hud.statusText, cx, H * 0.908f - fontPx * 0.5f, W * 0.92f, fontPx, 2, c, 1, 0);
    }

    if (hud.showSong) {
        const int alpha = std::max(0, std::min(255, hud.songAlpha));
        Color themeText = theme;
        themeText.a = static_cast<uint8_t>(alpha);
        Color whiteText = white;
        whiteText.a = static_cast<uint8_t>(alpha);
        Color outline = Rgba(0, 0, 0, static_cast<int>(alpha * 0.8f));

        const float npPx = H * 0.025f;
        const float titlePx = H * 0.031f;
        const float npTop = H * 0.806f;
        DrawTextCentered(hud.songState, cx, npTop, W * 0.9f, npPx, 2, themeText, 0, 1);

        const float titleTop = npTop + npPx + H * 0.002f;
        DrawTextCentered(hud.nowPlaying, cx, titleTop, W * 0.9f, titlePx, 2, whiteText, 1, 0);

        if (hud.showProgress) {
            const float barW = W * 0.15f;
            const float barH = std::max(3.0f * s, H * 0.0032f);
            const float barCy = titleTop + titlePx + H * 0.012f;
            const float left = cx - barW * 0.5f;
            Color bg = Rgba(150, 150, 150, static_cast<int>(alpha * 0.3f));
            RectPx(left, barCy - barH * 0.5f, barW, barH, bg);
            const float fgW = barW * Clamp01(hud.progress);
            if (fgW > 0.0f) {
                Color fg = theme;
                fg.a = static_cast<uint8_t>(alpha);
                RectPx(left, barCy - barH * 0.5f, fgW, barH, fg);
            }
            const float timePx = H * 0.017f;
            const float timeTop = barCy + barH * 0.5f + H * 0.003f;
            DrawTextCentered(hud.timeText, cx, timeTop, W * 0.9f, timePx, 1, whiteText, 0, 1);
        }
        (void)outline;
    }

    if (hud.showDistance) {
        Color c = theme;
        c.a = static_cast<uint8_t>(std::max(0, std::min(255, hud.distanceAlpha)));
        const float fontPx = H * 0.026f;
        DrawTextCentered(hud.distanceText, cx, H * 0.952f, W * 0.9f, fontPx, 1, c, 0, 1);
    }
}

void DrawVisualizer(const HudModel& hud)
{
    if (!hud.showVisualizer)
        return;
    const float W = static_cast<float>(g_screenW);
    const float H = static_cast<float>(g_screenH);
    const int barCount = spectrum::BarCount;

    // Same normalized geometry and positions as the GTA V original.
    const float totalWidth = W * 0.16f;
    const float barGap = W * 0.0016f;
    const float barWidth = (totalWidth - barGap * (barCount - 1)) / barCount;
    const float maxHeight = H * 0.024f;

    float baseX = W * 0.5f;
    float baseY = H * 0.792f;
    bool vertical = false;
    switch (hud.visualizerPosition) {
    case 0: baseX = W * 0.5f; baseY = H * 0.792f; vertical = false; break;
    case 1: baseX = W * 0.5f; baseY = H * 0.92f; vertical = false; break;
    case 2: baseX = W * 0.5f; baseY = H * 0.08f; vertical = false; break;
    case 3: baseX = W * 0.5f; baseY = H * 0.95f; vertical = false; break;
    case 4: baseX = W * 0.06f; baseY = H * 0.5f; vertical = true; break;
    case 5: baseX = W * 0.94f; baseY = H * 0.5f; vertical = true; break;
    default: break;
    }

    Color c = hud.theme;
    c.a = 200;
    if (!vertical) {
        const float startX = baseX - totalWidth * 0.5f + barWidth * 0.5f;
        for (int i = 0; i < barCount; ++i) {
            const float v = Clamp01(hud.bars[static_cast<size_t>(i)]);
            const float h = std::max(H * 0.0015f, v * maxHeight);
            const float x = startX + i * (barWidth + barGap);
            const float y = baseY - h * 0.5f;
            RectCentered(x, y, barWidth, h, c);
        }
    } else {
        const float totalHeight = H * 0.25f;
        const float vBarGap = H * 0.002f;
        const float vBarHeight = (totalHeight - vBarGap * (barCount - 1)) / barCount;
        const float vBarMaxWidth = W * 0.03f;
        const float startY = baseY - totalHeight * 0.5f + vBarHeight * 0.5f;
        for (int i = 0; i < barCount; ++i) {
            const float v = Clamp01(hud.bars[static_cast<size_t>(i)]);
            const float w = std::max(W * 0.002f, v * vBarMaxWidth);
            const float y = startY + i * (vBarHeight + vBarGap);
            const float x = baseX + w * 0.5f;
            RectCentered(x, y, w, vBarHeight, c);
        }
    }
}

// ---------------------------------------------------------------------------
// Menu panel
// ---------------------------------------------------------------------------

Color RowTextColor(RowStyle style, bool selected, Color theme)
{
    if (selected)
        return Rgba(255, 255, 255, 255);
    switch (style) {
    case RowStyle::Folder: return Rgba(176, 212, 255, 255);
    case RowStyle::Favorites: return Rgba(255, 220, 100, 255);
    case RowStyle::Back: return Rgba(255, 220, 110, 255);
    case RowStyle::Danger: return Rgba(255, 120, 120, 255);
    case RowStyle::FavoriteAction: return Rgba(255, 215, 0, 255);
    case RowStyle::Search: return Rgba(235, 238, 245, 255);
    case RowStyle::Track: return Rgba(238, 240, 246, 255);
    case RowStyle::Action:
    case RowStyle::Normal:
    default:
        return Rgba(238, 240, 246, 255);
    }
}

Color SubtitleColor(SubtitleRole role, Color theme)
{
    switch (role) {
    case SubtitleRole::Playing: return theme;
    case SubtitleRole::Empty: return Rgba(255, 105, 105, 255);
    case SubtitleRole::Normal:
    default: return Rgba(170, 215, 255, 255);
    }
}

void DrawMenuPanel(const MenuModel& menu, Color theme)
{
    if (!menu.visible)
        return;
    const float W = static_cast<float>(g_screenW);
    const float H = static_cast<float>(g_screenH);
    const float s = H / 1080.0f;

    float panelX = std::floor(W * 0.028f + 0.5f);
    float panelW = std::floor(std::max(W * 0.335f, 500.0f * s) + 0.5f);
    if (panelX + panelW > W - 4.0f * s)
        panelW = std::max(200.0f * s, W - 4.0f * s - panelX);
    const float headerH = 104.0f * s;
    const float rowH = 44.0f * s;
    const float rowGap = 4.0f * s;
    const float footerH = 42.0f * s;
    const float rowsH = kMenuRows * rowH;
    const float panelY = std::floor(H * 0.115f + 0.5f);
    const float panelH = headerH + rowsH + footerH + 8.0f * s;
    const float rowsTop = panelY + headerH + 4.0f * s;
    const float footerTop = panelY + headerH + rowsH + 8.0f * s;

    // Drop shadow and body.
    RectPx(panelX + 5.0f * s, panelY + 7.0f * s, panelW, panelH, Rgba(0, 0, 0, 130));
    RectPx(panelX, panelY, panelW, panelH, Rgba(12, 14, 19, 228));
    RectPx(panelX, panelY, panelW, headerH, Rgba(22, 25, 33, 238));

    // Accent line across the top and down the left edge.
    RectPx(panelX, panelY, panelW, std::max(3.0f * s, 3.0f), theme);
    RectPx(panelX, panelY + 3.0f * s, std::max(2.0f * s, 2.0f), panelH - 3.0f * s, Rgba(theme.r, theme.g, theme.b, 150));

    // Header: title (plus optional [SHUFFLE] tag) and subtitle.
    const float titlePx = 33.0f * s;
    const float titleTop = panelY + 20.0f * s;
    const std::string title = FitText(menu.title, panelW - 36.0f * s, titlePx, 2, 0);
    const float titleW = DrawTextLeft(title, panelX + 18.0f * s, titleTop, panelW - 36.0f * s, titlePx, 2, Rgba(255, 255, 255, 255), 0, 1);
    if (!menu.titleTag.empty()) {
        const float tagX = panelX + 18.0f * s + titleW + 10.0f * s;
        const float tagMax = panelW - 36.0f * s - titleW - 10.0f * s;
        DrawTextLeft(menu.titleTag, tagX, titleTop, tagMax, titlePx, 2, theme, 0, 1);
    }
    const float subtitlePx = 18.0f * s;
    DrawTextLeft(menu.subtitle, panelX + 19.0f * s, panelY + 64.0f * s, panelW - 38.0f * s, subtitlePx, 1,
                 SubtitleColor(menu.subtitleRole, theme), 0, 1);

    // Rows.
    const int total = static_cast<int>(menu.rows.size());
    int scroll = menu.scrollTop;
    if (scroll < 0)
        scroll = 0;
    if (scroll > std::max(0, total - kMenuRows))
        scroll = std::max(0, total - kMenuRows);
    const bool needScroll = total > kMenuRows;
    const float scrollReserve = needScroll ? 9.0f * s : 0.0f;
    const float rowX = panelX + 8.0f * s;
    const float rowW = panelW - 16.0f * s - scrollReserve;
    const float rowFontPx = 20.0f * s;
    const float rowInnerH = rowH - rowGap;

    for (int i = 0; i < kMenuRows; ++i) {
        const int idx = scroll + i;
        if (idx >= total)
            break;
        const MenuRowView& row = menu.rows[static_cast<size_t>(idx)];
        const float y = rowsTop + i * rowH;
        const bool selected = idx == menu.selected;

        if (selected) {
            RectPx(rowX, y, rowW, rowInnerH, Rgba(theme.r, theme.g, theme.b, 96));
            RectPx(rowX, y, std::max(4.0f * s, 3.0f), rowInnerH, theme);
        } else {
            const int alpha = (i % 2 == 0) ? 188 : 160;
            RectPx(rowX, y, rowW, rowInnerH, Rgba(30, 33, 42, alpha));
        }

        const float textTop = y + (rowInnerH - rowFontPx) * 0.5f - 1.0f * s;
        float textX = rowX + 16.0f * s;
        const float rightEdge = rowX + rowW - 14.0f * s;
        float labelMax = rightEdge - textX;

        // Optional prefix marker ("* " favourite, "> " current), coloured separately.
        if (!row.prefix.empty()) {
            const std::string prefixGame = str::ToGameText(row.prefix);
            Color pc = row.prefixColor;
            DrawGameText(prefixGame, textX, textTop, rowFontPx, 2, pc, 0, 1);
            const float prefixW = WidthOfGameText(prefixGame, rowFontPx, 2, 0);
            textX += prefixW;
            labelMax -= prefixW;
        }

        if (row.hasValue && !row.value.empty()) {
            const float valuePx = rowFontPx;
            const float valueMax = std::min(rowW * 0.46f, 230.0f * s);
            const std::string valueFit = FitText(row.value, valueMax, valuePx, 2, 0);
            const std::string valueGame = str::ToGameText(valueFit);
            const float valueW = WidthOfGameText(valueGame, valuePx, 2, 0);
            Color valueColor = selected ? Rgba(255, 255, 255, 255)
                                        : (row.valueThemed ? theme : Rgba(150, 156, 168, 255));
            DrawGameText(valueGame, rightEdge - valueW, textTop, valuePx, 2, valueColor, 0, 1);
            labelMax -= (valueW + 12.0f * s);
        }

        Color textColor = RowTextColor(row.style, selected, theme);
        DrawTextLeft(row.text, textX, textTop, labelMax, rowFontPx, 1, textColor, 0, 1);
    }

    // Scrollbar.
    if (needScroll) {
        const float trackX = panelX + panelW - 8.0f * s;
        const float trackY = rowsTop;
        const float trackW = 3.0f * s;
        const float trackH = rowsH;
        RectPx(trackX, trackY, trackW, trackH, Rgba(255, 255, 255, 28));
        const float thumbH = std::max(26.0f * s, trackH * static_cast<float>(kMenuRows) / static_cast<float>(total));
        const int maxScroll = std::max(1, total - kMenuRows);
        const float t = static_cast<float>(std::max(0, std::min(maxScroll, scroll))) / static_cast<float>(maxScroll);
        const float thumbY = trackY + (trackH - thumbH) * t;
        RectPx(trackX, thumbY, trackW, thumbH, Rgba(theme.r, theme.g, theme.b, 220));
    }

    // Footer separator and hint line.
    RectPx(panelX + 8.0f * s, footerTop, panelW - 16.0f * s, std::max(1.0f, 1.0f * s), Rgba(255, 255, 255, 34));
    DrawTextLeft(menu.footer, panelX + 18.0f * s, footerTop + 11.0f * s, panelW - 36.0f * s, 14.5f * s, 1,
                 Rgba(176, 182, 194, 255), 0, 1);
}

void DrawSearchEntry(const SearchEntryModel& search, Color theme)
{
    if (!search.visible)
        return;
    const float W = static_cast<float>(g_screenW);
    const float H = static_cast<float>(g_screenH);
    const float s = H / 1080.0f;

    RectPx(0.0f, 0.0f, W, H, Rgba(0, 0, 0, 110));

    float modalW = std::floor(std::max(W * 0.46f, 600.0f * s) + 0.5f);
    if (modalW > W * 0.9f)
        modalW = W * 0.9f;
    const float modalH = 228.0f * s;
    const float modalX = std::floor((W - modalW) * 0.5f + 0.5f);
    const float modalY = std::floor(H * 0.35f + 0.5f);

    RectPx(modalX + 5.0f * s, modalY + 7.0f * s, modalW, modalH, Rgba(0, 0, 0, 140));
    RectPx(modalX, modalY, modalW, modalH, Rgba(14, 16, 22, 240));
    RectPx(modalX, modalY, modalW, std::max(3.0f * s, 3.0f), theme);

    DrawTextLeft("SEARCH TRACKS", modalX + 28.0f * s, modalY + 24.0f * s, modalW - 56.0f * s, 28.0f * s, 2,
                 Rgba(255, 255, 255, 255), 0, 1);
    DrawTextLeft("Type part of the song title or artist name.", modalX + 28.0f * s, modalY + 61.0f * s,
                 modalW - 56.0f * s, 17.0f * s, 1, Rgba(170, 176, 190, 255), 0, 1);

    const float boxX = modalX + 28.0f * s;
    const float boxY = modalY + 96.0f * s;
    const float boxW = modalW - 56.0f * s;
    const float boxH = 54.0f * s;
    RectPx(boxX, boxY, boxW, boxH, Rgba(theme.r, theme.g, theme.b, 185));
    RectPx(boxX + 2.0f * s, boxY + 2.0f * s, boxW - 4.0f * s, boxH - 4.0f * s, Rgba(8, 10, 14, 240));

    std::string shown = search.input.empty() ? "_" : (search.input + "_");
    if (search.input.empty()) {
        DrawTextLeft("_", boxX + 14.0f * s, boxY + 14.0f * s, boxW - 28.0f * s, 23.0f * s, 1,
                     theme, 0, 1);
        DrawTextLeft("Start typing...", boxX + 32.0f * s, boxY + 15.0f * s, boxW - 50.0f * s, 21.0f * s, 1,
                     Rgba(130, 136, 150, 255), 0, 1);
    } else {
        DrawTextLeft(shown, boxX + 14.0f * s, boxY + 14.0f * s, boxW - 28.0f * s, 23.0f * s, 1,
                     Rgba(255, 255, 255, 255), 0, 1);
    }

    DrawTextLeft("A-Z   0-9   Space      Enter Apply      Backspace Delete      Esc Cancel",
                 modalX + 28.0f * s, modalY + 178.0f * s, modalW - 56.0f * s, 15.5f * s, 1,
                 Rgba(170, 176, 190, 255), 0, 1);
}

// ---------------------------------------------------------------------------
// CHud::Draw inline hook
// ---------------------------------------------------------------------------

typedef void (__cdecl *HudDrawFn)();

const uint8_t kHudDrawPrologue[13] = {
    0x80, 0x3D, 0x88, 0x30, 0xA4, 0x00, 0x01, // cmp byte ptr [0xA43088], 1
    0x0F, 0x84, 0x26, 0x02, 0x00, 0x00        // je  CHud::Draw+0x233
};

uint8_t* g_trampoline = nullptr;
uint8_t g_savedPrologue[13] = {};
HudDrawFn g_trampolineFn = nullptr;
void (*g_renderCallback)() = nullptr;
bool g_hookInstalled = false;

void __cdecl HudDrawDetour()
{
    if (g_trampolineFn)
        g_trampolineFn();
    if (g_renderCallback)
        g_renderCallback();
}

} // namespace

bool InstallHook(void (*renderCallback)())
{
    if (g_hookInstalled)
        return true;
    if (!renderCallback)
        return false;

    uint8_t* target = reinterpret_cast<uint8_t*>(kAddrHudDraw);
    if (std::memcmp(target, kHudDrawPrologue, sizeof(kHudDrawPrologue)) != 0)
        return false; // Different executable version: leave the overlay disabled.

    void* mem = VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!mem)
        return false;

    // Trampoline: original 13 prologue bytes + jmp back to CHud::Draw+13.
    std::memcpy(mem, target, sizeof(kHudDrawPrologue));
    uint8_t* jumpBack = static_cast<uint8_t*>(mem) + sizeof(kHudDrawPrologue);
    jumpBack[0] = 0xE9;
    const int32_t backRel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target + sizeof(kHudDrawPrologue)) -
                                                 (reinterpret_cast<uintptr_t>(jumpBack) + 5));
    std::memcpy(jumpBack + 1, &backRel, sizeof(backRel));

    // Patch: jmp HudDrawDetour + nops.
    uint8_t patch[13];
    std::memset(patch, 0x90, sizeof(patch));
    patch[0] = 0xE9;
    const int32_t detourRel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&HudDrawDetour) -
                                                   (reinterpret_cast<uintptr_t>(target) + 5));
    std::memcpy(patch + 1, &detourRel, sizeof(detourRel));

    DWORD oldProtect = 0;
    if (!VirtualProtect(target, sizeof(patch), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        VirtualFree(mem, 0, MEM_RELEASE);
        return false;
    }
    std::memcpy(g_savedPrologue, target, sizeof(g_savedPrologue));
    std::memcpy(target, patch, sizeof(patch));
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(patch));
    DWORD ignored = 0;
    VirtualProtect(target, sizeof(patch), oldProtect, &ignored);

    g_trampoline = static_cast<uint8_t*>(mem);
    g_trampolineFn = reinterpret_cast<HudDrawFn>(mem);
    g_renderCallback = renderCallback;
    g_hookInstalled = true;
    return true;
}

void RemoveHook()
{
    if (!g_hookInstalled)
        return;
    g_renderCallback = nullptr;

    uint8_t* target = reinterpret_cast<uint8_t*>(kAddrHudDraw);
    DWORD oldProtect = 0;
    if (VirtualProtect(target, sizeof(g_savedPrologue), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        std::memcpy(target, g_savedPrologue, sizeof(g_savedPrologue));
        FlushInstructionCache(GetCurrentProcess(), target, sizeof(g_savedPrologue));
        DWORD ignored = 0;
        VirtualProtect(target, sizeof(g_savedPrologue), oldProtect, &ignored);
    }
    if (g_trampoline)
        VirtualFree(g_trampoline, 0, MEM_RELEASE);
    g_trampoline = nullptr;
    g_trampolineFn = nullptr;
    g_hookInstalled = false;
}

void DrawFrame(const FrameModel& frame)
{
    // Nothing to do: do not even touch the game's font state.
    const bool anyHud = frame.hud.showVolume || frame.hud.showStatus || frame.hud.showSong ||
                        frame.hud.showDistance || frame.hud.showVisualizer;
    if (!anyHud && !frame.menu.visible && !frame.searchEntry.visible)
        return;

    g_screenW = std::max(320, frame.width);
    g_screenH = std::max(240, frame.height);

    FontGuard guard;
    DrawSongHud(frame.hud);
    DrawVisualizer(frame.hud);
    DrawMenuPanel(frame.menu, frame.theme);
    DrawSearchEntry(frame.searchEntry, frame.theme);
}

} // namespace ui
