// Local-only diagnostic policy on Horizon. No crash upload, watchdog or HTTP transport.
#include "report/reports.hpp"

#include <SDL3/SDL.h>

void reports_start(int, char**, bool) {}
void reports_finish() {}
bool reports_available() { return false; }
bool reports_question_due() { return false; }
ReportConsent report_consent() { return ReportConsent::no; }
void report_consent_set(bool) {}
void report_set_settings(std::vector<std::pair<std::string, std::string>>) {}
void report_set_gpu(const std::string&) {}
void report_note_game(int, bool, const std::string&) {}
void report_frame() {}
void report_busy(double) {}
bool report_send(const char* kind, const std::string& message, const std::string&,
                 const std::vector<std::string>&) {
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s: %s", kind, message.c_str());
    return false;
}
std::string report_send_manual(const std::string&, const std::string&, const std::string&) {
    return "Remote reporting is unavailable on Horizon";
}
std::string report_shot_path() { return "sdmc:/switch/PhantomCrash-NX/appdata/report-shot.png"; }
void report_crash_on_purpose() {}
