#include "CBGPUDashboard.hpp"
#include "CBGPUWidgets.hpp"
#include "slic3r/GUI/Widgets/Label.hpp"
#include <wx/sizer.h>
#include <wx/wrapsizer.h>
#include <wx/datetime.h>
#include <algorithm>

namespace Slic3r {
namespace GUI {

using namespace cbgpu;

static wxString K(const char* s) { return wxString::FromUTF8(s); }
static wxString U(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

static wxStaticText* text(wxWindow* p, const wxString& s, const wxFont& f, const wxColour& fg, const wxColour& bg) {
    auto* t = new wxStaticText(p, wxID_ANY, s);
    t->SetFont(f);
    t->SetForegroundColour(fg);
    t->SetBackgroundColour(bg);
    return t;
}

CBGPUDashboard::CBGPUDashboard(wxWindow* parent, std::function<void()> on_open_manager)
    : wxPanel(parent, wxID_ANY), m_on_open(std::move(on_open_manager))
{
    SetBackgroundColour(kBg);
    wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

    // Header
    wxBoxSizer* head = new wxBoxSizer(wxHORIZONTAL);
    wxBoxSizer* titles = new wxBoxSizer(wxVERTICAL);
    titles->Add(text(this, K("CBGPU 3D Printing"), Label::Head_24, kInk, kBg));
    m_subtitle = text(this, K("Loading…"), Label::Body_13, over(kInk, 158, kBg), kBg);
    titles->Add(m_subtitle, 0, wxTOP, 4);
    auto* open = new CgButton(this, wxID_ANY, K("Open Print Manager"), CgButton::Primary);
    open->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (m_on_open) m_on_open(); });
    head->Add(titles, 1, wxALIGN_CENTER_VERTICAL);
    head->Add(open, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(head, 0, wxEXPAND | wxALL, 24);

    // Summary tiles
    wxBoxSizer* tiles = new wxBoxSizer(wxHORIZONTAL);
    m_waiting = make_tile(this, tiles, K("Waiting"));
    m_printing = make_tile(this, tiles, K("Printing"));
    m_done_today = make_tile(this, tiles, K("Done today"));
    m_idle = make_tile(this, tiles, K("Idle printers"));
    root->Add(tiles, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 24);

    // Printers
    root->Add(text(this, K("Printers"), Label::Head_16, kInk, kBg), 0, wxLEFT | wxRIGHT | wxBOTTOM, 24);
    m_printer_panel = new wxPanel(this, wxID_ANY);
    m_printer_panel->SetBackgroundColour(kBg);
    m_printer_panel->SetSizer(new wxWrapSizer(wxHORIZONTAL));
    root->Add(m_printer_panel, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 24);

    // Next in queue
    root->Add(text(this, K("Up next"), Label::Head_16, kInk, kBg), 0, wxLEFT | wxRIGHT | wxBOTTOM, 24);
    m_queue_panel = new wxPanel(this, wxID_ANY);
    m_queue_panel->SetBackgroundColour(kBg);
    m_queue_panel->SetSizer(new wxBoxSizer(wxVERTICAL));
    root->Add(m_queue_panel, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 24);

    SetSizer(root);
    update({}, {}, false);
}

wxStaticText* CBGPUDashboard::make_tile(wxWindow* parent, wxSizer* row, const wxString& caption) {
    auto* tile = new CgCard(parent);
    auto* value = text(tile, wxT("-"), Label::Head_32, kInk, kTile);
    auto* cap = text(tile, caption, Label::Body_13, kT60, kTile);
    auto* s = new wxBoxSizer(wxVERTICAL);
    s->Add(value, 0, wxLEFT | wxRIGHT | wxTOP, 20);
    s->Add(cap, 0, wxALL, 20);
    tile->SetSizer(s);
    row->Add(tile, 1, wxEXPAND | wxRIGHT, 12);
    return value;
}

void CBGPUDashboard::update(const std::vector<CBGPUPrintJob>& jobs, const std::vector<CBGPUPrinter>& printers, bool logged_in) {
    Freeze();
    m_printer_panel->DestroyChildren();
    m_queue_panel->DestroyChildren();

    auto empty_note = [&](wxWindow* parent, const wxString& s) {
        parent->GetSizer()->Add(text(parent, s, Label::Body_14, over(kInk, 158, kBg), kBg), 0, wxBOTTOM, 8);
    };

    if (!logged_in) {
        m_subtitle->SetLabel(K("Sign in to see the print requests assigned to you."));
        for (auto* t : {m_waiting, m_printing, m_done_today, m_idle}) t->SetLabel(wxT("-"));
        empty_note(m_printer_panel, K("Sign-in required."));
        empty_note(m_queue_panel, K("Sign in from 'Open Print Manager'."));
        Layout();
        Thaw();
        return;
    }

    const std::string today = wxDateTime::Now().ToUTC().FormatISODate().ToStdString();
    int waiting = 0, printing = 0, done_today = 0, idle = 0;
    std::vector<const CBGPUPrintJob*> queue;
    for (const auto& j : jobs) {
        if (j.is_pending() || j.is_accepted()) { ++waiting; queue.push_back(&j); }
        else if (j.is_printing()) ++printing;
        else if (j.is_done() && j.completed_at.compare(0, 10, today) == 0) ++done_today;
    }
    for (const auto& p : printers) idle += (p.status == "idle");

    m_subtitle->SetLabel(wxString::Format(K("As of %s"), wxDateTime::Now().FormatTime()));
    m_waiting->SetLabel(wxString::Format(wxT("%d"), waiting));
    m_printing->SetLabel(wxString::Format(wxT("%d"), printing));
    m_done_today->SetLabel(wxString::Format(wxT("%d"), done_today));
    m_idle->SetLabel(wxString::Format(wxT("%d / %d"), idle, (int) printers.size()));

    // Printer cards
    wxSizer* grid = m_printer_panel->GetSizer();
    if (printers.empty()) empty_note(m_printer_panel, K("No printer info."));
    for (const auto& p : printers) {
        auto* card = new CgCard(m_printer_panel, kTile2);
        card->SetMinSize(wxSize(230, -1));
        wxColour sc = status_color(p.status);

        wxString detail = K("Idle");
        if (p.status == "printing" || p.status == "done") {
            detail = U(p.current_job_id.substr(0, 8));
            for (const auto& j : jobs)
                if (j.id == p.current_job_id) { detail = U(j.file_name); break; }
            if (!p.estimated_end_at.empty()) detail += K("\nEst. ") + format_time(p.estimated_end_at);
        } else if (p.status == "maintenance") {
            detail = K("Maintenance");
        }

        auto* cs = new wxBoxSizer(wxVERTICAL);
        cs->Add(text(card, printer_name_en(p.name), Label::Head_14, kInk, kTile2), 0, wxLEFT | wxRIGHT | wxTOP, 16);
        cs->Add(text(card, status_label_ko(p.status), Label::Head_12, sc, kTile2), 0, wxLEFT | wxRIGHT | wxTOP, 4);
        cs->Add(text(card, detail, Label::Body_12, over(kInk, 158, kTile2), kTile2), 0, wxALL, 16);
        card->SetSizer(cs);
        grid->Add(card, 0, wxRIGHT | wxBOTTOM, 12);
    }

    // Oldest waiting requests first: that is the order they should be printed in.
    std::sort(queue.begin(), queue.end(), [](const CBGPUPrintJob* a, const CBGPUPrintJob* b) { return a->created_at < b->created_at; });
    if (queue.empty()) empty_note(m_queue_panel, K("No requests waiting. Nice work!"));
    for (size_t i = 0; i < queue.size() && i < 6; ++i) {
        const auto* j = queue[i];
        auto* row = new CgCard(m_queue_panel);
        auto* rs = new wxBoxSizer(wxHORIZONTAL);
        rs->Add(text(row, wxString::Format(wxT("%zu"), i + 1), Label::Head_14, kAccent, kTile), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 16);
        rs->Add(text(row, U(j->file_name.empty() ? j->id.substr(0, 8) : j->file_name), Label::Head_14, kInk, kTile), 1, wxALIGN_CENTER_VERTICAL | wxLEFT, 16);
        rs->Add(text(row, U(j->material + (j->color.empty() ? "" : " / " + j->color)) + wxString::Format(K("  ·  Plate %d"), j->plate_count), Label::Body_12, kT60, kTile), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 16);
        rs->Add(text(row, U(j->user_email), Label::Body_12, kT60, kTile), 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 16);
        auto* pad = new wxBoxSizer(wxVERTICAL);
        pad->Add(rs, 1, wxEXPAND | wxTOP | wxBOTTOM, 16);
        row->SetSizer(pad);
        m_queue_panel->GetSizer()->Add(row, 0, wxEXPAND | wxBOTTOM, 8);
    }
    if (queue.size() > 6) empty_note(m_queue_panel, wxString::Format(K("%zu more"), queue.size() - 6));

    Layout();
    Thaw();
}

} // namespace GUI
} // namespace Slic3r
