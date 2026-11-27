#include "CBGPUConfig.hpp"
#include <fstream>
#include <boost/filesystem.hpp>
#include <boost/log/trivial.hpp>
#include "libslic3r/Utils.hpp"
#include "nlohmann/json.hpp"

namespace fs = boost::filesystem;

namespace Slic3r {
namespace GUI {

CBGPUConfig& CBGPUConfig::instance() {
    static CBGPUConfig inst;
    return inst;
}

std::string CBGPUConfig::get_config_file_path() const {
    fs::path p = fs::path(data_dir()) / "cbgpu_config.json";
    return p.string();
}

bool CBGPUConfig::load() {
    std::string path = get_config_file_path();
    if (!fs::exists(path)) {
        return false;
    }

    try {
        std::ifstream ifs(path);
        if (!ifs.is_open()) return false;

        nlohmann::json j;
        ifs >> j;

        if (j.contains("supabase_url") && !j["supabase_url"].is_null())
            supabase_url = j["supabase_url"].get<std::string>();
        if (j.contains("supabase_anon_key") && !j["supabase_anon_key"].is_null())
            supabase_anon_key = j["supabase_anon_key"].get<std::string>();
        if (j.contains("access_token") && !j["access_token"].is_null())
            access_token = j["access_token"].get<std::string>();
        if (j.contains("refresh_token") && !j["refresh_token"].is_null())
            refresh_token = j["refresh_token"].get<std::string>();
        if (j.contains("user_id") && !j["user_id"].is_null())
            user_id = j["user_id"].get<std::string>();
        if (j.contains("user_email") && !j["user_email"].is_null())
            user_email = j["user_email"].get<std::string>();
        if (j.contains("full_name") && !j["full_name"].is_null())
            full_name = j["full_name"].get<std::string>();
        if (j.contains("student_id") && !j["student_id"].is_null())
            student_id = j["student_id"].get<std::string>();
        if (j.contains("managed_printer_ids") && j["managed_printer_ids"].is_array()) {
            managed_printer_ids.clear();
            for (auto& item : j["managed_printer_ids"]) {
                if (item.is_number_integer()) managed_printer_ids.push_back(item.get<int>());
            }
        }
        return true;
    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(error) << "[CBGPU] Failed to load config: " << e.what();
        return false;
    }
}

bool CBGPUConfig::save() {
    std::string path = get_config_file_path();
    try {
        nlohmann::json j;
        j["supabase_url"] = supabase_url;
        j["supabase_anon_key"] = supabase_anon_key;
        j["access_token"] = access_token;
        j["refresh_token"] = refresh_token;
        j["user_id"] = user_id;
        j["user_email"] = user_email;
        j["full_name"] = full_name;
        j["student_id"] = student_id;
        j["managed_printer_ids"] = managed_printer_ids;

        std::ofstream ofs(path);
        if (!ofs.is_open()) return false;
        ofs << j.dump(2);
        return true;
    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(error) << "[CBGPU] Failed to save config: " << e.what();
        return false;
    }
}

void CBGPUConfig::logout() {
    access_token.clear();
    refresh_token.clear();
    user_id.clear();
    user_email.clear();
    full_name.clear();
    student_id.clear();
    managed_printer_ids.clear();
    save();
}

} // namespace GUI
} // namespace Slic3r
