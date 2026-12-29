#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

constexpr int LFS_ERR_OK = 0;
constexpr int LFS_ERR_IO = -5;
constexpr int LFS_O_RDONLY = 1;
constexpr int LFS_O_WRONLY = 2;
constexpr int LFS_O_CREAT = 0x100;
constexpr int LFS_O_TRUNC = 0x400;

struct lfs_file_t {
  std::string name;
};

struct lfs_dir_t {};

namespace Pinetime::Controllers {
  /** Files in memory. One operation can be made to fail. */
  class FS {
  public:
    enum class Op { None, Open, Write, Close, Rename };
    Op broken = Op::None;
    int writes = 0;
    std::map<std::string, std::vector<uint8_t>> files;

    int FileOpen(lfs_file_t* file, const char* name, int flags) {
      if ((flags & LFS_O_CREAT) != 0) {
        writes++;
        if (broken == Op::Open) {
          return LFS_ERR_IO;
        }
        files[name].clear();
      } else if (!files.contains(name)) {
        return LFS_ERR_IO;
      }
      file->name = name;
      return LFS_ERR_OK;
    }

    int FileRead(lfs_file_t* file, uint8_t* data, uint32_t size) {
      const auto& content = files[file->name];
      const auto count = std::min<size_t>(size, content.size());
      std::copy_n(content.begin(), count, data);
      return count;
    }

    int FileWrite(lfs_file_t* file, const uint8_t* data, uint32_t size) {
      files[file->name].assign(data, data + size);
      return broken == Op::Write ? LFS_ERR_IO : size;
    }

    int FileClose(lfs_file_t* file) {
      return broken == Op::Close && file->name == "/routine/new.dat" ? LFS_ERR_IO : LFS_ERR_OK;
    }

    int Rename(const char* from, const char* to) {
      if (broken == Op::Rename) {
        return LFS_ERR_IO;
      }
      files[to] = files[from];
      files.erase(from);
      return LFS_ERR_OK;
    }

    int DirOpen(const char*, lfs_dir_t*) {
      return LFS_ERR_OK;
    }

    int DirClose(lfs_dir_t*) {
      return LFS_ERR_OK;
    }

    int DirCreate(const char*) {
      return LFS_ERR_OK;
    }
  };
}
