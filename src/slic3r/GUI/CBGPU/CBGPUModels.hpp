#ifndef CBGPU_MODELS_HPP
#define CBGPU_MODELS_HPP

#include <string>
#include <vector>
#include "nlohmann/json.hpp"

namespace Slic3r {
namespace GUI {

struct CBGPUPrintJob {
    std::string id;
    std::string user_id;
    std::string user_email;
    std::string requester_name;
    std::string requester_student_id;
    std::string status;              // "pending", "accepted", "printing", "done", "rejected", "canceled"
    std::string mode;                // "beginner", "advanced"
    std::string file_path;
    std::string file_name;
    int quantity{1};
    int plate_count{1};
    int plates_completed{0};
    std::string material;
    std::string color;
    std::string purpose;
    std::string notes;
    int printer_id{0};               // 0 means null
    int preferred_printer_id{0};     // 0 means null
    std::string reject_reason;
    std::string started_at;
    std::string estimated_end_at;
    std::string completed_at;
    std::string created_at;

    bool is_pending() const { return status == "pending"; }
    bool is_accepted() const { return status == "accepted"; }
    bool is_printing() const { return status == "printing"; }
    bool is_done() const { return status == "done"; }

    static CBGPUPrintJob from_json(const nlohmann::json& j) {
        CBGPUPrintJob job;
        if (j.contains("id") && !j["id"].is_null()) job.id = j["id"].get<std::string>();
        if (j.contains("user_id") && !j["user_id"].is_null()) job.user_id = j["user_id"].get<std::string>();
        if (j.contains("user_email") && !j["user_email"].is_null()) job.user_email = j["user_email"].get<std::string>();
        if (j.contains("status") && !j["status"].is_null()) job.status = j["status"].get<std::string>();
        if (j.contains("mode") && !j["mode"].is_null()) job.mode = j["mode"].get<std::string>();
        if (j.contains("file_path") && !j["file_path"].is_null()) job.file_path = j["file_path"].get<std::string>();
        if (j.contains("file_name") && !j["file_name"].is_null()) job.file_name = j["file_name"].get<std::string>();
        if (j.contains("quantity") && !j["quantity"].is_null()) job.quantity = j["quantity"].get<int>();
        if (j.contains("plate_count") && !j["plate_count"].is_null()) job.plate_count = j["plate_count"].get<int>();
        if (j.contains("plates_completed") && !j["plates_completed"].is_null()) job.plates_completed = j["plates_completed"].get<int>();
        if (j.contains("material") && !j["material"].is_null()) job.material = j["material"].get<std::string>();
        if (j.contains("color") && !j["color"].is_null()) job.color = j["color"].get<std::string>();
        if (j.contains("purpose") && !j["purpose"].is_null()) job.purpose = j["purpose"].get<std::string>();
        if (j.contains("notes") && !j["notes"].is_null()) job.notes = j["notes"].get<std::string>();
        if (j.contains("printer_id") && !j["printer_id"].is_null()) job.printer_id = j["printer_id"].get<int>();
        if (j.contains("preferred_printer_id") && !j["preferred_printer_id"].is_null()) job.preferred_printer_id = j["preferred_printer_id"].get<int>();
        if (j.contains("reject_reason") && !j["reject_reason"].is_null()) job.reject_reason = j["reject_reason"].get<std::string>();
        if (j.contains("started_at") && !j["started_at"].is_null()) job.started_at = j["started_at"].get<std::string>();
        if (j.contains("estimated_end_at") && !j["estimated_end_at"].is_null()) job.estimated_end_at = j["estimated_end_at"].get<std::string>();
        if (j.contains("completed_at") && !j["completed_at"].is_null()) job.completed_at = j["completed_at"].get<std::string>();
        if (j.contains("created_at") && !j["created_at"].is_null()) job.created_at = j["created_at"].get<std::string>();
        return job;
    }
};

struct CBGPUPrinter {
    int id{0};
    std::string name;
    std::string status;              // "idle", "printing", "done", "maintenance"
    std::string current_job_id;
    std::string estimated_end_at;

    static CBGPUPrinter from_json(const nlohmann::json& j) {
        CBGPUPrinter p;
        if (j.contains("id") && !j["id"].is_null()) p.id = j["id"].get<int>();
        if (j.contains("name") && !j["name"].is_null()) p.name = j["name"].get<std::string>();
        if (j.contains("status") && !j["status"].is_null()) p.status = j["status"].get<std::string>();
        if (j.contains("current_job_id") && !j["current_job_id"].is_null()) p.current_job_id = j["current_job_id"].get<std::string>();
        if (j.contains("estimated_end_at") && !j["estimated_end_at"].is_null()) p.estimated_end_at = j["estimated_end_at"].get<std::string>();
        return p;
    }
};

} // namespace GUI
} // namespace Slic3r

#endif // CBGPU_MODELS_HPP
