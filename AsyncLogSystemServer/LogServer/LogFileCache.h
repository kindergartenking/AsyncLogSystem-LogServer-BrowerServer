#pragma once
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <list>
#include <memory>
#include <boost/filesystem.hpp>

namespace fs = boost::filesystem;

class LogFileCache {
public:
    // 构造函数：指定最大缓存文件句柄数量（默认100，可根据需求调整）
    explicit LogFileCache(size_t max_cache_size = 100)
        : max_cache_size_(max_cache_size) {
    }

    // 析构函数：关闭所有缓存的文件句柄
    ~LogFileCache() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& item : cache_) {
            if (item.second.stream->is_open()) {
                item.second.stream->flush();
                item.second.stream->close();
            }
        }
    }

    // 禁止拷贝和移动
    LogFileCache(const LogFileCache&) = delete;
    LogFileCache& operator=(const LogFileCache&) = delete;

    // 获取文件句柄（线程安全）
    std::shared_ptr<std::ofstream> getFileStream(const fs::path& file_path) {
        std::lock_guard<std::mutex> lock(mutex_);

        // 1. 如果文件已在缓存中，更新访问顺序并返回
        auto it = cache_.find(file_path.string());
        if (it != cache_.end()) {
            // 把这个文件移到访问顺序列表的最前面（表示最近使用）
            access_order_.erase(it->second.access_iter);
            access_order_.push_front(file_path.string());
            it->second.access_iter = access_order_.begin();
            return it->second.stream;
        }

        // 2. 如果缓存已满，淘汰最久未用的文件句柄
        if (cache_.size() >= max_cache_size_) {
            evictLRU();
        }

        // 3. 打开新文件句柄
        auto stream = std::make_shared<std::ofstream>(
            file_path.string(),
            std::ios::app | std::ios::out
        );

        if (!stream->is_open()) {
            return nullptr;
        }

        // 4. 加入缓存和访问顺序列表
        access_order_.push_front(file_path.string());
        cache_.emplace(
            file_path.string(),
            CacheEntry{ stream, access_order_.begin() }
        );

        return stream;
    }

private:
    // 缓存条目：文件流 + 访问顺序迭代器
    struct CacheEntry {
        std::shared_ptr<std::ofstream> stream;
        std::list<std::string>::iterator access_iter;
    };

    // 淘汰最久未用的文件句柄
    void evictLRU() {
        if (access_order_.empty()) {
            return;
        }

        // 访问顺序列表的最后一个是最久未用的
        std::string lru_path = access_order_.back();
        access_order_.pop_back();

        // 关闭文件并从缓存移除
        auto it = cache_.find(lru_path);
        if (it != cache_.end()) {
            if (it->second.stream->is_open()) {
                it->second.stream->flush();
                it->second.stream->close();
            }
            cache_.erase(it);
        }
    }

    size_t max_cache_size_;                          // 最大缓存数量
    std::unordered_map<std::string, CacheEntry> cache_; // 缓存：路径 -> 条目
    std::list<std::string> access_order_;            // 访问顺序：最近使用的在前面
    std::mutex mutex_;                                // 保护缓存的互斥锁
};