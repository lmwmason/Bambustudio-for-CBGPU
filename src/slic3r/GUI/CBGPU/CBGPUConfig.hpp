#ifndef CBGPU_CONFIG_HPP
#define CBGPU_CONFIG_HPP

#include <string>
#include <vector>

namespace Slic3r {
namespace GUI {

class CBGPUConfig {
public:
    static CBGPUConfig& instance();

    bool load();
    bool save();

    bool is_logged_in() const { return !access_token.empty(); }
    void logout();

    std::string supabase_url{"https://cbgpu.com"};
    std::string supabase_anon_key{"sb_publishable_fWE68mJ0qDMA0CdgU2D5nK_7jWO2mVR"};
    std::string access_token;
    std::string refresh_token;
    std::string user_id;
    std::string user_email;
    std::string full_name;
    std::string student_id;
    std::vector<int> managed_printer_ids;

private:
    CBGPUConfig() = default;
    std::string get_config_file_path() const;
};

} // namespace GUI
} // namespace Slic3r

#endif // CBGPU_CONFIG_HPP
