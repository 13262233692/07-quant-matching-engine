#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>
#include <charconv>
#include "types.h"

namespace quant {
namespace fix {

static constexpr char kSoh = '\x01';
static constexpr char kEquals = '=';
static constexpr std::string_view kBeginString = "FIX.4.4";

enum class MsgType : uint8_t {
    NEW_ORDER_SINGLE = 0,
    ORDER_CANCEL_REQUEST = 1,
    ORDER_CANCEL_REPLACE_REQUEST = 2,
    EXECUTION_REPORT = 3,
    HEARTBEAT = 4,
    TEST_REQUEST = 5,
    LOGON = 6,
    LOGOUT = 7,
    UNKNOWN = 255
};

enum class Tag : uint32_t {
    BeginString = 8,
    BodyLength = 9,
    MsgType = 35,
    MsgSeqNum = 34,
    SenderCompID = 49,
    TargetCompID = 56,
    SendingTime = 52,
    CheckSum = 10,
    ClOrdID = 11,
    OrderID = 37,
    Symbol = 55,
    Side = 54,
    OrderQty = 38,
    Price = 44,
    OrdType = 40,
    TimeInForce = 59,
    LastPx = 31,
    LastQty = 32,
    CumQty = 14,
    LeavesQty = 151,
    ExecType = 150,
    OrdStatus = 39,
    OrigClOrdID = 41,
    Text = 58,
    TestReqID = 112,
    HeartBtInt = 108,
    EncryptMethod = 98,
    ResetSeqNumFlag = 141,
    DisplayQty = 210
};

enum class Side : char {
    BUY = '1',
    SELL = '2'
};

enum class OrdType : char {
    MARKET = '1',
    LIMIT = '2',
    STOP = '3',
    STOP_LIMIT = '4'
};

enum class TimeInForce : char {
    DAY = '0',
    GTC = '1',
    IOC = '3',
    FOK = '4'
};

enum class ExecType : char {
    NEW = '0',
    PARTIAL_FILL = '1',
    FILL = '2',
    CANCELLED = '4',
    REJECTED = '8'
};

enum class OrdStatus : char {
    NEW = '0',
    PARTIALLY_FILLED = '1',
    FILLED = '2',
    CANCELLED = '4',
    REJECTED = '8'
};

struct FIXField {
    uint32_t tag;
    std::string_view value;
};

class FIXMessageView {
public:
    static constexpr size_t kMaxFields = 32;

    FIXMessageView() noexcept : field_count_(0), valid_(false) {}

    [[nodiscard]] bool parse(std::string_view buffer) noexcept;

    [[nodiscard]] std::string_view get(Tag tag) const noexcept;

    [[nodiscard]] bool has(Tag tag) const noexcept;

    template <typename T>
    [[nodiscard]] bool get_value(Tag tag, T& value) const noexcept;

    [[nodiscard]] std::string_view msg_type() const noexcept {
        return get(Tag::MsgType);
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }

    [[nodiscard]] size_t field_count() const noexcept { return field_count_; }

    [[nodiscard]] const FIXField* fields() const noexcept { return fields_; }

    [[nodiscard]] static uint8_t compute_checksum(std::string_view buffer) noexcept;

private:
    FIXField fields_[kMaxFields];
    size_t field_count_;
    bool valid_;

    [[nodiscard]] bool parse_field(std::string_view field) noexcept;
    [[nodiscard]] bool validate_checksum(std::string_view buffer) noexcept;
};

class FIXEncoder {
public:
    static constexpr size_t kBufferSize = 1024;
    static constexpr size_t kBodyLengthDigits = 10;

    FIXEncoder() noexcept : pos_(0) {}

    void reset() noexcept { pos_ = 0; }

    void add(Tag tag, std::string_view value) noexcept;

    void add(Tag tag, const char* value) noexcept {
        add(tag, std::string_view(value));
    }

    void add(Tag tag, uint64_t value) noexcept;

    void add(Tag tag, int64_t value) noexcept;

    void add(Tag tag, uint32_t value) noexcept;

    void add(Tag tag, uint16_t value) noexcept;

    void add(Tag tag, char value) noexcept;

    [[nodiscard]] std::string_view finish(std::string_view msg_type) noexcept;

    [[nodiscard]] std::string_view finalize() noexcept;

    [[nodiscard]] const char* data() const noexcept { return buffer_; }

    [[nodiscard]] size_t size() const noexcept { return pos_; }

private:
    char buffer_[kBufferSize];
    size_t pos_;

    void append_str(std::string_view str) noexcept {
        std::memcpy(buffer_ + pos_, str.data(), str.size());
        pos_ += str.size();
    }

    void append_char(char c) noexcept {
        buffer_[pos_++] = c;
    }

    void append_uint(uint64_t value) noexcept;
    void append_int(int64_t value) noexcept;
};

class FIXCodec {
public:
    static FIXCodec& instance() noexcept {
        static FIXCodec codec;
        return codec;
    }

    [[nodiscard]] FIXMessageView parse(std::string_view buffer) noexcept;

    [[nodiscard]] bool decode_new_order(const FIXMessageView& msg, OrderRequest& req) noexcept;

    [[nodiscard]] bool decode_cancel_order(const FIXMessageView& msg, OrderRequest& req) noexcept;

    [[nodiscard]] bool decode_modify_order(const FIXMessageView& msg, OrderRequest& req) noexcept;

    [[nodiscard]] std::string_view encode_execution_report(
        const OrderResponse& response,
        FIXEncoder& encoder
    ) noexcept;

    [[nodiscard]] std::string_view encode_heartbeat(
        std::string_view test_req_id,
        FIXEncoder& encoder
    ) noexcept;

    [[nodiscard]] std::string_view encode_logon(
        std::string_view sender_comp_id,
        std::string_view target_comp_id,
        uint32_t heart_bt_int,
        FIXEncoder& encoder
    ) noexcept;

private:
    FIXCodec() = default;

    [[nodiscard]] static SymbolID symbol_to_id(std::string_view symbol) noexcept;

    [[nodiscard]] static std::string_view id_to_symbol(SymbolID id) noexcept;
};

}
}
