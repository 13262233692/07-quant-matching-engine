#include <cassert>
#include <cstdio>
#include <cstring>
#include "fix_codec.h"

int main() {
    printf("=== FIX Codec Tests ===\n");

    printf("Test 1: FIXMessageView parse... ");
    const char* raw_msg = "8=FIX.4.4\x01""9=120\x01""35=D\x01""34=1\x01"
                          "49=SENDER\x01""56=TARGET\x01""52=20240101-12:00:00.000\x01"
                          "11=12345\x01""55=BTCUSDT\x01""54=1\x01"
                          "38=100\x01""44=10000\x01""40=2\x01""10=123\x01";

    std::string_view buffer(raw_msg, strlen(raw_msg));
    quant::fix::FIXMessageView msg;

    char temp[2048];
    std::memcpy(temp, raw_msg, buffer.size());

    uint32_t checksum = 0;
    for (size_t i = 0; i < buffer.size() - 7; ++i) {
        checksum += static_cast<uint8_t>(temp[i]);
    }
    checksum %= 256;
    char cs_str[4];
    cs_str[0] = '0' + (checksum / 100) % 10;
    cs_str[1] = '0' + (checksum / 10) % 10;
    cs_str[2] = '0' + checksum % 10;
    cs_str[3] = '\x01';
    std::memcpy(temp + buffer.size() - 7, "10=", 3);
    std::memcpy(temp + buffer.size() - 4, cs_str, 4);

    std::string_view corrected_buffer(temp, buffer.size());
    assert(msg.parse(corrected_buffer));
    assert(msg.valid());
    assert(msg.get(quant::fix::Tag::MsgType) == "D");
    assert(msg.get(quant::fix::Tag::ClOrdID) == "12345");
    assert(msg.get(quant::fix::Tag::Symbol) == "BTCUSDT");
    assert(msg.get(quant::fix::Tag::Side) == "1");
    printf("OK\n");

    printf("Test 2: get_value numeric parsing... ");
    uint64_t qty = 0;
    assert(msg.get_value(quant::fix::Tag::OrderQty, qty));
    assert(qty == 100);

    int64_t price = 0;
    assert(msg.get_value(quant::fix::Tag::Price, price));
    assert(price == 10000);
    printf("OK\n");

    printf("Test 3: FIXEncoder basic encoding... ");
    quant::fix::FIXEncoder encoder;
    encoder.finish("D");
    encoder.add(quant::fix::Tag::ClOrdID, "12345");
    encoder.add(quant::fix::Tag::Symbol, "BTCUSDT");
    encoder.add(quant::fix::Tag::Side, '1');
    encoder.add(quant::fix::Tag::OrderQty, static_cast<uint64_t>(100));
    encoder.add(quant::fix::Tag::Price, static_cast<int64_t>(10000));
    encoder.add(quant::fix::Tag::OrdType, '2');

    auto encoded = encoder.finalize();
    assert(!encoded.empty());
    assert(encoded.substr(0, 10) == "8=FIX.4.4\x01");

    quant::fix::FIXMessageView parsed;
    assert(parsed.parse(encoded));
    assert(parsed.valid());
    assert(parsed.get(quant::fix::Tag::MsgType) == "D");
    assert(parsed.get(quant::fix::Tag::ClOrdID) == "12345");
    printf("OK\n");

    printf("Test 4: FIXCodec decode new order... ");
    quant::fix::FIXEncoder enc2;
    enc2.finish("D");
    enc2.add(quant::fix::Tag::ClOrdID, static_cast<uint64_t>(1001));
    enc2.add(quant::fix::Tag::Symbol, "BTCUSDT");
    enc2.add(quant::fix::Tag::Side, '1');
    enc2.add(quant::fix::Tag::OrderQty, static_cast<uint64_t>(500));
    enc2.add(quant::fix::Tag::Price, static_cast<int64_t>(9950));
    enc2.add(quant::fix::Tag::OrdType, '2');
    auto msg2 = enc2.finalize();

    quant::fix::FIXMessageView parsed2;
    assert(parsed2.parse(msg2));

    quant::OrderRequest req{};
    assert(quant::fix::FIXCodec::instance().decode_new_order(parsed2, req));
    assert(req.type == quant::OrderRequest::Type::NEW);
    assert(req.data.new_order.cl_ord_id == 1001);
    assert(req.data.new_order.qty == 500);
    assert(req.data.new_order.price == 9950);
    assert(req.data.new_order.side == quant::OrderSide::BUY);
    assert(req.data.new_order.ord_type == quant::OrderType::LIMIT);
    assert(req.data.new_order.display_qty == 0);
    printf("OK\n");

    printf("Test 4.5: FIXCodec decode iceberg order with DisplayQty (Tag 210)... ");
    quant::fix::FIXEncoder enc_iceberg;
    enc_iceberg.finish("D");
    enc_iceberg.add(quant::fix::Tag::ClOrdID, static_cast<uint64_t>(1002));
    enc_iceberg.add(quant::fix::Tag::Symbol, "BTCUSDT");
    enc_iceberg.add(quant::fix::Tag::Side, '2');
    enc_iceberg.add(quant::fix::Tag::OrderQty, static_cast<uint64_t>(100000));
    enc_iceberg.add(quant::fix::Tag::Price, static_cast<int64_t>(10000));
    enc_iceberg.add(quant::fix::Tag::OrdType, '2');
    enc_iceberg.add(quant::fix::Tag::DisplayQty, static_cast<uint64_t>(1000));
    auto msg_iceberg = enc_iceberg.finalize();

    quant::fix::FIXMessageView parsed_iceberg;
    assert(parsed_iceberg.parse(msg_iceberg));

    quant::OrderRequest req_iceberg{};
    assert(quant::fix::FIXCodec::instance().decode_new_order(parsed_iceberg, req_iceberg));
    assert(req_iceberg.type == quant::OrderRequest::Type::NEW);
    assert(req_iceberg.data.new_order.cl_ord_id == 1002);
    assert(req_iceberg.data.new_order.qty == 100000);
    assert(req_iceberg.data.new_order.display_qty == 1000);
    assert(req_iceberg.data.new_order.price == 10000);
    assert(req_iceberg.data.new_order.side == quant::OrderSide::SELL);
    assert(req_iceberg.data.new_order.ord_type == quant::OrderType::LIMIT);
    printf("OK\n");

    printf("Test 5: FIXCodec encode execution report... ");
    quant::fix::FIXEncoder enc3;
    quant::OrderResponse resp{};
    resp.order_id = 5001;
    resp.cl_ord_id = 1001;
    resp.status = quant::OrderStatus::FILLED;
    resp.price = 9950;
    resp.cum_qty = 500;
    resp.leaves_qty = 0;

    auto report = quant::fix::FIXCodec::instance().encode_execution_report(resp, enc3);
    assert(!report.empty());

    quant::fix::FIXMessageView parsed3;
    assert(parsed3.parse(report));
    assert(parsed3.valid());
    assert(parsed3.get(quant::fix::Tag::MsgType) == "8");
    assert(parsed3.get(quant::fix::Tag::OrdStatus) == "2");
    printf("OK\n");

    printf("Test 6: Invalid message rejection... ");
    const char* bad_msg = "8=INVALID\x01""9=10\x01""35=D\x01""10=000\x01";
    std::string_view bad_buf(bad_msg, strlen(bad_msg));
    quant::fix::FIXMessageView bad_parsed;
    assert(!bad_parsed.parse(bad_buf));
    printf("OK\n");

    printf("All FIX codec tests passed!\n\n");
    return 0;
}
