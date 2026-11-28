#include "CBGPUApiClient.hpp"
#include "CBGPUConfig.hpp"
#include <cctype>
#include <cstdio>
#include <chrono>
#include <mutex>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <fstream>
#include <boost/filesystem.hpp>
#include <boost/log/trivial.hpp>
#include "slic3r/Utils/Http.hpp"
#include "libslic3r/Utils.hpp"
#include "nlohmann/json.hpp"

namespace fs = boost::filesystem;

namespace Slic3r {
namespace GUI {

static std::string current_iso8601_utc() {
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm gm{};
#if defined(_WIN32)
    gmtime_s(&gm, &tt);
#else
    gmtime_r(&tt, &gm);
#endif
    std::ostringstream ss;
    ss << std::put_time(&gm, "%Y-%m-%dT%H:%M:%SZ");
    return ss.str();
}

// Http::on_error fires for any HTTP >= 400 with an empty `error`; the real reason (RLS, expired JWT, ...) is in the body.
static std::string err_text(unsigned status, const std::string& error, const std::string& body) {
    return "Request failed (" + std::to_string(status) + "): " + error + (body.empty() ? "" : " " + body);
}

std::string CBGPUApiClient::cache_file_path(const CBGPUPrintJob& job) {
    std::string filename = job.file_name.empty() ? (job.id + ".3mf") : job.file_name;
    // Keep the cache name filesystem/HTML-safe (Plater refuses <, >, " in project paths) but keep the extension.
    for (auto& c : filename) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) c = '_';
    return (fs::path(data_dir()) / "cbgpu_cache" / (job.id + "_" + filename)).string();
}

// True if the JWT's `exp` is within `seconds` from now. Unparseable tokens report false (the 401 retry covers them).
static bool jwt_expires_within(const std::string& jwt, long seconds) {
    auto dot = jwt.find('.');
    if (dot == std::string::npos) return false;
    auto end = jwt.find('.', dot + 1);
    std::string b64 = jwt.substr(dot + 1, end == std::string::npos ? std::string::npos : end - dot - 1);
    std::string bin;
    int val = 0, bits = -8;
    for (unsigned char c : b64) {
        int d;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '-' || c == '+') d = 62;
        else if (c == '_' || c == '/') d = 63;
        else continue;
        val = (val << 6) + d;
        bits += 6;
        if (bits >= 0) { bin.push_back(char((val >> bits) & 0xFF)); bits -= 8; }
    }
    try {
        auto j = nlohmann::json::parse(bin);
        if (!j.contains("exp") || !j["exp"].is_number()) return false;
        long exp = j["exp"].get<long>();
        long now = (long) std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        return exp - now < seconds;
    } catch (...) { return false; }
}

CBGPUApiClient& CBGPUApiClient::instance() {
    static CBGPUApiClient inst;
    return inst;
}

std::string CBGPUApiClient::get_rest_url(const std::string& path) const {
    const auto& config = CBGPUConfig::instance();
    std::string base = config.supabase_url;
    if (!base.empty() && base.back() == '/') base.pop_back();
    std::string prefix = (base.find("/backend") != std::string::npos) ? "" : "/backend";
    return base + prefix + "/rest/v1" + path;
}

std::string CBGPUApiClient::get_storage_url(const std::string& bucket, const std::string& path) const {
    const auto& config = CBGPUConfig::instance();
    std::string base = config.supabase_url;
    if (!base.empty() && base.back() == '/') base.pop_back();
    std::string prefix = (base.find("/backend") != std::string::npos) ? "" : "/backend";
    // Private bucket => the `authenticated` route (the one the CBGPU web gateway authorizes), and each
    // path segment percent-encoded so names with spaces / Korean / '+' reach the server intact.
    std::string encoded;
    for (unsigned char c : path) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') encoded += char(c);
        else { char buf[4]; snprintf(buf, sizeof buf, "%%%02X", c); encoded += buf; }
    }
    return base + prefix + "/storage/v1/object/authenticated/" + bucket + "/" + encoded;
}

std::string CBGPUApiClient::get_auth_url(const std::string& path) const {
    const auto& config = CBGPUConfig::instance();
    std::string base = config.supabase_url;
    if (!base.empty() && base.back() == '/') base.pop_back();
    std::string prefix = (base.find("/backend") != std::string::npos) ? "" : "/backend";
    return base + prefix + "/auth/v1" + path;
}

void CBGPUApiClient::ensure_session(bool force, std::function<void(bool ok)> cb) {
    auto& config = CBGPUConfig::instance();
    if (config.refresh_token.empty() || (!force && !jwt_expires_within(config.access_token, 300))) {
        if (cb) cb(true);
        return;
    }

    // One refresh at a time: refresh tokens rotate, so concurrent refreshes would invalidate each other.
    static std::mutex mtx;
    static std::vector<std::function<void(bool)>> waiters;
    {
        std::lock_guard<std::mutex> lock(mtx);
        waiters.push_back(std::move(cb));
        if (waiters.size() > 1) return;
    }
    auto finish = [](bool ok) {
        std::vector<std::function<void(bool)>> w;
        { std::lock_guard<std::mutex> lock(mtx); w.swap(waiters); }
        for (auto& f : w) if (f) f(ok);
    };

    nlohmann::json payload;
    payload["refresh_token"] = config.refresh_token;
    Slic3r::Http http = Slic3r::Http::post(get_auth_url("/token?grant_type=refresh_token"));
    http.header("Content-Type", "application/json");
    if (!config.supabase_anon_key.empty()) http.header("apikey", config.supabase_anon_key);
    http.set_post_body(payload.dump());

    http.on_complete([finish](std::string body, unsigned status) {
        try {
            auto j = nlohmann::json::parse(body);
            auto& cfg = CBGPUConfig::instance();
            cfg.access_token = j.at("access_token").get<std::string>();
            if (j.contains("refresh_token")) cfg.refresh_token = j["refresh_token"].get<std::string>();
            cfg.save();
            finish(true);
        } catch (const std::exception& e) {
            BOOST_LOG_TRIVIAL(error) << "[CBGPU] token refresh parse failed: " << e.what();
            finish(false);
        }
    });
    http.on_error([finish](std::string body, std::string error, unsigned status) {
        // 4xx = refresh token expired/revoked -> session is over. Network errors keep the session and are retried later.
        if (status >= 400 && status < 500) CBGPUConfig::instance().logout();
        finish(status == 0); // offline: let the caller try with the old token instead of logging out
    });
    http.perform();
}

void CBGPUApiClient::login(const std::string& email, const std::string& password, Callback callback) {
    auto& config = CBGPUConfig::instance();
    std::string url = get_auth_url("/token?grant_type=password");

    nlohmann::json payload;
    payload["email"] = email;
    payload["password"] = password;

    Slic3r::Http http = Slic3r::Http::post(url);
    http.header("Content-Type", "application/json");
    if (!config.supabase_anon_key.empty()) {
        http.header("apikey", config.supabase_anon_key);
    }
    http.set_post_body(payload.dump());

    http.on_complete([callback](std::string body, unsigned status) {
        if (status >= 200 && status < 300) {
            try {
                auto j = nlohmann::json::parse(body);
                auto& cfg = CBGPUConfig::instance();
                if (j.contains("access_token")) cfg.access_token = j["access_token"].get<std::string>();
                if (j.contains("refresh_token")) cfg.refresh_token = j["refresh_token"].get<std::string>();
                if (j.contains("user") && j["user"].is_object()) {
                    auto u = j["user"];
                    if (u.contains("id")) cfg.user_id = u["id"].get<std::string>();
                    if (u.contains("email")) cfg.user_email = u["email"].get<std::string>();
                }
                cfg.save();
                if (callback) callback(true, "Login successful");
            } catch (const std::exception& e) {
                if (callback) callback(false, std::string("Failed to parse login response: ") + e.what());
            }
        } else {
            if (callback) callback(false, "Login failed (HTTP " + std::to_string(status) + "): " + body);
        }
    });

    http.on_error([callback](std::string body, std::string error, unsigned status) {
        if (callback) callback(false, err_text(status, error, body));
    });

    http.perform();
}

void CBGPUApiClient::fetch_print_jobs(JobsCallback callback) {
    const auto& config = CBGPUConfig::instance();
    // A manager only sees the requests assigned to them. Fail closed if we don't know who is logged in.
    if (config.user_id.empty()) {
        if (callback) callback(true, {}, "");
        return;
    }
    std::string url = get_rest_url("/print_jobs?select=*&manager_id=eq." + config.user_id + "&order=created_at.desc&limit=200");

    Slic3r::Http http = Slic3r::Http::get(url);
    if (!config.supabase_anon_key.empty()) {
        http.header("apikey", config.supabase_anon_key);
    }
    if (!config.access_token.empty()) {
        http.header("Authorization", "Bearer " + config.access_token);
    }

    http.on_complete([callback](std::string body, unsigned status) {
        if (status >= 200 && status < 300) {
            try {
                auto j = nlohmann::json::parse(body);
                std::vector<CBGPUPrintJob> jobs;
                if (j.is_array()) {
                    for (const auto& item : j) {
                        jobs.push_back(CBGPUPrintJob::from_json(item));
                    }
                }
                if (callback) callback(true, jobs, "");
            } catch (const std::exception& e) {
                if (callback) callback(false, {}, std::string("JSON parse error: ") + e.what());
            }
        } else {
            if (callback) callback(false, {}, "HTTP error " + std::to_string(status) + ": " + body);
        }
    });

    http.on_error([callback](std::string body, std::string error, unsigned status) {
        if (callback) callback(false, {}, err_text(status, error, body));
    });

    http.perform();
}

void CBGPUApiClient::fetch_printers(PrintersCallback callback) {
    const auto& config = CBGPUConfig::instance();
    std::string url = get_rest_url("/printers?select=*&order=id.asc");

    Slic3r::Http http = Slic3r::Http::get(url);
    if (!config.supabase_anon_key.empty()) {
        http.header("apikey", config.supabase_anon_key);
    }
    if (!config.access_token.empty()) {
        http.header("Authorization", "Bearer " + config.access_token);
    }

    http.on_complete([callback](std::string body, unsigned status) {
        if (status >= 200 && status < 300) {
            try {
                auto j = nlohmann::json::parse(body);
                std::vector<CBGPUPrinter> printers;
                if (j.is_array()) {
                    for (const auto& item : j) {
                        printers.push_back(CBGPUPrinter::from_json(item));
                    }
                }
                if (callback) callback(true, printers, "");
            } catch (const std::exception& e) {
                if (callback) callback(false, {}, std::string("JSON parse error: ") + e.what());
            }
        } else {
            if (callback) callback(false, {}, "HTTP error " + std::to_string(status) + ": " + body);
        }
    });

    http.on_error([callback](std::string body, std::string error, unsigned status) {
        if (callback) callback(false, {}, err_text(status, error, body));
    });

    http.perform();
}

void CBGPUApiClient::download_job_file(const CBGPUPrintJob& job, ProgressCallback on_progress, DownloadCallback callback) {
    const auto& config = CBGPUConfig::instance();
    if (job.file_path.empty()) {
        if (callback) callback(false, "", "No file path specified in this job");
        return;
    }

    std::string url = get_storage_url("manufacturing", job.file_path);
    fs::path cache_dir = fs::path(data_dir()) / "cbgpu_cache";
    if (!fs::exists(cache_dir)) {
        boost::system::error_code ec;
        fs::create_directories(cache_dir, ec);
    }
    fs::path target_file_path = cache_file_path(job);

    Slic3r::Http http = Slic3r::Http::get(url);
    if (!config.supabase_anon_key.empty()) {
        http.header("apikey", config.supabase_anon_key);
    }
    if (!config.access_token.empty()) {
        http.header("Authorization", "Bearer " + config.access_token);
    }

    http.on_progress([on_progress](Slic3r::Http::Progress progress, bool& cancel) {
        if (progress.dltotal > 0 && on_progress) {
            int percent = static_cast<int>((progress.dlnow * 100) / progress.dltotal);
            on_progress(percent);
        }
    });

    http.on_complete([target_file_path, callback](std::string body, unsigned status) {
        if (status >= 200 && status < 300) {
            try {
                std::ofstream ofs(target_file_path.string(), std::ios::out | std::ios::binary | std::ios::trunc);
                if (!ofs.is_open()) {
                    if (callback) callback(false, "", "Cannot write to local file: " + target_file_path.string());
                    return;
                }
                ofs.write(body.data(), body.size());
                ofs.close();
                if (callback) callback(true, target_file_path.string(), "");
            } catch (const std::exception& e) {
                if (callback) callback(false, "", std::string("File save failed: ") + e.what());
            }
        } else {
            if (callback) callback(false, "", "HTTP " + std::to_string(status) + ": " + body);
        }
    });

    http.on_error([callback, key = job.file_path, uid = CBGPUConfig::instance().user_id](std::string body, std::string error, unsigned status) {
        if (status == 404 && body.find("FILE_NOT_AVAILABLE") != std::string::npos) {
            // The gateway answers 404 both for "no such file" and "not allowed" on purpose.
            if (callback) callback(false, "", "The server refused this file (FILE_NOT_AVAILABLE): it is missing, or the server does not allow your account to read it.\nFile key: " + key + "\nSigned-in user id: " + uid);
            return;
        }
        if (callback) callback(false, "", err_text(status, error, body));
    });

    http.perform();
}

void CBGPUApiClient::start_print_job(const std::string& job_id, int printer_id, double hours, Callback callback) {
    const auto& config = CBGPUConfig::instance();
    std::string url = get_rest_url("/rpc/start_print_job");

    nlohmann::json payload;
    payload["p_job_id"] = job_id;
    payload["p_printer_id"] = printer_id;
    payload["p_hours"] = hours;

    Slic3r::Http http = Slic3r::Http::post(url);
    http.header("Content-Type", "application/json");
    if (!config.supabase_anon_key.empty()) {
        http.header("apikey", config.supabase_anon_key);
    }
    if (!config.access_token.empty()) {
        http.header("Authorization", "Bearer " + config.access_token);
    }
    http.set_post_body(payload.dump());

    http.on_complete([callback](std::string body, unsigned status) {
        if (status >= 200 && status < 300) {
            if (callback) callback(true, "Job started successfully");
        } else {
            if (callback) callback(false, "Failed to start job (HTTP " + std::to_string(status) + "): " + body);
        }
    });

    http.on_error([callback](std::string body, std::string error, unsigned status) {
        if (callback) callback(false, err_text(status, error, body));
    });

    http.perform();
}

void CBGPUApiClient::complete_plate(const CBGPUPrintJob& job, int printer_id, Callback callback) {
    const auto& config = CBGPUConfig::instance();
    int new_completed = job.plates_completed + 1;
    bool is_final = (new_completed >= job.plate_count);

    nlohmann::json job_updates;
    job_updates["plates_completed"] = new_completed;
    if (is_final) {
        job_updates["status"] = "done";
        job_updates["completed_at"] = current_iso8601_utc();
    }

    std::string job_url = get_rest_url("/print_jobs?id=eq." + job.id);
    Slic3r::Http http_job = Slic3r::Http::patch(job_url);
    http_job.header("Content-Type", "application/json");
    if (!config.supabase_anon_key.empty()) http_job.header("apikey", config.supabase_anon_key);
    if (!config.access_token.empty()) http_job.header("Authorization", "Bearer " + config.access_token);
    http_job.set_post_body(job_updates.dump());

    const int plate_count = job.plate_count;
    http_job.on_complete([this, printer_id, is_final, callback, new_completed, plate_count](std::string body, unsigned status) {
        if (status >= 200 && status < 300) {
            if (is_final && printer_id > 0) {
                // Printer moves to 'done' (awaiting collection)
                const auto& cfg = CBGPUConfig::instance();
                nlohmann::json printer_updates;
                printer_updates["status"] = "done";
                printer_updates["estimated_end_at"] = nullptr;

                std::string p_url = get_rest_url("/printers?id=eq." + std::to_string(printer_id));
                Slic3r::Http http_p = Slic3r::Http::patch(p_url);
                http_p.header("Content-Type", "application/json");
                if (!cfg.supabase_anon_key.empty()) http_p.header("apikey", cfg.supabase_anon_key);
                if (!cfg.access_token.empty()) http_p.header("Authorization", "Bearer " + cfg.access_token);
                http_p.set_post_body(printer_updates.dump());
                http_p.on_complete([callback](std::string b, unsigned s) {
                    if (callback) callback(true, "All plates finished! Marked as done.");
                });
                http_p.on_error([callback](std::string b, std::string err, unsigned s) {
                    if (callback) callback(true, "Job updated, but printer status update had warning: " + err);
                });
                http_p.perform();
            } else {
                if (callback) callback(true, "Plate completed (" + std::to_string(new_completed) + "/" + std::to_string(plate_count) + ")");
            }
        } else {
            if (callback) callback(false, "Failed to update plate status (HTTP " + std::to_string(status) + "): " + body);
        }
    });

    http_job.on_error([callback](std::string body, std::string error, unsigned status) {
        if (callback) callback(false, err_text(status, error, body));
    });

    http_job.perform();
}

void CBGPUApiClient::fail_and_requeue_job(const CBGPUPrintJob& job, int printer_id, Callback callback) {
    const auto& config = CBGPUConfig::instance();

    // 1. Try atomic RPC 'fail_print_job' first if available
    std::string rpc_url = get_rest_url("/rpc/fail_print_job");
    nlohmann::json rpc_payload;
    rpc_payload["p_job_id"] = job.id;
    rpc_payload["p_printer_id"] = printer_id;

    Slic3r::Http http_rpc = Slic3r::Http::post(rpc_url);
    http_rpc.header("Content-Type", "application/json");
    if (!config.supabase_anon_key.empty()) http_rpc.header("apikey", config.supabase_anon_key);
    if (!config.access_token.empty()) http_rpc.header("Authorization", "Bearer " + config.access_token);
    http_rpc.set_post_body(rpc_payload.dump());

    // Http routes every HTTP >= 400 (e.g. 404 when the RPC isn't deployed) to on_error, so both
    // handlers below share this sequential REST fallback (job reset + printer release).
    auto fallback = [this, job, printer_id, callback]() {
        const auto& cfg = CBGPUConfig::instance();
        nlohmann::json job_updates;
        job_updates["status"] = "accepted";
        job_updates["printer_id"] = nullptr;
        job_updates["started_at"] = nullptr;
        job_updates["estimated_end_at"] = nullptr;

        std::string job_url = get_rest_url("/print_jobs?id=eq." + job.id);
        Slic3r::Http http_job = Slic3r::Http::patch(job_url);
        http_job.header("Content-Type", "application/json");
        if (!cfg.supabase_anon_key.empty()) http_job.header("apikey", cfg.supabase_anon_key);
        if (!cfg.access_token.empty()) http_job.header("Authorization", "Bearer " + cfg.access_token);
        http_job.set_post_body(job_updates.dump());

        http_job.on_complete([this, printer_id, callback](std::string b, unsigned s) {
            if (s >= 200 && s < 300) {
                if (printer_id > 0) {
                    const auto& c = CBGPUConfig::instance();
                    nlohmann::json printer_updates;
                    printer_updates["status"] = "idle";
                    printer_updates["current_job_id"] = nullptr;
                    printer_updates["started_at"] = nullptr;
                    printer_updates["estimated_end_at"] = nullptr;

                    std::string p_url = get_rest_url("/printers?id=eq." + std::to_string(printer_id));
                    Slic3r::Http http_p = Slic3r::Http::patch(p_url);
                    http_p.header("Content-Type", "application/json");
                    if (!c.supabase_anon_key.empty()) http_p.header("apikey", c.supabase_anon_key);
                    if (!c.access_token.empty()) http_p.header("Authorization", "Bearer " + c.access_token);
                    http_p.set_post_body(printer_updates.dump());

                    http_p.on_complete([callback](std::string b2, unsigned s2) {
                        if (callback) callback(true, "Job reset to queue and printer released.");
                    });
                    http_p.on_error([callback](std::string b2, std::string err2, unsigned s2) {
                        if (callback) callback(true, "Job reset to queue, but printer release had warning: " + err2);
                    });
                    http_p.perform();
                } else {
                    if (callback) callback(true, "Job reset to queue.");
                }
            } else {
                if (callback) callback(false, "Failed to requeue job (HTTP " + std::to_string(s) + "): " + b);
            }
        });

        http_job.on_error([callback](std::string b, std::string error, unsigned s) {
            if (callback) callback(false, err_text(s, error, b));
        });

        http_job.perform();
    };

    http_rpc.on_complete([callback, fallback](std::string body, unsigned status) {
        if (callback) callback(true, "Job reset to queue and printer released (via atomic RPC).");
    });
    http_rpc.on_error([fallback](std::string body, std::string error, unsigned status) { fallback(); });

    http_rpc.perform();
}

} // namespace GUI
} // namespace Slic3r
