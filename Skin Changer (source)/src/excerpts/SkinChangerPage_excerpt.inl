// EXCERPT - not a standalone file.
// From: src\gui\menu\SyncPages.h, lines 2956-4163 of the full Aether source (copied 2026-10-27).
// The menu side: skin page (DrawMiscSkins), wrap page (DrawMiscWraps), the Misc > Cosmetics tab and the standalone Cosmetics window. Uses Aether's own UI helpers (RowToggle, ButtonControl, CosmeticCard ...), which are not included.

// ---- Skin Changer ----------------------------------------------------------
//
// The menu side of features/misc/SkinChanger.cpp.  The page only queues picks
// and reads what the worker published, so a frame never waits on the game.

static skinchanger::Catalog g_SkinCat;
static int  g_SkinCategory = 0;     // 0 = every category
static int  g_SkinWeapon   = 0;
static char g_SkinSearch[48] = {};
static bool g_SkinAnyWeapon = false;
static std::string g_SkinWeaponName;

static bool ContainsNoCase(const std::string& hay, const char* needle)
{
    if (!needle || !*needle) return true;
    const size_t n = strlen(needle);
    if (n > hay.size()) return false;
    for (size_t i = 0; i + n <= hay.size(); i++)
    {
        size_t j = 0;
        while (j < n && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == n) return true;
    }
    return false;
}

// One skin in the list: the whole row is the button, the skin it is wearing
// carries the accent mark, and the right side says what clicking it does.
static bool SkinListRow(int index, const char* name, const char* hint, bool on)
{
    ImGui::PushID(index);
    const float h = 30.f;
    const ImVec2 mn(g_ContentL - 7.f, g_RowY - 1.f), mx(g_ContentR + 7.f, g_RowY + h + 1.f);
    RowHover("##row", mn, mx);
    ImGui::SetCursorScreenPos(mn);
    const bool hit = ImGui::InvisibleButton("##hit", ImVec2(mx.x - mn.x, mx.y - mn.y));
    const bool hov = ImGui::IsItemHovered();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (on)
        dl->AddRectFilled(ImVec2(g_ContentL - 3.f, g_RowY + 8.f), ImVec2(g_ContentL - 1.f, g_RowY + h - 8.f),
            GC(g_T.pillActive), 1.f);
    Txt(dl, g_FontRegular, ImVec2(g_ContentL + 8.f, g_RowY + (h - g_FontRegular->FontSize) * 0.5f),
        GC(on || hov ? g_T.textPrimary : g_T.textDim), name);
    if (hint && (on || hov))
        TxtRight(dl, g_FontSmall, g_ContentR, g_RowY + (h - g_FontSmall->FontSize) * 0.5f,
            GC(on ? g_T.pillActive : g_T.textDim), hint);

    g_RowY += h + 2.f;
    ImGui::PopID();
    return hit;
}

// One skin as a tile in the grid: the same click, laid out like a locker.
// The tile at `a` is `size`; the name is clipped to it.
static bool SkinTile(int index, ImVec2 a, ImVec2 size, const char* name, const char* sub, bool on)
{
    ImGui::PushID(index);
    ImGui::SetCursorScreenPos(a);
    const bool hit = ImGui::InvisibleButton("##tile", size);
    const bool hov = ImGui::IsItemHovered();
    const ImVec2 b(a.x + size.x, a.y + size.y);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, GC(hov ? Mix(g_T.controlBg, IM_COL32(255, 255, 255, 40), 0.35f) : g_T.controlBg),
        g_T.roundControl);
    dl->AddRect(a, b, GC(on ? g_T.pillActive : (hov ? g_T.controlBorderHi : g_T.controlBorder)),
        g_T.roundControl, 0, on ? 2.f : g_T.borderThickness);

    dl->PushClipRect(ImVec2(a.x + 6.f, a.y), ImVec2(b.x - 6.f, b.y), true);
    const ImVec2 ts = TSize(g_FontRegular, name);
    const float nx = ts.x < size.x - 12.f ? a.x + (size.x - ts.x) * 0.5f : a.x + 6.f;
    Txt(dl, g_FontRegular, ImVec2(nx, a.y + size.y * 0.5f - ts.y - 1.f),
        GC(on || hov ? g_T.textPrimary : g_T.textDim), name);
    if (sub && *sub)
    {
        const ImVec2 ss = TSize(g_FontSmall, sub);
        Txt(dl, g_FontSmall, ImVec2(a.x + Maxf(6.f, (size.x - ss.x) * 0.5f), a.y + size.y * 0.5f + 2.f),
            GC(on ? g_T.pillActive : g_T.textFaint), sub);
    }
    dl->PopClipRect();

    ImGui::PopID();
    return hit;
}

static bool g_SkinGrid = true;
static std::string g_SkinHeldSeen, g_SkinHeldPending;
static double g_SkinHeldSince = 0.0;

// ---- Cosmetic grid ----------------------------------------------------------
//
// The skin and wrap changers are two grids: click a weapon card, then a
// cosmetic card.  Cards share one look: a thumbnail well (the game's icon
// when one is cached, otherwise a tinted monogram), the name under it, a
// badge in the corner, and the accent ring plus a check when selected.
// Right-click toggles a favourite.

// Small selectable chips in one row (wrapping when out of room).  Returns true
// when the choice changed.
static bool ChipRow(const char* id, const char* const* items, int n, int* cur)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (g_T.noir)
    {
        // Noir: the in-section segmented control (spec section 6) - a 28 dp
        // pill track (w 4%, border w 8%), equal segments sized to the widest
        // label + 32, a dark thumb inset 3 (#101218 -> #0B0C10, border
        // w 12%), Bold 13 labels (selected white, rest #AFB1B8).
        ImFont* f = g_FontBold ? g_FontBold : g_FontRegular;
        float seg = NoirPx(56.f);
        for (int i = 0; i < n; i++) seg = Maxf(seg, floorf(f->CalcTextSizeA(f->FontSize, FLT_MAX, 0.f, items[i]).x + NoirPx(32.f)));
        seg = Minf(seg, floorf((g_ContentR - g_ContentL) / ImMax(1, n)));
        const float h = NoirPx(28.f), in = NoirPx(3.f);
        const ImVec2 t0(floorf(g_ContentL), floorf(g_RowY + NoirPx(2.f))), t1(t0.x + seg * n, t0.y + h);
        NoirPill(dl, t0, t1, GC(IM_COL32(255, 255, 255, 10)));
        NoirPillStroke(dl, t0, t1, GC(IM_COL32(255, 255, 255, 20)));
        bool changed = false;
        ImGui::PushID(id);
        for (int i = 0; i < n; i++)
        {
            const float x = t0.x + seg * i;
            ImGui::PushID(i);
            ImGui::SetCursorScreenPos(ImVec2(x, t0.y));
            const bool hit = ImGui::InvisibleButton("##seg", ImVec2(seg, h));
            const bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            const bool on = i == *cur;
            if (on)
            {
                const ImVec2 k0(x + in, t0.y + in), k1(x + seg - in, t1.y - in);
                const int v0 = dl->VtxBuffer.Size;
                NoirPill(dl, k0, k1, IM_COL32_WHITE);
                NoirShadeV(dl, v0, k0.y, GC(IM_COL32(0x10, 0x12, 0x18, 255)), k1.y, GC(IM_COL32(0x0B, 0x0C, 0x10, 255)));
                NoirPillStroke(dl, k0, k1, GC(IM_COL32(255, 255, 255, 31)));
            }
            const ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0.f, items[i]);
            dl->AddText(f, f->FontSize, ImFloor(ImVec2(x + (seg - ts.x) * 0.5f, t0.y + (h - ts.y) * 0.5f)),
                GC(on ? IM_COL32(255, 255, 255, 255) : hov ? IM_COL32(0xD0, 0xD1, 0xD6, 255) : IM_COL32(0xAF, 0xB1, 0xB8, 255)), items[i]);
            if (hit && !on) { *cur = i; changed = true; }
        }
        ImGui::PopID();
        g_RowY = t1.y + NoirPx(10.f);
        return changed;
    }
    const float h = 26.f, padX = 12.f, gap = 6.f, dt = ImGui::GetIO().DeltaTime;
    float x = g_ContentL, y = g_RowY;
    bool changed = false;
    ImGui::PushID(id);
    for (int i = 0; i < n; i++)
    {
        const float w = TSize(g_FontRegular, items[i]).x + padX * 2.f;
        if (x + w > g_ContentR && x > g_ContentL) { x = g_ContentL; y += h + gap; }
        ImGui::PushID(i);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        const bool hit = ImGui::InvisibleButton("##chip", ImVec2(w, h));
        const bool hov = ImGui::IsItemHovered();
        const bool on = i == *cur;
        float& hv = AnimF("##chiphov", 0.f);
        float& sv = AnimF("##chipsel", on ? 1.f : 0.f);
        hv = anim::motion::approach(hv, hov ? 1.f : 0.f, anim::motion::kHover, dt);
        sv = anim::motion::approach(sv, on ? 1.f : 0.f, anim::motion::kHover, dt);
        const ImVec2 a(x, y), b(x + w, y + h);
        ImU32 fill = Mix(g_T.controlBg, IM_COL32(255, 255, 255, 34), hv * 0.6f);
        fill = Mix(fill, Mix(g_T.controlBg, g_T.pillActive, 0.42f), sv);
        dl->AddRectFilled(a, b, GC(fill), h * 0.5f);
        dl->AddRect(a, b, GC(Mix(g_T.controlBorder, g_T.pillActive, sv)), h * 0.5f, 0, g_T.borderThickness);
        Txt(dl, g_FontRegular, ImVec2(x + padX, y + (h - g_FontRegular->FontSize) * 0.5f),
            GC(Mix(g_T.textDim, g_T.textPrimary, Maxf(sv, hv * 0.6f))), items[i]);
        if (hit && !on) { *cur = i; changed = true; }
        ImGui::PopID();
        x += w + gap;
    }
    ImGui::PopID();
    g_RowY = y + h + 12.f;
    return changed;
}

// A monogram for a card without a thumbnail: the first letters of up to two
// words ("Keyper" -> "KE", "Arch Katana" -> "AK").
static std::string Monogram(const char* name)
{
    std::string out;
    bool start = true;
    for (const char* p = name; *p && out.size() < 2; ++p)
    {
        const unsigned char ch = (unsigned char)*p;
        if (std::isalnum(ch) && start) { out += (char)std::toupper(ch); start = false; }
        else if (ch == ' ' || ch == '-') start = true;
    }
    if (out.size() == 1 && name[1] && std::isalnum((unsigned char)name[1])) out += (char)std::toupper((unsigned char)name[1]);
    return out;
}

// A stable tint per name, so a card keeps its colour between frames and runs.
static ImU32 NameTint(const char* name)
{
    unsigned h = 2166136261u;
    for (const char* p = name; *p; ++p) h = (h ^ (unsigned char)*p) * 16777619u;
    float r, g, b;
    ImGui::ColorConvertHSVtoRGB((h % 360) / 360.f, 0.42f, 0.86f, r, g, b);
    return IM_COL32((int)(r * 255), (int)(g * 255), (int)(b * 255), 255);
}

static ImU32 RarityColour(const char* r)
{
    if (!r) return IM_COL32(170, 172, 182, 255);
    if (!strcmp(r, "Common"))       return IM_COL32(170, 176, 186, 255);
    if (!strcmp(r, "Rare"))         return IM_COL32(86, 156, 255, 255);
    if (!strcmp(r, "Legendary"))    return IM_COL32(255, 170, 60, 255);
    if (!strcmp(r, "Mythical"))     return IM_COL32(236, 84, 112, 255);
    if (!strcmp(r, "Unique"))       return IM_COL32(178, 112, 255, 255);
    if (!strcmp(r, "Genuine"))      return IM_COL32(80, 214, 160, 255);
    if (!strcmp(r, "Unobtainable")) return IM_COL32(196, 78, 78, 255);
    return IM_COL32(170, 172, 182, 255);
}

struct CardInfo
{
    const char* name = "";
    const char* sub = nullptr;      // second line (current pick, weapon, rarity)
    ImU32 subCol = 0;               // its colour (rarity); 0 = the default
    const char* badge = nullptr;    // corner badge text ("FX", "ANIM")
    ImU32 badgeCol = 0;
    ImU32 tint = 0;                 // monogram colour; 0 = from the name
    ImU32 swatch = 0;               // a colour tile instead of the monogram (wraps)
    bool on = false;                // selected
    bool fav = false;
    bool dim = false;               // shown but not applicable
    bool shuffle = false;           // the Random card: a shuffle mark instead of a picture
    bool wrap = false;              // a wrap: drawn on a cloth (texture or its real colour)
    bool nothing = false;           // the No Wrap card: a crossed-out circle
    ImU32 swatchRgb = 0;            // the wrap's colour (may be black)
    ImTextureID thumb = nullptr;
};

// 0 = nothing, 1 = left click, 2 = right click.
static int CosmeticCard(int id, ImVec2 a, ImVec2 size, const CardInfo& c)
{
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##card", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hov = ImGui::IsItemHovered();
    const int hit = ImGui::IsItemClicked(ImGuiMouseButton_Left) ? 1 : ImGui::IsItemClicked(ImGuiMouseButton_Right) ? 2 : 0;
    const float dt = ImGui::GetIO().DeltaTime;
    float& hv = AnimF("##cardhov", 0.f);
    float& sv = AnimF("##cardsel", c.on ? 1.f : 0.f);
    hv = anim::motion::approach(hv, hov ? 1.f : 0.f, anim::motion::kHover, dt);
    sv = anim::motion::approach(sv, c.on ? 1.f : 0.f, anim::motion::kHover, dt);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float lift = -2.f * hv;
    const ImVec2 p0(a.x, a.y + lift), p1(a.x + size.x, a.y + size.y + lift);
    const float rad = 12.f;
    const float alpha = c.dim ? 0.45f : 1.f;

    // Body, with a soft accent wash when selected.
    ImU32 body = Mix(g_T.controlBg, IM_COL32(255, 255, 255, 30), hv * 0.5f);
    body = Mix(body, Mix(g_T.controlBg, g_T.pillActive, 0.18f), sv);
    dl->AddRectFilled(p0, p1, GC(body, alpha), rad);

    // Thumbnail well: most of the card.  The name sits across its bottom.
    const float subH = c.sub ? g_FontSmall->FontSize + 6.f : 0.f;
    const ImVec2 t0(p0.x + 5.f, p0.y + 5.f), t1(p1.x - 5.f, p1.y - 5.f - subH);
    dl->AddRectFilled(t0, t1, GC(IM_COL32(0, 0, 0, 70), alpha), rad - 3.f);
    const ImU32 tint = c.tint ? c.tint : NameTint(c.name);
    if (c.wrap)
    {
        // A wrap is shown the way the game's own wrap cards show it: on a
        // waving cloth, softly shaded, over a well tinted by rarity.  The
        // cloth carries the wrap's real texture when it has one, otherwise its
        // real colour (never a monogram: a black wrap is drawn black).
        const ImU32 rc = c.tint ? c.tint : IM_COL32(150, 156, 170, 255);
        dl->AddRectFilledMultiColor(t0, t1, GC((rc & 0x00FFFFFF) | IM_COL32(0, 0, 0, 34), alpha), GC((rc & 0x00FFFFFF) | IM_COL32(0, 0, 0, 34), alpha),
            GC((rc & 0x00FFFFFF) | IM_COL32(0, 0, 0, 10), alpha), GC((rc & 0x00FFFFFF) | IM_COL32(0, 0, 0, 10), alpha));
        const float W = t1.x - t0.x, H = t1.y - t0.y;
        const float cx0 = t0.x + W * 0.12f, cx1 = t1.x - W * 0.12f;
        const float cy0 = t0.y + H * 0.14f, cy1 = t1.y - H * 0.30f;
        const float amp = H * 0.06f;
        const float tm = (float)ImGui::GetTime() * (0.9f + 1.6f * hv);
        const int N = 14;
        const ImU32 base = c.swatchRgb | IM_COL32_A_MASK;
        dl->PushClipRect(t0, t1, true);
        // Shadow under the cloth.
        dl->AddRectFilled(ImVec2(cx0 + 4.f, cy1 + 2.f), ImVec2(cx1 + 4.f, cy1 + 6.f), GC(IM_COL32(0, 0, 0, 60), alpha), 3.f);
        for (int i = 0; i < N; ++i)
        {
            const float u0 = (float)i / N, u1 = (float)(i + 1) / N;
            auto wave = [&](float u) { return sinf(u * 5.2f + tm) * amp * (0.35f + 0.65f * u); };
            const float x0 = cx0 + (cx1 - cx0) * u0, x1 = cx0 + (cx1 - cx0) * u1;
            const float w0 = wave(u0), w1 = wave(u1);
            // Light on the slope facing up-left, shade on the other.
            const float slope = cosf((u0 + u1) * 0.5f * 5.2f + tm);
            const float lit = ImClamp(0.78f + 0.30f * slope, 0.45f, 1.10f);
            const int g = (int)ImClamp(255.f * lit, 0.f, 255.f);
            const ImU32 shade = IM_COL32(g, g, g, 255);
            const ImVec2 q0(x0, cy0 + w0), q1(x1, cy0 + w1), q2(x1, cy1 + w1 * 0.7f), q3(x0, cy1 + w0 * 0.7f);
            if (c.thumb)
                dl->AddImageQuad(c.thumb, q0, q1, q2, q3, ImVec2(u0, 0.f), ImVec2(u1, 0.f), ImVec2(u1, 1.f), ImVec2(u0, 1.f), GC(shade, alpha));
            else
            {
                const ImU32 col = lit >= 1.f ? Mix(base, IM_COL32_WHITE, (lit - 1.f) * 1.6f) : Mix(IM_COL32(0, 0, 0, 255), base, lit);
                dl->AddQuadFilled(q0, q1, q2, q3, GC(col, alpha));
            }
        }
        // A thin top hem and a sheen across the cloth.
        for (int i = 0; i < N; ++i)
        {
            const float u0 = (float)i / N, u1 = (float)(i + 1) / N;
            auto wave = [&](float u) { return sinf(u * 5.2f + tm) * amp * (0.35f + 0.65f * u); };
            dl->AddLine(ImVec2(cx0 + (cx1 - cx0) * u0, cy0 + wave(u0)), ImVec2(cx0 + (cx1 - cx0) * u1, cy0 + wave(u1)),
                GC(IM_COL32(255, 255, 255, 50), alpha), 1.f);
        }
        dl->PopClipRect();
    }
    else if (c.thumb)
    {
        // Square image, as large as the well allows, lifted a little above
        // the name and scaled up a touch on hover.
        // Item icons come with a wide transparent margin, so they are drawn
        // larger (clipped to the well); wrap textures fill their square.
        const float grow = c.swatch ? 0.96f : 1.50f;
        const float side = Minf(t1.x - t0.x, t1.y - t0.y) * (grow + 0.05f * hv);
        const ImVec2 mid((t0.x + t1.x) * 0.5f, (t0.y + t1.y) * 0.5f - 6.f);
        dl->PushClipRect(t0, t1, true);
        if (!c.swatch)
        {
            // A soft light behind the icon: some game icons are near-black
            // (Burst Rifle, Crossbow) and vanished on the dark well.
            const float r = Minf(t1.x - t0.x, t1.y - t0.y) * 0.46f;
            for (int i = 4; i >= 1; --i)
                dl->AddCircleFilled(mid, r * (0.35f + 0.16f * (float)i), GC(IM_COL32(190, 200, 220, 9), alpha), 40);
        }
        dl->AddImage(c.thumb, ImVec2(mid.x - side * 0.5f, mid.y - side * 0.5f),
            ImVec2(mid.x + side * 0.5f, mid.y + side * 0.5f), ImVec2(0, 0), ImVec2(1, 1), GC(IM_COL32_WHITE, alpha));
        dl->PopClipRect();
    }
    else if (c.shuffle)
    {
        // Two crossing arrows.
        const ImVec2 m((t0.x + t1.x) * 0.5f, (t0.y + t1.y) * 0.5f - 8.f);
        const float s = Minf(t1.x - t0.x, t1.y - t0.y) * 0.22f;
        const ImU32 col = GC(IM_COL32(240, 240, 245, 255), alpha);
        dl->AddBezierCubic(ImVec2(m.x - s * 1.4f, m.y - s * 0.7f), ImVec2(m.x - s * 0.2f, m.y - s * 0.7f), ImVec2(m.x + s * 0.2f, m.y + s * 0.7f), ImVec2(m.x + s * 1.2f, m.y + s * 0.7f), col, 3.f);
        dl->AddBezierCubic(ImVec2(m.x - s * 1.4f, m.y + s * 0.7f), ImVec2(m.x - s * 0.2f, m.y + s * 0.7f), ImVec2(m.x + s * 0.2f, m.y - s * 0.7f), ImVec2(m.x + s * 1.2f, m.y - s * 0.7f), col, 3.f);
        for (int k = -1; k <= 1; k += 2)
            dl->AddTriangleFilled(ImVec2(m.x + s * 1.55f, m.y + k * s * 0.7f), ImVec2(m.x + s * 1.05f, m.y + k * s * 0.7f - s * 0.35f),
                ImVec2(m.x + s * 1.05f, m.y + k * s * 0.7f + s * 0.35f), col);
    }
    else if (c.nothing)
    {
        const ImVec2 m((t0.x + t1.x) * 0.5f, (t0.y + t1.y) * 0.5f - 8.f);
        const float r = Minf(t1.x - t0.x, t1.y - t0.y) * 0.24f;
        const ImU32 col = GC(IM_COL32(200, 204, 214, 220), alpha);
        dl->AddCircle(m, r, col, 32, 2.4f);
        dl->AddLine(ImVec2(m.x - r * 0.7f, m.y + r * 0.7f), ImVec2(m.x + r * 0.7f, m.y - r * 0.7f), col, 2.4f);
    }
    else
    {
        // A tinted wash rising from the bottom, and the monogram.
        const ImU32 lo = (tint & 0x00FFFFFF) | (IM_COL32_A_MASK & ((ImU32)(52 * alpha) << IM_COL32_A_SHIFT));
        const ImU32 hi = (tint & 0x00FFFFFF);
        dl->AddRectFilledMultiColor(ImVec2(t0.x + 1.f, t0.y + (t1.y - t0.y) * 0.35f), ImVec2(t1.x - 1.f, t1.y - 1.f), hi, hi, lo, lo);
        const std::string mono = Monogram(c.name);
        ImFont* f = g_FontBold ? g_FontBold : g_FontRegular;
        const float fs = Minf(t1.y - t0.y, 60.f) * 0.46f;
        const ImVec2 ms = f->CalcTextSizeA(fs, FLT_MAX, 0.f, mono.c_str());
        dl->AddText(f, fs, ImVec2((t0.x + t1.x - ms.x) * 0.5f, (t0.y + t1.y - ms.y) * 0.5f), GC(Mix(tint, IM_COL32_WHITE, 0.25f), alpha), mono.c_str());
    }

    // Name across the bottom of the picture: bold, one size on every card,
    // with a soft shadow and a dark fade under it so it reads over any image.
    // A long name wraps to a second line at a word break; a second line that
    // still does not fit ends in "..." and the full name shows on hover.
    dl->PushClipRect(ImVec2(p0.x + 4.f, p0.y), ImVec2(p1.x - 4.f, p1.y), true);
    {
        ImFont* f = g_FontBold ? g_FontBold : g_FontRegular;
        const float fs = f->FontSize;
        const float maxW = size.x - 14.f;
        auto width = [&](const std::string& s) { return f->CalcTextSizeA(fs, FLT_MAX, 0.f, s.c_str()).x; };

        std::string lines[2];
        int count = 1;
        bool cut = false;
        const std::string name = c.name;
        if (width(name) <= maxW)
            lines[0] = name;
        else
        {
            // Greedy: as many whole words as fit on the first line.
            std::size_t brk = std::string::npos;
            for (std::size_t i = name.find(' '); i != std::string::npos; i = name.find(' ', i + 1))
            {
                if (width(name.substr(0, i)) <= maxW) brk = i;
                else break;
            }
            if (brk == std::string::npos) { lines[0] = name; }
            else { lines[0] = name.substr(0, brk); lines[1] = name.substr(brk + 1); count = 2; }
            for (int li = 0; li < count; ++li)
            {
                if (width(lines[li]) <= maxW) continue;
                cut = true;
                while (!lines[li].empty() && width(lines[li] + "...") > maxW) lines[li].pop_back();
                while (!lines[li].empty() && lines[li].back() == ' ') lines[li].pop_back();
                lines[li] += "...";
            }
        }

        const float lh = fs + 1.f;
        const float ny = t1.y - lh * (float)count - 5.f;
        // Scrim: clear to ~72% black under the name, solid from the text
        // down, so a name reads over a white texture too.
        const float sy = ny - 22.f;
        dl->AddRectFilledMultiColor(ImVec2(t0.x, sy), ImVec2(t1.x, ny), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
            GC(IM_COL32(0, 0, 0, 185), alpha), GC(IM_COL32(0, 0, 0, 185), alpha));
        dl->AddRectFilled(ImVec2(t0.x, ny), ImVec2(t1.x, t1.y), GC(IM_COL32(0, 0, 0, 185), alpha), rad - 3.f, ImDrawFlags_RoundCornersBottom);
        const ImU32 ncol = GC(Mix(IM_COL32(225, 225, 232, 255), IM_COL32_WHITE, Maxf(sv, hv)), alpha);
        for (int li = 0; li < count; ++li)
        {
            const float lw = width(lines[li]);
            const float nx = p0.x + Maxf(7.f, (size.x - lw) * 0.5f);
            const float ly = ny + lh * (float)li;
            dl->AddText(f, fs, ImVec2(nx + 1.f, ly + 1.5f), GC(IM_COL32(0, 0, 0, 230), alpha), lines[li].c_str());
            dl->AddText(f, fs, ImVec2(nx - 0.5f, ly + 1.f), GC(IM_COL32(0, 0, 0, 140), alpha), lines[li].c_str());
            dl->AddText(f, fs, ImVec2(nx, ly), ncol, lines[li].c_str());
        }
        if (cut && hov) Tip(c.name);
    }
    if (c.sub)
    {
        const ImVec2 ss = TSize(g_FontSmall, c.sub);
        Txt(dl, g_FontSmall, ImVec2(p0.x + Maxf(7.f, (size.x - ss.x) * 0.5f), t1.y + 3.f),
            GC(c.subCol ? c.subCol : (c.on ? g_T.pillActive : g_T.textFaint), alpha), c.sub);
    }
    dl->PopClipRect();

    // Frame: a soft accent edge when selected (the tab style: tint, a thin
    // accent line and the check badge), not a thick bright ring.
    {
        const ImU32 accEdge = (g_T.pillActive & 0x00FFFFFFu) | IM_COL32(0, 0, 0, 150);
        dl->AddRect(p0, p1, GC(Mix(Mix(g_T.controlBorder, g_T.controlBorderHi, hv), accEdge, sv), alpha), rad, 0,
            g_T.borderThickness + 0.5f * sv);
    }

    // Corner badge.
    if (c.badge)
    {
        const ImVec2 bs = TSize(g_FontSmall, c.badge);
        const ImVec2 b0(t0.x + 5.f, t0.y + 5.f), b1(b0.x + bs.x + 10.f, b0.y + bs.y + 4.f);
        dl->AddRectFilled(b0, b1, GC((c.badgeCol & 0x00FFFFFF) | IM_COL32(0, 0, 0, 200), alpha), (b1.y - b0.y) * 0.5f);
        Txt(dl, g_FontSmall, ImVec2(b0.x + 5.f, b0.y + 2.f), GC(IM_COL32(16, 16, 20, 255), alpha), c.badge);
    }
    // Check mark when selected, a star dot for favourites.
    if (sv > 0.02f)
    {
        const ImVec2 cc(t1.x - 10.f, t0.y + 10.f);
        dl->AddCircleFilled(cc, 8.f, GC(g_T.pillActive, sv * alpha));
        dl->AddLine(ImVec2(cc.x - 3.6f, cc.y + 0.2f), ImVec2(cc.x - 1.f, cc.y + 2.8f), GC(IM_COL32(16, 16, 20, 255), sv), 1.8f);
        dl->AddLine(ImVec2(cc.x - 1.f, cc.y + 2.8f), ImVec2(cc.x + 3.8f, cc.y - 2.6f), GC(IM_COL32(16, 16, 20, 255), sv), 1.8f);
    }
    else if (c.fav)
    {
        const ImVec2 cc(t1.x - 10.f, t0.y + 10.f);
        ImVec2 star[10];
        for (int i = 0; i < 10; i++)
        {
            const float ang = -IM_PI * 0.5f + i * IM_PI / 5.f, r = (i & 1) ? 2.6f : 6.f;
            star[i] = ImVec2(cc.x + cosf(ang) * r, cc.y + sinf(ang) * r);
        }
        dl->AddConvexPolyFilled(star, 10, GC(IM_COL32(255, 206, 84, 255), alpha));
    }
    ImGui::PopID();
    return hit;
}

// Lays cards out left to right: call next() for each card's corner, then
// finish() to move the page below the last row.
struct CardGrid
{
    float w, h, gap;
    int cols, n = 0;
    float y0;
    CardGrid(float minW, float cardH, float gap_ = 8.f) : h(cardH), gap(gap_), y0(g_RowY)
    {
        cols = (int)Maxf(1.f, (g_ContentR - g_ContentL + gap) / (minW + gap));
        w = (g_ContentR - g_ContentL - gap * (cols - 1)) / cols;
    }
    ImVec2 next()
    {
        const ImVec2 at(g_ContentL + (n % cols) * (w + gap), y0 + (n / cols) * (h + gap));
        ++n;
        return at;
    }
    void finish() { g_RowY = y0 + ((n + cols - 1) / cols) * (h + gap) + 4.f; }
};

// Weapon groups for the chips: the menu's categories folded into four.
static const char* const kWeaponGroups[] = { "All", "Primary", "Secondary", "Melee", "Utility" };
static bool InWeaponGroup(const std::string& weapon, int group)
{
    if (group <= 0) return true;
    const char* c = skinchanger::category_of(weapon);
    switch (group)
    {
    case 1: return !strcmp(c, "Rifles") || !strcmp(c, "Marksman") || !strcmp(c, "Shotguns") || !strcmp(c, "Heavy");
    case 2: return !strcmp(c, "Pistols");
    case 3: return !strcmp(c, "Melee");
    default: return !strcmp(c, "Utility");
    }
}

static int  g_SkinGroup = 0, g_SkinFilter = 0, g_SkinSort = 0, g_SkinRarity = 0;
static char g_SkinWeaponSearch[48] = {};
static bool g_SkinTools = false;

static void DrawMiscSkins(bool embedded = false)
{
    if (!embedded) PageHeader("Misc", "Movement & utility tweaks.", nullptr);
    skinchanger::note_ui_open();

    if (skinchanger::catalog_version() != g_SkinCat.version)
        skinchanger::copy_catalog(g_SkinCat);
    const std::vector<skinchanger::AppliedInfo> applied = skinchanger::applied();

    SectionHead("Skin Changer");
    RowToggle("sk_on", "Skin Changer", &settings::skins::enabled,
              "Swaps the weapon models the client clones from - only you see it");
    {
        bool ok = false;
        const std::string st = skinchanger::status(&ok);
        StatusRow("Status", st.c_str(), ok);
    }
    // Picks waiting for the owned-skin step, one wrapped line each.
    for (const skinchanger::PendingCode& p : skinchanger::pending_code())
    {
        std::string text;
        if (p.loaded)
            text = p.skin + " code is loaded - switch back to the default " + p.weapon + " now";
        else if (!p.equipped.empty())
            text = p.skin + ": hold your " + p.equipped + " once to load its code";
        else if (p.blocks && p.weapon == "Gunblade")
            text = p.skin + " waits for its code - equip any " + p.weapon + " skin you own, hold it once, then switch back to the default";
        else if (p.blocks)
            // Medkit skins and Keynade: the default code cannot drive their
            // parts (tested: models around the camera, shards over the screen).
            text = p.skin + " can't go on the default " + p.weapon + ": the default code can't drive its parts, so it breaks. It works over any "
                 + p.weapon + " skin you own, or force it with Apply Mismatched Skins Anyway (it will look broken)";
        else
            text = p.skin + " is on, with its sounds and animations. Optional: its " + p.extras
                 + " show once its code is loaded (hold an owned " + p.weapon + " skin once)";
        // A pick that is on and only missing extras is a hint, not a warning.
        StatusRow(p.weapon.c_str(), text.c_str(), p.loaded, !p.blocks && !p.loaded);
    }
    RowToggle("sk_reapply", "Re-apply After Respawn", &settings::skins::auto_reapply,
              "puts your picks back when a new match rebuilds the viewmodels");
    RowToggle("sk_misfit", "Apply Mismatched Skins Anyway", &settings::skins::allow_misfit,
              "Medkit skins and Keynade go on the default weapon without the owned-skin step - they look broken until their code loads");
    {
        // The everyday actions up front; the diagnostics behind a toggle.
        const float gap = 8.f, bx = g_ContentL, by = g_RowY;
        if (ButtonControl("sk_respawn", ImVec2(bx, by), ImVec2(170.f, 32.f), "Respawn to Apply", true))
            skinchanger::request_respawn();
        if (ButtonControl("sk_resetall", ImVec2(bx + 170.f + gap, by), ImVec2(130.f, 32.f), "Clear All Picks"))
            skinchanger::request_restore_all();
        if (ButtonControl("sk_tools", ImVec2(bx + 308.f + gap, by), ImVec2(120.f, 32.f), g_SkinTools ? "Hide Tools" : "Tools"))
            g_SkinTools = !g_SkinTools;
        g_RowY = by + 32.f + 10.f;
        if (g_SkinTools)
        {
            const float bw = 110.f, y = g_RowY;
            if (ButtonControl("sk_rescan", ImVec2(bx, y), ImVec2(bw, 28.f), "Rescan")) skinchanger::request_rescan();
            if (ButtonControl("sk_dump", ImVec2(bx + (bw + gap), y), ImVec2(bw, 28.f), "Dump")) skinchanger::request_dump();
            if (ButtonControl("sk_audit", ImVec2(bx + 2.f * (bw + gap), y), ImVec2(bw, 28.f), "Audit")) skinchanger::request_audit();
            if (ButtonControl("sk_probe", ImVec2(bx + 3.f * (bw + gap), y), ImVec2(bw, 28.f), "Probe")) skinchanger::request_probe();
            if (ButtonControl("sk_effects", ImVec2(bx + 4.f * (bw + gap), y), ImVec2(bw, 28.f), "Effects")) skinchanger::request_effects_dump();
            g_RowY = y + 28.f + 10.f;
        }
    }

    if (g_SkinCat.weapons.empty())
    {
        NoteRow("No weapons found yet - join a match (Tools > Rescan)");
        return;
    }

    SectionHead("Weapon");
    RowToggle("sk_follow", "Follow Held Weapon", &settings::skins::follow_held,
              "the weapon below switches to the one in your hand");
    {
        // Off by default (saved in configs).  When on, only a weapon held for
        // 1.5 s moves the list, so a quick melee (F) or quick utility (G)
        // press does not, and never while a dropdown, the search box or
        // anything else in the menu is in use.
        const std::string held = skinchanger::held_weapon();
        const double now = ImGui::GetTime();
        if (held != g_SkinHeldPending)
        {
            g_SkinHeldPending = held;
            g_SkinHeldSince = now;
        }
        if (settings::skins::follow_held && !held.empty() && held != g_SkinHeldSeen
            && now - g_SkinHeldSince >= 1.5 && !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
        {
            g_SkinHeldSeen = held;
            g_SkinWeaponName = held;
            g_SkinGroup = 0;
        }
    }

    // What is picked per weapon: the worker's applied list, plus picks still
    // on their way (shown the same, since the card is the user's choice).
    std::unordered_map<std::string, std::string> picked;
    for (const auto& a : applied) picked[a.weapon] = a.skin;

    // ---- weapon grid --------------------------------------------------------
    ChipRow("sk_groups", kWeaponGroups, 5, &g_SkinGroup);
    SearchField("sk_wsearch", ImVec2(g_ContentL, g_RowY), g_ContentR - g_ContentL, 32.f, g_SkinWeaponSearch,
                sizeof g_SkinWeaponSearch, "search weapons");
    g_RowY += 32.f + 12.f;

    std::vector<const std::string*> weps;
    for (const std::string& w : g_SkinCat.weapons)
        if (InWeaponGroup(w, g_SkinGroup) && ContainsNoCase(w, g_SkinWeaponSearch)) weps.push_back(&w);
    if (weps.empty())
    {
        NoteRow("No weapon matches");
        return;
    }
    bool found = false;
    for (const auto* w : weps) found |= *w == g_SkinWeaponName;
    if (!found && g_SkinWeaponName.empty()) g_SkinWeaponName = *weps.front();

    {
        CardGrid grid(112.f, 92.f);
        int idx = 0;
        for (const auto* w : weps)
        {
            auto pk = picked.find(*w);
            CardInfo ci;
            ci.name = w->c_str();
            ci.sub = pk != picked.end() ? pk->second.c_str() : "Default";
            ci.on = *w == g_SkinWeaponName;
            ci.tint = IM_COL32(150, 160, 180, 255);
            ci.thumb = itemthumbs::get(*w);
            if (pk != picked.end()) { ci.badge = "SKIN"; ci.badgeCol = g_T.pillActive; }
            if (CosmeticCard(20000 + idx++, grid.next(), ImVec2(grid.w, grid.h), ci) == 1)
                g_SkinWeaponName = *w;
        }
        grid.finish();
    }
    const std::string weapon = g_SkinWeaponName;
    const auto wearIt = picked.find(weapon);
    const char* wearing = wearIt != picked.end() ? wearIt->second.c_str() : nullptr;

    // ---- skin grid ----------------------------------------------------------
    SectionHead((weapon + " skins").c_str());
    StatusRow("Wearing", wearing ? wearing : "Default", wearing != nullptr);
    {
        static const char* const kFilters[] = { "All", "Favourites", "With effects" };
        static const char* const kSorts[] = { "A - Z", "Favourites first" };
        ChipRow("sk_filter", kFilters, 3, &g_SkinFilter);
        // Rarity, from the game's own item info (shown once it has been read).
        static const char* const kSkinRarities[] = { "Any rarity", "Common", "Rare", "Legendary", "Mythical", "Unique", "Genuine", "Unobtainable" };
        ChipRow("sk_rarity", kSkinRarities, 8, &g_SkinRarity);
        ChipRow("sk_sort", kSorts, 2, &g_SkinSort);
        SearchField("sk_search", ImVec2(g_ContentL, g_RowY), g_ContentR - g_ContentL, 32.f, g_SkinSearch,
                    sizeof g_SkinSearch, "search skins");
        g_RowY += 32.f + 10.f;
    }

    std::vector<const skinchanger::SkinInfo*> list;
    for (const auto& s : g_SkinCat.skins)
    {
        if (s.weapon != weapon || !ContainsNoCase(s.name, g_SkinSearch)) continue;
        if (g_SkinFilter == 1 && !skinchanger::is_favourite(s.name)) continue;
        if (g_SkinFilter == 2 && !skinchanger::skin_extras(s.name)) continue;
        if (g_SkinRarity > 0)
        {
            static const char* const kR[] = { "", "Common", "Rare", "Legendary", "Mythical", "Unique", "Genuine", "Unobtainable" };
            if (skinchanger::skin_rarity(s.name) != kR[g_SkinRarity]) continue;
        }
        list.push_back(&s);
    }
    if (g_SkinSort == 1)
        std::stable_sort(list.begin(), list.end(), [](const skinchanger::SkinInfo* a, const skinchanger::SkinInfo* b) {
            return skinchanger::is_favourite(a->name) > skinchanger::is_favourite(b->name); });

    {
        const float gap = 8.f, bx = g_ContentL, by = g_RowY;
        (void)gap;
        if (ButtonControl("sk_default", ImVec2(bx, by), ImVec2(140.f, 30.f), "Restore Default") && wearing)
            skinchanger::request_restore(weapon);
        g_RowY = by + 30.f + 12.f;
    }

    if (list.empty())
        NoteRow(g_SkinSearch[0] || g_SkinFilter ? "No skin matches" : "No skins loaded for this weapon yet");
    else
    {
        CardGrid grid(128.f, 118.f);
        {
            CardInfo rnd;
            rnd.name = "Random";
            rnd.shuffle = true;
            if (CosmeticCard(29999, grid.next(), ImVec2(grid.w, grid.h), rnd) == 1)
                skinchanger::request_apply(weapon, list[(size_t)(ImGui::GetTime() * 1000.0) % list.size()]->name);
        }
        int idx = 0;
        for (const auto* s : list)
        {
            const char* fx = skinchanger::skin_extras(s->name);
            CardInfo ci;
            ci.name = s->name.c_str();
            ci.thumb = itemthumbs::get(s->name);
            ci.on = wearing && s->name == wearing;
            ci.fav = skinchanger::is_favourite(s->name);
            const std::string rar = skinchanger::skin_rarity(s->name);
            ci.sub = ci.on ? "equipped" : (rar.empty() ? nullptr : rar.c_str());
            if (!rar.empty()) { ci.subCol = RarityColour(rar.c_str()); ci.tint = ci.subCol; }
            if (fx) { ci.badge = "FX"; ci.badgeCol = IM_COL32(120, 220, 255, 255); }
            const int hit = CosmeticCard(30000 + idx++, grid.next(), ImVec2(grid.w, grid.h), ci);
            if (hit == 1)
            {
                if (ci.on) skinchanger::request_restore(weapon);
                else skinchanger::request_apply(weapon, s->name);
            }
            else if (hit == 2)
                skinchanger::toggle_favourite(s->name);
            if (ImGui::IsItemHovered() && fx)
                Tip((std::string("Its code adds: ") + fx).c_str());
        }
        grid.finish();
    }
    NoteRow("Click to pick, click again to restore, right-click to favourite.  FX = the skin's code adds effects.");
    NoteRow("Weapons are built once per spawn: press Respawn to Apply to see picks now");
}

// ---- Wrap Changer ----------------------------------------------------------
//
// The menu side of the wrap changer in features/misc/SkinChanger.cpp: picks a
// wrap per weapon (or one for every weapon) and shows what the worker could
// put on.  The wrap list is the client's own (WrapNames.h).

static int  g_WrapCategory = 0, g_WrapWeapon = 0, g_WrapRarity = 0;
static char g_WrapSearch[48] = {};
static std::string g_WrapWeaponName;

static void DrawMiscWraps(bool embedded = false)
{
    if (!embedded) PageHeader("Misc", "Movement & utility tweaks.", nullptr);
    skinchanger::note_ui_open();
    {
        // Wrap swatches: each wrap's first texture through the thumbnail cache.
        static bool s_ids = false;
        if (!s_ids)
        {
            s_ids = true;
            std::unordered_map<std::string, std::string> ids;
            for (const auto& w : wrapnames::kWraps) if (w.texture[0]) ids[w.name] = w.texture;
            itemthumbs::set_ids(std::move(ids));
        }
    }
    if (skinchanger::catalog_version() != g_SkinCat.version)
        skinchanger::copy_catalog(g_SkinCat);

    SectionHead("Wrap Changer");
    RowToggle("wr_on", "Wrap Changer", &settings::wraps::enabled,
              "shows a picked wrap in place of the one equipped - only you see it");
    {
        bool ok = false;
        const std::string st = skinchanger::wrap_status(&ok);
        StatusRow("Status", st.c_str(), ok);
    }
    NoteRow("Needs a wrap you own equipped on the weapon (it is the one replaced), and \"Wraps Disabled\" off in the Rivals settings");
    NoteRow("Weapons wearing the same equipped wrap share one slot and show the same pick - equip different wraps you own to choose them separately");
    {
        const float bw = 160.f, gap = 8.f, bx = g_ContentL, by = g_RowY;
        if (ButtonControl("wr_respawn", ImVec2(bx, by), ImVec2(bw, 30.f), "Respawn to Apply"))
            skinchanger::request_respawn();
        if (ButtonControl("wr_resetall", ImVec2(bx + bw + gap, by), ImVec2(bw, 30.f), "Clear All Wraps"))
        {
            skinchanger::request_wrap_clear_all();
            settings::wraps::apply_all = false;
        }
        g_RowY = by + 30.f + 8.f;
    }

    std::string weapon;
    {
        SectionHead("Weapon");
        if (g_SkinCat.weapons.empty())
        {
            NoteRow("No weapons found yet - join a match");
            return;
        }
        ChipRow("wr_groups", kWeaponGroups, 5, &g_WrapCategory);
        std::vector<const std::string*> weps;
        for (const std::string& w : g_SkinCat.weapons)
            if (InWeaponGroup(w, g_WrapCategory)) weps.push_back(&w);
        if (weps.empty()) { NoteRow("Nothing in this group"); return; }
        if (g_WrapWeaponName.empty()) g_WrapWeaponName = *weps.front();
        CardGrid grid(112.f, 92.f);
        int idx = 0;
        for (const auto* w : weps)
        {
            const std::string pk = skinchanger::wrap_pick(*w);
            CardInfo ci;
            ci.name = w->c_str();
            ci.sub = pk.empty() ? "no pick" : (pk == skinchanger::kNoWrap ? "No Wrap" : pk.c_str());
            ci.on = *w == g_WrapWeaponName;
            ci.tint = IM_COL32(150, 160, 180, 255);
            ci.thumb = itemthumbs::get(*w);
            if (!pk.empty() && pk != skinchanger::kNoWrap) { ci.badge = "WRAP"; ci.badgeCol = g_T.pillActive; }
            if (CosmeticCard(40000 + idx++, grid.next(), ImVec2(grid.w, grid.h), ci) == 1)
                g_WrapWeaponName = *w;
        }
        grid.finish();
        weapon = g_WrapWeaponName;
        const std::string pick = skinchanger::wrap_pick(weapon);
        StatusRow("Picked", pick.empty() ? "nothing (your equipped wrap)" : (pick == skinchanger::kNoWrap ? "No Wrap (your equipped wrap)" : pick.c_str()),
                  !pick.empty());
        // Weapons that share this one's equipped wrap share its slot.
        const std::string eq = skinchanger::wrap_equipped(weapon);
        const std::vector<std::string> shared = skinchanger::wrap_sharing(weapon);
        if (!eq.empty())
        {
            std::string t = "wears " + eq;
            if (!shared.empty())
            {
                t += " - shared with ";
                for (std::size_t i = 0; i < shared.size() && i < 6; ++i) t += (i ? ", " : "") + shared[i];
                if (shared.size() > 6) t += " +" + std::to_string(shared.size() - 6);
                t += ", so they show the same pick";
            }
            StatusRow("Equipped", t.c_str(), true, true);
        }
        if (!g_SkinCat.weapons.empty() && !pick.empty() && pick != skinchanger::kNoWrap
            && RowButton("wr_allbtn", "Use on All Weapons"))
            skinchanger::request_wrap_all(pick, g_SkinCat.weapons);
    }

    SectionHead("Wraps");
    static const char* kRarities[] = { "All", "Common", "Rare", "Legendary", "Mythical", "Unique", "Genuine", "Unobtainable" };
    static const char* const kWrapSorts[] = { "A - Z", "Rarity", "Favourites first", "Animated first" };
    static int s_wrapSort = 0;
    ChipRow("wr_rarity", kRarities, (int)(sizeof kRarities / sizeof kRarities[0]), &g_WrapRarity);
    ChipRow("wr_sort", kWrapSorts, 4, &s_wrapSort);
    SearchField("wr_search", ImVec2(g_ContentL, g_RowY), g_ContentR - g_ContentL, 32.f, g_WrapSearch, sizeof g_WrapSearch, "search wraps");
    g_RowY += 32.f + 12.f;

    const std::string current = skinchanger::wrap_pick(weapon);
    std::vector<const wrapnames::Wrap*> list;
    for (const wrapnames::Wrap& w : wrapnames::kWraps)
        if ((g_WrapRarity == 0 || !strcmp(w.rarity, kRarities[g_WrapRarity])) && ContainsNoCase(w.name, g_WrapSearch))
            list.push_back(&w);
    auto rank = [](const char* r) {
        static const char* order[] = { "Common", "Rare", "Legendary", "Mythical", "Unique", "Genuine", "Unobtainable" };
        for (int i = 0; i < 7; i++) if (!strcmp(r, order[i])) return i;
        return 7;
    };
    if (s_wrapSort == 1) std::stable_sort(list.begin(), list.end(), [&](auto a, auto b) { return rank(a->rarity) < rank(b->rarity); });
    if (s_wrapSort == 2) std::stable_sort(list.begin(), list.end(), [](auto a, auto b) { return skinchanger::is_favourite(a->name) > skinchanger::is_favourite(b->name); });
    if (s_wrapSort == 3) std::stable_sort(list.begin(), list.end(), [](auto a, auto b) { return a->animated > b->animated; });

    if (list.empty()) NoteRow("No wrap matches");
    else
    {
        CardGrid grid(124.f, 112.f);
        int idx = 0;
        // "No Wrap" first: this weapon keeps its own equipped wrap, saved as
        // an explicit choice; other weapons are not touched.
        {
            CardInfo nw;
            nw.name = "No Wrap"; nw.nothing = true;
            nw.sub = "keep yours";
            nw.tint = IM_COL32(150, 156, 170, 255);
            nw.on = current == skinchanger::kNoWrap;
            if (CosmeticCard(49999, grid.next(), ImVec2(grid.w, grid.h), nw) == 1 && !weapon.empty())
                skinchanger::request_wrap(weapon, skinchanger::kNoWrap);
        }
        for (const auto* w : list)
        {
            CardInfo ci;
            ci.name = w->name;
            ci.sub = w->rarity;
            ci.tint = RarityColour(w->rarity); ci.subCol = ci.tint;
            ci.wrap = true;
            ci.swatchRgb = IM_COL32(w->r, w->g, w->b, 0);
            ci.thumb = itemthumbs::get(w->name);
            ci.on = current == w->name;
            ci.fav = skinchanger::is_favourite(w->name);
            if (w->animated) { ci.badge = "ANIM"; ci.badgeCol = IM_COL32(255, 214, 110, 255); }
            const int hit = CosmeticCard(50000 + idx++, grid.next(), ImVec2(grid.w, grid.h), ci);
            if (hit == 1 && !weapon.empty())
            {
                if (ci.on) skinchanger::request_wrap_clear(weapon);
                else skinchanger::request_wrap(weapon, w->name);
            }
            else if (hit == 2)
                skinchanger::toggle_favourite(w->name);
        }
        grid.finish();
    }
    NoteRow("Click to pick, click again to clear, right-click to favourite.  ANIM = animated wrap.");
    const std::vector<skinchanger::WrapRow> rows = skinchanger::wrap_rows();
    if (!rows.empty())
    {
        SectionHead("Applied");
        for (const auto& r : rows)
        {
            const std::string text = r.pick + (r.equipped.empty() ? "" : " (replaces " + r.equipped + ")") + ": " + r.note;
            StatusRow(r.weapon.c_str(), text.c_str(), r.on);
        }
    }
}

// ---- Cosmetics ---------------------------------------------------------------
//
// One page for skins and wraps: a type switch on top, one weapon selection
// shared by both grids.  The two engines underneath are unchanged.

static int g_CosmeticType = 0;

static void DrawMiscCosmetics()
{
    PageHeader("Misc", "Skins and wraps - click a weapon, then a cosmetic.", nullptr);
    if (ButtonControl("cos_openwin", ImVec2(g_ContentL, g_RowY), ImVec2(190.f, 32.f), settings::skins::window_open ? "Close Cosmetics Window" : "Open Cosmetics Window", true))
        settings::skins::window_open = !settings::skins::window_open;
    g_RowY += 42.f;
    {
        // The hotkey box sits right after its label, not at the far edge.
        const float h = 34.f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        TxtBold(dl, "Window Hotkey", ImVec2(g_ContentL, g_RowY + (h - RowNameH()) * 0.5f), GC(g_T.textPrimary));
        const float lw = TSize(g_FontBold ? g_FontBold : g_FontRegular, "Window Hotkey").x;
        KeybindControlVk("cos_winkey", ImVec2(g_ContentL + lw + 14.f, g_RowY + (h - 28.f) * 0.5f), ImVec2(96.f, 28.f),
            &settings::skins::window_key);
        g_RowY += h + K::RowGap;
    }
    static const char* const kTypes[] = { "Skins", "Wraps" };
    ChipRow("cos_type", kTypes, 2, &g_CosmeticType);
    if (g_CosmeticType == 0)
    {
        DrawMiscSkins(true);
        g_WrapWeaponName = g_SkinWeaponName;
        g_WrapCategory = g_SkinGroup;
    }
    else
    {
        if (!g_SkinWeaponName.empty()) g_WrapWeaponName = g_SkinWeaponName;
        g_WrapCategory = g_SkinGroup;
        DrawMiscWraps(true);
        g_SkinWeaponName = g_WrapWeaponName;
        g_SkinGroup = g_WrapCategory;
    }
}

// ---- Cosmetics window --------------------------------------------------------
//
// The standalone changer: one compact, draggable window like a locker.  Weapon
// grid, item grid (Random first), Skin / Wrap switch, Apply to all, Reset,
// Close.  It remembers where it was left; Esc closes it.  The same engines
// and config keys as the Misc > Cosmetics page.

static char g_CosWeaponFilter[48] = {}, g_CosItemFilter[48] = {};
static std::string g_CosLastWrap;

// Lays `n` cards out in a scrolling child `rows` rows tall, 6 per row.
template <class F>
static void CosGrid(const char* id, int n, float cardH, int rows, F&& draw)
{
    const float gap = 8.f;
    ImGui::BeginChild(id, ImVec2(0.f, rows * (cardH + gap) - gap + 4.f), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float wAvail = ImGui::GetContentRegionAvail().x;
    const float w = (wAvail - gap * 5.f) / 6.f;
    for (int i = 0; i < n; ++i)
        draw(i, ImVec2(start.x + (i % 6) * (w + gap), start.y + (i / 6) * (cardH + gap)), ImVec2(w, cardH));
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(wAvail, ((n + 5) / 6) * (cardH + gap) - gap));
    ImGui::EndChild();
}

static void DrawCosmeticsWindow()
{
    if (!settings::skins::window_open) return;
    skinchanger::note_ui_open();
    if (skinchanger::catalog_version() != g_SkinCat.version)
        skinchanger::copy_catalog(g_SkinCat);

    const float W = 760.f, H = 760.f;
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    if (settings::skins::window_x < 0.f) { settings::skins::window_x = (ds.x - W) * 0.5f; settings::skins::window_y = (ds.y - H) * 0.5f; }
    ImGui::SetNextWindowPos(ImVec2(settings::skins::window_x, settings::skins::window_y), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(W, H), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.f, 14.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    if (!ImGui::Begin("Cosmetics##aether", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar))
    {
        ImGui::End(); ImGui::PopStyleColor(); ImGui::PopStyleVar(3);
        return;
    }
    // Always above the main panel: its rows were drawn through the window.
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    const ImVec2 wp = ImGui::GetWindowPos();
    settings::skins::window_x = wp.x;
    settings::skins::window_y = wp.y;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 w1(wp.x + W, wp.y + H);
    if (ImGui::IsMouseHoveringRect(wp, w1, false)) uifx::trail_blocked() = true;
    DrawBackdropRect(dl, wp, w1, 16.f);
    // The main panel's own dark plate, never lighter than it: SlateFill() is a
    // white wash meant for controls and turned this window near-white with
    // No Transparency on.  The window sits outside the panel's frost capture,
    // so it keeps enough of its own body to stay dark over a bright scene.
    {
        ImU32 bg = g_T.windowBg;
        const int a = (int)((bg >> IM_COL32_A_SHIFT) & 0xFF);
        (void)a;
        bg = (bg & 0x00FFFFFFu) | IM_COL32_A_MASK;   // fully opaque: nothing of the panel shows through
        dl->AddRectFilled(wp, w1, GC(bg), 16.f);
    }
    GradV(dl, wp, w1, 16.f, GC(IM_COL32(255, 255, 255, 12)), GC(IM_COL32(255, 255, 255, 0)));
    dl->AddRect(wp, w1, GC(IM_COL32(255, 255, 255, 28)), 16.f, 0, g_T.borderThickness);

    // The page helpers lay out against g_ContentL/R and g_RowY; point them at
    // this window for the duration.
    const float saveL = g_ContentL, saveR = g_ContentR, saveY = g_RowY;
    g_ContentL = wp.x + 16.f;
    g_ContentR = w1.x - 16.f;
    g_RowY = wp.y + 14.f;

    TxtBold(dl, "Cosmetics", ImVec2(g_ContentL, g_RowY), GC(g_T.textPrimary), false);
    if (ButtonControl("cosw_x", ImVec2(g_ContentR - 30.f, g_RowY - 3.f), ImVec2(30.f, 26.f), nullptr, false, "x"))
        settings::skins::window_open = false;
    g_RowY += 34.f;

    static const char* const kTypes[] = { "Skins", "Wraps" };
    ChipRow("cosw_type", kTypes, 2, &g_CosmeticType);
    const bool wraps = g_CosmeticType == 1;

    // Weapons.
    SearchField("cosw_wf", ImVec2(g_ContentL, g_RowY), g_ContentR - g_ContentL, 30.f, g_CosWeaponFilter, sizeof g_CosWeaponFilter, "weapon filter");
    g_RowY += 38.f;
    std::unordered_map<std::string, std::string> picked;
    for (const auto& a : skinchanger::applied()) picked[a.weapon] = a.skin;
    std::vector<const std::string*> weps;
    for (const std::string& w : g_SkinCat.weapons)
        if (ContainsNoCase(w, g_CosWeaponFilter)) weps.push_back(&w);
    if (g_SkinWeaponName.empty() && !weps.empty()) g_SkinWeaponName = *weps.front();
    ImGui::SetCursorScreenPos(ImVec2(g_ContentL, g_RowY));
    CosGrid("##cosw_weps", (int)weps.size(), 92.f, 2, [&](int i, ImVec2 at, ImVec2 sz) {
        const std::string& w = *weps[(size_t)i];
        CardInfo ci;
        ci.name = w.c_str();
        ci.thumb = itemthumbs::get(w);
        ci.on = w == g_SkinWeaponName;
        ci.tint = IM_COL32(150, 160, 180, 255);
        const std::string wrapPick = skinchanger::wrap_pick(w);
        auto pk = picked.find(w);
        if (!wraps && pk != picked.end()) { ci.badge = "SKIN"; ci.badgeCol = g_T.pillActive; }
        if (wraps && !wrapPick.empty()) { ci.badge = "WRAP"; ci.badgeCol = g_T.pillActive; }
        if (CosmeticCard(60000 + i, at, sz, ci) == 1) g_SkinWeaponName = w;
    });
    g_RowY = ImGui::GetCursorScreenPos().y + 8.f;
    if (g_SkinCat.weapons.empty())
    {
        Txt(dl, g_FontSmall, ImVec2(g_ContentL, g_RowY - 150.f), GC(g_T.textFaint), "No weapons yet - join a match");
    }
    const std::string weapon = g_SkinWeaponName;
    g_WrapWeaponName = weapon;

    // Items.
    SearchField("cosw_if", ImVec2(g_ContentL, g_RowY), g_ContentR - g_ContentL, 30.f, g_CosItemFilter, sizeof g_CosItemFilter, wraps ? "wrap filter" : "skin filter");
    g_RowY += 38.f;
    ImGui::SetCursorScreenPos(ImVec2(g_ContentL, g_RowY));
    if (!wraps)
    {
        auto pk = picked.find(weapon);
        const std::string wearing = pk != picked.end() ? pk->second : std::string();
        std::vector<const skinchanger::SkinInfo*> list;
        for (const auto& s : g_SkinCat.skins)
            if (s.weapon == weapon && ContainsNoCase(s.name, g_CosItemFilter)) list.push_back(&s);
        CosGrid("##cosw_items", (int)list.size() + 1, 112.f, 2, [&](int i, ImVec2 at, ImVec2 sz) {
            if (i == 0)
            {
                CardInfo rnd; rnd.name = "Random"; rnd.sub = "any"; rnd.shuffle = true;
                if (CosmeticCard(70000, at, sz, rnd) == 1 && !list.empty())
                    skinchanger::request_apply(weapon, list[(size_t)(ImGui::GetTime() * 1000.0) % list.size()]->name);
                return;
            }
            const auto* s = list[(size_t)(i - 1)];
            CardInfo ci;
            ci.name = s->name.c_str();
            ci.thumb = itemthumbs::get(s->name);
            ci.on = s->name == wearing;
            ci.fav = skinchanger::is_favourite(s->name);
            const std::string rar = skinchanger::skin_rarity(s->name);
            if (!rar.empty()) { ci.sub = rar.c_str(); ci.subCol = RarityColour(rar.c_str()); }
            if (skinchanger::skin_extras(s->name)) { ci.badge = "FX"; ci.badgeCol = IM_COL32(120, 220, 255, 255); }
            const int hit = CosmeticCard(70000 + i, at, sz, ci);
            if (hit == 1) { if (ci.on) skinchanger::request_restore(weapon); else skinchanger::request_apply(weapon, s->name); }
            else if (hit == 2) skinchanger::toggle_favourite(s->name);
        });
    }
    else
    {
        const std::string current = skinchanger::wrap_pick(weapon);
        std::vector<const wrapnames::Wrap*> list;
        for (const auto& w : wrapnames::kWraps)
            if (ContainsNoCase(w.name, g_CosItemFilter)) list.push_back(&w);
        // Card 0 is "No Wrap" (this weapon keeps its own equipped wrap, saved
        // as an explicit choice), card 1 Random, then the wraps.
        CosGrid("##cosw_items", (int)list.size() + 2, 112.f, 2, [&](int i, ImVec2 at, ImVec2 sz) {
            auto pickWrap = [&](const char* name) {
                g_CosLastWrap = name;
                if (!weapon.empty()) skinchanger::request_wrap(weapon, name);
            };
            if (i == 0)
            {
                CardInfo nw; nw.name = "No Wrap"; nw.nothing = true; nw.sub = "keep yours";
                nw.tint = IM_COL32(150, 156, 170, 255);
                nw.on = current == skinchanger::kNoWrap;
                if (CosmeticCard(79999, at, sz, nw) == 1 && !weapon.empty())
                    skinchanger::request_wrap(weapon, skinchanger::kNoWrap);
                return;
            }
            if (i == 1)
            {
                CardInfo rnd; rnd.name = "Random"; rnd.sub = "any"; rnd.shuffle = true;
                if (CosmeticCard(80000, at, sz, rnd) == 1 && !list.empty())
                    pickWrap(list[(size_t)(ImGui::GetTime() * 1000.0) % list.size()]->name);
                return;
            }
            const auto* w = list[(size_t)(i - 2)];
            CardInfo ci;
            ci.name = w->name;
            ci.sub = w->rarity;
            ci.tint = RarityColour(w->rarity); ci.subCol = ci.tint;
            ci.wrap = true;
            ci.swatchRgb = IM_COL32(w->r, w->g, w->b, 0);
            ci.thumb = itemthumbs::get(w->name);
            ci.on = current == w->name;
            ci.fav = skinchanger::is_favourite(w->name);
            if (w->animated) { ci.badge = "ANIM"; ci.badgeCol = IM_COL32(255, 214, 110, 255); }
            const int hit = CosmeticCard(80000 + i, at, sz, ci);
            if (hit == 1)
            {
                if (ci.on) { if (!weapon.empty()) skinchanger::request_wrap_clear(weapon); }
                else pickWrap(w->name);
            }
            else if (hit == 2) skinchanger::toggle_favourite(w->name);
        });
    }
    g_RowY = ImGui::GetCursorScreenPos().y + 10.f;

    // Actions.
    {
        const float bw = (g_ContentR - g_ContentL - 8.f) * 0.5f;
        if (wraps)
        {
            // One-shot: writes the selected weapon's wrap as every weapon's pick.
            const std::string sel = skinchanger::wrap_pick(weapon);
            const bool can = !sel.empty() && sel != skinchanger::kNoWrap;
            // Only offered when there is a wrap to use: as a dead button it
            // read as a hint.
            if (can)
            {
                if (ButtonControl("cosw_all", ImVec2(g_ContentL, g_RowY), ImVec2(g_ContentR - g_ContentL, 30.f),
                        ("Use " + sel + " on all weapons").c_str()))
                    skinchanger::request_wrap_all(sel, g_SkinCat.weapons);
            }
            else
                Txt(dl, g_FontSmall, ImVec2(g_ContentL, g_RowY + 8.f), GC(g_T.textDim), "Pick a wrap for this weapon to use it on all weapons");
        }        else if (ButtonControl("cosw_respawn", ImVec2(g_ContentL, g_RowY), ImVec2(g_ContentR - g_ContentL, 30.f), "Respawn to Apply", true))
            skinchanger::request_respawn();
        g_RowY += 38.f;
        if (ButtonControl("cosw_reset", ImVec2(g_ContentL, g_RowY), ImVec2(bw, 30.f), "Reset to defaults"))
        {
            if (wraps) { skinchanger::request_wrap_clear_all(); settings::wraps::apply_all = false; g_CosLastWrap.clear(); }
            else skinchanger::request_restore_all();
        }
        if (ButtonControl("cosw_close", ImVec2(g_ContentL + bw + 8.f, g_RowY), ImVec2(bw, 30.f), "Close"))
            settings::skins::window_open = false;
        g_RowY += 38.f;
    }
    {
        bool ok = false;
        const std::string st = wraps ? skinchanger::wrap_status(&ok) : skinchanger::status(&ok);
        dl->PushClipRect(ImVec2(g_ContentL, g_RowY), ImVec2(g_ContentR, w1.y - 6.f), true);
        // Waiting or "pick something" states are hints, not errors.
        const bool waiting = _strnicmp(st.c_str(), "join a match", 12) == 0 || _strnicmp(st.c_str(), "pick ", 5) == 0 || _strnicmp(st.c_str(), "waiting", 7) == 0;
        Txt(dl, g_FontSmall, ImVec2(g_ContentL, g_RowY), GC(ok || waiting ? g_T.textDim : IM_COL32(232, 150, 96, 255)), st.c_str());
        Txt(dl, g_FontSmall, ImVec2(g_ContentL, g_RowY + g_FontSmall->FontSize + 4.f), GC(g_T.textFaint),
            "Click a weapon, then a cosmetic. Click again to clear, right-click to favourite. Drag anywhere to move, Esc to close.");
        dl->PopClipRect();
    }

    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape))
        settings::skins::window_open = false;

    g_ContentL = saveL; g_ContentR = saveR; g_RowY = saveY;
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}
