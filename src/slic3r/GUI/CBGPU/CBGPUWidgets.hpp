#ifndef CBGPU_WIDGETS_HPP
#define CBGPU_WIDGETS_HPP

// Owner-drawn widgets that reproduce the CBGPU app's look (cbgpu-app lib/core/theme + shared/widgets/kit.dart):
// flat tiles with a hairline edge, radius 12 cards, pill buttons, 10px-radius chips.

#include <functional>
#include <string>
#include <vector>
#include <wx/control.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>

namespace Slic3r {
namespace GUI {
namespace cbgpu {

// AppColors.dark
extern const wxColour kBg, kTile, kTile2, kInk, kT80, kT60, kAccent, kOnAccent, kDanger, kOk, kInfo;
wxColour with_alpha(const wxColour& c, int alpha);   // for gc drawing
wxColour over(const wxColour& fg, int alpha, const wxColour& bg); // opaque blend, for wxStaticText colours

wxString format_time(const std::string& iso_utc);    // "2026-11-28T02:27:58Z" -> local "11-28 11:27"
// Printer names are stored in Korean ("프린터1"); show them as "Printer 1".
wxString printer_name_en(const std::string& name);
wxString status_label_ko(const std::string& status);
wxColour status_color(const std::string& status);

// Pill button: Primary (accent), Secondary (tile + edge), Danger (soft red). Sends wxEVT_BUTTON with its id.
class CgButton : public wxControl {
public:
    enum Kind { Primary, Secondary, Danger };
    CgButton(wxWindow* parent, wxWindowID id, const wxString& label, Kind kind = Secondary, int height = 40);
    bool Enable(bool enable = true) override;
    void SetLabel(const wxString& label) override;
protected:
    wxSize DoGetBestSize() const override;
private:
    void on_paint(wxPaintEvent&);
    void fire();
    wxString m_label; Kind m_kind; int m_height; bool m_hover{false}, m_down{false};
};

// Segmented pill tabs ("Waiting 3", "Printing 1", ...).
class CgTabs : public wxControl {
public:
    CgTabs(wxWindow* parent, const std::vector<wxString>& labels);
    void SetLabels(const std::vector<wxString>& labels);
    void SetSelection(int i);
    int GetSelection() const { return m_sel; }
    std::function<void(int)> on_change;
protected:
    wxSize DoGetBestSize() const override;
private:
    void on_paint(wxPaintEvent&);
    int hit(const wxPoint& p) const;
    std::vector<wxString> m_labels; int m_sel{0};
};

struct CgRow {
    std::string id;
    wxString title, sub, meta, chip;
    wxColour chip_color;
};

// Scrollable list of rounded cards. Selection is kept by id across SetRows().
class CgList : public wxScrolledWindow {
public:
    CgList(wxWindow* parent);
    void SetRows(std::vector<CgRow> rows);
    void SetEmptyText(const wxString& t) { m_empty = t; Refresh(); }
    std::string selected_id() const { return m_sel_id; }
    std::function<void(const std::string&)> on_select;   // single click / arrow keys
    std::function<void(const std::string&)> on_activate; // double click / Enter
private:
    void on_paint(wxPaintEvent&);
    void on_click(wxMouseEvent&);
    void on_dclick(wxMouseEvent&);
    void on_key(wxKeyEvent&);
    int row_at(const wxPoint& logical) const;
    void select_index(int i, bool notify);
    std::vector<CgRow> m_rows; std::string m_sel_id; wxString m_empty;
};

// Rounded tile panel (children sit inside with their own padding).
class CgCard : public wxPanel {
public:
    CgCard(wxWindow* parent, const wxColour& fill = wxColour(27, 28, 32));
private:
    void on_paint(wxPaintEvent&);
    wxColour m_fill;
};

} // namespace cbgpu
} // namespace GUI
} // namespace Slic3r

#endif
