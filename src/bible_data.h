#pragma once

#include <map>
#include <string>
#include <vector>

#include "sqlite_reader.h"

struct Book {
    int id = 0;
    std::string clong, cshort, elong, eshort, pylong, pyshort;
};

struct Verse {
    int bookid = 0;
    int chapter = 0;
    int verse = 0;
    std::string content;  // UTF-8，不含换行
};

struct RefRange {
    int bookId = 0;
    int chapter = 0;
    int startVerse = 1;
    int endVerse = 1;
};

struct VersionInfo {
    std::string code;       // 版本代码，如 CUVS / WCB / KJV
    std::wstring name;      // 界面显示名，如 和合本
    std::wstring license;   // 版权/授权说明
    bool english = false;   // 英文译本：标题使用英文书卷名
};

class BibleDatabase {
public:
    bool load(const std::wstring& dbPath, std::string* err = nullptr);
    // 由已解析的书卷与经文构建索引（供多版本加载使用）
    void setData(std::vector<Book> books, std::vector<Verse> verses, bool english = false);

    const std::vector<Book>& books() const { return books_; }
    const Book* findBook(int id) const;

    // 与原软件 SQL like '{0}%' 一致：对 6 个名称字段做不区分大小写前缀匹配
    std::vector<const Book*> matchBooks(const std::string& keyword) const;

    // 解析 "<书名> <章>[:|<空格>]<起始节>[-|:|<空格>]<结束节>"
    bool parseReference(const std::string& input, RefRange& out, std::string* err = nullptr) const;

    // 取指定范围内的经文（自动裁剪到实际存在的章节与节号）
    std::vector<Verse> getVerses(int bookId, int chapter, int start, int end) const;

    int chapterCount(int bookId) const;
    int verseCount(int bookId, int chapter) const;
    std::string titleOf(int bookId, int chapter, int start, int end, bool abbreviate = false) const;

    // 经文定位辅助：判断某书卷/章/节是否存在
    bool locateNext(int& bookId, int& chapter, int& verse) const;
    bool locatePrev(int& bookId, int& chapter, int& verse) const;

private:
    std::vector<Book> books_;
    std::vector<Verse> verses_;
    std::map<int, std::pair<int, int>> chapterRange_;  // key = bookid*1000+chapter -> {minVerse,maxVerse}
    std::map<int, int> bookMaxChapter_;
    std::map<int, int> bookMinChapter_;
    bool english_ = false;

    static int key(int book, int chapter) { return book * 1000 + chapter; }
};

// 多版本圣经库：主库 cuvs.db + versions\*.db 扩展译本
class BibleLibrary {
public:
    bool loadAll(const std::wstring& dir, std::string* err = nullptr);

    const std::vector<VersionInfo>& versions() const { return versions_; }
    const std::vector<BibleDatabase>& dbs() const { return dbs_; }
    int indexOfCode(const std::string& code) const;

private:
    std::vector<VersionInfo> versions_;
    std::vector<BibleDatabase> dbs_;

    bool addFile(const std::wstring& path, std::string* err);
};
