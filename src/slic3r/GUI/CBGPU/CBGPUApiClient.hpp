#ifndef CBGPU_API_CLIENT_HPP
#define CBGPU_API_CLIENT_HPP

#include <string>
#include <vector>
#include <functional>
#include "CBGPUModels.hpp"

namespace Slic3r {
namespace GUI {

class CBGPUApiClient {
public:
    using Callback = std::function<void(bool success, const std::string& message)>;
    using JobsCallback = std::function<void(bool success, const std::vector<CBGPUPrintJob>& jobs, const std::string& error)>;
    using PrintersCallback = std::function<void(bool success, const std::vector<CBGPUPrinter>& printers, const std::string& error)>;
    using DownloadCallback = std::function<void(bool success, const std::string& local_file_path, const std::string& error)>;
    using ProgressCallback = std::function<void(int percent)>;

    static CBGPUApiClient& instance();

    // Local cache location of a job's file (sanitized name); same path download_job_file writes to.
    static std::string cache_file_path(const CBGPUPrintJob& job);

    // Renews the access token via the refresh token when it expires within 5 min (or `force`).
    // cb(false) means the session is gone (refresh token rejected) and the user was logged out.
    void ensure_session(bool force, std::function<void(bool ok)> cb);

    void login(const std::string& email, const std::string& password, Callback callback);

    void fetch_print_jobs(JobsCallback callback);
    void fetch_printers(PrintersCallback callback);

    void download_job_file(const CBGPUPrintJob& job, ProgressCallback on_progress, DownloadCallback callback);

    void start_print_job(const std::string& job_id, int printer_id, double hours, Callback callback);

    void complete_plate(const CBGPUPrintJob& job, int printer_id, Callback callback);

    void fail_and_requeue_job(const CBGPUPrintJob& job, int printer_id, Callback callback);

private:
    CBGPUApiClient() = default;
    std::string get_rest_url(const std::string& path) const;
    std::string get_storage_url(const std::string& bucket, const std::string& path) const;
    std::string get_auth_url(const std::string& path) const;
};

} // namespace GUI
} // namespace Slic3r

#endif // CBGPU_API_CLIENT_HPP
