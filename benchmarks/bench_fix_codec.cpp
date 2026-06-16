#include <cstdio>
#include <chrono>
#include <vector>
#include <cstring>
#include "fix_codec.h"

constexpr int kIterations = 1000000;

int main() {
    printf("=== FIX Codec Benchmark ===\n\n");

    quant::fix::FIXEncoder encoder;
    encoder.finish("D");
    encoder.add(quant::fix::Tag::ClOrdID, static_cast<uint64_t>(12345));
    encoder.add(quant::fix::Tag::Symbol, "BTCUSDT");
    encoder.add(quant::fix::Tag::Side, '1');
    encoder.add(quant::fix::Tag::OrderQty, static_cast<uint64_t>(1000));
    encoder.add(quant::fix::Tag::Price, static_cast<int64_t>(45000));
    encoder.add(quant::fix::Tag::OrdType, '2');
    auto test_msg = encoder.finalize();

    std::vector<char> msg_buffer(test_msg.begin(), test_msg.end());
    std::string_view test_sv(msg_buffer.data(), msg_buffer.size());

    printf("1. FIX Message Parsing:\n");
    quant::fix::FIXMessageView msg;
    int parsed_count = 0;

    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        quant::fix::FIXMessageView m;
        if (m.parse(test_sv)) {
            parsed_count++;
        }
    }
    auto end = std::chrono::high_resolution_clock::now();

    auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_msg = static_cast<double>(duration) / kIterations;
    double msgs_per_sec = 1e9 / ns_per_msg;

    printf("   Parsed %d messages in %.3f ms\n", parsed_count, duration / 1e6);
    printf("   Message size: %zu bytes\n", test_msg.size());
    printf("   %.2f ns per message\n", ns_per_msg);
    printf("   %.2f million messages/sec\n\n", msgs_per_sec / 1e6);

    printf("2. FIX Field Extraction:\n");
    quant::fix::FIXMessageView parsed;
    parsed.parse(test_sv);

    start = std::chrono::high_resolution_clock::now();
    uint64_t total_qty = 0;
    int64_t total_price = 0;
    for (int i = 0; i < kIterations; ++i) {
        uint64_t qty = 0;
        int64_t price = 0;
        parsed.get_value(quant::fix::Tag::OrderQty, qty);
        parsed.get_value(quant::fix::Tag::Price, price);
        total_qty += qty;
        total_price += price;
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_msg = static_cast<double>(duration) / kIterations;

    printf("   %d field extractions in %.3f ms\n", kIterations * 2, duration / 1e6);
    printf("   %.2f ns per extraction (avg)\n", ns_per_msg / 2);
    printf("   %.2f million extractions/sec\n\n", (2 * 1e9 / ns_per_msg) / 1e6);

    printf("3. FIX Message Encoding:\n");
    quant::fix::FIXEncoder enc;
    int encoded_count = 0;

    start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        enc.reset();
        enc.finish("D");
        enc.add(quant::fix::Tag::ClOrdID, static_cast<uint64_t>(i));
        enc.add(quant::fix::Tag::Symbol, "BTCUSDT");
        enc.add(quant::fix::Tag::Side, '1');
        enc.add(quant::fix::Tag::OrderQty, static_cast<uint64_t>(100 + (i % 1000)));
        enc.add(quant::fix::Tag::Price, static_cast<int64_t>(10000 + (i % 500)));
        enc.add(quant::fix::Tag::OrdType, '2');
        enc.finalize();
        encoded_count++;
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    ns_per_msg = static_cast<double>(duration) / kIterations;
    msgs_per_sec = 1e9 / ns_per_msg;

    printf("   Encoded %d messages in %.3f ms\n", encoded_count, duration / 1e6);
    printf("   %.2f ns per message\n", ns_per_msg);
    printf("   %.2f million messages/sec\n\n", msgs_per_sec / 1e6);

    printf("4. Checksum Calculation:\n");
    start = std::chrono::high_resolution_clock::now();
    uint32_t checksum_sum = 0;
    for (int i = 0; i < kIterations * 10; ++i) {
        checksum_sum += quant::fix::FIXMessageView::compute_checksum(test_sv);
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_calc = static_cast<double>(duration) / (kIterations * 10);

    printf("   %d checksum calculations in %.3f ms\n", kIterations * 10, duration / 1e6);
    printf("   %.2f ns per calculation\n", ns_per_calc);
    printf("   %.2f million checksums/sec\n\n", 1e9 / ns_per_calc / 1e6);

    printf("5. Full round-trip (encode + parse + decode):\n");
    quant::fix::FIXEncoder enc2;
    quant::OrderRequest req{};
    int round_trips = 0;

    start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < 500000; ++i) {
        enc2.reset();
        enc2.finish("D");
        enc2.add(quant::fix::Tag::ClOrdID, static_cast<uint64_t>(i));
        enc2.add(quant::fix::Tag::Symbol, "BTCUSDT");
        enc2.add(quant::fix::Tag::Side, (i % 2 == 0) ? '1' : '2');
        enc2.add(quant::fix::Tag::OrderQty, static_cast<uint64_t>(100));
        enc2.add(quant::fix::Tag::Price, static_cast<int64_t>(10000 + (i % 100)));
        enc2.add(quant::fix::Tag::OrdType, '2');
        auto encoded = enc2.finalize();

        quant::fix::FIXMessageView view;
        if (view.parse(encoded)) {
            quant::OrderRequest r{};
            if (quant::fix::FIXCodec::instance().decode_new_order(view, r)) {
                round_trips++;
            }
        }
    }
    end = std::chrono::high_resolution_clock::now();

    duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    double ns_per_roundtrip = static_cast<double>(duration) / 500000;

    printf("   %d round-trips in %.3f ms\n", round_trips, duration / 1e6);
    printf("   %.2f ns per round-trip\n", ns_per_roundtrip);
    printf("   %.2f million round-trips/sec\n\n", 1e9 / ns_per_roundtrip / 1e6);

    printf("Benchmark complete.\n");
    return 0;
}
