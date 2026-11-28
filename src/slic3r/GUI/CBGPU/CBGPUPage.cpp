#include "CBGPUPage.hpp"
#include "CBGPUConfig.hpp"
#include "CBGPUApiClient.hpp"
#include "slic3r/GUI/MainFrame.hpp"
#include "slic3r/GUI/Plater.hpp"
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/Widgets/Label.hpp"
#include <wx/sizer.h>
#include <wx/msgdlg.h>
#include <wx/textdlg.h>
#include <wx/choicdlg.h>
#include <wx/app.h>
#include <wx/image.h>
#include <wx/zipstrm.h>
#include <wx/wfstream.h>
#include <boost/filesystem.hpp>
#include <algorithm>
#include <cctype>

namespace fs = boost::filesystem;

namespace Slic3r {
namespace GUI {

using namespace cbgpu;

static wxString K(const char* utf8) { return wxString::FromUTF8(utf8); }
static wxString U(const std::string& s) { return wxString::FromUTF8(s.c_str()); }
// Function, not a static: kInk/kBg live in another TU, so a static here could be built before them.
static wxColour muted_on_bg() { return over(kInk, 158, kBg); }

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
wxEND_EVENT_TABLE()

CBGPUPage::CBGPUPage(wxWindow* parent, MainFrame* main_frame)
    : wxPanel(parent, wxID_ANY), m_main_frame(main_frame), m_refresh_timer(this, ID_CBGPU_TIMER)
{
    SetBackgroundColour(kBg);
    CBGPUConfig::instance().load();
    create_ui();
    update_login_status_ui();

    if (CBGPUConfig::instance().is_logged_in()) {
        refresh_data();
    }

    // Auto-refresh every 30 seconds (also renews the login token before it expires)
    m_refresh_timer.Start(30000);
}

CBGPUPage::~CBGPUPage() {
    if (m_refresh_timer.IsRunning()) {
        m_refresh_timer.Stop();
    }
}

void CBGPUPage::create_ui() {
    wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

    // ---- Header: title + status on the left, quiet buttons on the right
    wxBoxSizer* head = new wxBoxSizer(wxHORIZONTAL);
    wxBoxSizer* titles = new wxBoxSizer(wxVERTICAL);
    m_title = new wxStaticText(this, wxID_ANY, K("프린팅 관리"));
    m_title->SetFont(Label::Head_20);
    m_title->SetForegroundColour(kInk);
    m_status_label = new wxStaticText(this, wxID_ANY, K("로그인 확인 중…"));
    m_status_label->SetFont(Label::Body_13);
    m_status_label->SetForegroundColour(muted_on_bg());
    titles->Add(m_title);
    titles->Add(m_status_label, 0, wxTOP, 4);

    auto* settings_btn = new CgButton(this, ID_CBGPU_SETTINGS, K("설정"), CgButton::Secondary, 36);
    auto* refresh_btn = new CgButton(this, ID_CBGPU_REFRESH, K("새로고침"), CgButton::Secondary, 36);
    m_auth_btn = new CgButton(this, ID_CBGPU_LOGIN, K("로그인"), CgButton::Primary, 36);
    head->Add(titles, 1, wxALIGN_CENTER_VERTICAL);
    head->Add(settings_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    head->Add(refresh_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    head->Add(m_auth_btn, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(head, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 24);

    // ---- CgTabs
    m_tabs = new CgTabs(this, {K("대기"), K("출력 중"), K("완료"), K("프린터")});
    m_tabs->on_change = [this](int i) { show_tab(i); };
    root->Add(m_tabs, 0, wxLEFT | wxRIGHT | wxTOP, 24);

    // ---- Body: list on the left, detail card on the right
    wxBoxSizer* body = new wxBoxSizer(wxHORIZONTAL);

    wxBoxSizer* lists = new wxBoxSizer(wxVERTICAL);
    auto make_list = [&](const char* empty, std::function<void(const std::string&)> activate) {
        auto* l = new CgList(this);
        l->SetEmptyText(K(empty));
        l->on_select = [this](const std::string&) { update_detail(); update_actions(); };
        l->on_activate = activate;
        lists->Add(l, 1, wxEXPAND);
        return l;
    };
    auto activate_load = [this](const std::string&) { if (auto j = get_selected_job()) load_job_to_plater(j); };
    m_queue_list = make_list("기다리는 신청이 없어요", activate_load);
    m_printing_list = make_list("출력 중인 신청이 없어요", activate_load);
    m_done_list = make_list("완료된 신청이 없어요", activate_load);
    m_printer_list = make_list("프린터를 불러오는 중이에요", nullptr);
    m_printing_list->Hide(); m_done_list->Hide(); m_printer_list->Hide();
    body->Add(lists, 1, wxEXPAND | wxRIGHT, 16);

    CgCard* card = new CgCard(this);
    card->SetMinSize(wxSize(340, -1));
    wxBoxSizer* cs = new wxBoxSizer(wxVERTICAL);

    m_preview = new wxStaticBitmap(card, wxID_ANY, wxBitmap(1, 1));
    m_preview->Hide();
    m_detail_title = new wxStaticText(card, wxID_ANY, wxEmptyString);
    m_detail_title->SetFont(Label::Head_16);
    m_detail_title->SetForegroundColour(kInk);
    m_detail_title->SetBackgroundColour(kTile);
    m_detail_hint = new wxStaticText(card, wxID_ANY, K("목록에서 신청을 선택하면\n여기에 자세한 내용이 보여요.\n더블클릭하면 바로 Plater에 불러와요."));
    m_detail_hint->SetFont(Label::Body_13);
    m_detail_hint->SetForegroundColour(kT60);
    m_detail_hint->SetBackgroundColour(kTile);

    m_detail_grid = new wxPanel(card, wxID_ANY);
    m_detail_grid->SetBackgroundColour(kTile);
    auto* grid = new wxFlexGridSizer(2, 8, 12);
    grid->AddGrowableCol(1, 1);
    const char* labels[] = {"신청자", "신청 시각", "소재 / 색상", "플레이트", "선호 프린터", "사용 목적", "메모"};
    for (const char* name : labels) {
        auto* l = new wxStaticText(m_detail_grid, wxID_ANY, K(name));
        l->SetFont(Label::Body_12); l->SetForegroundColour(kT60); l->SetBackgroundColour(kTile);
        auto* v = new wxStaticText(m_detail_grid, wxID_ANY, wxEmptyString);
        v->SetFont(Label::Body_13); v->SetForegroundColour(kInk); v->SetBackgroundColour(kTile);
        grid->Add(l, 0, wxALIGN_TOP);
        grid->Add(v, 1, wxEXPAND);
        m_detail_rows.emplace_back(l, v);
    }
    m_detail_grid->SetSizer(grid);

    m_btn_start = new CgButton(card, ID_CBGPU_START, K("출력 시작"), CgButton::Primary);
    m_btn_plate_done = new CgButton(card, ID_CBGPU_PLATE_DONE, K("플레이트 완료"), CgButton::Primary);
    m_btn_load = new CgButton(card, ID_CBGPU_LOAD, K("Plater에 불러오기"), CgButton::Secondary);
    m_btn_fail_requeue = new CgButton(card, ID_CBGPU_FAIL_REQUEUE, K("실패 · 대기열로 되돌리기"), CgButton::Danger);

    cs->Add(m_preview, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 14);
    cs->Add(m_detail_title, 0, wxEXPAND | wxBOTTOM, 14);
    cs->Add(m_detail_hint, 0, wxEXPAND);
    cs->Add(m_detail_grid, 0, wxEXPAND);
    cs->AddStretchSpacer(1);
    cs->Add(m_btn_start, 0, wxEXPAND | wxTOP, 16);
    cs->Add(m_btn_plate_done, 0, wxEXPAND | wxTOP, 16);
    cs->Add(m_btn_load, 0, wxEXPAND | wxTOP, 8);
    cs->Add(m_btn_fail_requeue, 0, wxEXPAND | wxTOP, 8);
    wxBoxSizer* pad = new wxBoxSizer(wxVERTICAL);
    pad->Add(cs, 1, wxEXPAND | wxALL, 20);
    card->SetSizer(pad);
    body->Add(card, 0, wxEXPAND);

    root->Add(body, 1, wxEXPAND | wxALL, 24);
    SetSizer(root);

    update_detail();
    update_actions();
    Layout();
}

CgList* CBGPUPage::current_list() const {
    switch (m_tab) {
    case 0: return m_queue_list;
    case 1: return m_printing_list;
    case 2: return m_done_list;
    default: return m_printer_list;
    }
}

void CBGPUPage::show_tab(int i) {
    m_tab = i;
    m_queue_list->Show(i == 0);
    m_printing_list->Show(i == 1);
    m_done_list->Show(i == 2);
    m_printer_list->Show(i == 3);
    update_detail();
    update_actions();
    Layout();
}

void CBGPUPage::update_login_status_ui() {
    const auto& config = CBGPUConfig::instance();
    if (config.is_logged_in()) {
        std::string display_name = config.full_name.empty() ? config.user_email : config.full_name;
        int waiting = 0, printing = 0;
        for (const auto& j : m_jobs) { waiting += (j.is_pending() || j.is_accepted()); printing += j.is_printing(); }
        wxString line = wxString::Format(K("%s  ·  대기 %d  ·  출력 중 %d"), U(display_name), waiting, printing);
        if (!m_last_msg.empty()) line += wxT("  ·  ") + m_last_msg;
        m_status_label->SetLabel(line);
        m_auth_btn->SetLabel(K("로그아웃"));
    } else {
        m_status_label->SetLabel(K("로그인하면 나에게 온 프린팅 신청이 보여요."));
        m_auth_btn->SetLabel(K("로그인"));
    }
    Layout();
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

    m_status_label->SetLabel(K("불러오는 중…"));

    // Renew the token first when it is about to expire (also covers an app restart after >1h).
    CBGPUApiClient::instance().ensure_session(false, [this](bool ok) {
        wxTheApp->CallAfter([this, ok]() {
            if (!ok) {
                m_jobs.clear();
                m_printers.clear();
                update_lists_ui();
                update_login_status_ui();
                m_status_label->SetLabel(K("로그인이 만료됐어요. 다시 로그인해 주세요."));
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
                        else { update_login_status_ui(); m_status_label->SetLabel(K("로그인이 만료됐어요. 다시 로그인해 주세요.")); }
                    });
                });
                return;
            } else {
                m_status_label->SetLabel(K("불러오지 못했어요: ") + U(err));
            }
        });
    });

    CBGPUApiClient::instance().fetch_printers([this](bool success, const std::vector<CBGPUPrinter>& printers, const std::string&) {
        wxTheApp->CallAfter([this, success, printers]() {
            if (success) {
                m_printers = printers;
                update_lists_ui();
            }
        });
    });
}

void CBGPUPage::update_lists_ui() {
    std::vector<CgRow> queue, printing, done, printer_rows;
    std::vector<const CBGPUPrintJob*> q, p, d;
    for (const auto& job : m_jobs) {
        if (job.is_pending() || job.is_accepted()) q.push_back(&job);
        else if (job.is_printing()) p.push_back(&job);
        else if (job.is_done()) d.push_back(&job);
    }
    // Oldest request first: that is the order they should be printed in.
    std::sort(q.begin(), q.end(), [](const CBGPUPrintJob* a, const CBGPUPrintJob* b) { return a->created_at < b->created_at; });

    auto name = [](const CBGPUPrintJob& j) { return U(j.file_name.empty() ? j.id.substr(0, 8) : j.file_name); };
    auto mat = [](const CBGPUPrintJob& j) {
        std::string m = j.material + (j.color.empty() ? "" : (" / " + j.color));
        return U(m) + wxString::Format(K("  ·  플레이트 %d"), j.plate_count);
    };
    for (auto* j : q)
        queue.push_back({j->id, name(*j), mat(*j) + (j->user_email.empty() ? wxString() : wxT("  ·  ") + U(j->user_email)),
                         format_time(j->created_at), status_label_ko(j->status), status_color(j->status)});
    for (auto* j : p)
        printing.push_back({j->id, name(*j), wxString::Format(K("프린터 #%d  ·  플레이트 %d / %d"), j->printer_id, j->plates_completed, j->plate_count),
                            j->estimated_end_at.empty() ? wxString() : K("예상 ") + format_time(j->estimated_end_at), status_label_ko(j->status), status_color(j->status)});
    for (auto* j : d)
        done.push_back({j->id, name(*j), mat(*j), format_time(j->completed_at), status_label_ko(j->status), status_color(j->status)});
    for (const auto& pr : m_printers) {
        wxString sub = K("비어 있어요");
        wxString meta;
        if (pr.status == "printing" || pr.status == "done") {
            sub = U(pr.current_job_id.substr(0, 8));
            for (const auto& j : m_jobs) if (j.id == pr.current_job_id) { sub = name(j); break; }
            if (!pr.estimated_end_at.empty()) meta = K("예상 ") + format_time(pr.estimated_end_at);
        } else if (pr.status == "maintenance") sub = K("점검 중");
        printer_rows.push_back({std::to_string(pr.id), U(pr.name), sub, meta, status_label_ko(pr.status), status_color(pr.status)});
    }

    m_queue_list->SetRows(std::move(queue));
    m_printing_list->SetRows(std::move(printing));
    m_done_list->SetRows(std::move(done));
    m_printer_list->SetRows(std::move(printer_rows));
    m_printer_list->SetEmptyText(K("프린터가 없어요"));

    m_tabs->SetLabels({wxString::Format(K("대기 %d"), (int) q.size()), wxString::Format(K("출력 중 %d"), (int) p.size()),
                       wxString::Format(K("완료 %d"), (int) d.size()), wxString::Format(K("프린터 %d"), (int) m_printers.size())});
    update_detail();
    update_actions();
    Layout();
    notify_listener();
}

std::shared_ptr<CBGPUPrintJob> CBGPUPage::get_selected_job() {
    if (m_tab > 2) return nullptr;
    const std::string id = current_list()->selected_id();
    if (id.empty()) return nullptr;
    for (const auto& j : m_jobs)
        if (j.id == id) return std::make_shared<CBGPUPrintJob>(j);
    return nullptr;
}

void CBGPUPage::update_detail() {
    auto job = get_selected_job();
    const bool has = job != nullptr;
    m_detail_hint->Show(!has);
    m_detail_grid->Show(has);
    m_detail_title->Show(has);
    if (m_tab > 2) m_detail_hint->SetLabel(K("프린터 상태는\n홈 화면에서도 한눈에 볼 수 있어요."));
    else m_detail_hint->SetLabel(K("목록에서 신청을 선택하면\n여기에 자세한 내용이 보여요.\n더블클릭하면 바로 Plater에 불러와요."));
    if (!has) {
        m_preview->Hide();
        m_detail_hint->GetParent()->Layout();
        Layout();
        return;
    }

    m_detail_title->SetLabel(U(job->file_name.empty() ? job->id : job->file_name));
    m_detail_title->Wrap(296);
    const std::string mat = job->material + (job->color.empty() ? "" : " / " + job->color);
    const wxString vals[] = {
        U(job->user_email.empty() ? "-" : job->user_email), format_time(job->created_at), U(mat.empty() ? "-" : mat),
        wxString::Format(wxT("%d"), job->plate_count),
        job->preferred_printer_id > 0 ? wxString::Format(wxT("#%d"), job->preferred_printer_id) : wxString(wxT("-")),
        U(job->purpose.empty() ? "-" : job->purpose), U(job->notes.empty() ? "-" : job->notes)};
    for (size_t i = 0; i < m_detail_rows.size(); ++i) {
        m_detail_rows[i].second->SetLabel(vals[i]);
        m_detail_rows[i].second->Wrap(200);
    }
    show_preview(job);
    m_detail_grid->Layout();
    m_detail_grid->GetParent()->Layout();
    Layout();
}

// Show only the actions that make sense for the current tab, so there is always one obvious next step.
void CBGPUPage::update_actions() {
    const bool has_sel = get_selected_job() != nullptr;
    m_btn_start->Show(m_tab == 0);
    m_btn_plate_done->Show(m_tab == 1);
    m_btn_fail_requeue->Show(m_tab == 1);
    m_btn_load->Show(m_tab <= 2);
    for (CgButton* b : {m_btn_start, m_btn_plate_done, m_btn_fail_requeue, m_btn_load}) b->Enable(has_sel);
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
            const int max_w = 296, max_h = 190;
            double s = std::min((double) max_w / img.GetWidth(), (double) max_h / img.GetHeight());
            m_preview->SetBitmap(wxBitmap(img.Scale(std::max(1, int(img.GetWidth() * s)), std::max(1, int(img.GetHeight() * s)), wxIMAGE_QUALITY_HIGH)));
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

void CBGPUPage::on_settings_clicked(wxCommandEvent&) {
    auto& config = CBGPUConfig::instance();

    wxTextEntryDialog url_dlg(this, K("CBGPU 서버 주소"), K("서버 설정"), U(config.supabase_url));
    if (url_dlg.ShowModal() != wxID_OK) return;
    config.supabase_url = url_dlg.GetValue().ToStdString();

    wxTextEntryDialog key_dlg(this, K("CBGPU 공개 키 (anon key)"), K("서버 설정"), U(config.supabase_anon_key));
    if (key_dlg.ShowModal() != wxID_OK) return;
    config.supabase_anon_key = key_dlg.GetValue().ToStdString();

    config.save();
    m_last_msg = K("설정을 저장했어요");
    update_login_status_ui();
    if (config.is_logged_in()) refresh_data();
}

void CBGPUPage::on_login_clicked(wxCommandEvent&) {
    auto& config = CBGPUConfig::instance();
    if (config.is_logged_in()) {
        config.logout();
        m_jobs.clear();
        m_printers.clear();
        m_last_msg.clear();
        update_lists_ui();
        update_login_status_ui();
        return;
    }

    wxTextEntryDialog email_dlg(this, K("CBGPU 계정 이메일"), K("로그인"), U(config.user_email));
    if (email_dlg.ShowModal() != wxID_OK) return;
    std::string email = email_dlg.GetValue().ToStdString();

    wxPasswordEntryDialog pass_dlg(this, K("비밀번호"), K("로그인"));
    if (pass_dlg.ShowModal() != wxID_OK) return;
    std::string password = pass_dlg.GetValue().ToStdString();

    m_status_label->SetLabel(K("로그인하는 중…"));
    m_last_msg.clear();

    CBGPUApiClient::instance().login(email, password, [this](bool success, const std::string& msg) {
        wxTheApp->CallAfter([this, success, msg]() {
            if (success) {
                m_last_msg = K("로그인했어요");
                update_login_status_ui();
                refresh_data();
            } else {
                wxMessageBox(U(msg), K("로그인하지 못했어요"), wxOK | wxICON_ERROR);
                update_login_status_ui();
            }
        });
    });
}

void CBGPUPage::on_refresh_clicked(wxCommandEvent&) {
    refresh_data();
}

void CBGPUPage::on_load_to_plater_clicked(wxCommandEvent&) {
    auto job = get_selected_job();
    if (!job) {
        wxMessageBox(K("먼저 목록에서 신청을 선택해 주세요."), K("알림"), wxOK | wxICON_WARNING);
        return;
    }
    load_job_to_plater(job);
}

void CBGPUPage::load_job_to_plater(std::shared_ptr<CBGPUPrintJob> job, std::function<void()> on_loaded) {
    m_status_label->SetLabel(K("파일을 받는 중: ") + U(job->file_name));

    CBGPUApiClient::instance().download_job_file(*job,
        [this](int percent) {
            wxTheApp->CallAfter([this, percent]() {
                m_status_label->SetLabel(wxString::Format(K("파일을 받는 중… %d%%"), percent));
            });
        },
        [this, job, on_loaded](bool success, const std::string& path, const std::string& err) {
            wxTheApp->CallAfter([this, job, on_loaded, success, path, err]() {
                if (!success) {
                    wxMessageBox(K("파일을 받지 못했어요.\n\n") + U(err), K("다운로드 실패"), wxOK | wxICON_ERROR);
                    m_last_msg = K("다운로드 실패");
                    update_login_status_ui();
                    return;
                }
                Plater* plater = m_main_frame ? m_main_frame->plater() : nullptr;
                if (!plater) {
                    m_last_msg = K("Plater를 사용할 수 없어요");
                    update_login_status_ui();
                    return;
                }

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
                m_last_msg = ok ? K("Plater에 불러왔어요") : K("불러오지 못했거나 취소했어요");
                update_login_status_ui();
                if (ok && on_loaded) on_loaded();
                if (!ok)
                    wxMessageBox(K("Plater에 불러오지 못했어요.\n파일: ") + U(path), K("불러오기 실패"), wxOK | wxICON_ERROR);
            });
        }
    );
}

void CBGPUPage::on_start_print_clicked(wxCommandEvent&) {
    auto job = get_selected_job();
    if (!job) {
        wxMessageBox(K("먼저 대기 중인 신청을 선택해 주세요."), K("알림"), wxOK | wxICON_WARNING);
        return;
    }
    // One click: load the model into the Plater, then ask where it prints and mark it as printing.
    load_job_to_plater(job, [this, job]() { ask_printer_and_start(job); });
}

void CBGPUPage::ask_printer_and_start(std::shared_ptr<CBGPUPrintJob> job) {
    if (m_printers.empty()) {
        wxMessageBox(K("프린터 정보가 없어요. 새로고침한 뒤 다시 시도해 주세요."), K("알림"), wxOK | wxICON_WARNING);
        return;
    }

    wxArrayString printer_choices;
    int default_idx = -1;
    for (size_t i = 0; i < m_printers.size(); ++i) {
        const auto& p = m_printers[i];
        printer_choices.Add(wxString::Format(wxT("#%d  %s  (%s)"), p.id, U(p.name), status_label_ko(p.status)));
        if (p.status == "idle" && (p.id == job->preferred_printer_id || default_idx < 0)) default_idx = (int) i;
    }

    wxSingleChoiceDialog choice_dlg(this, K("어느 프린터로 출력할까요?"), K("출력 시작"), printer_choices);
    if (default_idx >= 0) choice_dlg.SetSelection(default_idx);
    if (choice_dlg.ShowModal() != wxID_OK) return;

    int printer_id = m_printers[choice_dlg.GetSelection()].id;

    wxTextEntryDialog hour_dlg(this, K("예상 출력 시간 (시간 단위)"), K("예상 시간"), wxT("4.0"));
    if (hour_dlg.ShowModal() != wxID_OK) return;

    double hours = 4.0;
    hour_dlg.GetValue().ToDouble(&hours);
    if (hours <= 0) hours = 4.0;

    m_status_label->SetLabel(K("출력 중으로 바꾸는 중…"));

    CBGPUApiClient::instance().start_print_job(job->id, printer_id, hours, [this](bool success, const std::string& msg) {
        wxTheApp->CallAfter([this, success, msg]() {
            m_last_msg = success ? K("출력 중으로 표시했어요") : K("출력 시작에 실패했어요");
            if (!success) wxMessageBox(U(msg), K("출력 시작 실패"), wxOK | wxICON_ERROR);
            refresh_data();
        });
    });
}

void CBGPUPage::on_plate_done_clicked(wxCommandEvent&) {
    auto job = get_selected_job();
    if (!job) {
        wxMessageBox(K("먼저 출력 중인 신청을 선택해 주세요."), K("알림"), wxOK | wxICON_WARNING);
        return;
    }

    int completed = job->plates_completed + 1;
    wxString prompt = wxString::Format(K("플레이트 %d / %d 출력이 끝났나요?"), completed, job->plate_count);
    if (wxMessageBox(prompt, K("플레이트 완료"), wxYES_NO | wxICON_QUESTION) != wxYES) {
        return;
    }

    m_status_label->SetLabel(K("저장하는 중…"));

    CBGPUApiClient::instance().complete_plate(*job, job->printer_id, [this](bool success, const std::string& msg) {
        wxTheApp->CallAfter([this, success, msg]() {
            m_last_msg = success ? K("플레이트 완료를 기록했어요") : U(msg);
            if (!success) wxMessageBox(U(msg), K("오류"), wxOK | wxICON_ERROR);
            refresh_data();
        });
    });
}

void CBGPUPage::on_fail_requeue_clicked(wxCommandEvent&) {
    auto job = get_selected_job();
    if (!job) {
        wxMessageBox(K("먼저 실패한 신청을 선택해 주세요."), K("알림"), wxOK | wxICON_WARNING);
        return;
    }

    wxString confirm_msg = wxString::Format(
        K("'%s' 출력이 실패했나요?\n\n이 신청은 대기열로 돌아가고, 프린터 #%d는 다시 '대기' 상태가 돼요."),
        U(job->file_name), job->printer_id);

    if (wxMessageBox(confirm_msg, K("실패 · 대기열로 되돌리기"), wxYES_NO | wxICON_WARNING) != wxYES) {
        return;
    }

    m_status_label->SetLabel(K("대기열로 되돌리는 중…"));

    CBGPUApiClient::instance().fail_and_requeue_job(*job, job->printer_id, [this](bool success, const std::string& msg) {
        wxTheApp->CallAfter([this, success, msg]() {
            if (success) m_last_msg = K("대기열로 되돌리고 프린터를 비웠어요");
            else wxMessageBox(U(msg), K("되돌리지 못했어요"), wxOK | wxICON_ERROR);
            refresh_data();
        });
    });
}

void CBGPUPage::on_timer(wxTimerEvent&) {
    if (CBGPUConfig::instance().is_logged_in()) {
        refresh_data();
    }
}

} // namespace GUI
} // namespace Slic3r
