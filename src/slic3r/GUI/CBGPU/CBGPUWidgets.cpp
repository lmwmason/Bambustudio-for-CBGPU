#include "CBGPUWidgets.hpp"
#include "slic3r/GUI/Widgets/Label.hpp"
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/datetime.h>
#include <algorithm>

namespace Slic3r {
namespace GUI {
namespace cbgpu {

const wxColour kBg(17, 18, 20), kTile(27, 28, 32), kTile2(41, 42, 47), kInk(243, 238, 232);
const wxColour kAccent(242, 140, 40), kOnAccent(17, 18, 20), kDanger(255, 107, 107), kOk(91, 211, 138), kInfo(108, 182, 255);
// t80/t60 are ink at 82%/62% over a tile; wxStaticText can't take alpha, so pre-blend.
const wxColour kT80 = over(kInk, 209, kTile), kT60 = over(kInk, 158, kTile);

wxColour with_alpha(const wxColour& c, int a) { return wxColour(c.Red(), c.Green(), c.Blue(), a); }
wxColour over(const wxColour& f, int a, const wxColour& b) {
    auto mix = [a](int x, int y) { return (x * a + y * (255 - a)) / 255; };
    return wxColour(mix(f.Red(), b.Red()), mix(f.Green(), b.Green()), mix(f.Blue(), b.Blue()));
}

wxString format_time(const std::string& iso) {
    if (iso.size() < 19) return wxString::FromUTF8(iso.c_str());
    wxDateTime dt;
    if (!dt.ParseFormat(wxString::FromUTF8(iso.substr(0, 19).c_str()), wxT("%Y-%m-%dT%H:%M:%S"))) return wxString::FromUTF8(iso.c_str());
    dt.MakeFromTimezone(wxDateTime::UTC);
    return dt.Format(wxT("%m-%d %H:%M"));
}

wxString printer_name_en(const std::string& name) {
    static const std::string ko = "\xED\x94\x84\xEB\xA6\xB0\xED\x84\xB0"; // "프린터"
    if (name.compare(0, ko.size(), ko) == 0) {
        std::string rest = name.substr(ko.size());
        while (!rest.empty() && rest.front() == ' ') rest.erase(0, 1);
        return wxString::FromUTF8(("Printer " + rest).c_str());
    }
    return wxString::FromUTF8(name.c_str());
}

wxString status_label_ko(const std::string& s) {
    if (s == "pending") return wxString::FromUTF8("Requested");
    if (s == "accepted") return wxString::FromUTF8("Accepted");
    if (s == "printing") return wxString::FromUTF8("Printing");
    if (s == "done") return wxString::FromUTF8("Done");
    if (s == "idle") return wxString::FromUTF8("Idle");
    if (s == "maintenance") return wxString::FromUTF8("Maintenance");
    return wxString::FromUTF8(s.c_str());
}
wxColour status_color(const std::string& s) {
    if (s == "printing" || s == "accepted") return kAccent;
    if (s == "done" || s == "idle") return kOk;
    if (s == "maintenance") return kDanger;
    return kInfo;
}

static void draw_round(wxGCDC& dc, const wxRect& r, double radius, const wxColour& fill, const wxColour& edge = wxColour(), double edge_w = 1.0) {
    dc.SetBrush(fill.IsOk() ? wxBrush(fill) : *wxTRANSPARENT_BRUSH);
    dc.SetPen(edge.IsOk() ? wxPen(edge, std::max(1, (int) edge_w)) : *wxTRANSPARENT_PEN);
    dc.DrawRoundedRectangle(r, radius);
}
static wxString ellipsize(wxDC& dc, wxString s, int max_w) {
    if (dc.GetTextExtent(s).x <= max_w) return s;
    while (s.length() > 1 && dc.GetTextExtent(s + wxT("…")).x > max_w) s.RemoveLast();
    return s + wxT("…");
}
static const wxColour kEdge = with_alpha(kInk, 26); // ink @ 10%

// ---------------- CgButton ----------------
CgButton::CgButton(wxWindow* parent, wxWindowID id, const wxString& label, Kind kind, int height)
    : wxControl(parent, id, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE), m_label(label), m_kind(kind), m_height(height)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetFont(Label::Head_14);
    SetCursor(wxCursor(wxCURSOR_HAND));
    Bind(wxEVT_PAINT, &CgButton::on_paint, this);
    Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent&) { m_hover = true; Refresh(); });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { m_hover = m_down = false; Refresh(); });
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) { if (IsEnabled()) { m_down = true; Refresh(); } });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) { bool fire_it = m_down && m_hover; m_down = false; Refresh(); if (fire_it) fire(); });
    SetMinSize(DoGetBestSize());
}
void CgButton::fire() {
    wxCommandEvent e(wxEVT_BUTTON, GetId());
    e.SetEventObject(this);
    GetEventHandler()->ProcessEvent(e);
}
bool CgButton::Enable(bool e) { bool r = wxControl::Enable(e); Refresh(); return r; }
void CgButton::SetLabel(const wxString& l) { m_label = l; InvalidateBestSize(); SetMinSize(DoGetBestSize()); Refresh(); }
wxSize CgButton::DoGetBestSize() const {
    wxClientDC dc(const_cast<CgButton*>(this));
    dc.SetFont(GetFont());
    return wxSize(dc.GetTextExtent(m_label).x + 36, m_height);
}
void CgButton::on_paint(wxPaintEvent&) {
    wxAutoBufferedPaintDC pdc(this);
    pdc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
    pdc.Clear();
    wxGCDC dc(pdc);
    const wxRect r(GetClientSize());
    const bool en = IsEnabled();
    wxColour fill, edge, text;
    switch (m_kind) {
    case Primary:
        fill = en ? (m_down ? over(kAccent, 215, kBg) : m_hover ? wxColour(246, 156, 64) : kAccent) : over(kAccent, 80, kBg);
        text = en ? kOnAccent : kT60; break;
    case Danger:
        fill = with_alpha(kDanger, en ? (m_hover ? 52 : 31) : 14); text = en ? kDanger : over(kDanger, 110, kBg); break;
    default:
        fill = m_hover && en ? kTile2 : kTile; edge = kEdge; text = en ? kInk : kT60; break;
    }
    draw_round(dc, r, r.height / 2.0, fill, edge);
    dc.SetFont(GetFont());
    dc.SetTextForeground(text);
    wxSize te = dc.GetTextExtent(m_label);
    dc.DrawText(m_label, (r.width - te.x) / 2, (r.height - te.y) / 2 + (m_down ? 1 : 0));
}

// ---------------- CgTabs ----------------
CgTabs::CgTabs(wxWindow* parent, const std::vector<wxString>& labels) : wxControl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE), m_labels(labels) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetFont(Label::Head_13);
    SetCursor(wxCursor(wxCURSOR_HAND));
    Bind(wxEVT_PAINT, &CgTabs::on_paint, this);
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) { int i = hit(e.GetPosition()); if (i >= 0 && i != m_sel) { m_sel = i; Refresh(); if (on_change) on_change(i); } });
    SetMinSize(DoGetBestSize());
}
void CgTabs::SetLabels(const std::vector<wxString>& l) { m_labels = l; InvalidateBestSize(); SetMinSize(DoGetBestSize()); Refresh(); }
void CgTabs::SetSelection(int i) { if (i >= 0 && i < (int) m_labels.size()) { m_sel = i; Refresh(); } }
wxSize CgTabs::DoGetBestSize() const {
    wxClientDC dc(const_cast<CgTabs*>(this));
    dc.SetFont(GetFont());
    int w = 0;
    for (auto& l : m_labels) w += dc.GetTextExtent(l).x + 32 + 8;
    return wxSize(w, 38);
}
int CgTabs::hit(const wxPoint& p) const {
    wxClientDC dc(const_cast<CgTabs*>(this));
    dc.SetFont(GetFont());
    int x = 0;
    for (size_t i = 0; i < m_labels.size(); ++i) {
        int w = dc.GetTextExtent(m_labels[i]).x + 32;
        if (p.x >= x && p.x < x + w) return (int) i;
        x += w + 8;
    }
    return -1;
}
void CgTabs::on_paint(wxPaintEvent&) {
    wxAutoBufferedPaintDC pdc(this);
    pdc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
    pdc.Clear();
    wxGCDC dc(pdc);
    dc.SetFont(GetFont());
    int x = 0;
    const int h = GetClientSize().y;
    for (size_t i = 0; i < m_labels.size(); ++i) {
        wxSize te = dc.GetTextExtent(m_labels[i]);
        wxRect r(x, 0, te.x + 32, h);
        bool sel = (int) i == m_sel;
        // selected = accent @16% + accent text (Pill(accent:true)); others = tile2-ish ghost
        draw_round(dc, r, h / 2.0, sel ? with_alpha(kAccent, 41) : kTile, sel ? wxColour() : kEdge);
        dc.SetTextForeground(sel ? kAccent : kT80);
        dc.DrawText(m_labels[i], r.x + 16, (h - te.y) / 2);
        x += r.width + 8;
    }
}

// ---------------- CgList ----------------
static const int kRowH = 76, kGap = 8;
CgList::CgList(wxWindow* parent) : wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxWANTS_CHARS | wxBORDER_NONE) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(kBg);
    SetScrollRate(0, 12);
    Bind(wxEVT_PAINT, &CgList::on_paint, this);
    Bind(wxEVT_LEFT_DOWN, &CgList::on_click, this);
    Bind(wxEVT_LEFT_DCLICK, &CgList::on_dclick, this);
    Bind(wxEVT_KEY_DOWN, &CgList::on_key, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
}
void CgList::SetRows(std::vector<CgRow> rows) {
    m_rows = std::move(rows);
    bool found = false;
    for (auto& r : m_rows) if (r.id == m_sel_id) found = true;
    if (!found) m_sel_id.clear();
    SetVirtualSize(-1, std::max(1, (int) m_rows.size() * (kRowH + kGap)));
    Refresh();
}
int CgList::row_at(const wxPoint& p) const {
    int i = p.y / (kRowH + kGap);
    if (p.y < 0 || i >= (int) m_rows.size() || p.y % (kRowH + kGap) >= kRowH) return -1;
    return i;
}
void CgList::select_index(int i, bool notify) {
    if (i < 0 || i >= (int) m_rows.size()) return;
    m_sel_id = m_rows[i].id;
    Refresh();
    if (notify && on_select) on_select(m_sel_id);
}
void CgList::on_click(wxMouseEvent& e) {
    SetFocus();
    int i = row_at(CalcUnscrolledPosition(e.GetPosition()));
    if (i >= 0) select_index(i, true);
}
void CgList::on_dclick(wxMouseEvent& e) {
    int i = row_at(CalcUnscrolledPosition(e.GetPosition()));
    if (i >= 0) { select_index(i, true); if (on_activate) on_activate(m_sel_id); }
}
void CgList::on_key(wxKeyEvent& e) {
    int cur = -1;
    for (size_t i = 0; i < m_rows.size(); ++i) if (m_rows[i].id == m_sel_id) cur = (int) i;
    switch (e.GetKeyCode()) {
    case WXK_DOWN: select_index(std::min(cur + 1, (int) m_rows.size() - 1), true); break;
    case WXK_UP: select_index(std::max(cur - 1, 0), true); break;
    case WXK_RETURN: case WXK_NUMPAD_ENTER: if (cur >= 0 && on_activate) on_activate(m_sel_id); break;
    default: e.Skip();
    }
}
void CgList::on_paint(wxPaintEvent&) {
    wxAutoBufferedPaintDC pdc(this);
    DoPrepareDC(pdc);
    pdc.SetBackground(wxBrush(kBg));
    pdc.Clear();
    wxGCDC dc(pdc);
    const int w = GetClientSize().x;
    if (m_rows.empty()) {
        dc.SetFont(Label::Body_14);
        dc.SetTextForeground(over(kInk, 158, kBg));
        wxSize te = dc.GetTextExtent(m_empty);
        dc.DrawText(m_empty, (w - te.x) / 2, 48);
        return;
    }
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const CgRow& row = m_rows[i];
        wxRect r(0, (int) i * (kRowH + kGap), w, kRowH);
        const bool sel = row.id == m_sel_id;
        draw_round(dc, r.Deflate(1), 12, sel ? over(kAccent, 20, kTile) : kTile, sel ? kAccent : kEdge, sel ? 2 : 1);

        // chip (top right)
        int chip_w = 0;
        if (!row.chip.empty()) {
            dc.SetFont(Label::Head_12);
            wxSize ce = dc.GetTextExtent(row.chip);
            chip_w = ce.x + 20;
            wxRect cr(r.GetRight() - 16 - chip_w, r.y + 14, chip_w, ce.y + 6);
            draw_round(dc, cr, 10, with_alpha(row.chip_color, 41));
            dc.SetTextForeground(row.chip_color);
            dc.DrawText(row.chip, cr.x + 10, cr.y + 3);
        }
        dc.SetFont(Label::Head_14);
        dc.SetTextForeground(kInk);
        dc.DrawText(ellipsize(dc, row.title, w - 32 - (chip_w ? chip_w + 12 : 0)), r.x + 16, r.y + 12);
        dc.SetFont(Label::Body_12);
        dc.SetTextForeground(kT60);
        dc.DrawText(ellipsize(dc, row.sub, w - 32), r.x + 16, r.y + 38);
        if (!row.meta.empty()) {
            wxSize me = dc.GetTextExtent(row.meta);
            dc.DrawText(row.meta, r.GetRight() - 16 - me.x, r.y + 12 + 2 + (chip_w ? 26 : 0) - (chip_w ? 0 : 0));
        }
    }
}

// ---------------- CgCard ----------------
CgCard::CgCard(wxWindow* parent, const wxColour& fill) : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE), m_fill(fill) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(fill);
    Bind(wxEVT_PAINT, &CgCard::on_paint, this);
}
void CgCard::on_paint(wxPaintEvent&) {
    wxAutoBufferedPaintDC pdc(this);
    pdc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
    pdc.Clear();
    wxGCDC dc(pdc);
    draw_round(dc, wxRect(GetClientSize()).Deflate(1), 12, m_fill, kEdge);
}

} // namespace cbgpu
} // namespace GUI
} // namespace Slic3r
