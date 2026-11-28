#include "CBGPUPage.hpp"
#include "CBGPUConfig.hpp"
#include "CBGPUApiClient.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "slic3r/GUI/Plater.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include <wx/sizer.h>
#include <wx/msgdlg.h>
#include <wx/textdlg.h>
#include <wx/textctrl.h>
#include <wx/app.h>
#include <wx/log.h>
#include <boost/filesystem.hpp>
#include <algorithm>
#include <wx/image.h>
#include <wx/zipstrm.h>
#include <wx/wfstream.h>
#include <cctype>

namespace fs = boost::filesystem;

namespace Slic3r {
namespace GUI {

enum {
    ID_CBGPU_LOGIN = wxID_HIGHEST + 2001,
    ID_CBGPU_SETTINGS,
    ID_CBGPU_REFRESH,
    ID_CBGPU_LOAD,
    ID_CBGPU_START,
    ID_CBGPU_PLATE_DONE,
    ID_CBGPU_FAIL_REQUEUE,
    ID_CBGPU_TIMER
};

wxBEGIN_EVENT_TABLE(CBGPUPage, wxPanel)
    EVT_BUTTON(ID_CBGPU_LOGIN, CBGPUPage::on_login_clicked)
    EVT_BUTTON(ID_CBGPU_SETTINGS, CBGPUPage::on_settings_clicked)
    EVT_BUTTON(ID_CBGPU_REFRESH, CBGPUPage::on_refresh_clicked)
    EVT_BUTTON(ID_CBGPU_LOAD, CBGPUPage::on_load_to_plater_clicked)
    EVT_BUTTON(ID_CBGPU_START, CBGPUPage::on_start_print_clicked)
    EVT_BUTTON(ID_CBGPU_PLATE_DONE, CBGPUPage::on_plate_done_clicked)
    EVT_BUTTON(ID_CBGPU_FAIL_REQUEUE, CBGPUPage::on_fail_requeue_clicked)
    EVT_TIMER(ID_CBGPU_TIMER, CBGPUPage::on_timer)
    EVT_LIST_ITEM_SELECTED(wxID_ANY, CBGPUPage::on_job_selected)
    EVT_NOTEBOOK_PAGE_CHANGED(wxID_ANY, CBGPUPage::on_tab_changed)
    EVT_LIST_ITEM_ACTIVATED(wxID_ANY, CBGPUPage::on_job_activated)
wxEND_EVENT_TABLE()

CBGPUPage::CBGPUPage(wxWindow* parent, MainFrame* main_frame)
    : wxPanel(parent, wxID_ANY), m_main_frame(main_frame), m_refresh_timer(this, ID_CBGPU_TIMER)
{
    // CBGPU Dark Theme: Deep Dark Charcoal Background (#111214)
    SetBackgroundColour(wxColour(17, 18, 20));
    CBGPUConfig::instance().load();
    create_ui();
    update_login_status_ui();

    if (CBGPUConfig::instance().is_logged_in()) {
        refresh_data();
    }

    // Auto-refresh every 30 seconds
    m_refresh_timer.Start(30000);
}

CBGPUPage::~CBGPUPage() {
    if (m_refresh_timer.IsRunning()) {
        m_refresh_timer.Stop();
    }
}

void CBGPUPage::create_ui() {
    wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);

    // CBGPU Palette Constants (Matching CBGPU Flutter app & Web dark theme)
    const wxColour col_bg(17, 18, 20);         // #111214
    const wxColour col_tile(27, 28, 32);       // #1B1C20
    const wxColour col_tile2(41, 42, 47);      // #292A2F
    const wxColour col_ink(243, 238, 232);     // #F3EEE8
    const wxColour col_muted(165, 165, 172);   // Muted text
    const wxColour col_brand(242, 140, 40);    // #F28C28 (CBGPU Signature Brand Orange)
    const wxColour col_danger(255, 107, 107);  // #FF6B6B (CBGPU Danger Soft)

    // 1. Top bar: Title with brand color, User info, Buttons
    wxPanel* top_panel = new wxPanel(this, wxID_ANY);
    top_panel->SetBackgroundColour(col_tile);

    wxBoxSizer* top_sizer = new wxBoxSizer(wxHORIZONTAL);
    wxStaticText* title = new wxStaticText(top_panel, wxID_ANY, wxT("CBGPU 3D Printing Manager"));
    title->SetForegroundColour(col_brand);
    wxFont title_font = title->GetFont();
    title_font.SetPointSize(title_font.GetPointSize() + 4);
    title_font.SetWeight(wxFONTWEIGHT_BOLD);
    title->SetFont(title_font);

    m_status_label = new wxStaticText(top_panel, wxID_ANY, wxT("Checking login..."));
    m_status_label->SetForegroundColour(col_muted);

    wxButton* settings_btn = new wxButton(top_panel, ID_CBGPU_SETTINGS, wxT("Settings"));
    settings_btn->SetBackgroundColour(col_tile2);
    settings_btn->SetForegroundColour(col_ink);

    m_refresh_btn = new wxButton(top_panel, ID_CBGPU_REFRESH, wxT("Refresh"));
    m_refresh_btn->SetBackgroundColour(col_tile2);
    m_refresh_btn->SetForegroundColour(col_ink);

    m_auth_btn = new wxButton(top_panel, ID_CBGPU_LOGIN, wxT("Login"));
    m_auth_btn->SetBackgroundColour(col_brand);
    m_auth_btn->SetForegroundColour(col_bg);
    m_auth_btn->SetFont(m_auth_btn->GetFont().Bold());

    top_sizer->Add(title, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 15);
    top_sizer->Add(m_status_label, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 15);
    top_sizer->Add(settings_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    top_sizer->Add(m_refresh_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    top_sizer->Add(m_auth_btn, 0, wxALIGN_CENTER_VERTICAL);

    top_panel->SetSizer(top_sizer);
    main_sizer->Add(top_panel, 0, wxEXPAND | wxALL, 12);

    // 2. Sub-notebook tabs: Queued, In-Progress, Completed, Printers
    m_sub_notebook = new wxNotebook(this, wxID_ANY);
    m_sub_notebook->SetBackgroundColour(col_bg);
    m_sub_notebook->SetForegroundColour(col_ink);

    auto style_list = [&](wxListCtrl* list) {
        list->SetBackgroundColour(col_tile);
        list->SetForegroundColour(col_ink);
    };

    // Tab 1: Queued Requests (Pending / Accepted)
    m_queue_list = new wxListCtrl(m_sub_notebook, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
    style_list(m_queue_list);
    m_queue_list->InsertColumn(0, wxT("ID"), wxLIST_FORMAT_LEFT, 80);
    m_queue_list->InsertColumn(1, wxT("File Name"), wxLIST_FORMAT_LEFT, 200);
    m_queue_list->InsertColumn(2, wxT("Mode"), wxLIST_FORMAT_CENTER, 90);
    m_queue_list->InsertColumn(3, wxT("Material / Color"), wxLIST_FORMAT_LEFT, 130);
    m_queue_list->InsertColumn(4, wxT("Plates"), wxLIST_FORMAT_CENTER, 70);
    m_queue_list->InsertColumn(5, wxT("Status"), wxLIST_FORMAT_CENTER, 90);
    m_queue_list->InsertColumn(6, wxT("Requested At"), wxLIST_FORMAT_LEFT, 150);
    m_sub_notebook->AddPage(m_queue_list, wxT("Queued Requests"));

    // Tab 2: Printing
    m_printing_list = new wxListCtrl(m_sub_notebook, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
    style_list(m_printing_list);
    m_printing_list->InsertColumn(0, wxT("ID"), wxLIST_FORMAT_LEFT, 80);
    m_printing_list->InsertColumn(1, wxT("File Name"), wxLIST_FORMAT_LEFT, 200);
    m_printing_list->InsertColumn(2, wxT("Printer"), wxLIST_FORMAT_CENTER, 80);
    m_printing_list->InsertColumn(3, wxT("Progress"), wxLIST_FORMAT_CENTER, 90);
    m_printing_list->InsertColumn(4, wxT("Est. Finish"), wxLIST_FORMAT_LEFT, 150);
    m_sub_notebook->AddPage(m_printing_list, wxT("Printing"));

    // Tab 3: Completed
    m_done_list = new wxListCtrl(m_sub_notebook, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
    style_list(m_done_list);
    m_done_list->InsertColumn(0, wxT("ID"), wxLIST_FORMAT_LEFT, 80);
    m_done_list->InsertColumn(1, wxT("File Name"), wxLIST_FORMAT_LEFT, 200);
    m_done_list->InsertColumn(2, wxT("Material"), wxLIST_FORMAT_LEFT, 120);
    m_done_list->InsertColumn(3, wxT("Completed At"), wxLIST_FORMAT_LEFT, 150);
    m_sub_notebook->AddPage(m_done_list, wxT("Completed"));

    // Tab 4: Printers Status
    m_printer_list = new wxListCtrl(m_sub_notebook, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
    style_list(m_printer_list);
    m_printer_list->InsertColumn(0, wxT("ID"), wxLIST_FORMAT_LEFT, 60);
    m_printer_list->InsertColumn(1, wxT("Printer Name"), wxLIST_FORMAT_LEFT, 160);
    m_printer_list->InsertColumn(2, wxT("Status"), wxLIST_FORMAT_CENTER, 120);
    m_printer_list->InsertColumn(3, wxT("Current Job"), wxLIST_FORMAT_LEFT, 180);
    m_sub_notebook->AddPage(m_printer_list, wxT("Printers"));

    main_sizer->Add(m_sub_notebook, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);

    wxBoxSizer* detail_sizer = new wxBoxSizer(wxHORIZONTAL);
    m_preview = new wxStaticBitmap(this, wxID_ANY, wxBitmap(1, 1));
    m_preview->SetMinSize(wxSize(180, 180));
    m_preview->Hide();
    m_detail_text = new wxStaticText(this, wxID_ANY, wxT("Select a request to see details. Double-click a row to load it into the Plater."));
    m_detail_text->SetForegroundColour(col_ink);
    m_detail_text->SetBackgroundColour(col_bg);
    detail_sizer->Add(m_preview, 0, wxRIGHT, 12);
    detail_sizer->Add(m_detail_text, 1, wxALIGN_CENTER_VERTICAL);
    main_sizer->Add(detail_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);

    // 3. Bottom Action Bar: Load, Start Print, Plate Done, Fail & Requeue
    wxPanel* action_panel = new wxPanel(this, wxID_ANY);
    action_panel->SetBackgroundColour(col_tile);

    wxBoxSizer* action_sizer = new wxBoxSizer(wxHORIZONTAL);

    // Primary action: Load to Plater (CBGPU Brand Accent Orange Button)
    m_btn_load = new wxButton(action_panel, ID_CBGPU_LOAD, wxT("Load to Plater"));
    m_btn_load->SetBackgroundColour(col_brand);
    m_btn_load->SetForegroundColour(col_bg);
    m_btn_load->SetFont(m_btn_load->GetFont().Bold());
    m_btn_load->SetToolTip(wxT("Download 3MF/STL and load into BambuStudio plater"));

    m_btn_start = new wxButton(action_panel, ID_CBGPU_START, wxT("Start Printing"));
    m_btn_start->SetBackgroundColour(col_tile2);
    m_btn_start->SetForegroundColour(col_ink);
    m_btn_start->SetToolTip(wxT("Load the file into the Plater, then pick a printer and mark the job as printing"));

    m_btn_plate_done = new wxButton(action_panel, ID_CBGPU_PLATE_DONE, wxT("Plate Done"));
    m_btn_plate_done->SetBackgroundColour(col_tile2);
    m_btn_plate_done->SetForegroundColour(col_ink);
    m_btn_plate_done->SetToolTip(wxT("Increment completed plate or finish job"));

    m_btn_fail_requeue = new wxButton(action_panel, ID_CBGPU_FAIL_REQUEUE, wxT("Fail & Requeue"));
    m_btn_fail_requeue->SetBackgroundColour(col_tile2);
    m_btn_fail_requeue->SetForegroundColour(col_danger);
    m_btn_fail_requeue->SetFont(m_btn_fail_requeue->GetFont().Bold());
    m_btn_fail_requeue->SetToolTip(wxT("If print fails, reset job back to queue and free printer"));

    action_sizer->Add(m_btn_load, 0, wxALL, 8);
    action_sizer->Add(m_btn_start, 0, wxTOP | wxBOTTOM | wxRIGHT, 8);
    action_sizer->Add(m_btn_plate_done, 0, wxTOP | wxBOTTOM | wxRIGHT, 8);
    action_sizer->Add(m_btn_fail_requeue, 0, wxTOP | wxBOTTOM | wxRIGHT, 8);

    action_panel->SetSizer(action_sizer);
    main_sizer->Add(action_panel, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);

    for (wxButton* b : {m_btn_load, m_btn_start, m_btn_plate_done, m_btn_fail_requeue, m_auth_btn, m_refresh_btn, settings_btn})
        b->SetMinSize(wxSize(-1, 34)); // same height everywhere

    SetSizer(main_sizer);
    Layout();
    update_actions();
}

void CBGPUPage::update_login_status_ui() {
    const auto& config = CBGPUConfig::instance();
    if (config.is_logged_in()) {
        std::string display_name = config.full_name.empty() ? config.user_email : config.full_name;
        int waiting = 0, printing = 0;
        for (const auto& j : m_jobs) { waiting += (j.is_pending() || j.is_accepted()); printing += j.is_printing(); }
        wxString line = wxString::Format(wxT("%s  |  %d waiting  |  %d printing"), wxString::FromUTF8(display_name.c_str()), waiting, printing);
        if (!m_last_msg.empty()) line += wxT("  |  ") + m_last_msg;
        m_status_label->SetLabel(line);
        m_auth_btn->SetLabel(wxT("Logout"));
    } else {
        m_status_label->SetLabel(wxT("Not logged in. Please log in to manage print requests."));
        m_auth_btn->SetLabel(wxT("Login"));
    }
}

void CBGPUPage::set_data_listener(DataListener l) {
    m_listener = std::move(l);
    notify_listener();
}

void CBGPUPage::notify_listener() {
    if (m_listener) m_listener(m_jobs, m_printers, CBGPUConfig::instance().is_logged_in());
}

void CBGPUPage::refresh_data() {
    if (!CBGPUConfig::instance().is_logged_in()) return;

    m_status_label->SetLabel(wxT("Updating requests..."));

    // Renew the token first when it is about to expire (also covers an app restart after >1h).
    CBGPUApiClient::instance().ensure_session(false, [this](bool ok) {
        wxTheApp->CallAfter([this, ok]() {
            if (!ok) {
                m_jobs.clear();
                m_printers.clear();
                update_lists_ui();
                update_login_status_ui();
                m_status_label->SetLabel(wxT("Session expired. Please log in again."));
                return;
            }
            fetch_all(true);
        });
    });
}

void CBGPUPage::fetch_all(bool allow_retry) {
    CBGPUApiClient::instance().fetch_print_jobs([this, allow_retry](bool success, const std::vector<CBGPUPrintJob>& jobs, const std::string& err) {
        wxTheApp->CallAfter([this, success, jobs, err, allow_retry]() {
            if (success) {
                m_jobs = jobs;
                update_lists_ui();
                update_login_status_ui();
            } else if (allow_retry && err.find("(401)") != std::string::npos) {
                // Token rejected despite looking valid (clock skew, revoked): force one refresh and retry once.
                CBGPUApiClient::instance().ensure_session(true, [this](bool ok) {
                    wxTheApp->CallAfter([this, ok]() {
                        if (ok) fetch_all(false);
                        else { update_login_status_ui(); m_status_label->SetLabel(wxT("Session expired. Please log in again.")); }
                    });
                });
                return;
            } else {
                m_status_label->SetLabel(wxString::Format(wxT("Fetch error: %s"), wxString::FromUTF8(err.c_str())));
            }
        });
    });

    CBGPUApiClient::instance().fetch_printers([this](bool success, const std::vector<CBGPUPrinter>& printers, const std::string& err) {
        wxTheApp->CallAfter([this, success, printers]() {
            if (success) {
                m_printers = printers;
                m_printer_list->DeleteAllItems();
                for (size_t i = 0; i < m_printers.size(); ++i) {
                    const auto& p = m_printers[i];
                    long item = m_printer_list->InsertItem(i, wxString::Format(wxT("%d"), p.id));
                    m_printer_list->SetItem(item, 1, wxString::FromUTF8(p.name.c_str()));
                    m_printer_list->SetItem(item, 2, wxString::FromUTF8(p.status.c_str()));
                    m_printer_list->SetItem(item, 3, wxString::FromUTF8(p.current_job_id.c_str()));
                }
                notify_listener();
            }
        });
    });
}

void CBGPUPage::update_lists_ui() {
    auto prev = get_selected_job();
    const std::string prev_id = prev ? prev->id : std::string();
    m_queue_list->DeleteAllItems();
    m_printing_list->DeleteAllItems();
    m_done_list->DeleteAllItems();

    long q_idx = 0;
    long p_idx = 0;
    long d_idx = 0;

    // Re-select the previously selected job so the 30s auto-refresh doesn't wipe the user's choice.
    auto reselect = [&prev_id](wxListCtrl* l, const CBGPUPrintJob& job, long item) {
        if (!prev_id.empty() && job.id == prev_id)
            l->SetItemState(item, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
    };

    for (const auto& job : m_jobs) {
        if (job.is_pending() || job.is_accepted()) {
            long item = m_queue_list->InsertItem(q_idx++, wxString::FromUTF8(job.id.substr(0, 8).c_str()));
            m_queue_list->SetItem(item, 1, wxString::FromUTF8(job.file_name.c_str()));
            m_queue_list->SetItem(item, 2, wxString::FromUTF8(job.mode.c_str()));
            std::string mat = job.material + (job.color.empty() ? "" : (" / " + job.color));
            m_queue_list->SetItem(item, 3, wxString::FromUTF8(mat.c_str()));
            m_queue_list->SetItem(item, 4, wxString::Format(wxT("%d"), job.plate_count));
            m_queue_list->SetItem(item, 5, wxString::FromUTF8(job.status.c_str()));
            m_queue_list->SetItem(item, 6, wxString::FromUTF8(job.created_at.c_str()));
            m_queue_list->SetItemData(item, reinterpret_cast<wxUIntPtr>(&job));
            reselect(m_queue_list, job, item);
        } else if (job.is_printing()) {
            long item = m_printing_list->InsertItem(p_idx++, wxString::FromUTF8(job.id.substr(0, 8).c_str()));
            m_printing_list->SetItem(item, 1, wxString::FromUTF8(job.file_name.c_str()));
            m_printing_list->SetItem(item, 2, wxString::Format(wxT("#%d"), job.printer_id));
            m_printing_list->SetItem(item, 3, wxString::Format(wxT("%d / %d"), job.plates_completed, job.plate_count));
            m_printing_list->SetItem(item, 4, wxString::FromUTF8(job.estimated_end_at.c_str()));
            m_printing_list->SetItemData(item, reinterpret_cast<wxUIntPtr>(&job));
            reselect(m_printing_list, job, item);
        } else if (job.is_done()) {
            long item = m_done_list->InsertItem(d_idx++, wxString::FromUTF8(job.id.substr(0, 8).c_str()));
            m_done_list->SetItem(item, 1, wxString::FromUTF8(job.file_name.c_str()));
            m_done_list->SetItem(item, 2, wxString::FromUTF8(job.material.c_str()));
            m_done_list->SetItem(item, 3, wxString::FromUTF8(job.completed_at.c_str()));
            m_done_list->SetItemData(item, reinterpret_cast<wxUIntPtr>(&job));
            reselect(m_done_list, job, item);
        }
    }
    update_actions();
    notify_listener();
}

std::shared_ptr<CBGPUPrintJob> CBGPUPage::get_selected_job() {
    int sel_tab = m_sub_notebook->GetSelection();
    wxListCtrl* cur_list = nullptr;
    if (sel_tab == 0) cur_list = m_queue_list;
    else if (sel_tab == 1) cur_list = m_printing_list;
    else if (sel_tab == 2) cur_list = m_done_list;

    if (!cur_list) return nullptr;
    long item = cur_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (item == -1) return nullptr;

    // Copy: m_jobs is replaced on every refresh, so a raw pointer dangles across modal dialogs/async callbacks.
    return std::make_shared<CBGPUPrintJob>(*reinterpret_cast<CBGPUPrintJob*>(cur_list->GetItemData(item)));
}

void CBGPUPage::on_settings_clicked(wxCommandEvent& event) {
    auto& config = CBGPUConfig::instance();

    wxTextEntryDialog url_dlg(this, wxT("Enter CBGPU Supabase API URL:"), wxT("CBGPU Server Settings"), wxString::FromUTF8(config.supabase_url.c_str()));
    if (url_dlg.ShowModal() != wxID_OK) return;
    config.supabase_url = url_dlg.GetValue().ToStdString();

    wxTextEntryDialog key_dlg(this, wxT("Enter CBGPU Supabase Anon Key (Public Key):"), wxT("CBGPU Server Settings"), wxString::FromUTF8(config.supabase_anon_key.c_str()));
    if (key_dlg.ShowModal() != wxID_OK) return;
    config.supabase_anon_key = key_dlg.GetValue().ToStdString();

    config.save();
    m_last_msg = wxT("Settings saved");
    if (config.is_logged_in()) {
        refresh_data();
    }
}

void CBGPUPage::on_login_clicked(wxCommandEvent& event) {
    auto& config = CBGPUConfig::instance();
    if (config.is_logged_in()) {
        config.logout();
        update_login_status_ui();
        m_jobs.clear();
        m_printers.clear();
        update_lists_ui();
        return;
    }

    // Show login dialog
    wxTextEntryDialog email_dlg(this, wxT("Enter your CBGPU account email:"), wxT("CBGPU Login"), wxString::FromUTF8(config.user_email.c_str()));
    if (email_dlg.ShowModal() != wxID_OK) return;
    std::string email = email_dlg.GetValue().ToStdString();

    wxPasswordEntryDialog pass_dlg(this, wxT("Enter password:"), wxT("CBGPU Login"));
    if (pass_dlg.ShowModal() != wxID_OK) return;
    std::string password = pass_dlg.GetValue().ToStdString();

    m_status_label->SetLabel(wxT("Signing in to CBGPU..."));

    m_last_msg.clear();
    CBGPUApiClient::instance().login(email, password, [this](bool success, const std::string& msg) {
        wxTheApp->CallAfter([this, success, msg]() {
            if (success) {
                m_last_msg = wxT("Logged in");
                update_login_status_ui();
                refresh_data();
            } else {
                wxMessageBox(wxString::FromUTF8(msg.c_str()), wxT("Login Failed"), wxOK | wxICON_ERROR);
                update_login_status_ui();
            }
        });
    });
}

void CBGPUPage::on_refresh_clicked(wxCommandEvent& event) {
    refresh_data();
}

void CBGPUPage::on_job_selected(wxListEvent& event) {
    auto job = get_selected_job();
    if (!job || !m_detail_text) return;
    wxString txt = wxString::Format(wxT("%s (%s) | %s | %s | %s / %s | plates: %d | preferred printer: %s\nPurpose: %s\nNotes: %s"),
        wxString::FromUTF8(job->file_name.c_str()), wxString::FromUTF8(job->mode.c_str()),
        wxString::FromUTF8(job->user_email.c_str()), wxString::FromUTF8(job->created_at.c_str()),
        wxString::FromUTF8(job->material.c_str()), wxString::FromUTF8(job->color.c_str()), job->plate_count,
        job->preferred_printer_id > 0 ? wxString::Format(wxT("#%d"), job->preferred_printer_id) : wxString(wxT("-")),
        wxString::FromUTF8(job->purpose.c_str()), wxString::FromUTF8(job->notes.c_str()));
    m_detail_text->SetLabel(txt);
    show_preview(job);
    update_actions();
    Layout();
}

void CBGPUPage::on_tab_changed(wxBookCtrlEvent& event) {
    update_actions();
    event.Skip();
}

// Show only the actions that make sense for the selected job, so there is always an obvious next step.
void CBGPUPage::update_actions() {
    if (!m_sub_notebook || !m_btn_load) return;
    const int tab = m_sub_notebook->GetSelection();
    const bool has_sel = tab >= 0 && tab <= 2 && get_selected_job() != nullptr;
    m_btn_start->Show(tab == 0);
    m_btn_plate_done->Show(tab == 1);
    m_btn_fail_requeue->Show(tab == 1);
    m_btn_load->Show(tab <= 2);
    for (wxButton* b : {m_btn_start, m_btn_plate_done, m_btn_fail_requeue, m_btn_load}) b->Enable(has_sel);
    m_btn_load->GetParent()->Layout();
}

// Thumbnail from the 3mf's own metadata (plate/thumbnail png). Downloads the file once if not cached yet.
void CBGPUPage::show_preview(std::shared_ptr<CBGPUPrintJob> job) {
    auto apply = [this, id = job->id](const std::string& path) {
        auto cur = get_selected_job();
        if (!cur || cur->id != id) return; // selection moved on
        wxImage img;
        wxFFileInputStream in(wxString::FromUTF8(path.c_str()));
        if (in.IsOk()) {
            wxZipInputStream zip(in);
            std::unique_ptr<wxZipEntry> e;
            while ((e.reset(zip.GetNextEntry())), e) {
                wxString n = e->GetName();
                if (n.Lower().EndsWith(wxT(".png")) && (n.Contains(wxT("plate_1")) || n.Contains(wxT("thumbnail")))) {
                    wxImage tmp;
                    if (tmp.LoadFile(zip, wxBITMAP_TYPE_PNG)) { img = tmp; break; }
                }
            }
        }
        if (img.IsOk()) {
            const int h = 180, w = std::max(1, img.GetWidth() * h / std::max(1, img.GetHeight()));
            m_preview->SetBitmap(wxBitmap(img.Scale(w, h, wxIMAGE_QUALITY_HIGH)));
            m_preview->Show();
        } else {
            m_preview->Hide();
        }
        Layout();
    };
    m_preview->Hide();
    std::string lower = job->file_name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
    if (lower.size() < 4 || lower.compare(lower.size() - 4, 4, ".3mf") != 0 || job->file_path.empty()) return;
    const std::string path = CBGPUApiClient::cache_file_path(*job);
    if (fs::exists(path)) { apply(path); return; }
    CBGPUApiClient::instance().download_job_file(*job, nullptr, [apply](bool ok, const std::string& p, const std::string&) {
        if (ok) wxTheApp->CallAfter([apply, p]() { apply(p); });
    });
}

void CBGPUPage::on_job_activated(wxListEvent& event) {
    if (auto job = get_selected_job()) load_job_to_plater(job);
}

void CBGPUPage::on_load_to_plater_clicked(wxCommandEvent& event) {
    auto job = get_selected_job();
    if (!job) {
        wxMessageBox(wxT("Please select a print job from the list first."), wxT("Notice"), wxOK | wxICON_WARNING);
        return;
    }
    load_job_to_plater(job);
}

void CBGPUPage::load_job_to_plater(std::shared_ptr<CBGPUPrintJob> job, std::function<void()> on_loaded) {
    m_status_label->SetLabel(wxString::Format(wxT("Downloading %s..."), wxString::FromUTF8(job->file_name.c_str())));

    CBGPUApiClient::instance().download_job_file(*job,
        [this](int percent) {
            wxTheApp->CallAfter([this, percent]() {
                m_status_label->SetLabel(wxString::Format(wxT("Downloading: %d%%"), percent));
            });
        },
        [this, job, on_loaded](bool success, const std::string& path, const std::string& err) {
            wxTheApp->CallAfter([this, job, on_loaded, success, path, err]() {
                if (!success) {
                    wxMessageBox(wxString::Format(wxT("Failed to download model: %s"), wxString::FromUTF8(err.c_str())), wxT("Download Error"), wxOK | wxICON_ERROR);
                    m_status_label->SetLabel(wxT("Download failed"));
                    return;
                }
                Plater* plater = m_main_frame ? m_main_frame->plater() : nullptr;
                if (!plater) {
                    m_status_label->SetLabel(wxT("Plater not available"));
                    return;
                }

                m_status_label->SetLabel(wxT("Loading model into Plater..."));
                m_main_frame->select_tab(MainFrame::TabPosition::tp3DEditor);

                std::string lower = path;
                std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
                bool is_3mf = lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".3mf") == 0;
                bool ok;
                if (is_3mf) {
                    // Opens the file as the current project; wxID_CANCEL means the user declined to close the open one.
                    ok = plater->load_project(wxString::FromUTF8(path.c_str())) != wxID_CANCEL;
                } else {
                    ok = !plater->load_files(std::vector<std::string>{path}).empty();
                }
                m_last_msg = ok ? wxT("Loaded to Plater") : wxT("Load failed or cancelled");
                update_login_status_ui();
                if (ok && on_loaded) on_loaded();
                if (!ok)
                    wxMessageBox(wxString::Format(wxT("Could not load '%s' into the Plater.\nFile: %s"),
                        wxString::FromUTF8(job->file_name.c_str()), wxString::FromUTF8(path.c_str())),
                        wxT("Load Error"), wxOK | wxICON_ERROR);
            });
        }
    );
}

void CBGPUPage::on_start_print_clicked(wxCommandEvent& event) {
    auto job = get_selected_job();
    if (!job) {
        wxMessageBox(wxT("Please select a queued job first."), wxT("Notice"), wxOK | wxICON_WARNING);
        return;
    }
    // One click: load the model into the Plater, then ask where it prints and mark it as printing.
    load_job_to_plater(job, [this, job]() { ask_printer_and_start(job); });
}

void CBGPUPage::ask_printer_and_start(std::shared_ptr<CBGPUPrintJob> job) {
    if (m_printers.empty()) {
        wxMessageBox(wxT("No printers available. Please refresh printer status."), wxT("Notice"), wxOK | wxICON_WARNING);
        return;
    }

    wxArrayString printer_choices;
    int default_idx = -1;
    for (size_t i = 0; i < m_printers.size(); ++i) {
        const auto& p = m_printers[i];
        printer_choices.Add(wxString::Format(wxT("#%d: %s (%s)"), p.id, wxString::FromUTF8(p.name.c_str()), wxString::FromUTF8(p.status.c_str())));
        if (p.status == "idle" && (p.id == job->preferred_printer_id || default_idx < 0)) default_idx = (int)i;
    }

    wxSingleChoiceDialog choice_dlg(this, wxT("Select the printer to send this print to:"), wxT("Start Print"), printer_choices);
    if (default_idx >= 0) choice_dlg.SetSelection(default_idx);
    if (choice_dlg.ShowModal() != wxID_OK) return;

    int printer_id = m_printers[choice_dlg.GetSelection()].id;

    wxTextEntryDialog hour_dlg(this, wxT("Enter estimated printing duration (hours):"), wxT("Estimated Time"), wxT("4.0"));
    if (hour_dlg.ShowModal() != wxID_OK) return;

    double hours = 4.0;
    hour_dlg.GetValue().ToDouble(&hours);
    if (hours <= 0) hours = 4.0;

    m_status_label->SetLabel(wxT("Updating status to printing..."));

    CBGPUApiClient::instance().start_print_job(job->id, printer_id, hours, [this](bool success, const std::string& msg) {
        wxTheApp->CallAfter([this, success, msg]() {
            m_last_msg = success ? wxT("Marked as printing") : wxT("Failed to start");
            if (!success) wxMessageBox(wxString::FromUTF8(msg.c_str()), wxT("Failed to Start Print"), wxOK | wxICON_ERROR);
            refresh_data();
        });
    });
}

void CBGPUPage::on_plate_done_clicked(wxCommandEvent& event) {
    auto job = get_selected_job();
    if (!job) {
        wxMessageBox(wxT("Please select an active printing job."), wxT("Notice"), wxOK | wxICON_WARNING);
        return;
    }

    int completed = job->plates_completed + 1;
    wxString prompt = wxString::Format(wxT("Mark plate %d of %d as completed?"), completed, job->plate_count);
    if (wxMessageBox(prompt, wxT("Confirm Plate Completion"), wxYES_NO | wxICON_QUESTION) != wxYES) {
        return;
    }

    m_status_label->SetLabel(wxT("Updating plate status..."));

    CBGPUApiClient::instance().complete_plate(*job, job->printer_id, [this](bool success, const std::string& msg) {
        wxTheApp->CallAfter([this, success, msg]() {
            m_last_msg = wxString::FromUTF8(msg.c_str());
            if (!success) wxMessageBox(m_last_msg, wxT("Error"), wxOK | wxICON_ERROR);
            refresh_data();
        });
    });
}

void CBGPUPage::on_fail_requeue_clicked(wxCommandEvent& event) {
    auto job = get_selected_job();
    if (!job) {
        wxMessageBox(wxT("Please select the job that failed."), wxT("Notice"), wxOK | wxICON_WARNING);
        return;
    }

    wxString confirm_msg = wxString::Format(
        wxT("Did printing fail for '%s'?\n\nThis will:\n1. Reset the job back to 'accepted' queue.\n2. Release printer #%d back to 'idle'.\n\nContinue?"),
        wxString::FromUTF8(job->file_name.c_str()), job->printer_id);

    if (wxMessageBox(confirm_msg, wxT("Fail & Requeue Confirmation"), wxYES_NO | wxICON_WARNING) != wxYES) {
        return;
    }

    m_status_label->SetLabel(wxT("Requeuing job and releasing printer..."));

    CBGPUApiClient::instance().fail_and_requeue_job(*job, job->printer_id, [this](bool success, const std::string& msg) {
        wxTheApp->CallAfter([this, success, msg]() {
            if (success) {
                m_last_msg = wxT("Job returned to queue, printer idle");
            } else {
                wxMessageBox(wxString::FromUTF8(msg.c_str()), wxT("Failed to Requeue"), wxOK | wxICON_ERROR);
            }
            refresh_data();
        });
    });
}

void CBGPUPage::on_timer(wxTimerEvent& event) {
    if (CBGPUConfig::instance().is_logged_in()) {
        refresh_data();
    }
}

} // namespace GUI
} // namespace Slic3r
