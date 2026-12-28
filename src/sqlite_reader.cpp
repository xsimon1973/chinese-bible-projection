#include "sqlite_reader.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace sqlite_ro {

namespace {

const char kMagic[] = "SQLite format 3";

std::string intToStr(int64_t v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(v));
    return buf;
}

}  // namespace

bool Database::open(const std::wstring& path, std::string* err) {
    pageSize_ = reserved_ = pageCount_ = 0;
    data_.clear();

    std::ifstream f(path.c_str(), std::ios::binary | std::ios::ate);
    if (!f) {
        if (err) *err = "无法打开数据库文件";
        return false;
    }
    const std::streamsize size = f.tellg();
    if (size < 100) {
        if (err) *err = "数据库文件过小";
        return false;
    }
    f.seekg(0, std::ios::beg);
    data_.resize(static_cast<size_t>(size));
    if (!f.read(reinterpret_cast<char*>(data_.data()), size)) {
        if (err) *err = "读取数据库失败";
        return false;
    }

    if (std::memcmp(data_.data(), kMagic, 15) != 0) {
        if (err) *err = "不是有效的 SQLite 数据库";
        return false;
    }
    uint16_t ps = readU16(data_.data() + 16);
    pageSize_ = (ps == 1) ? 65536 : ps;
    reserved_ = data_[20];
    if (pageSize_ < 512 || pageSize_ > 65536 || reserved_ >= pageSize_) {
        if (err) *err = "数据库页大小无效";
        return false;
    }
    pageCount_ = data_.size() / pageSize_;
    return true;
}

uint16_t Database::readU16(const uint8_t* p) const {
    return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

uint32_t Database::readU32(const uint8_t* p) const {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

const uint8_t* Database::page(size_t pageNo) const {
    if (pageNo == 0 || pageNo > pageCount_) return nullptr;
    return data_.data() + (pageNo - 1) * pageSize_;
}

bool Database::readVarint(const uint8_t* p, const uint8_t* end, uint64_t& value, size_t& used) const {
    value = 0;
    used = 0;
    for (int i = 0; i < 9; ++i) {
        if (p + used >= end) return false;
        uint8_t c = p[used++];
        if (i == 8) {
            value = (value << 8) | c;
            break;
        }
        value = (value << 7) | (c & 0x7f);
        if ((c & 0x80) == 0) break;
    }
    return true;
}

uint32_t Database::findTableRoot(const std::string& tableName) const {
    const uint8_t* p1 = page(1);
    if (!p1) return 0;
    const size_t hdr = 100;
    const uint8_t type = p1[hdr];
    if (type != 0x0d && type != 0x05) return 0;

    const size_t ptrOff = hdr + (type == 0x0d ? 8 : 12);
    const size_t nCells = readU16(p1 + hdr + 3);
    const uint8_t* end = data_.data() + pageSize_;

    for (size_t i = 0; i < nCells; ++i) {
        uint16_t cellOff = readU16(p1 + ptrOff + i * 2);
        if (cellOff < hdr || cellOff >= pageSize_) continue;
        const uint8_t* cp = p1 + cellOff;
        uint64_t payloadLen = 0;
        size_t used = 0;
        if (!readVarint(cp, end, payloadLen, used)) continue;
        cp += used;
        uint64_t rowid = 0;
        if (!readVarint(cp, end, rowid, used)) continue;
        cp += used;

        const size_t u = usableSize();
        const size_t maxLocal = u - 35;
        const size_t minLocal = ((u - 12) * 32 / 255) - 23;
        size_t localLen = static_cast<size_t>(std::min<uint64_t>(payloadLen, maxLocal));
        if (payloadLen > maxLocal) {
            localLen = minLocal + ((payloadLen - minLocal) % (u - 4));
            if (localLen > maxLocal) localLen = minLocal;
        }
        uint32_t overflow = 0;
        if (payloadLen > maxLocal) {
            if (cp + localLen + 4 > end) continue;
            overflow = readU32(cp + localLen);
        }
        std::string payload;
        if (!readPayload(payloadLen, cp, localLen, overflow, payload)) continue;

        Row row;
        if (!decodeRecord(payload, row) || row.values.size() < 5) continue;
        // sqlite_master: type, name, tbl_name, rootpage, sql
        if (row.values[0] == "table" && row.values[1] == tableName) {
            try {
                return static_cast<uint32_t>(std::stoul(row.values[3]));
            } catch (...) {
                return 0;
            }
        }
    }
    return 0;
}

bool Database::readPayload(uint64_t payloadLen, const uint8_t* local, size_t localLen,
                           uint32_t firstOverflow, std::string& out) const {
    out.clear();
    if (payloadLen > 64 * 1024 * 1024) return false;
    out.reserve(static_cast<size_t>(payloadLen));
    out.append(reinterpret_cast<const char*>(local), localLen);
    uint64_t remaining = payloadLen - localLen;
    uint32_t next = firstOverflow;
    const size_t u = usableSize();
    while (remaining > 0) {
        if (remaining + u - 4 < remaining) return false;
        const uint8_t* op = page(next);
        if (!op) return false;
        size_t take = static_cast<size_t>(std::min<uint64_t>(remaining, u - 4));
        out.append(reinterpret_cast<const char*>(op + 4), take);
        remaining -= take;
        if (remaining > 0) next = readU32(op);
    }
    return true;
}

bool Database::decodeRecord(const std::string& payload, Row& row) const {
    row.values.clear();
    const uint8_t* p = reinterpret_cast<const uint8_t*>(payload.data());
    const uint8_t* end = p + payload.size();
    uint64_t headerSize = 0;
    size_t used = 0;
    if (!readVarint(p, end, headerSize, used) || headerSize > payload.size() || headerSize == 0) return false;
    p += used;
    const uint8_t* hdrEnd = p + headerSize - used;
    const uint8_t* body = hdrEnd;

    std::vector<uint64_t> serials;
    while (p < hdrEnd) {
        uint64_t s = 0;
        if (!readVarint(p, hdrEnd, s, used)) return false;
        p += used;
        serials.push_back(s);
    }

    for (uint64_t s : serials) {
        if (body > end) return false;
        if (s == 0) {
            row.values.emplace_back();
        } else if (s <= 6) {
            static const int lens[] = {0, 1, 2, 3, 4, 6, 8};
            int n = lens[s];
            if (body + n > end) return false;
            uint64_t uv = 0;
            for (int i = 0; i < n; ++i) uv = (uv << 8) | body[i];
            int64_t v = static_cast<int64_t>(uv);
            if (s >= 2 && (body[0] & 0x80)) {
                // SQLite 整数以补码存储
                uv |= ~((uint64_t(1) << (n * 8)) - 1);
                v = static_cast<int64_t>(uv);
            }
            row.values.push_back(intToStr(v));
            body += n;
        } else if (s == 7) {
            if (body + 8 > end) return false;
            double v = 0;
            std::memcpy(&v, body, 8);
            char buf[48];
            std::snprintf(buf, sizeof(buf), "%g", v);
            row.values.emplace_back(buf);
            body += 8;
        } else if (s == 8 || s == 9) {
            row.values.emplace_back(s == 8 ? "0" : "1");
        } else if (s >= 12) {
            size_t n = static_cast<size_t>((s - 12) / 2);
            if (body + n > end) return false;
            row.values.emplace_back(reinterpret_cast<const char*>(body), n);
            body += n;
        } else {
            return false;  // 10/11 为保留值
        }
    }
    return true;
}

bool Database::walkTableTree(uint32_t pageNo, const std::function<bool(const Row&)>& visitor) const {
    const uint8_t* pg = page(pageNo);
    if (!pg) return false;
    const size_t hdr = (pageNo == 1) ? 100 : 0;
    const uint8_t type = pg[hdr];
    if (type != 0x05 && type != 0x0d) return false;

    const size_t nCells = readU16(pg + hdr + 3);
    const size_t ptrOff = hdr + (type == 0x0d ? 8 : 12);
    const uint8_t* end = data_.data() + (pageNo - 1) * pageSize_ + pageSize_;
    const size_t u = usableSize();
    const size_t maxLocal = u - 35;
    const size_t minLocal = ((u - 12) * 32 / 255) - 23;

    for (size_t i = 0; i < nCells; ++i) {
        uint16_t cellOff = readU16(pg + ptrOff + i * 2);
        if (cellOff < hdr || cellOff >= pageSize_) continue;
        const uint8_t* cp = pg + cellOff;

        if (type == 0x05) {
            if (cp + 4 > end) continue;
            uint32_t child = readU32(cp);
            cp += 4;
            if (!walkTableTree(child, visitor)) return false;
        } else {
            uint64_t rowid = 0;
            size_t used = 0;
            uint64_t payloadLen = 0;
            if (!readVarint(cp, end, payloadLen, used)) continue;
            cp += used;
            if (!readVarint(cp, end, rowid, used)) continue;
            cp += used;

            size_t localLen = static_cast<size_t>(std::min<uint64_t>(payloadLen, maxLocal));
            uint32_t overflow = 0;
            if (payloadLen > maxLocal) {
                localLen = minLocal + ((payloadLen - minLocal) % (u - 4));
                if (localLen > maxLocal) localLen = minLocal;
                if (cp + localLen + 4 > end) continue;
                overflow = readU32(cp + localLen);
            } else {
                if (cp + localLen > end) continue;
            }
            std::string payload;
            if (!readPayload(payloadLen, cp, localLen, overflow, payload)) continue;
            Row row;
            if (!decodeRecord(payload, row)) continue;
            if (!visitor(row)) return true;
        }
    }
    if (type == 0x05) {
        uint32_t right = readU32(pg + hdr + 8);
        if (!walkTableTree(right, visitor)) return false;
    }
    return true;
}

bool Database::scanTable(const std::string& tableName,
                         const std::function<bool(const Row&)>& visitor,
                         std::string* err) const {
    uint32_t root = findTableRoot(tableName);
    if (root == 0) {
        if (err) *err = "找不到表: " + tableName;
        return false;
    }
    if (!walkTableTree(root, visitor)) {
        if (err) *err = "解析表数据失败: " + tableName;
        return false;
    }
    return true;
}

}  // namespace sqlite_ro
