#ifndef CBGPU_DASHBOARD_HPP
#define CBGPU_DASHBOARD_HPP

#include <functional>
#include <vector>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/button.h>
#include "CBGPUModels.hpp"

namespace Slic3r {
namespace GUI {

// Home tab: read-only overview of CBGPU 3D printing (queue, printers, what is next).
class CBGPUDashboard : public wxPanel {
public:
    CBGPUDashboard(wxWindow* parent, std::function<void()> on_open_manager);

    void update(const std::vector<CBGPUPrintJob>& jobs, const std::vector<CBGPUPrinter>& printers, bool logged_in);

private:
    wxStaticText* make_tile(wxWindow* parent, wxSizer* row, const wxString& caption);

    std::function<void()> m_on_open;
    wxStaticText* m_subtitle{nullptr};
    wxStaticText* m_waiting{nullptr};
    wxStaticText* m_printing{nullptr};
    wxStaticText* m_done_today{nullptr};
    wxStaticText* m_idle{nullptr};
    wxPanel* m_printer_panel{nullptr};
    wxStaticText* m_queue_text{nullptr};
};

} // namespace GUI
} // namespace Slic3r

#endif // CBGPU_DASHBOARD_HPP
