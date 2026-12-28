#include "bible_data.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <regex>

#include <windows.h>

#include "utf8.h"

namespace {

bool startsWithNoCase(const std::string& s, const std::string& prefix) {
    return lowerAscii(s).compare(0, prefix.size(), lowerAscii(prefix)) == 0;
}

bool allDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

int toInt(const std::string& s) {
    try { return std::stoi(s); } catch (...) { return 0; }
}

// 去掉经文末尾的 CR/LF 与多余空白
std::string cleanVerseText(const std::string& s) {
    size_t b = s.size();
    while (b > 0 && (s[b - 1] == '\r' || s[b - 1] == '\n' || s[b - 1] == ' ')) --b;
    size_t a = 0;
    while (a < b && (s[a] == '\r' || s[a] == '\n')) ++a;
    return s.substr(a, b - a);
}

// 英文书卷名首字母大写：genesis -> Genesis，1 samuel -> 1 Samuel，song of songs -> Song of Songs
std::string englishDisplayName(const std::string& s) {
    static const char* smallWords[] = {"of", "the", "and", "in", "to", "for", "on", "at", "by", "with"};
    std::string out;
    size_t i = 0;
    bool firstWord = true;
    while (i <= s.size()) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        std::string word = s.substr(i, j - i);
        if (!word.empty()) {
            std::string lower = lowerAscii(word);
            bool small = false;
            if (!firstWord) {
                for (const char* w : smallWords) {
                    if (lower == w) { small = true; break; }
                }
            }
            if (small) {
                out += lower;
            } else {
                bool cap = true;
                for (char c : word) {
                    unsigned char uc = static_cast<unsigned char>(c);
                    if (std::isalpha(uc)) {
                        out += cap ? static_cast<char>(std::toupper(uc)) : c;
                        cap = false;
                    } else {
                        out += c;
                        if (c == '-' || c == '\'') cap = true;
                        else if (std::isdigit(uc)) cap = true;
                    }
                }
            }
            firstWord = false;
        }
        if (j >= s.size()) break;
        out += ' ';
        i = j + 1;
    }
    return out;
}

}  // namespace

void BibleDatabase::setData(std::vector<Book> books, std::vector<Verse> verses, bool english) {
    books_ = std::move(books);
    verses_ = std::move(verses);
    english_ = english;
    chapterRange_.clear();
    bookMaxChapter_.clear();
    bookMinChapter_.clear();

    std::sort(books_.begin(), books_.end(), [](const Book& a, const Book& b) { return a.id < b.id; });
    std::sort(verses_.begin(), verses_.end(), [](const Verse& a, const Verse& b) {
        if (a.bookid != b.bookid) return a.bookid < b.bookid;
        if (a.chapter != b.chapter) return a.chapter < b.chapter;
        return a.verse < b.verse;
    });

    for (const Verse& v : verses_) {
        int k = key(v.bookid, v.chapter);
        auto it = chapterRange_.find(k);
        if (it == chapterRange_.end()) {
            chapterRange_[k] = {v.verse, v.verse};
        } else {
            it->second.first = std::min(it->second.first, v.verse);
            it->second.second = std::max(it->second.second, v.verse);
        }
        auto& mx = bookMaxChapter_[v.bookid];
        mx = std::max(mx, v.chapter);
        auto& mn = bookMinChapter_[v.bookid];
        if (mn == 0 || v.chapter < mn) mn = v.chapter;
    }
}

bool BibleDatabase::load(const std::wstring& dbPath, std::string* err) {
    sqlite_ro::Database db;
    if (!db.open(dbPath, err)) return false;

    std::vector<Book> books;
    if (!db.scanTable("book", [&](const sqlite_ro::Row& r) {
            if (r.values.size() < 7) return true;
            Book b;
            b.id = toInt(r.values[0]);
            b.clong = r.values[1];
            b.cshort = r.values[2];
            b.elong = r.values[3];
            b.eshort = r.values[4];
            b.pylong = r.values[5];
            b.pyshort = r.values[6];
            books.push_back(std::move(b));
            return true;
        }, err)) {
        return false;
    }

    std::vector<Verse> verses;
    if (!db.scanTable("verse", [&](const sqlite_ro::Row& r) {
            if (r.values.size() < 5) return true;
            if (r.values[4] != "CUVS") return true;
            Verse v;
            v.bookid = toInt(r.values[0]);
            v.chapter = toInt(r.values[1]);
            v.verse = toInt(r.values[2]);
            v.content = cleanVerseText(r.values[3]);
            verses.push_back(std::move(v));
            return true;
        }, err)) {
        return false;
    }

    setData(std::move(books), std::move(verses));
    return true;
}

namespace {

std::wstring defaultVersionName(const std::string& code) {
    if (code == "CUVS") return L"和合本";
    if (code == "CUV") return L"和合本（繁体）";
    return utf8ToWide(code);
}

std::wstring defaultVersionLicense(const std::string& code) {
    if (code == "CUVS" || code == "CUV") return L"公有领域（Public Domain）";
    return L"未注明授权信息";
}

}  // namespace

int BibleLibrary::indexOfCode(const std::string& code) const {
    for (size_t i = 0; i < versions_.size(); ++i) {
        if (versions_[i].code == code) return static_cast<int>(i);
    }
    return -1;
}

bool BibleLibrary::addFile(const std::wstring& path, std::string* err) {
    sqlite_ro::Database db;
    if (!db.open(path, err)) return false;

    std::vector<Book> books;
    if (db.hasTable("book")) {
        if (!db.scanTable("book", [&](const sqlite_ro::Row& r) {
                if (r.values.size() < 7) return true;
                Book b;
                b.id = toInt(r.values[0]);
                b.clong = r.values[1];
                b.cshort = r.values[2];
                b.elong = r.values[3];
                b.eshort = r.values[4];
                b.pylong = r.values[5];
                b.pyshort = r.values[6];
                books.push_back(std::move(b));
                return true;
            }, err)) {
            return false;
        }
    }
    if (books.empty() && !dbs_.empty()) books = dbs_.front().books();
    if (books.empty()) {
        if (err) *err = "数据库缺少 book 表";
        return false;
    }

    // 可选的 version 表：code, name, license, lang（en 表示英文译本）
    struct Meta {
        std::wstring name;
        std::wstring license;
        bool english = false;
    };
    std::map<std::string, Meta> meta;
    std::vector<std::string> metaOrder;
    if (db.hasTable("version")) {
        db.scanTable("version", [&](const sqlite_ro::Row& r) {
            if (r.values.empty()) return true;
            const std::string& code = r.values[0];
            if (code.empty()) return true;
            Meta m;
            if (r.values.size() > 1) m.name = utf8ToWide(r.values[1]);
            if (r.values.size() > 2) m.license = utf8ToWide(r.values[2]);
            if (r.values.size() > 3) m.english = (lowerAscii(r.values[3]) == "en");
            meta[code] = m;
            if (std::find(metaOrder.begin(), metaOrder.end(), code) == metaOrder.end()) {
                metaOrder.push_back(code);
            }
            return true;
        }, nullptr);
    }

    // 单次扫描 verse 表，按 version 字段分组
    std::map<std::string, std::vector<Verse>> groups;
    if (!db.scanTable("verse", [&](const sqlite_ro::Row& r) {
            if (r.values.size() < 5) return true;
            std::string code = r.values[4].empty() ? std::string("CUVS") : r.values[4];
            Verse v;
            v.bookid = toInt(r.values[0]);
            v.chapter = toInt(r.values[1]);
            v.verse = toInt(r.values[2]);
            v.content = cleanVerseText(r.values[3]);
            if (v.content.empty()) return true;  // 跳过空缺经节
            groups[code].push_back(std::move(v));
            return true;
        }, err)) {
        return false;
    }
    if (groups.empty()) {
        if (err) *err = "verse 表中没有经文";
        return false;
    }

    std::vector<std::string> codes;
    for (const auto& c : metaOrder) {
        if (groups.count(c) && std::find(codes.begin(), codes.end(), c) == codes.end()) {
            codes.push_back(c);
        }
    }
    for (const auto& kv : groups) {
        if (std::find(codes.begin(), codes.end(), kv.first) == codes.end()) {
            codes.push_back(kv.first);
        }
    }

    for (const auto& code : codes) {
        if (indexOfCode(code) >= 0) continue;  // 已加载的版本不重复加载
        VersionInfo vi;
        vi.code = code;
        bool english = false;
        auto it = meta.find(code);
        if (it != meta.end()) {
            vi.name = it->second.name;
            vi.license = it->second.license;
            english = it->second.english;
        }
        vi.english = english;
        if (vi.name.empty()) vi.name = defaultVersionName(code);
        if (vi.license.empty()) vi.license = defaultVersionLicense(code);
        BibleDatabase bd;
        bd.setData(books, std::move(groups[code]), english);
        versions_.push_back(std::move(vi));
        dbs_.push_back(std::move(bd));
    }
    return true;
}

bool BibleLibrary::loadAll(const std::wstring& dir, std::string* err) {
    versions_.clear();
    dbs_.clear();

    if (!addFile(dir + L"\\cuvs.db", err)) return false;

    std::vector<std::wstring> files;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\versions\\*.db").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                files.push_back(dir + L"\\versions\\" + fd.cFileName);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(files.begin(), files.end());
    for (const auto& f : files) addFile(f, nullptr);

    if (versions_.empty()) {
        if (err) *err = "没有可用的圣经版本";
        return false;
    }
    return true;
}

const Book* BibleDatabase::findBook(int id) const {
    auto it = std::lower_bound(books_.begin(), books_.end(), id,
                               [](const Book& b, int v) { return b.id < v; });
    if (it != books_.end() && it->id == id) return &(*it);
    return nullptr;
}

std::vector<const Book*> BibleDatabase::matchBooks(const std::string& keyword) const {
    std::vector<const Book*> result;
    std::string kw = lowerAscii(trimAscii(keyword));
    if (kw.empty()) {
        for (const Book& b : books_) result.push_back(&b);
        return result;
    }
    for (const Book& b : books_) {
        if (startsWithNoCase(b.clong, kw) || startsWithNoCase(b.cshort, kw) ||
            startsWithNoCase(b.elong, kw) || startsWithNoCase(b.eshort, kw) ||
            startsWithNoCase(b.pylong, kw) || startsWithNoCase(b.pyshort, kw)) {
            result.push_back(&b);
        }
    }
    return result;
}

bool BibleDatabase::parseReference(const std::string& input, RefRange& out, std::string* err) const {
    std::string s = normalizeInput(input);
    // 折叠连续空格
    std::string norm;
    for (char c : s) {
        if (c == ' ' && !norm.empty() && norm.back() == ' ') continue;
        norm += c;
    }
    norm = trimAscii(norm);
    if (norm.empty()) {
        if (err) *err = "请输入经文索引";
        return false;
    }

    // 将尾部数字/分隔符剥离，剩余部分为书名
    static const std::regex tailRe(
        R"((.*?)\s*(\d+)\s*(?:[:.\-—\s]+\s*(\d+))?\s*(?:[:.\-—\s]+\s*(\d+))?\s*$)");
    std::smatch m;
    if (!std::regex_match(norm, m, tailRe)) {
        if (err) *err = "格式错误，示例：约翰福音 3:16-21 或 john 3 16 21";
        return false;
    }
    std::string bookName = trimAscii(m[1].str());
    if (bookName.empty() || !allDigits(m[2].str())) {
        if (err) *err = "书名或章号无效，示例：约翰福音 3:16-21";
        return false;
    }
    int chapter = toInt(m[2].str());
    bool hasStart = m[3].matched && allDigits(m[3].str());
    bool hasEnd = m[4].matched && allDigits(m[4].str());
    int start = hasStart ? toInt(m[3].str()) : 1;
    int end = hasEnd ? toInt(m[4].str()) : (hasStart ? start : 0);

    auto matches = matchBooks(bookName);
    if (matches.empty()) {
        if (err) *err = "未找到书卷：" + bookName;
        return false;
    }
    // 优先精确匹配（不区分大小写）
    const Book* chosen = nullptr;
    for (const Book* b : matches) {
        if (lowerAscii(b->clong) == lowerAscii(bookName) ||
            lowerAscii(b->cshort) == lowerAscii(bookName) ||
            lowerAscii(b->elong) == lowerAscii(bookName) ||
            lowerAscii(b->eshort) == lowerAscii(bookName) ||
            lowerAscii(b->pylong) == lowerAscii(bookName) ||
            lowerAscii(b->pyshort) == lowerAscii(bookName)) {
            chosen = b;
            break;
        }
    }
    if (!chosen) chosen = matches.front();

    int maxCh = chapterCount(chosen->id);
    if (maxCh == 0) {
        if (err) *err = "当前版本不包含《" + chosen->clong + "》（该版本可能仅含新约）";
        return false;
    }
    if (chapter < bookMinChapter_.at(chosen->id) || chapter > maxCh) {
        if (err) *err = "章号超出范围";
        return false;
    }
    int maxV = verseCount(chosen->id, chapter);
    if (maxV == 0) {
        if (err) *err = "该章没有经文";
        return false;
    }
    if (!hasStart) {
        start = 1;
        end = maxV;
    } else if (!hasEnd) {
        end = start;
    }
    if (start < 1 || start > maxV || end < start) {
        if (err) *err = "节号超出范围";
        return false;
    }
    end = std::min(end, maxV);

    out.bookId = chosen->id;
    out.chapter = chapter;
    out.startVerse = start;
    out.endVerse = end;
    return true;
}

std::vector<Verse> BibleDatabase::getVerses(int bookId, int chapter, int start, int end) const {
    std::vector<Verse> out;
    int maxV = verseCount(bookId, chapter);
    if (maxV == 0) return out;
    start = std::max(1, start);
    end = std::min(maxV, end);
    if (end < start) return out;

    Verse lo{bookId, chapter, start, ""};
    auto it = std::lower_bound(verses_.begin(), verses_.end(), lo,
                               [](const Verse& a, const Verse& b) {
                                   if (a.bookid != b.bookid) return a.bookid < b.bookid;
                                   if (a.chapter != b.chapter) return a.chapter < b.chapter;
                                   return a.verse < b.verse;
                               });
    for (; it != verses_.end() && it->bookid == bookId && it->chapter == chapter &&
           it->verse <= end; ++it) {
        out.push_back(*it);
    }
    return out;
}

int BibleDatabase::chapterCount(int bookId) const {
    auto it = bookMaxChapter_.find(bookId);
    return it == bookMaxChapter_.end() ? 0 : it->second;
}

int BibleDatabase::verseCount(int bookId, int chapter) const {
    auto it = chapterRange_.find(key(bookId, chapter));
    return it == chapterRange_.end() ? 0 : it->second.second;
}

std::string BibleDatabase::titleOf(int bookId, int chapter, int start, int end, bool abbreviate) const {
    const Book* b = findBook(bookId);
    if (!b) return "";
    std::string name;
    if (english_) {
        name = englishDisplayName(abbreviate ? b->eshort : b->elong);
    } else {
        name = abbreviate ? b->cshort : b->clong;
    }
    char buf[64];
    if (start == end) {
        std::snprintf(buf, sizeof(buf), " %d:%d", chapter, start);
    } else {
        std::snprintf(buf, sizeof(buf), " %d:%d-%d", chapter, start, end);
    }
    return name + buf;
}

bool BibleDatabase::locateNext(int& bookId, int& chapter, int& verse) const {
    auto it = chapterRange_.find(key(bookId, chapter));
    if (it != chapterRange_.end() && verse < it->second.second) {
        ++verse;
        return true;
    }
    int maxCh = chapterCount(bookId);
    if (chapter < maxCh) {
        ++chapter;
        if (chapterRange_.count(key(bookId, chapter))) {
            verse = chapterRange_.at(key(bookId, chapter)).first;
            return true;
        }
        return locateNext(bookId, chapter, verse);
    }
    size_t idx = 0;
    for (; idx < books_.size(); ++idx) if (books_[idx].id == bookId) break;
    if (idx + 1 < books_.size()) {
        bookId = books_[idx + 1].id;
        chapter = bookMinChapter_.at(bookId);
        verse = chapterRange_.count(key(bookId, chapter))
                    ? chapterRange_.at(key(bookId, chapter)).first : 1;
        return true;
    }
    return false;
}

bool BibleDatabase::locatePrev(int& bookId, int& chapter, int& verse) const {
    auto it = chapterRange_.find(key(bookId, chapter));
    if (it != chapterRange_.end() && verse > it->second.first) {
        --verse;
        return true;
    }
    int minCh = bookMinChapter_.at(bookId);
    if (chapter > minCh) {
        --chapter;
        auto p = chapterRange_.find(key(bookId, chapter));
        if (p != chapterRange_.end()) {
            verse = p->second.second;
            return true;
        }
        return locatePrev(bookId, chapter, verse);
    }
    size_t idx = 0;
    for (; idx < books_.size(); ++idx) if (books_[idx].id == bookId) break;
    if (idx > 0) {
        bookId = books_[idx - 1].id;
        chapter = bookMaxChapter_.at(bookId);
        auto p = chapterRange_.find(key(bookId, chapter));
        verse = p != chapterRange_.end() ? p->second.second : 1;
        return true;
    }
    return false;
}
