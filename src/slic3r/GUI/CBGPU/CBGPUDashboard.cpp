#include "CBGPUDashboard.hpp"
#include <wx/sizer.h>
#include <wx/wrapsizer.h>
#include <wx/datetime.h>
#include <algorithm>

namespace Slic3r {
namespace GUI {

// Same palette as CBGPUPage / the CBGPU app.
static const wxColour col_bg(17, 18, 20);
static const wxColour col_tile(27, 28, 32);
static const wxColour col_tile2(41, 42, 47);
static const wxColour col_ink(243, 238, 232);
static const wxColour col_muted(165, 165, 172);
static const wxColour col_brand(242, 140, 40);
static const wxColour col_ok(91, 211, 138);
static const wxColour col_info(108, 182, 255);
static const wxColour col_danger(255, 107, 107);

static wxFont scaled(wxFont f, int delta, bool bold) {
    f.SetPointSize(f.GetPointSize() + delta);
    if (bold) f.SetWeight(wxFONTWEIGHT_BOLD);
    return f;
}

CBGPUDashboard::CBGPUDashboard(wxWindow* parent, std::function<void()> on_open_manager)
    : wxPanel(parent, wxID_ANY), m_on_open(std::move(on_open_manager))
{
    SetBackgroundColour(col_bg);
    wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

    // Header
    wxBoxSizer* head = new wxBoxSizer(wxHORIZONTAL);
    wxBoxSizer* titles = new wxBoxSizer(wxVERTICAL);
    wxStaticText* title = new wxStaticText(this, wxID_ANY, wxT("CBGPU 3D Printing"));
    title->SetForegroundColour(col_brand);
    title->SetFont(scaled(title->GetFont(), 8, true));
    m_subtitle = new wxStaticText(this, wxID_ANY, wxT("Loading..."));
    m_subtitle->SetForegroundColour(col_muted);
    titles->Add(title);
    titles->Add(m_subtitle, 0, wxTOP, 4);
    wxButton* open = new wxButton(this, wxID_ANY, wxT("Open Print Manager"));
    open->SetBackgroundColour(col_brand);
    open->SetForegroundColour(col_bg);
    open->SetFont(open->GetFont().Bold());
    open->SetMinSize(wxSize(-1, 36));
    open->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (m_on_open) m_on_open(); });
    head->Add(titles, 1, wxALIGN_CENTER_VERTICAL);
    head->Add(open, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(head, 0, wxEXPAND | wxALL, 24);

    // Summary tiles
    wxBoxSizer* tiles = new wxBoxSizer(wxHORIZONTAL);
    m_waiting = make_tile(this, tiles, wxT("Waiting"));
    m_printing = make_tile(this, tiles, wxT("Printing"));
    m_done_today = make_tile(this, tiles, wxT("Done today"));
    m_idle = make_tile(this, tiles, wxT("Printers idle"));
    root->Add(tiles, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 24);

    // Printers
    wxStaticText* ph = new wxStaticText(this, wxID_ANY, wxT("Printers"));
    ph->SetForegroundColour(col_ink);
    ph->SetFont(scaled(ph->GetFont(), 2, true));
    root->Add(ph, 0, wxLEFT | wxRIGHT | wxBOTTOM, 24);
    m_printer_panel = new wxPanel(this, wxID_ANY);
    m_printer_panel->SetBackgroundColour(col_bg);
    m_printer_panel->SetSizer(new wxWrapSizer(wxHORIZONTAL));
    root->Add(m_printer_panel, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 24);

    // Next in queue
    wxStaticText* qh = new wxStaticText(this, wxID_ANY, wxT("Next in queue"));
    qh->SetForegroundColour(col_ink);
    qh->SetFont(scaled(qh->GetFont(), 2, true));
    root->Add(qh, 0, wxLEFT | wxRIGHT | wxBOTTOM, 24);
    wxPanel* qbox = new wxPanel(this, wxID_ANY);
    qbox->SetBackgroundColour(col_tile);
    m_queue_text = new wxStaticText(qbox, wxID_ANY, wxEmptyString);
    m_queue_text->SetForegroundColour(col_ink);
    wxBoxSizer* qs = new wxBoxSizer(wxVERTICAL);
    qs->Add(m_queue_text, 1, wxEXPAND | wxALL, 16);
    qbox->SetSizer(qs);
    root->Add(qbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 24);

    SetSizer(root);
    update({}, {}, false);
}

wxStaticText* CBGPUDashboard::make_tile(wxWindow* parent, wxSizer* row, const wxString& caption) {
    wxPanel* tile = new wxPanel(parent, wxID_ANY);
    tile->SetBackgroundColour(col_tile);
    wxStaticText* value = new wxStaticText(tile, wxID_ANY, wxT("-"));
    value->SetForegroundColour(col_ink);
    value->SetFont(scaled(value->GetFont(), 14, true));
    wxStaticText* cap = new wxStaticText(tile, wxID_ANY, caption);
    cap->SetForegroundColour(col_muted);
    wxBoxSizer* s = new wxBoxSizer(wxVERTICAL);
    s->Add(value, 0, wxLEFT | wxRIGHT | wxTOP, 16);
    s->Add(cap, 0, wxALL, 16);
    tile->SetSizer(s);
    row->Add(tile, 1, wxEXPAND | wxRIGHT, 12);
    return value;
}

void CBGPUDashboard::update(const std::vector<CBGPUPrintJob>& jobs, const std::vector<CBGPUPrinter>& printers, bool logged_in) {
    Freeze();

    if (!logged_in) {
        m_subtitle->SetLabel(wxT("Not logged in. Open the Print Manager to sign in."));
        m_waiting->SetLabel(wxT("-"));
        m_printing->SetLabel(wxT("-"));
        m_done_today->SetLabel(wxT("-"));
        m_idle->SetLabel(wxT("-"));
        m_printer_panel->DestroyChildren();
        m_queue_text->SetLabel(wxT("Sign in to see the print queue."));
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

    m_subtitle->SetLabel(wxString::Format(wxT("Updated %s"), wxDateTime::Now().FormatTime()));
    m_waiting->SetLabel(wxString::Format(wxT("%d"), waiting));
    m_printing->SetLabel(wxString::Format(wxT("%d"), printing));
    m_done_today->SetLabel(wxString::Format(wxT("%d"), done_today));
    m_idle->SetLabel(wxString::Format(wxT("%d / %d"), idle, (int) printers.size()));

    // Printer cards
    m_printer_panel->DestroyChildren();
    wxSizer* grid = m_printer_panel->GetSizer();
    for (const auto& p : printers) {
        wxPanel* card = new wxPanel(m_printer_panel, wxID_ANY);
        card->SetBackgroundColour(col_tile2);
        card->SetMinSize(wxSize(220, -1));
        wxColour sc = p.status == "idle" ? col_ok : p.status == "printing" ? col_brand : p.status == "done" ? col_info : col_danger;

        wxString detail = wxT("Free");
        if (p.status == "printing" || p.status == "done") {
            detail = wxT("Job ") + wxString::FromUTF8(p.current_job_id.substr(0, 8).c_str());
            for (const auto& j : jobs)
                if (j.id == p.current_job_id) { detail = wxString::FromUTF8(j.file_name.c_str()); break; }
            if (!p.estimated_end_at.empty())
                detail += wxT("\nETA ") + wxString::FromUTF8(p.estimated_end_at.substr(0, 16).c_str());
        } else if (p.status == "maintenance") {
            detail = wxT("Maintenance");
        }

        wxStaticText* name = new wxStaticText(card, wxID_ANY, wxString::FromUTF8(p.name.c_str()));
        name->SetForegroundColour(col_ink);
        name->SetFont(scaled(name->GetFont(), 1, true));
        wxStaticText* st = new wxStaticText(card, wxID_ANY, wxString::FromUTF8(p.status.c_str()).Upper());
        st->SetForegroundColour(sc);
        st->SetFont(scaled(st->GetFont(), 0, true));
        wxStaticText* det = new wxStaticText(card, wxID_ANY, detail);
        det->SetForegroundColour(col_muted);
        wxBoxSizer* cs = new wxBoxSizer(wxVERTICAL);
        cs->Add(name, 0, wxLEFT | wxRIGHT | wxTOP, 14);
        cs->Add(st, 0, wxLEFT | wxRIGHT | wxTOP, 4);
        cs->Add(det, 0, wxALL, 14);
        card->SetSizer(cs);
        grid->Add(card, 0, wxRIGHT | wxBOTTOM, 12);
    }

    // Oldest waiting requests first: that is the order they should be printed in.
    std::sort(queue.begin(), queue.end(), [](const CBGPUPrintJob* a, const CBGPUPrintJob* b) { return a->created_at < b->created_at; });
    wxString q;
    for (size_t i = 0; i < queue.size() && i < 6; ++i) {
        const auto* j = queue[i];
        q += wxString::Format(wxT("%zu.  %s   %s / %s   x%d plate   %s\n"), i + 1,
                              wxString::FromUTF8(j->file_name.c_str()), wxString::FromUTF8(j->material.c_str()),
                              wxString::FromUTF8(j->color.c_str()), j->plate_count,
                              wxString::FromUTF8(j->user_email.c_str()));
    }
    if (queue.size() > 6) q += wxString::Format(wxT("+ %zu more"), queue.size() - 6);
    m_queue_text->SetLabel(q.empty() ? wxString(wxT("No requests waiting. Nice!")) : q);

    Layout();
    Thaw();
}

} // namespace GUI
} // namespace Slic3r
