#ifndef CBGPU_PAGE_HPP
#define CBGPU_PAGE_HPP

#include <wx/panel.h>
#include <wx/listctrl.h>
#include <wx/stattext.h>
#include <wx/button.h>
#include <wx/textctrl.h>
#include <wx/choice.h>
#include <wx/spinctrl.h>
#include <wx/timer.h>
#include <wx/notebook.h>
#include <vector>
#include <memory>
#include <functional>
#include <wx/statbmp.h>
#include "CBGPUModels.hpp"

namespace Slic3r {
namespace GUI {

class MainFrame;

class CBGPUPage : public wxPanel {
public:
    CBGPUPage(wxWindow* parent, MainFrame* main_frame);
    ~CBGPUPage();

    void refresh_data();

    // Lets the Home dashboard mirror our data without polling the server a second time.
    using DataListener = std::function<void(const std::vector<CBGPUPrintJob>&, const std::vector<CBGPUPrinter>&, bool logged_in)>;
    void set_data_listener(DataListener l);

private:
    void create_ui();
    void update_login_status_ui();
    void update_lists_ui();

    void on_login_clicked(wxCommandEvent& event);
    void on_logout_clicked(wxCommandEvent& event);
    void on_settings_clicked(wxCommandEvent& event);
    void on_refresh_clicked(wxCommandEvent& event);
    void on_load_to_plater_clicked(wxCommandEvent& event);
    void on_start_print_clicked(wxCommandEvent& event);
    void on_plate_done_clicked(wxCommandEvent& event);
    void on_fail_requeue_clicked(wxCommandEvent& event);
    void on_timer(wxTimerEvent& event);
    void on_job_selected(wxListEvent& event);
    void on_job_activated(wxListEvent& event);
    void load_job_to_plater(std::shared_ptr<CBGPUPrintJob> job, std::function<void()> on_loaded = {});
    void ask_printer_and_start(std::shared_ptr<CBGPUPrintJob> job);
    void update_actions();
    void fetch_all(bool allow_retry);
    void show_preview(std::shared_ptr<CBGPUPrintJob> job);
    void on_tab_changed(wxBookCtrlEvent& event);

    std::shared_ptr<CBGPUPrintJob> get_selected_job();

    MainFrame* m_main_frame{nullptr};
    wxTimer m_refresh_timer;

    // UI elements
    wxStaticText* m_status_label{nullptr};
    wxButton* m_auth_btn{nullptr};
    wxButton* m_refresh_btn{nullptr};

    wxNotebook* m_sub_notebook{nullptr};
    wxListCtrl* m_queue_list{nullptr};
    wxListCtrl* m_printing_list{nullptr};
    wxListCtrl* m_done_list{nullptr};
    wxListCtrl* m_printer_list{nullptr};

    // Action buttons
    wxButton* m_btn_load{nullptr};
    wxButton* m_btn_start{nullptr};
    wxButton* m_btn_plate_done{nullptr};
    wxButton* m_btn_fail_requeue{nullptr};

    // Detail text
    wxStaticText* m_detail_text{nullptr};
    wxStaticBitmap* m_preview{nullptr};
    DataListener m_listener;
    void notify_listener();
    wxString m_last_msg; // last action result, shown in the status line instead of a modal popup

    // Cached data
    std::vector<CBGPUPrintJob> m_jobs;
    std::vector<CBGPUPrinter> m_printers;

    wxDECLARE_EVENT_TABLE();
};

} // namespace GUI
} // namespace Slic3r

#endif // CBGPU_PAGE_HPP
