namespace HelpFig {

namespace M = FrameBar::Model;

struct Mark { int cell; bool below; int number; };

constexpr float kWidth = 548.0f;
constexpr float kSwatchH = 16.0f;

float Unit(float) { return Scale::Get().layoutScale; }

const Row* FindRows(int pane, const char* const* path, int depth, const char* first, int rows, int& count) {
    count = 0;
    RowListBuilder builder = PaneRowBuilder(pane);
    if (!builder) return nullptr;
    int n = 0;
    Row* list = builder(n);
    for (int d = 0; d < depth; ++d) {
        RowListBuilder next = nullptr;
        for (int i = 0; i < n; ++i)
            if (list[i].label && list[i].submenuBuilder && std::strcmp(list[i].label, path[d]) == 0) next = list[i].submenuBuilder;
        if (!next) return nullptr;
        list = next(n);
    }
    for (int i = 0; i < n; ++i) {
        if (list[i].label && std::strcmp(list[i].label, first) == 0) {
            count = (std::min)(rows, n - i);
            return list + i;
        }
    }
    return nullptr;
}

float PreviewHeight(const Row* rows, int count) {
    if (!rows || count <= 0) return 0.0f;
    const float layoutScale = Scale::Get().layoutScale;
    return RowPreviewHeight(rows, count, kWidth * layoutScale) / layoutScale + 8.0f;
}

void DrawPreview(ImDrawList* dl, float x, float y, float w, float h, const Row* rows, int count, int focus) {
    if (!rows) return;
    const float inset = Scale::Snap(12.0f * Unit(w));
    dl->AddRectFilled(ImVec2(x + inset - 4.0f, y), ImVec2(x + w - inset + 4.0f, y + h), Theme::kTabBand);
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    DrawRowPreview(dl, x + inset, y + 4.0f, w - inset * 2.0f, rows, count, focus);
    dl->PopClipRect();
}

void DrawMarker(ImDrawList* dl, int n, float cx, float y) {
    ImFont* font = Layout::BodyFont();
    if (!font) return;
    char text[4];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "%d", n);
    const float px = font->FontSize;
    const float w = Layout::MeasureTextW(font, px, text);
    Layout::DrawOutlinedText(dl, font, px, Scale::Snap(cx - w * 0.5f), Scale::Snap(y), Theme::kTextActive, text);
}

void DrawFrameBar(ImDrawList* dl, float x, float y, float w, float h, const M::View& view,
                  const Mark* marks, int markCount, int detail, const char* left, const char* right,
                  FrameBar::DrawCtx* out = nullptr) {
    const float s = Unit(w);
    const float sf = (std::min)(2.0f * s, w / (view.count * M::kPitch + 2.0f * M::kBarX));
    const float cellsW = view.count * M::kPitch * sf;
    const float ox = x + (w - cellsW) * 0.5f - M::kBarX * sf;
    const float barTop = y + h * 0.5f - (M::kRowPitch + M::kCellH) * sf * 0.5f;
    const float oy = barTop - M::kBarY * sf;
    if (out) *out = FrameBar::DrawCtx{ox, oy, sf};
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    FrameBar::Draw(dl, FrameBar::DrawCtx{ox, oy, sf}, view, true, left ? left : "", right ? right : "", detail);
    ImFont* font = Layout::BodyFont();
    const float numberH = font ? font->FontSize : 11.0f;
    for (int i = 0; i < markCount; ++i) {
        const Mark& m = marks[i];
        const float cx = ox + (M::kBarX + m.cell * M::kPitch + M::kCellW * 0.5f) * sf;
        const float my = m.below ? barTop + (M::kRowPitch + M::kCellH + 2.0f) * sf + 2.0f * s
                                 : barTop - 2.0f * sf - 2.0f * s - numberH;
        DrawMarker(dl, m.number, cx, my);
    }
    dl->PopClipRect();
}

void DrawSwatch(ImDrawList* dl, float x, float y, float w, float h, uint32_t first, uint32_t second, const char* text) {
    const float s = Unit(w);
    const float cw = 6.0f * s, ch = 11.0f * s;
    const float top = Scale::Snap(y + (h - ch) * 0.5f);
    float cx = x + 10.0f * s;
    for (uint32_t c : {first, second}) {
        if (!c) continue;
        dl->AddRectFilled(ImVec2(Scale::Snap(cx), top), ImVec2(Scale::Snap(cx + cw), Scale::Snap(top + ch)), c);
        cx += cw + 3.0f * s;
    }
    ImFont* font = Layout::BodyFont();
    if (!font) return;
    const float px = font->FontSize;
    Layout::DrawString(dl, font, px, Scale::Snap(x + 30.0f * s), Scale::Snap(y + (h - px) * 0.5f),
                       Theme::kTextInactive, I18n::Tr(text));
}

bool HideMirror() { return true; }

uint32_t KindColor(M::Kind k) { return FrameBar::CellColor(k, false); }

}
