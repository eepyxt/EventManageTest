#ifndef REPORT_UI_H
#define REPORT_UI_H

#include <vector>
#include <string>
#include <map>
#include <ctime>
#include "Event.h"
#include "Transaction.h"

enum class Mode {
    Daily,
    Monthly,
    Yearly,
    Invalid
};

class ReportUI {
public:
    // Main Menus
    static void showGeneralReport(const std::vector<Transaction>& transactions,
        const std::string& type);
	static void showSummaryReportMenu(const std::vector<Event>& events);
    static void showCustomReportMenu(const std::vector<Event>& events);
    static void showRefundReportMenu(const std::vector<Transaction>& transactions);

    // Refund/summary helpers
    static void showRefundSummary(const std::map<std::string, Summary>& summary);
    static void showTop3Sales(const std::map<std::string, Summary>& summary);
    static std::map<std::string, Summary> generateSummary(const std::vector<Transaction>& transactions);

    // Utilities
    static std::time_t getDateInput(const std::string& prompt, Mode& mode);
};

#endif
