#include "ReportUI.h"
#include "ReportManager.h"
#include "EventManager.h"
#include "Event.h"
#include "FileManager.h"
#include "validation.h"
#include "function.h"
#include "Transaction.h"
#include "payment.h"

#include <iostream>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <limits>
#include <map>
#include <regex>

using namespace std;

vector<Transaction> loadTransactionsByDateRange(const string& filename, time_t start, time_t end) {
    // Load all transactions from text file
    vector<Transaction> transactions;
    ifstream file(filename);
    if (!file.is_open()) return transactions;

    // Filter by date range
    vector<Transaction> filtered;
    copy_if(transactions.begin(), transactions.end(), back_inserter(filtered),
        [start, end](const Transaction& t) {
            return t.date >= start && t.date <= end;
        });

    return filtered;
}

// --------------------- Date Conversion ---------------------
time_t stringToTime(const string& dateStr, const string& timeStr) {
    tm tmStruct{};
    istringstream ss(dateStr + " " + timeStr);
    ss >> get_time(&tmStruct, "%Y-%m-%d %H:%M:%S");
    if (ss.fail()) {
        ss.clear();
        ss.str(dateStr + " " + timeStr);
        ss >> get_time(&tmStruct, "%Y-%m-%d %H:%M");
        tmStruct.tm_sec = 0;
    }
    tmStruct.tm_isdst = -1;
    return mktime(&tmStruct);
}

// --------------------- Date Input Helper ---------------------
time_t ReportUI::getDateInput(const string& prompt, Mode& mode) {
    while (true) {
        string input;
        cout << prompt;
        std::getline(std::cin, input);

        if (isCancel(input)) return -1;

        tm tmStruct{};
		istringstream ss;
        // Daily
        if (input.size()== 10 && input[4] == '-' && input[7] == '-') {
            ss.str(input);
            ss >> std::get_time(&tmStruct, "%Y-%m-%d");
            mode = Mode::Daily;
        }
        // Monthly
        else if (input.size() == 7 && input[4] == '-') {
            ss.str(input + "-01"); // treat as first day of month
            ss >> std::get_time(&tmStruct, "%Y-%m-%d");
            mode = Mode::Monthly;
        }
        // Yearly
        else if (input.size() == 4 && all_of(input.begin(), input.end(), ::isdigit)) {
            ss.str(input + "-01-01"); // treat as first day of year
            ss >> std::get_time(&tmStruct, "%Y-%m-%d");
            mode = Mode::Yearly;
        }
        else {
            std::cout << "Invalid date format!\n";
            mode = Mode::Invalid;
            return -1;
        }

        if (ss.fail()) {
            cout << "Error parsing date. Try again.\n";
            mode = Mode::Invalid;
            continue;
        }

        tmStruct.tm_hour = tmStruct.tm_min = tmStruct.tm_sec = 0;
        time_t t = mktime(&tmStruct);

        if (t == -1) {
            cout << "Error converting to time. Try again.\n";
            mode = Mode::Invalid;
            continue;
        }
        return t;
    }
}

int getLastDayOfMonth(int year, int month) {
    static const int daysInMonth[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };

    if (month == 2) { // February
        bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    return daysInMonth[month - 1];
}

// --------------------- General Report ---------------------
void ReportUI::showGeneralReport(const vector<Transaction>& transactions,
    const string& title) {
    const int width = 80;
    string fullTitle = "General Report (" + title + ")";
    int padding = (width - fullTitle.size()) / 2;

    cout << "\n" << string(width, '=') << "\n";
    cout << string(padding, ' ') << fullTitle << "\n";
    cout << string(width, '=') << "\n\n";

    cout << left << setw(20) << "Event Category"
        << right << setw(12) << "Quantity"
        << setw(15) << "Amount"
        << setw(12) << "Status"
        << setw(20) << "Date" << "\n";

    cout << string(width, '-') << "\n";

    int totalQty = 0;
    double totalAmt = 0.0;

    for (const auto& t : transactions) {
        char dateBuf[20];
        tm tmDate{};
#ifdef _WIN32
        localtime_s(&tmDate, &t.date);
#else
        localtime_r(&t.date, &tmDate);
#endif
        strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d", &tmDate);

        cout << left << setw(20) << t.category
            << right << setw(12) << t.quantity
            << setw(15) << fixed << setprecision(2) << t.amount
            << setw(12) << t.status
            << setw(20) << dateBuf << "\n";

        totalQty += t.quantity;
        totalAmt += t.amount;
    }

    cout << string(width, '-') << "\n";
    cout << left << setw(20) << "TOTAL"
        << right << setw(12) << totalQty
        << setw(15) << fixed << setprecision(2) << totalAmt
        << setw(12) << "-"
        << setw(20) << "-" << "\n\n";
}

// --------------------- Refund Summary (Transactions) ---------------------
void ReportUI::showRefundReportMenu(const vector<Transaction>& transactions) {
    const int width = 90;
    string title = "Refund Summary Report";
    int padding = (width - title.size()) / 2;

    cout << "\n" << string(width, '=') << "\n";
    cout << string(padding, ' ') << title << "\n";
    cout << string(width, '=') << "\n\n";

    cout << left << setw(20) << "Event Category"
        << right << setw(12) << "Refund Qty"
        << setw(15) << "Refund Amount"
        << setw(12) << "Sold Qty"
        << setw(15) << "Total Amount"
        << setw(12) << "Refund %" << "\n";

    cout << string(width, '-') << "\n";

    map<string, Summary> summary;
    for (const auto& t : transactions) {
        auto& s = summary[t.category];
        s.totalQuantity += t.quantity;
        s.totalAmount += t.amount;
        if (t.status == "Refunded") {
            s.refundQuantity += t.quantity;
            s.refundAmount += t.amount;
        }
    }

    int totalRefundQty = 0, totalSoldQty = 0;
    double totalRefundAmt = 0.0, totalSalesAmt = 0.0;

    for (auto& entry : summary) {
        const auto& cat = entry.first;
        const auto& s = entry.second;
        double refundPerc = s.totalQuantity > 0
            ? (double)s.refundQuantity / s.totalQuantity * 100.0
            : 0.0;

        cout << left << setw(20) << cat
            << right << setw(12) << s.refundQuantity
            << setw(15) << fixed << setprecision(2) << s.refundAmount
            << setw(12) << s.totalQuantity
            << setw(15) << s.totalAmount
            << setw(11) << fixed << setprecision(2) << refundPerc << "\n";

        totalRefundQty += s.refundQuantity;
        totalSoldQty += s.totalQuantity;
        totalRefundAmt += s.refundAmount;
        totalSalesAmt += s.totalAmount;
    }

    cout << string(width, '-') << "\n";
    double overallRefundPerc = totalSoldQty > 0
        ? (double)totalRefundQty / totalSoldQty * 100.0
        : 0.0;
    cout << left << setw(20) << "TOTAL"
        << right << setw(12) << totalRefundQty
        << setw(15) << fixed << setprecision(2) << totalRefundAmt
        << setw(12) << totalSoldQty
        << setw(15) << totalSalesAmt
        << setw(11) << fixed << setprecision(2) << overallRefundPerc << "\n\n";
}

// --------------------- Generate Summary ---------------------
map<string, Summary> ReportUI::generateSummary(const vector<Transaction>& transactions) {
    map<string, Summary> summary;
    for (auto& t : transactions) {
        auto& s = summary[t.category];
        s.totalCount++;
        s.totalQuantity += t.quantity;
        s.totalAmount += t.amount;

        if (t.status == "Refunded") {
            s.refundCount++;
            s.refundQuantity += t.quantity;
            s.refundAmount += t.amount;
        }
    }
    return summary;
}

// --------------------- Refund Summary (Summary Map) ---------------------
void ReportUI::showRefundSummary(const map<string, Summary>& summary) {
    vector<Payment> payments = loadPaymentsFromFile();

    const int width = 90;
    string title = "Refund Summary Report";
    int padding = (width - title.size()) / 2;

    cout << "\n" << string(width, '=') << "\n";
    cout << string(padding, ' ') << title << "\n";
    cout << string(width, '=') << "\n\n";

    cout << left << setw(20) << "Event Category"
        << right << setw(12) << "Refund Qty"
        << setw(15) << "Refund Amount"
        << setw(12) << "Sold Qty"
        << setw(15) << "Total Amount"
        << setw(12) << "Refund %" << endl;

    cout << string(width, '-') << endl;

    int totalRefundQty = 0, totalSoldQty = 0;
    double totalRefundAmt = 0.0, totalSalesAmt = 0.0;

    for (auto& entry : summary) {
        const auto& cat = entry.first;

        int refundQty = 0, soldQty = 0;
        double refundAmt = 0.0, soldAmt = 0.0;

        for (const auto& p : payments) {
            if (p.eventName == cat) {
                if (p.status == "Refunded") {
                    for (auto& ticket : p.tickets) {
                        refundQty += ticket.second;
                        refundAmt += p.amount;
                    }
                }
                else if (p.status == "Paid") {
                    for (auto& ticket : p.tickets) {
                        soldQty += ticket.second;
                        soldAmt += p.amount;
                    }
                }
            }
        }

        double refundPerc = (soldQty + refundQty) > 0
            ? (double)refundQty / (soldQty + refundQty) * 100.0
            : 0.0;

        cout << left << setw(20) << cat
            << right << setw(12) << refundQty
            << setw(15) << fixed << setprecision(2) << refundAmt
            << setw(12) << (soldQty + refundQty)
            << setw(15) << soldAmt
            << setw(11) << fixed << setprecision(2) << refundPerc << endl;

        totalRefundQty += refundQty;
        totalSoldQty += (soldQty + refundQty);
        totalRefundAmt += refundAmt;
        totalSalesAmt += soldAmt;
    }

    cout << string(width, '-') << endl;
    double overallRefundPerc = totalSoldQty > 0
        ? (double)totalRefundQty / totalSoldQty * 100.0
        : 0.0;

    cout << left << setw(20) << "TOTAL"
        << right << setw(12) << totalRefundQty
        << setw(15) << fixed << setprecision(2) << totalRefundAmt
        << setw(12) << totalSoldQty
        << setw(15) << totalSalesAmt
        << setw(11) << fixed << setprecision(2) << overallRefundPerc << endl;
}

// --------------------- Top 3 Sales ---------------------
void ReportUI::showTop3Sales(const map<string, Summary> & summary) {
    map<string, double> salesByCategory;
	vector<Transaction> transactions = parseFile("payment_records.txt");

    for (const auto& t : transactions) {
        if (t.status != "Refunded") {
            salesByCategory[t.category] += t.amount;
        }
    }

    vector<pair<string, double>> sortedSales(salesByCategory.begin(), salesByCategory.end());
    sort(sortedSales.begin(), sortedSales.end(),
        [](const auto& a, const auto& b) { return a.second > b.second; });

    cout << "\n=== Top 3 Event Categories by Sales ===\n";
    for (size_t i = 0; i < min<size_t>(3, sortedSales.size()); i++) {
        cout << i + 1 << ". " << sortedSales[i].first
            << " - RM " << fixed << setprecision(2) << sortedSales[i].second << "\n";
    }
    cout << "\n";
}

// --------------------- Custom Report Menu ---------------------
void ReportUI::showCustomReportMenu(const vector<Event>& events) {
    if (events.empty()) {
        cout << "No events available.\n";
        return;
    }

    vector<Event> filteredEvents = events;

    while (true) {
        cout << "\n====== Custom Report Menu ======\n"
            << "1. Filter by Organizer\n"
            << "2. Filter by Category\n"
            << "3. Filter by Date Range\n"
            << "4. Filter by Minimum Tickets Available\n"
            << "5. Sort by Start Date\n"
            << "6. Sort by Total Tickets\n"
            << "7. Display Report\n"
            << "8. Reset Filters\n"
            << "9. Exit Report Menu\n";

        int choice = getIntInput("Choose an option: ", true);
        if (choice == -1) {
            // user cancelled
            return;
        }
        switch (choice) {
        case 1: { // Filter by Organizer
            clearScreen();
            string organizer;
            cout << "Enter organizer name (letters, spaces, commas only, q to cancel): ";
            std::getline(std::cin, organizer);

            if (!isCancel(organizer)) {
                if (!isValidNameOrLocation(organizer)) {
                    cout << "Invalid organizer name.\n";
                }
                else {
                    filteredEvents = ReportManager::filterByOrganizer(filteredEvents, organizer);
                    cout << "Filtered " << filteredEvents.size() << " events.\n";
                }
            }
            break;
        }

        case 2: { // Filter by Category
            clearScreen();
            cout << "-------------------- Categories --------------------\n";
            for (int i = 0; i < (int)EventCategory::Count; i++) {
                cout << "  " << i << ". " << Event::categoryToString((EventCategory)i) << "\n";
            }
            cout << "----------------------------------------------------\n";

            int catChoice = getIntInput("Enter category index (0-" + to_string((int)EventCategory::Count - 1) + ", q to cancel): ", true);
            if (catChoice != -1) {
                if (catChoice >= 0 && catChoice < (int)EventCategory::Count) {
                    filteredEvents = ReportManager::filterByCategory(filteredEvents, static_cast<EventCategory>(catChoice));
                    cout << "Filtered " << filteredEvents.size() << " events.\n";
                }
                else {
                    cout << "Invalid category index.\n";
                }
            }
            break;
        }

        case 3: { // Filter by Date Range
            clearScreen();
			Mode modeStart, modeEnd;
            time_t start = getDateInput("Enter start date (YYYY-MM-DD, q to cancel): ", modeStart);
            if (start == -1) break;

            time_t end = getDateInput("Enter end date (YYYY-MM-DD, q to cancel): ", modeEnd);
            if (end == -1) break;

            if (difftime(end, start) < 0) {
                cout << "End date cannot be earlier than start date.\n";
                break;
            }

            filteredEvents = ReportManager::filterByDateRange(filteredEvents, start, end);
            cout << "Filtered " << filteredEvents.size() << " events.\n";
            break;
        }

        case 4: { // Filter by Minimum Tickets
            clearScreen();
            int minTickets = getIntInput("Enter minimum total tickets (q to cancel): ", true);
            if (minTickets != -1) {
                filteredEvents = ReportManager::filterByMinTickets(filteredEvents, minTickets);
                cout << "Filtered " << filteredEvents.size() << " events.\n";
            }
            break;
        }

        case 5: { // Sort by Start Date
            clearScreen();
            int order = getIntInput("Sort by Start Date: 1 = Ascending, 2 = Descending (q to cancel): ", true);
            if (order == 1 || order == 2) {
                ReportManager::sortByStartDate(filteredEvents, order == 1);
                cout << "Sorted by start date.\n";
            }
            else if (order != -1) {
                cout << "Invalid choice.\n";
            }
            break;
        }

        case 6: { // Sort by Total Tickets
            clearScreen();
            int order = getIntInput("Sort by Total Tickets: 1 = Ascending, 2 = Descending (q to cancel): ", true);
            if (order == 1 || order == 2) {
                ReportManager::sortByTotalTickets(filteredEvents, order == 1);
                cout << "Sorted by total tickets.\n";
            }
            else if (order != -1) {
                cout << "Invalid choice.\n";
            }
            break;
        }

        case 7: { // Display Report
            clearScreen();
            if (filteredEvents.empty()) {
                cout << "No events to display.\n";
            }
            else {
                vector<Transaction> transactions;
                for (const auto& e : filteredEvents) {
                    transactions.push_back(ReportManager::eventToTransaction(e));
                }

                if (transactions.empty()) {
                    cout << "No transactions derived from filtered events.\n";
                }
                else {
                    showGeneralReport(transactions, "custom");
                }
            }
            break;
        }

        case 8: { // Reset filters
            filteredEvents = events;
            cout << "Filters reset. Showing all events.\n";
            break;
        }

        case 9: { // Exit
            cout << "Exiting report menu...\n";
            return;
        }

        default:
            cout << "Invalid option. Try again.\n";
        }
    }
}

// --------------------- Summary Report Menu ---------------------
void ReportUI::showSummaryReportMenu(const vector<Event>& events) {
    vector<Payment> payments = loadPaymentsFromFile();
    if (payments.empty()) {
        cout << "No payment records found.\n";
        return;
    }


    // Convert Payment -> Transaction
    vector<Transaction> transactions;
    for (const auto& p : payments) {
        for (const auto& ticket : p.tickets) {
            int categoryIndex = ticket.first;
            int quantity = ticket.second;

            Transaction t;
            t.category = p.eventName;  // Or map eventName to actual category if needed
            t.status = p.status;     // "Paid" / "Refunded"
            t.quantity = quantity;
            t.amount = p.amount;     // currently storing full amount

            transactions.push_back(t);
        }
    }

    auto summary = generateSummary(transactions);

    while (true) {
        cout << "\n====== Summary Report Menu ======\n"
            << "1. Top 3 Sales Event Category\n"
            << "2. Refund Summary Report\n"
            << "3. Daily / Monthly / Yearly Report\n"
            << "4. Exit\n";

        int choice = getIntInput("Choose an option : ",true);
        if (choice == -1) {
            cout << "Operation cancelled.\n";
            return;
        }
        switch (choice) {
        case 1:
            showTop3Sales(summary);
            break;
        case 2:
            showRefundSummary(summary);
            break;
        case 3: { // Daily / Monthly / Yearly report
            Mode mode;
            time_t date = getDateInput("Enter date (YYYY-MM-DD / YYYY-MM / YYYY, q to cancel): ", mode);
            if (date == -1 || mode == Mode::Invalid) break;

            tm tmStruct{};
#ifdef _WIN32
            localtime_s(&tmStruct, &date);
#else
            localtime_r(&date, &tmStruct);
#endif

            time_t start, end;
            std::string modeName;

            switch (mode) {
            case Mode::Daily:
                tmStruct.tm_hour = tmStruct.tm_min = tmStruct.tm_sec = 0;
                start = mktime(&tmStruct);

                tmStruct.tm_hour = 23; tmStruct.tm_min = 59; tmStruct.tm_sec = 59;
                end = mktime(&tmStruct);

                modeName = "daily";
                break;

            case Mode::Monthly:
                tmStruct.tm_mday = 1; tmStruct.tm_hour = tmStruct.tm_min = tmStruct.tm_sec = 0;
                start = mktime(&tmStruct);

                tmStruct.tm_mon++; tmStruct.tm_mday = 0; tmStruct.tm_hour = 23; tmStruct.tm_min = 59; tmStruct.tm_sec = 59;
                end = mktime(&tmStruct);

                modeName = "monthly";
                break;

            case Mode::Yearly:
                tmStruct.tm_mon = 0; tmStruct.tm_mday = 1; tmStruct.tm_hour = tmStruct.tm_min = tmStruct.tm_sec = 0;
                start = mktime(&tmStruct);

                tmStruct.tm_mon = 11; tmStruct.tm_mday = 31; tmStruct.tm_hour = 23; tmStruct.tm_min = 59; tmStruct.tm_sec = 59;
                end = mktime(&tmStruct);

                modeName = "yearly";
                break;

            default:
                std::cout << "Invalid mode.\n";
                break;
            }

            vector<Transaction> filtered = loadTransactionsByDateRange("transactions.json", start, end);

            if (filtered.empty()) {
                cout << "No transactions found in the selected " << modeName << " period.\n";
            }
            else {
                showGeneralReport(filtered, modeName);
            }
            break;

			
        }

        case 4:
            cout << "Exiting summary report menu...\n";
            return;
        default:
            cout << "Invalid option. Try again.\n";
        }

        cout << "\nPress Enter to return to Summary Report Menu...";
        std::cin.ignore(numeric_limits<streamsize>::max(), '\n');
    }
}
