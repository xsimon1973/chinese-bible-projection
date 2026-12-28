#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sqlite_ro {

struct Row {
    std::vector<std::string> values;
};

// 只读 SQLite 3 B-Tree 解析器（无外部依赖，专为本地 cuvs.db 设计）
class Database {
public:
    bool open(const std::wstring& path, std::string* err = nullptr);
    bool isOpen() const { return pageSize_ != 0; }

    // 遍历普通表（table b-tree）的全部记录；返回 false 可提前中止
    bool scanTable(const std::string& tableName,
                   const std::function<bool(const Row&)>& visitor,
                   std::string* err = nullptr) const;

    bool hasTable(const std::string& tableName) const { return findTableRoot(tableName) != 0; }

    size_t pageSize() const { return pageSize_; }
    size_t pageCount() const { return pageCount_; }

private:
    std::vector<uint8_t> data_;
    size_t pageSize_ = 0;
    size_t reserved_ = 0;
    size_t pageCount_ = 0;

    const uint8_t* page(size_t pageNo) const;
    size_t usableSize() const { return pageSize_ - reserved_; }
    bool readVarint(const uint8_t* p, const uint8_t* end, uint64_t& value, size_t& used) const;
    uint16_t readU16(const uint8_t* p) const;
    uint32_t readU32(const uint8_t* p) const;
    uint32_t findTableRoot(const std::string& tableName) const;
    bool walkTableTree(uint32_t pageNo, const std::function<bool(const Row&)>& visitor) const;
    bool readPayload(uint64_t payloadLen, const uint8_t* local, size_t localLen,
                     uint32_t firstOverflow, std::string& out) const;
    bool decodeRecord(const std::string& payload, Row& row) const;
};

}  // namespace sqlite_ro
