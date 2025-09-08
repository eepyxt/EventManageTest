#include "refund_summary.h"

int main() {
    string filename = "sample_payment_record.txt";
    auto transactions = parseFile(filename);
    auto summary = generateSummary(transactions);

    showRefundSummary(summary);
    showTop3Sales(summary);

    return 0;
}
