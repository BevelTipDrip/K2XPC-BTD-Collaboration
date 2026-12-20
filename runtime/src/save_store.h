// Save data on disk: one folder per save, changed only as a whole.
//
// A change is prepared in <name>.tmp next to the save. When everything in it has reached the disk it is renamed to <name>.new, which is the
// moment the save counts as made. The old folder then moves to <name>.old, <name>.new takes its place and <name>.old is deleted. After a crash
// or power cut recover() finishes the swap if .new exists and discards .tmp otherwise, so a save is always the complete old or the complete new one.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

struct SaveInfo { std::string title, subtitle, detail, list_param; unsigned attribute = 0; };

class SaveStore {
public:
    explicit SaveStore(std::filesystem::path root) : root_(std::move(root)) {}
    ~SaveStore() { if (open_) abort(); }
    static bool valid_dir(const std::string& n);                        // A-Z 0-9 _ -, 1 to 31 characters
    static bool valid_file(const std::string& n);                       // 8.3 in the same alphabet; PARAM.SFO is the system's
    std::filesystem::path dir(const std::string& n) const { return root_ / n; }
    void recover(const std::string& name);
    bool exists(const std::string& name) const;
    bool info(const std::string& name, SaveInfo& out) const;            // false when PARAM.SFO is missing or damaged
    // one change at a time
    bool begin(const std::string& name, bool keep_files);
    bool write(const std::string& file, const void* d, size_t n, size_t offset, bool truncate);
    bool erase(const std::string& file);
    bool set_info(const SaveInfo& i);
    bool commit();
    void abort();
    static void (*step)(const char* what);                              // test hook, called before every change on disk
private:
    std::filesystem::path root_; std::string name_; bool open_ = false, committing_ = false;
    std::filesystem::path side(const char* ext) const { return root_ / (name_ + ext); }
};
