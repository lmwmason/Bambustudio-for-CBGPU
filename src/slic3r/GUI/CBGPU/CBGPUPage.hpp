#ifndef CBGPU_PAGE_HPP
#define CBGPU_PAGE_HPP

#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/statbmp.h>
#include <wx/timer.h>
#include <functional>
#include <memory>
#include <vector>
#include "CBGPUModels.hpp"
#include "CBGPUWidgets.hpp"

namespace Slic3r {
namespace GUI {

class MainFrame;

// "CBGPU" tab: the manager's print queue. Visual language follows the CBGPU app (see CBGPUWidgets.hpp).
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
    void update_detail();
    void update_actions();
    void fetch_all(bool allow_retry);
    void notify_listener();
    void show_tab(int i);

    void on_login_clicked(wxCommandEvent& event);
    void on_settings_clicked(wxCommandEvent& event);
    void on_refresh_clicked(wxCommandEvent& event);
    void on_load_to_plater_clicked(wxCommandEvent& event);
    void on_start_print_clicked(wxCommandEvent& event);
    void on_plate_done_clicked(wxCommandEvent& event);
    void on_fail_requeue_clicked(wxCommandEvent& event);
    void on_timer(wxTimerEvent& event);

    void load_job_to_plater(std::shared_ptr<CBGPUPrintJob> job, std::function<void()> on_loaded = {});
    void ask_printer_and_start(std::shared_ptr<CBGPUPrintJob> job);
    void show_preview(std::shared_ptr<CBGPUPrintJob> job);

    // Copy of the selected job (m_jobs is replaced on every refresh, so never hand out pointers into it).
    std::shared_ptr<CBGPUPrintJob> get_selected_job();
    cbgpu::CgList* current_list() const;

    MainFrame* m_main_frame{nullptr};
    wxTimer m_refresh_timer;

    wxStaticText* m_title{nullptr};
    wxStaticText* m_status_label{nullptr};
    cbgpu::CgButton* m_auth_btn{nullptr};
    cbgpu::CgTabs* m_tabs{nullptr};
    cbgpu::CgList* m_queue_list{nullptr};
    cbgpu::CgList* m_printing_list{nullptr};
    cbgpu::CgList* m_done_list{nullptr};
    cbgpu::CgList* m_printer_list{nullptr};
    int m_tab{0};

    // Detail card
    wxStaticBitmap* m_preview{nullptr};
    wxStaticText* m_detail_title{nullptr};
    wxStaticText* m_detail_hint{nullptr};
    wxPanel* m_detail_grid{nullptr};
    std::vector<std::pair<wxStaticText*, wxStaticText*>> m_detail_rows; // label, value
    cbgpu::CgButton* m_btn_load{nullptr};
    cbgpu::CgButton* m_btn_start{nullptr};
    cbgpu::CgButton* m_btn_plate_done{nullptr};
    cbgpu::CgButton* m_btn_fail_requeue{nullptr};

    wxString m_last_msg; // last action result, shown in the status line instead of a modal popup
    DataListener m_listener;
    std::vector<CBGPUPrintJob> m_jobs;
    std::vector<CBGPUPrinter> m_printers;

    wxDECLARE_EVENT_TABLE();
};

} // namespace GUI
} // namespace Slic3r

#endif // CBGPU_PAGE_HPP
