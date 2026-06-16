#include "fix_codec.h"

namespace quant {
namespace fix {

template <typename T>
bool FIXMessageView::get_value(Tag tag, T& value) const noexcept {
    const auto sv = get(tag);
    if (sv.empty()) {
        return false;
    }
    const auto result = std::from_chars(sv.data(), sv.data() + sv.size(), value);
    return result.ec == std::errc() && result.ptr == sv.data() + sv.size();
}

template bool FIXMessageView::get_value<uint64_t>(Tag, uint64_t&) const noexcept;
template bool FIXMessageView::get_value<uint32_t>(Tag, uint32_t&) const noexcept;
template bool FIXMessageView::get_value<int64_t>(Tag, int64_t&) const noexcept;
template bool FIXMessageView::get_value<int32_t>(Tag, int32_t&) const noexcept;

bool FIXMessageView::parse_field(std::string_view field) noexcept {
    const auto eq_pos = field.find(kEquals);
    if (eq_pos == std::string_view::npos) {
        return false;
    }

    uint32_t tag = 0;
    const auto tag_str = field.substr(0, eq_pos);
    const auto result = std::from_chars(tag_str.data(), tag_str.data() + tag_str.size(), tag);
    if (result.ec != std::errc() || result.ptr != tag_str.data() + tag_str.size()) {
        return false;
    }

    if (field_count_ >= kMaxFields) {
        return false;
    }

    fields_[field_count_].tag = tag;
    fields_[field_count_].value = field.substr(eq_pos + 1);
    field_count_++;

    return true;
}

uint8_t FIXMessageView::compute_checksum(std::string_view buffer) noexcept {
    uint32_t sum = 0;
    for (char c : buffer) {
        sum += static_cast<uint8_t>(c);
    }
    return static_cast<uint8_t>(sum % 256);
}

bool FIXMessageView::validate_checksum(std::string_view buffer) noexcept {
    const auto checksum_pos = buffer.rfind(kSoh);
    if (checksum_pos == std::string_view::npos || checksum_pos < 7) {
        return false;
    }

    const auto checksum_field = buffer.substr(checksum_pos + 1);
    if (!checksum_field.starts_with("10=")) {
        return false;
    }

    const auto calculated = compute_checksum(buffer.substr(0, checksum_pos + 1));
    const auto expected_str = checksum_field.substr(3);
    uint32_t expected = 0;
    const auto result = std::from_chars(expected_str.data(), expected_str.data() + expected_str.size(), expected);
    if (result.ec != std::errc()) {
        return false;
    }

    return calculated == static_cast<uint8_t>(expected);
}

bool FIXMessageView::parse(std::string_view buffer) noexcept {
    field_count_ = 0;
    valid_ = false;

    if (buffer.empty()) {
        return false;
    }

    if (!validate_checksum(buffer)) {
        return false;
    }

    size_t start = 0;
    size_t pos = buffer.find(kSoh);

    while (pos != std::string_view::npos) {
        if (!parse_field(buffer.substr(start, pos - start))) {
            return false;
        }
        start = pos + 1;
        pos = buffer.find(kSoh, start);
    }

    const auto begin_string = get(Tag::BeginString);
    if (begin_string != kBeginString) {
        return false;
    }

    valid_ = true;
    return true;
}

std::string_view FIXMessageView::get(Tag tag) const noexcept {
    const uint32_t tag_val = static_cast<uint32_t>(tag);
    for (size_t i = 0; i < field_count_; ++i) {
        if (fields_[i].tag == tag_val) {
            return fields_[i].value;
        }
    }
    return {};
}

bool FIXMessageView::has(Tag tag) const noexcept {
    return !get(tag).empty();
}

void FIXEncoder::append_uint(uint64_t value) noexcept {
    char tmp[20];
    char* p = tmp + sizeof(tmp);
    if (value == 0) {
        *--p = '0';
    } else {
        while (value > 0) {
            *--p = static_cast<char>('0' + (value % 10));
            value /= 10;
        }
    }
    const size_t len = static_cast<size_t>(tmp + sizeof(tmp) - p);
    std::memcpy(buffer_ + pos_, p, len);
    pos_ += len;
}

void FIXEncoder::append_int(int64_t value) noexcept {
    if (value < 0) {
        buffer_[pos_++] = '-';
        value = -value;
    }
    append_uint(static_cast<uint64_t>(value));
}

void FIXEncoder::add(Tag tag, std::string_view value) noexcept {
    append_uint(static_cast<uint32_t>(tag));
    append_char(kEquals);
    append_str(value);
    append_char(kSoh);
}

void FIXEncoder::add(Tag tag, uint64_t value) noexcept {
    append_uint(static_cast<uint32_t>(tag));
    append_char(kEquals);
    append_uint(value);
    append_char(kSoh);
}

void FIXEncoder::add(Tag tag, int64_t value) noexcept {
    append_uint(static_cast<uint32_t>(tag));
    append_char(kEquals);
    append_int(value);
    append_char(kSoh);
}

void FIXEncoder::add(Tag tag, uint32_t value) noexcept {
    add(tag, static_cast<uint64_t>(value));
}

void FIXEncoder::add(Tag tag, uint16_t value) noexcept {
    add(tag, static_cast<uint64_t>(value));
}

void FIXEncoder::add(Tag tag, char value) noexcept {
    append_uint(static_cast<uint32_t>(tag));
    append_char(kEquals);
    append_char(value);
    append_char(kSoh);
}

std::string_view FIXEncoder::finish(std::string_view msg_type) noexcept {
    pos_ = 0;

    add(Tag::BeginString, kBeginString);
    const size_t body_length_pos = pos_;

    append_uint(static_cast<uint32_t>(Tag::BodyLength));
    append_char(kEquals);
    constexpr size_t kBodyLengthDigits = 10;
    const size_t body_length_fill_pos = pos_;
    pos_ += kBodyLengthDigits;
    append_char(kSoh);

    add(Tag::MsgType, msg_type);

    const size_t body_start = pos_;

    return std::string_view(buffer_ + body_start, 0);
}

std::string_view FIXEncoder::finalize() noexcept {
    const size_t body_length = pos_ - (kBodyLengthDigits + 5);

    char tmp[20];
    char* p = tmp + sizeof(tmp);
    uint64_t bl = body_length;
    if (bl == 0) {
        *--p = '0';
    } else {
        while (bl > 0) {
            *--p = static_cast<char>('0' + (bl % 10));
            bl /= 10;
        }
    }

    const size_t len = static_cast<size_t>(tmp + sizeof(tmp) - p);
    const size_t pad = kBodyLengthDigits - len;
    for (size_t i = 0; i < pad; ++i) {
        buffer_[pos_ - body_length + i - 1] = ' ';
    }
    std::memcpy(buffer_ + pos_ - body_length + pad - 1, p, len);

    const uint8_t checksum = FIXMessageView::compute_checksum(
        std::string_view(buffer_, pos_)
    );

    append_uint(static_cast<uint32_t>(Tag::CheckSum));
    append_char(kEquals);

    char cs_buf[4];
    cs_buf[0] = static_cast<char>('0' + (checksum / 100) % 10);
    cs_buf[1] = static_cast<char>('0' + (checksum / 10) % 10);
    cs_buf[2] = static_cast<char>('0' + checksum % 10);
    cs_buf[3] = kSoh;
    append_str(std::string_view(cs_buf, 4));

    return std::string_view(buffer_, pos_);
}

FIXMessageView FIXCodec::parse(std::string_view buffer) noexcept {
    FIXMessageView msg;
    msg.parse(buffer);
    return msg;
}

bool FIXCodec::decode_new_order(const FIXMessageView& msg, OrderRequest& req) noexcept {
    req.type = OrderRequest::Type::NEW;

    uint64_t cl_ord_id = 0;
    if (!msg.get_value(Tag::ClOrdID, cl_ord_id)) {
        return false;
    }
    req.data.new_order.cl_ord_id = cl_ord_id;

    const auto symbol = msg.get(Tag::Symbol);
    req.data.new_order.symbol = symbol_to_id(symbol);

    const auto side = msg.get(Tag::Side);
    if (side.empty()) {
        return false;
    }
    req.data.new_order.side = (side[0] == static_cast<char>(Side::BUY))
        ? OrderSide::BUY
        : OrderSide::SELL;

    uint64_t qty = 0;
    if (!msg.get_value(Tag::OrderQty, qty)) {
        return false;
    }
    req.data.new_order.qty = qty;

    const auto ord_type = msg.get(Tag::OrdType);
    if (ord_type.empty()) {
        return false;
    }
    switch (ord_type[0]) {
        case static_cast<char>(OrdType::MARKET):
            req.data.new_order.ord_type = OrderType::MARKET;
            req.data.new_order.price = 0;
            break;
        case static_cast<char>(OrdType::LIMIT): {
            int64_t price = 0;
            if (!msg.get_value(Tag::Price, price)) {
                return false;
            }
            req.data.new_order.price = price;
            req.data.new_order.ord_type = OrderType::LIMIT;
            break;
        }
        case static_cast<char>(OrdType::STOP): {
            int64_t price = 0;
            if (!msg.get_value(Tag::Price, price)) {
                return false;
            }
            req.data.new_order.price = price;
            req.data.new_order.ord_type = OrderType::STOP;
            break;
        }
        default:
            return false;
    }

    req.arrival_time = current_timestamp();

    uint64_t display_qty = 0;
    if (msg.has(Tag::DisplayQty) && msg.get_value(Tag::DisplayQty, display_qty)) {
        req.data.new_order.display_qty = display_qty;
    } else {
        req.data.new_order.display_qty = 0;
    }

    return true;
}

bool FIXCodec::decode_cancel_order(const FIXMessageView& msg, OrderRequest& req) noexcept {
    req.type = OrderRequest::Type::CANCEL;

    uint64_t cl_ord_id = 0;
    if (!msg.get_value(Tag::ClOrdID, cl_ord_id)) {
        return false;
    }
    req.data.cancel.cl_ord_id = cl_ord_id;

    uint64_t order_id = 0;
    if (msg.has(Tag::OrderID) && msg.get_value(Tag::OrderID, order_id)) {
        req.data.cancel.order_id = order_id;
    } else {
        uint64_t orig_cl_ord_id = 0;
        if (!msg.get_value(Tag::OrigClOrdID, orig_cl_ord_id)) {
            return false;
        }
        req.data.cancel.order_id = orig_cl_ord_id;
    }

    req.arrival_time = current_timestamp();
    return true;
}

bool FIXCodec::decode_modify_order(const FIXMessageView& msg, OrderRequest& req) noexcept {
    req.type = OrderRequest::Type::MODIFY;

    uint64_t cl_ord_id = 0;
    if (!msg.get_value(Tag::ClOrdID, cl_ord_id)) {
        return false;
    }
    req.data.modify.cl_ord_id = cl_ord_id;

    uint64_t order_id = 0;
    if (!msg.get_value(Tag::OrderID, order_id)) {
        return false;
    }
    req.data.modify.order_id = order_id;

    int64_t new_price = 0;
    if (!msg.get_value(Tag::Price, new_price)) {
        return false;
    }
    req.data.modify.new_price = new_price;

    uint64_t new_qty = 0;
    if (!msg.get_value(Tag::OrderQty, new_qty)) {
        return false;
    }
    req.data.modify.new_qty = new_qty;

    req.arrival_time = current_timestamp();
    return true;
}

std::string_view FIXCodec::encode_execution_report(
    const OrderResponse& response,
    FIXEncoder& encoder
) noexcept {
    encoder.finish("8");

    encoder.add(Tag::OrderID, response.order_id);
    encoder.add(Tag::ClOrdID, response.cl_ord_id);

    char exec_type = '0';
    char ord_status = '0';
    switch (response.status) {
        case OrderStatus::NEW:
            exec_type = '0'; ord_status = '0'; break;
        case OrderStatus::PARTIAL_FILL:
            exec_type = '1'; ord_status = '1'; break;
        case OrderStatus::FILLED:
            exec_type = '2'; ord_status = '2'; break;
        case OrderStatus::CANCELLED:
            exec_type = '4'; ord_status = '4'; break;
        case OrderStatus::REJECTED:
            exec_type = '8'; ord_status = '8'; break;
    }

    encoder.add(Tag::ExecType, exec_type);
    encoder.add(Tag::OrdStatus, ord_status);
    encoder.add(Tag::Symbol, id_to_symbol(0));
    encoder.add(Tag::Side, static_cast<char>(Side::BUY));
    encoder.add(Tag::CumQty, response.cum_qty);
    encoder.add(Tag::LeavesQty, response.leaves_qty);

    if (response.price > 0) {
        encoder.add(Tag::LastPx, response.price);
    }

    return encoder.finalize();
}

std::string_view FIXCodec::encode_heartbeat(
    std::string_view test_req_id,
    FIXEncoder& encoder
) noexcept {
    encoder.finish("0");
    if (!test_req_id.empty()) {
        encoder.add(Tag::TestReqID, test_req_id);
    }
    return encoder.finalize();
}

std::string_view FIXCodec::encode_logon(
    std::string_view sender_comp_id,
    std::string_view target_comp_id,
    uint32_t heart_bt_int,
    FIXEncoder& encoder
) noexcept {
    encoder.finish("A");
    encoder.add(Tag::EncryptMethod, static_cast<uint32_t>(0));
    encoder.add(Tag::HeartBtInt, heart_bt_int);
    encoder.add(Tag::ResetSeqNumFlag, 'Y');
    encoder.add(Tag::SenderCompID, sender_comp_id);
    encoder.add(Tag::TargetCompID, target_comp_id);
    return encoder.finalize();
}

SymbolID FIXCodec::symbol_to_id(std::string_view symbol) noexcept {
    if (symbol.empty()) return 0;

    uint64_t hash = 14695981039346656037ULL;
    for (char c : symbol) {
        hash ^= static_cast<uint8_t>(c);
        hash *= 1099511628211ULL;
    }
    return static_cast<SymbolID>(hash % MAX_SYMBOLS);
}

std::string_view FIXCodec::id_to_symbol(SymbolID) noexcept {
    return "BTCUSDT";
}

}
}
